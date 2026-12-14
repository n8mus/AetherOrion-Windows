#include "gui/orion/OrionRttyUi.h"

#include <QAction>
#include <QDateTime>
#include <QDockWidget>
#include <QKeySequence>
#include <QMainWindow>
#include <QMap>
#include <QMenu>
#include <QPointer>
#include <QStatusBar>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <vector>

#include "core/AppSettings.h"
#include "core/DecoderPcmAdapter.h"
#include "core/backends/orion/log/LogbookIndex.h"
#include "core/backends/orion/OrionBackend.h"
#include "core/backends/orion/rtty/RttyEngine.h"
#include "gui/AppletPanel.h"
#include "gui/SpectrumWidget.h"
#include "gui/orion/OrionContestHost.h"
#ifdef AETHER_ORION_CONTEST
#include "gui/orion/OrionContestUi.h"
#endif
#include "gui/orion/OrionCwUi.h"
#include "gui/orion/OrionDeckArrows.h"
#include "gui/orion/OrionLogbookUi.h"
#include "gui/orion/OrionRttyDeck.h"
#include "gui/orion/OrionRttyTx.h"
#include "gui/orion/OrionRotorApplet.h"
#include "core/backends/orion/contest/CtyLookup.h"
#include "core/backends/orion/log/OrionLogbook.h"
#include "models/DecoderAudioModel.h"
#include "gui/orion/OrionTuningIndicatorUi.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "models/SpotModel.h"

