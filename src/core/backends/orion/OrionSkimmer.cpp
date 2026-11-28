#include "core/backends/orion/OrionSkimmer.h"

#include "core/CtyDatParser.h"
#include "core/backends/orion/MasterScp.h"
#include "core/backends/orion/OrionSkimmerFeed.h"
#ifdef AETHER_ORION_SDRPLAY
#include "core/backends/orion/rtty/RttySkimmer.h"
#endif
#include "core/backends/orion/skimmer/SkimServer.h"
#include "core/backends/orion/skimmer/SkimmerEngine.h"
#ifdef AETHER_ORION_SDRPLAY
#include "core/backends/orion/skimmer/SkimStft.h"
#endif

#include <QDir>
#include <QFile>
#include <QLoggingCategory>

#include <algorithm>

Q_DECLARE_LOGGING_CATEGORY(lcOrion)

namespace AetherSDR::orion {


OrionSkimmer::OrionSkimmer(double inputRate, const Settings& settings, QObject* parent)
    : QObject(parent)
    , m_engine(std::make_unique<skim::SkimmerEngine>(inputRate,
                                                     std::clamp(settings.channels, 4, 64)))
    , m_cty(std::make_unique<CtyDatParser>())
    , m_settings(settings)
{
    m_feed = std::make_unique<OrionSkimmerFeed>(m_engine.get());

    // Calls whose prefix maps to no country are decode artifacts (the
    // console's rule, with AetherSDR's own cty.dat).
    m_ctyLoaded = settings.ctyPath.startsWith(QLatin1Char(':'))
        ? m_cty->loadFromResource(settings.ctyPath)
        : m_cty->loadFromFile(settings.ctyPath);
    if (m_ctyLoaded) {
        CtyDatParser* cty = m_cty.get();
        m_engine->setCallValidator([cty](const QString& call) {
            return cty->entityForCallsign(call) != nullptr;
        });
    } else {
        qCWarning(lcOrion) << "Skimmer: no cty.dat at" << settings.ctyPath
                           << "- calls are checked by shape and repetition only";
    }
    const QSet<QString> known = loadMasterScp(settings.masterScpPath);
    m_knownCalls = known.size();
    m_engine->setKnownCalls(known);

    connect(m_engine.get(), &skim::SkimmerEngine::spotFound, this, &OrionSkimmer::spotFound);
    m_feed->start();

    // The RTTY bank: IQ in on its own feed (no LO gate: it follows the LO
    // itself), the same cty.dat and MASTER.SCP checks as the CW bank.
#ifdef AETHER_ORION_SDRPLAY
    m_rtty = new rtty::RttySkimmer(inputRate, 16, this);
    if (m_ctyLoaded) {
        CtyDatParser* cty = m_cty.get();
        m_rtty->setCallValidator([cty](const QString& call) {
            return cty->entityForCallsign(call) != nullptr;
        });
    }
    m_rtty->setKnownCalls(known);
    m_rtty->setMyCall(settings.spotterCall);
    rtty::RttySkimmer* rtty = m_rtty;
    m_rttyFeed = std::make_unique<OrionSkimmerFeed>(
        [rtty](const std::complex<float>* d, std::size_t n) { rtty->processIq(d, n); },
        /*gateOnLayoutLo=*/false);
    m_rttyFeed->setPaused(true);
    m_rttyFeed->start();
    connect(m_rtty, &rtty::RttySkimmer::spotFound, this, &OrionSkimmer::rttySpotFound);
#endif
#ifdef AETHER_ORION_SDRPLAY
    // The SKIM waterfall's STFT, on its own feed thread (stage 2).
    m_stft = new skim::SkimStft(inputRate, this);
    skim::SkimStft* stft = m_stft;
    m_viewFeed = std::make_unique<OrionSkimmerFeed>(
        [stft](const std::complex<float>* d, std::size_t n) { stft->processIq(d, n); },
        /*gateOnLayoutLo=*/false);
    m_viewFeed->setPaused(true);
    m_viewFeed->start();
#endif
}

void OrionSkimmer::setViewActive(bool active)
{
    if (!m_stft || !m_viewFeed) {
        return;
    }
    m_stft->setEnabled(active);
    m_viewFeed->setPaused(!active);
}

OrionSkimmer::~OrionSkimmer()
{
    // The feeds' workers call into the engine and the STFT: they stop first.
    m_feed->stop();
    if (m_rttyFeed) {
        m_rttyFeed->stop();
    }
    if (m_viewFeed) {
        m_viewFeed->stop();
    }
    if (m_server) {
        m_server->stop();
    }
}

bool OrionSkimmer::startServer(QString* error)
{
    if (m_settings.telnetPort <= 0) {
        return true;
    }
    m_server = std::make_unique<skim::SkimServer>();
    if (!m_settings.spotterCall.isEmpty()) {
        m_server->setSpotterCall(m_settings.spotterCall);
    }
    if (!m_server->start(static_cast<quint16>(m_settings.telnetPort))) {
        if (error) {
            *error = tr("cannot listen on localhost:%1").arg(m_settings.telnetPort);
        }
        m_server.reset();
        return false;
    }
    connect(m_engine.get(), &skim::SkimmerEngine::spotFound, m_server.get(),
            &skim::SkimServer::announce);
#ifdef AETHER_ORION_SDRPLAY
    if (m_rtty) {
        connect(m_rtty, &rtty::RttySkimmer::spotFound, m_server.get(),
                [srv = m_server.get()](const QString& call, qint64 hz, bool) {
                    srv->announceRtty(call, hz);
                });
    }
#endif
    return true;
}

quint16 OrionSkimmer::serverPort() const
{
    return m_server && m_server->active() ? m_server->port() : 0;
}

int OrionSkimmer::serverClients() const
{
    return m_server ? m_server->clientCount() : 0;
}

void OrionSkimmer::setActive(bool active)
{
    if (active == m_engine->enabled()) {
        return;
    }
    m_engine->setEnabled(active);   // off frees every channel
    m_feed->setPaused(!active);
    if (!active) {
        m_feed->setLayoutLo(0);     // nothing passes until the next layout
    }
}

bool OrionSkimmer::isActive() const
{
    return m_engine->enabled();
}

void OrionSkimmer::onFullSpectrum(const std::vector<float>& db, int spanHz, qint64 loHz,
                                  qint64 dialHz)
{
#ifdef AETHER_ORION_SDRPLAY
    if (m_rtty && m_rtty->enabled()) {
        // Follows the dial and the LO, expires channels, parks free ones on
        // new finds (the console ran this once a second; the capture
        // spectrum arrives every 2.5 s while either bank is on).
        m_rtty->update(dialHz, static_cast<int>(loHz - dialHz), spanHz);
    }
#endif
    if (!m_engine->enabled()) {
        return;
    }
    m_engine->updateFromSpectrum(db, spanHz, dialHz, static_cast<int>(loHz - dialHz));
    m_feed->setLayoutLo(loHz);
}

void OrionSkimmer::setRttyActive(bool active)
{
#ifdef AETHER_ORION_SDRPLAY
    if (!m_rtty || active == m_rtty->enabled()) {
        return;
    }
    m_rtty->setEnabled(active);        // off frees every channel
    m_rttyFeed->setPaused(!active);
#else
    Q_UNUSED(active)
#endif
}

bool OrionSkimmer::isRttyActive() const
{
#ifdef AETHER_ORION_SDRPLAY
    return m_rtty && m_rtty->enabled();
#else
    return false;
#endif
}

int OrionSkimmer::rttyActiveChannels() const
{
    int n = 0;
#ifdef AETHER_ORION_SDRPLAY
    if (m_rtty) {
        for (const auto& c : m_rtty->channelInfo()) {
            n += c.active ? 1 : 0;
        }
    }
#endif
    return n;
}

void OrionSkimmer::setChannelCount(int channels)
{
    m_engine->setChannelCount(std::clamp(channels, 4, 64));
}

int OrionSkimmer::activeChannels() const
{
    int n = 0;
    for (const auto& c : m_engine->channelInfo()) {
        n += c.active ? 1 : 0;
    }
    return n;
}

int OrionSkimmer::channelCount() const
{
    return m_engine->channelCount();
}

quint64 OrionSkimmer::droppedSamples() const
{
    return m_feed->droppedSamples();
}

}  // namespace AetherSDR::orion