namespace AetherSDR {

using orion::contest::CtyLookup;
using orion::contest::OrionContestCallbook;
using orion::contest::OrionContestRotor;
using orion::rtty::RttyDeck;
using orion::rtty::RttyEngine;
using orion::rtty::OrionRttyTx;
using orion::OrionBackend;

namespace {
QPointer<QDockWidget> g_dock;
QPointer<QAction> g_deckAction;
QPointer<RttyDeck> g_deck;

// The contest deck's seam into the modem the panel owns (set at the end of
// installOrionRttyDeck, which keeps the objects in its own shared state).
std::function<RttyEngine*()> g_engineFn;
std::function<void(bool)> g_listenFn;
std::function<bool(const QString&)> g_sendFn;
std::function<void()> g_abortFn;

// The console's cty.dat reader, loaded once from AetherSDR's own copy.
const CtyLookup& cty()
{
    static CtyLookup lookup;
    static bool tried = false;
    if (!tried) {
        tried = true;
        lookup.load(QStringLiteral(":/cty.dat"));
    }
    return lookup;
}
}  // namespace

RttyEngine* orionRttyEngine() { return g_engineFn ? g_engineFn() : nullptr; }
void orionRttyListen(bool on) { if (g_listenFn) g_listenFn(on); }
bool orionRttySend(const QString& text) { return g_sendFn && g_sendFn(text); }
void orionRttyAbort() { if (g_abortFn) g_abortFn(); }

bool setOrionRttyDeckVisible(bool on)
{
    if (!g_deckAction) {
        return false;
    }
    if (g_deckAction->isChecked() != on) {
        g_deckAction->setChecked(on);
    }
    return true;
}

void installOrionRttyDeck(QMainWindow* window, QMenu* menu, RadioModel* model,
                          AudioEngine* audio, std::function<SliceModel*()> activeSlice,
                          std::function<void(const QString&, double, const QString&)> spot)
{
    auto* act = menu->addAction(QObject::tr("RTTY panel"));
    act->setCheckable(true);
    act->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Y")));
    act->setToolTip(QObject::tr("The RTTY deck under the spectrum: the console's modem reading "
                                "the slice's audio, CALL/NAME/RST entry with LOG IT, F1-F12, "
                                "a type-to-send pane. F-keys and Enter transmit through the SignaLink."));
    g_deckAction = act;

    const auto say = [window](const QString& text, int ms) {
        if (window->statusBar()) window->statusBar()->showMessage(text, ms);
    };
    const auto rigHz = [activeSlice]() -> qint64 {
        SliceModel* s = activeSlice ? activeSlice() : nullptr;
        return s ? qint64(std::llround(s->frequency() * 1e6)) : 0;
    };

    auto deck = std::make_shared<QPointer<RttyDeck>>();
    auto engine = std::make_shared<QPointer<RttyEngine>>();
    auto rxAudio = std::make_shared<std::unique_ptr<DecoderAudioModel>>();
    auto tx = std::make_shared<QPointer<OrionRttyTx>>();
    // An RTTY contest is listening (the contest deck's seam): the RY lines
    // stay up although the panel's own deck is hidden.
    auto contestListening = std::make_shared<bool>(false);

    // The radio's RTTY mode. The Orion has no RTTY mode of its own: RTTY is
    // a sideband (the console's rule): the one you are on stays if it is USB
    // or LSB, anything else (CW, AM, FM) goes to LSB, the convention. What
    // was there before is put back when neither the panel nor an RTTY
    // contest is up — unless the operator has changed the mode since.
    auto savedMode = std::make_shared<QString>();      // empty: nothing to restore
    auto appliedMode = std::make_shared<QString>();    // what we set, to see a later change
    // The TX filter: RTTY wants at least 2800 Hz (the console's rule); the
    // backend keeps the operator's width and puts it back.
    const auto txFloor = [model](bool on) {
        if (auto* ob = model ? dynamic_cast<OrionBackend*>(model->backend()) : nullptr)
            ob->setRttyTxFloor(on);
    };
    const auto enterRttyMode = [=] {
        txFloor(true);
        SliceModel* s = activeSlice ? activeSlice() : nullptr;
        if (!s || !savedMode->isEmpty()) return;
        const QString cur = s->mode().toUpper();
        if (cur == QLatin1String("USB") || cur == QLatin1String("LSB")) return;
        *savedMode = s->mode();
        *appliedMode = QStringLiteral("LSB");
        s->setMode(*appliedMode);
        say(QObject::tr("RTTY: the radio goes to LSB (%1 comes back when RTTY closes)")
                .arg(*savedMode), 6000);
    };
    const auto leaveRttyMode = [=](bool stillWanted) {
        if (stillWanted) return;
        txFloor(false);
        if (savedMode->isEmpty()) return;
        SliceModel* s = activeSlice ? activeSlice() : nullptr;
        if (s && s->mode().toUpper() == *appliedMode) s->setMode(*savedMode);
        savedMode->clear();
    };

    // The tone pair on the pans: the mark and the space, as RF about the
    // dial (LSB puts the higher audio tone lower in RF, USB the other way).
    const auto pushTones = [=](bool shown) {
        double loMhz = 0.0, hiMhz = 0.0;
        bool on = false;
        SliceModel* s = activeSlice ? activeSlice() : nullptr;
        // The VFO flag's tuning indicator reads the same mark, shift and sideband.
        if (shown && s && *engine) {
            orionTuningIndicatorRtty(true, int(std::lround((*engine)->effectiveMarkHz())),
                                     (*engine)->settings().shiftHz,
                                     s->mode().toUpper().startsWith(QLatin1String("LSB")));
        } else {
            orionTuningIndicatorRtty(false, 0, 0, true);
        }
        if (shown && s && *engine) {
            const auto& st = (*engine)->settings();
            const double dial = s->frequency();
            const bool lsb = s->mode().toUpper().startsWith(QLatin1String("LSB"));
            const double mark = (*engine)->effectiveMarkHz();
            const double space = mark + st.shiftHz;
            const double sign = lsb ? -1.0 : 1.0;
            loMhz = dial + sign * mark / 1e6;
            hiMhz = dial + sign * space / 1e6;
            on = true;
        }
        for (auto* pan : window->findChildren<SpectrumWidget*>()) {
            pan->setOrionDigiTones(on, loMhz, hiMhz);
        }
    };

    const auto build = [=] {
        if (*deck) return;
        // The modem, at AetherSDR's decoder PCM rate.
        auto* eng = new RttyEngine(DecoderPcmBlock::kSampleRateHz, window);
        *engine = eng;
        eng->apply(RttyEngine::loadSettings(), /*save=*/false);
        eng->setMyCall(AppSettings::instance().value(QStringLiteral("StationCallsign")).toString());

        OrionRotorApplet* applet = nullptr;
        if (auto* panel = window->findChild<AppletPanel*>()) applet = panel->orionRotorApplet();
        auto* rotor = new OrionContestRotor(applet, window);
        auto* callbook = new OrionContestCallbook(window);
        orion::logbook::LogbookIndex* idx = nullptr;
#ifdef AETHER_ORION_LOGBOOK
        if (orion::logbook::OrionLogbook* book = orionLogbook()) idx = book->index();
#endif
        auto* d = new RttyDeck(eng, idx, &cty(), rotor, callbook, window);
        *deck = d;
#ifdef AETHER_ORION_LOGBOOK
        d->setContext(orionQsoContext());
#endif

        // Receive: the active slice's audio, 24 kHz mono, into the demod.
        *rxAudio = std::make_unique<DecoderAudioModel>(*model, DecoderAudioModel::Consumer::Rtty);
        QObject::connect(rxAudio->get(), &DecoderAudioModel::pcmReady, eng,
                         [eng](const DecoderPcmBlock& block) {
                             if (!block.samples.isEmpty()) {
                                 eng->feedAudio(block.samples.constData(), block.samples.size());
                             }
                         });
        QObject::connect(eng, &RttyEngine::textDecoded, d, &RttyDeck::appendRead);
        // Calls heard in CQ / DE patterns: onto the band map as RTTY spots.
        QObject::connect(eng, &RttyEngine::heard, window, [=](const QString& call, bool) {
            if (!model) return;
            const qint64 hz = rigHz();
            if (hz <= 0) return;
            static int nextRttyId = -800000;
            QMap<QString, QString> kvs;
            kvs[QStringLiteral("callsign")] = call;
            kvs[QStringLiteral("rx_freq")] = QString::number(hz / 1e6, 'f', 6);
            kvs[QStringLiteral("tx_freq")] = QString::number(hz / 1e6, 'f', 6);
            kvs[QStringLiteral("source")] = QStringLiteral("RTTY");
            kvs[QStringLiteral("mode")] = QStringLiteral("RTTY");
            kvs[QStringLiteral("lifetime_seconds")] = QString::number(10 * 60);
            kvs[QStringLiteral("timestamp")] = QString::number(QDateTime::currentSecsSinceEpoch());
            kvs[QStringLiteral("color")] = QStringLiteral("#FF5DB2F0");
            model->spotModel().applySpotStatus(nextRttyId--, kvs);
        });

        // LOG from the deck: the shared record into the station log.
        QObject::connect(d, &RttyDeck::logRequested, window, [=] {
#ifdef AETHER_ORION_LOGBOOK
            bool ok = false;
            const QString line = orionLogFromContext(rigHz(), QStringLiteral("RTTY"), &ok);
            say(line, ok ? 4000 : 6000);
            if (ok && *deck) (*deck)->clearForNext();
#else
            say(QObject::tr("The station log is not built in (Qt6::Sql missing)."), 6000);
#endif
        });
        QObject::connect(d, &RttyDeck::spotDxRequested, window,
                         [spot, say](const QString& call, qint64 hz) {
                             if (!spot) {
                                 say(QObject::tr("spot NOT sent — no cluster hook"), 4000);
                                 return;
                             }
                             spot(call, hz / 1e6, QString());
                         });
        // Transmit: the producer keys and paces; the deck only asks.
        auto* xmit = new OrionRttyTx(model, audio, eng, window);
        *tx = xmit;
        QObject::connect(xmit, &OrionRttyTx::activeChanged, d, &RttyDeck::showTx);
        QObject::connect(xmit, &OrionRttyTx::finished, window, [say](bool aborted, const QString& why) {
            if (aborted) say(QObject::tr("RTTY: %1").arg(why), 6000);
        });
        const auto beginOver = [=]() -> bool {
            if (xmit->active()) return true;
            QString why;
            if (!xmit->begin(activeSlice ? activeSlice() : nullptr, &why)) {
                say(QObject::tr("RTTY TX: %1").arg(why), 6000);
                return false;
            }
            return true;
        };
        // An F-key or Enter: one over, or more text into the one running;
        // `hold` (the TX button down) keeps the key up after it.
        QObject::connect(d, &RttyDeck::sendRequested, window, [=](const QString& text, bool hold) {
            if (!beginOver()) return;
            xmit->send(text);
            if (!hold) xmit->end();
        });
        QObject::connect(d, &RttyDeck::txHoldChanged, window, [=](bool on) {
            if (on) {
                beginOver();
            } else if (xmit->active()) {
                xmit->end();
            }
        });
        QObject::connect(d, &RttyDeck::abortRequested, window, [=] {
            if (xmit->active()) xmit->abort(QObject::tr("stopped by the operator"));
        });
        // NARROW: 500 Hz on the tone pair, through the slice's filter.
        QObject::connect(d, &RttyDeck::narrowRequested, window, [=](bool on) {
            SliceModel* s = activeSlice ? activeSlice() : nullptr;
            if (!s || !*engine) return;
            if (on) {
                const auto& st = (*engine)->settings();
                const int lo = st.markHz - 100;
                const int hi = st.markHz + st.shiftHz + 100;
                const bool lsb = s->mode().toUpper().startsWith(QLatin1String("LSB"));
                if (lsb) s->setFilterWidth(-hi, -lo);
                else s->setFilterWidth(lo, hi);
            } else {
                s->setFilterWidth(s->mode().toUpper().startsWith(QLatin1String("LSB")) ? -2800 : 100,
                                  s->mode().toUpper().startsWith(QLatin1String("LSB")) ? -100 : 2800);
            }
            (*deck)->showNarrow(on);
        });
        // ←/→: the next spot up or down the band under the dial.
        QObject::connect(d, &RttyDeck::walkSpots, window, [=](int dir) {
            SliceModel* s = activeSlice ? activeSlice() : nullptr;
            if (!s || !model) return;
            const QString band =
                orion::logbook::LogbookIndex::bandForHz(qint64(std::llround(s->frequency() * 1e6)));
            std::vector<const SpotData*> spots;
            for (auto it = model->spotModel().spots().cbegin();
                 it != model->spotModel().spots().cend(); ++it) {
                if (it->rxFreqMhz <= 0.0 || it->callsign.isEmpty()) continue;
                if (orion::logbook::LogbookIndex::bandForHz(qint64(std::llround(it->rxFreqMhz * 1e6)))
                    != band) continue;
                spots.push_back(&*it);
            }
            std::sort(spots.begin(), spots.end(), [](const SpotData* a, const SpotData* b) {
                return a->rxFreqMhz < b->rxFreqMhz;
            });
            const double here = s->frequency();
            const double eps = 0.0000201;
            const SpotData* pick = nullptr;
            if (dir > 0) {
                for (const SpotData* sp : spots) if (sp->rxFreqMhz > here + eps) { pick = sp; break; }
            } else {
                for (auto it = spots.rbegin(); it != spots.rend(); ++it)
                    if ((*it)->rxFreqMhz < here - eps) { pick = *it; break; }
            }
            if (!pick) {
                say(QObject::tr("no spot %1 on %2 to walk")
                        .arg(dir > 0 ? QObject::tr("above") : QObject::tr("below"), band), 4000);
                return;
            }
            s->setFrequency(pick->rxFreqMhz);
            d->prefillCall(pick->callsign, qint64(std::llround(pick->rxFreqMhz * 1e6)));
        });
        // The dial, mode and sideband sense, once a second while the deck is up.
        auto* feed = new QTimer(d);
        feed->setInterval(1000);
        QObject::connect(feed, &QTimer::timeout, d, [=] {
            pushTones((*deck)->isVisible() || *contestListening);
            if (!(*deck)->isVisible()) return;
            SliceModel* s = activeSlice ? activeSlice() : nullptr;
            (*deck)->setRig(rigHz(), QStringLiteral("RTTY"));
            if (s && *engine) (*engine)->setSidebandUsb(s->mode().toUpper().startsWith(QLatin1String("USB")));
            if (s && *rxAudio) (*rxAudio)->setSlice(s);
        });
        feed->start();

        auto* dock = new QDockWidget(window);
        dock->setObjectName(QStringLiteral("orionRttyDeckDock"));
        dock->setTitleBarWidget(new QWidget(dock));
        dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
        dock->setAllowedAreas(Qt::BottomDockWidgetArea);
        dock->setWidget(d);
        d->setMinimumHeight(250);
        window->addDockWidget(Qt::BottomDockWidgetArea, dock);
        g_dock = dock;
        auto* arrows = new orion::DeckArrowFilter(window, [d](int dir) { emit d->walkSpots(dir); }, d);
        QObject::connect(dock, &QDockWidget::visibilityChanged, arrows,
                         &orion::DeckArrowFilter::setActive);
    };

    // The contest deck's way in: the same objects, the panel's deck kept
    // hidden unless the operator raised it.
    g_engineFn = [=]() -> RttyEngine* {
        build();
        if (g_dock && !act->isChecked()) g_dock->hide();
        return *engine;
    };
    g_listenFn = [=](bool on) {
        *contestListening = on;
        if (on) {
            build();
            if (g_dock && !act->isChecked()) g_dock->hide();
            enterRttyMode();
        } else {
            leaveRttyMode(act->isChecked());
        }
        if (!*engine) return;
        SliceModel* s = activeSlice ? activeSlice() : nullptr;
        if (on && s && *rxAudio) (*rxAudio)->setSlice(s);
        if (*rxAudio) (*rxAudio)->setEnabled(on || act->isChecked());
        (*engine)->setRxEnabled(on || act->isChecked());
    };
    g_sendFn = [=](const QString& text) -> bool {
        build();
        if (g_dock && !act->isChecked()) g_dock->hide();
        if (!*tx) return false;
        OrionRttyTx* xmit = *tx;
        if (!xmit->active()) {
            QString why;
            if (!xmit->begin(activeSlice ? activeSlice() : nullptr, &why)) {
                say(QObject::tr("RTTY TX: %1").arg(why), 6000);
                return false;
            }
        }
        xmit->send(text);
        xmit->end();
        return true;
    };
    g_abortFn = [=] {
        if (*tx && (*tx)->active()) (*tx)->abort(QObject::tr("stopped by the operator"));
    };

    QObject::connect(act, &QAction::toggled, window, [=](bool on) {
        if (on) {
            setOrionCwDeckVisible(false);        // one deck under the pan
#ifdef AETHER_ORION_CONTEST
            setOrionContestDeckVisible(false);
#endif
            build();
            enterRttyMode();
            SliceModel* s = activeSlice ? activeSlice() : nullptr;
            if (s && *rxAudio) (*rxAudio)->setSlice(s);
            if (*rxAudio) (*rxAudio)->setEnabled(true);
            if (*engine) (*engine)->setRxEnabled(true);
            (*deck)->setRig(rigHz(), QStringLiteral("RTTY"));
            g_dock->show();
            (*deck)->setFocus();
            say(QObject::tr("RTTY: reading the slice's audio; the AFC locks the strongest tone pair "
                            "in the passband. F-keys transmit through the SignaLink."), 8000);
        } else if (g_dock) {
            if (*tx && (*tx)->active()) (*tx)->abort(QObject::tr("the RTTY panel closed"));
            leaveRttyMode(*contestListening);
            if (*engine) (*engine)->setRxEnabled(false);
            if (*rxAudio) (*rxAudio)->setEnabled(false);
            g_dock->hide();
        }
    });
}

}  // namespace AetherSDR
