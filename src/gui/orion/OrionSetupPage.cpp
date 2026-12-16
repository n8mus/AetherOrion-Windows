#include "gui/orion/OrionSetupPage.h"

#include "core/AppSettings.h"
#include "core/backends/IRadioBackend.h"
#include "models/RadioModel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariantMap>

#include <array>
#include <functional>
#include <memory>

namespace AetherSDR {

namespace {

// Request ids are not allocated centrally (RadioSetupDialog's note); this
// decade is the fork's own so it cannot collide with the dialog's counters.
constexpr quint64 kOrionRequestIdBase = 0x0700000000000000ull;

quint64 nextRequestId()
{
    static quint64 next = kOrionRequestIdBase;
    return next++;
}

bool orionConnected(RadioModel* model)
{
    return model && model->backend() && model->isConnected()
        && model->backendDeclaresExtension(QStringLiteral("orion"));
}

// Ask the backend `verb` and hand the reply map to `fill` (on the GUI
// thread). The reply may come synchronously, so the handler is armed first.
void askOrion(RadioModel* model, QObject* context, const QString& verb,
              std::function<void(const QVariantMap&)> fill, const QVariantMap& fields = {})
{
    IRadioBackend* backend = model->backend();
    const quint64 requestId = nextRequestId();
    auto* guard = new QObject(context);
    QObject::connect(backend, &IRadioBackend::extensionResult, guard,
                     [guard, requestId, fill](quint64 id, const QVariant& result) {
        if (id != requestId) return;
        guard->deleteLater();
        fill(result.toMap());
    });
    QObject::connect(backend, &IRadioBackend::extensionError, guard,
                     [guard, requestId](quint64 id, const QString&) {
        if (id == requestId) guard->deleteLater();
    });
    model->invokeBackendExtension(QStringLiteral("orion"), verb, requestId, fields);
}

QComboBox* routingCombo()
{
    auto* combo = new QComboBox;
    combo->addItem(QObject::tr("VFO A (main)"), QStringLiteral("M"));
    combo->addItem(QObject::tr("VFO B (sub)"), QStringLiteral("S"));
    combo->addItem(QObject::tr("Both"), QStringLiteral("B"));
    return combo;
}

}  // namespace

QWidget* buildOrionSetupPage(RadioModel* model)
{
    auto* page = new QWidget;
    auto* vbox = new QVBoxLayout(page);
    vbox->setSpacing(8);

    auto* notConnected = new QLabel(
        QObject::tr("Connect the Orion to change these settings."));
    notConnected->setWordWrap(true);
    vbox->addWidget(notConnected);

    // ---- audio routing (*UC) -------------------------------------------------
    auto* audioBox = new QGroupBox(QObject::tr("Audio routing"));
    auto* audioLay = new QVBoxLayout(audioBox);
    auto* audioIntro = new QLabel(QObject::tr(
        "Which receiver you hear on the Orion's own outputs: each headphone side and "
        "the speaker can carry VFO A, VFO B or both. This is the radio's setting; it "
        "stays in the radio when AetherSDR closes."));
    audioIntro->setWordWrap(true);
    audioLay->addWidget(audioIntro);
    auto* audioForm = new QFormLayout;
    const std::array<const char*, 3> keys{"left", "right", "speaker"};
    const std::array<QString, 3> labels{QObject::tr("Headphones left:"),
                                        QObject::tr("Headphones right:"),
                                        QObject::tr("Speaker:")};
    auto combos = std::make_shared<std::array<QPointer<QComboBox>, 3>>();
    for (std::size_t i = 0; i < keys.size(); ++i) {
        (*combos)[i] = routingCombo();
        audioForm->addRow(labels[i], (*combos)[i]);
    }
    audioLay->addLayout(audioForm);
    vbox->addWidget(audioBox);

    // ---- antenna and VFO routing (*KA, *KV) -----------------------------------
    auto* routeBox = new QGroupBox(QObject::tr("Antennas and VFO roles"));
    auto* routeLay = new QVBoxLayout(routeBox);
    auto* routeIntro = new QLabel(QObject::tr(
        "Which receiver listens on each antenna port, and which VFO does what, the way "
        "the radio's own routing screen has it. The transmitter uses the main receiver's "
        "ANT1 or ANT2; on the RX-only jack it stays on the antenna it had."));
    routeIntro->setWordWrap(true);
    routeLay->addWidget(routeIntro);
    auto* routeGrid = new QGridLayout;
    routeGrid->addWidget(new QLabel(QObject::tr("Port")), 0, 0);
    routeGrid->addWidget(new QLabel(QObject::tr("Main")), 0, 1);
    routeGrid->addWidget(new QLabel(QObject::tr("Sub")), 0, 2);
    const std::array<QString, 3> portNames{QObject::tr("ANT 1"), QObject::tr("ANT 2"),
                                           QObject::tr("RX-only jack")};
    auto antBoxes = std::make_shared<std::array<std::array<QPointer<QCheckBox>, 2>, 3>>();
    for (int p = 0; p < 3; ++p) {
        routeGrid->addWidget(new QLabel(portNames[static_cast<std::size_t>(p)]), p + 1, 0);
        for (int c = 0; c < 2; ++c) {
            auto* cb = new QCheckBox;
            cb->setObjectName(QStringLiteral("orionAnt%1%2").arg(p).arg(c == 0 ? 'M' : 'S'));
            (*antBoxes)[static_cast<std::size_t>(p)][static_cast<std::size_t>(c)] = cb;
            routeGrid->addWidget(cb, p + 1, c + 1);
        }
    }
    routeLay->addLayout(routeGrid);
    auto* roleForm = new QFormLayout;
    const auto roleCombo = [](bool allowNone) {
        auto* c = new QComboBox;
        c->addItem(QObject::tr("VFO A"), QStringLiteral("A"));
        c->addItem(QObject::tr("VFO B"), QStringLiteral("B"));
        if (allowNone) c->addItem(QObject::tr("None"), QStringLiteral("N"));
        return c;
    };
    auto* roleTx = roleCombo(false);
    roleTx->setObjectName(QStringLiteral("orionRoleTx"));
    auto* roleMain = roleCombo(false);
    roleMain->setObjectName(QStringLiteral("orionRoleMain"));
    auto* roleSub = roleCombo(true);
    roleSub->setObjectName(QStringLiteral("orionRoleSub"));
    roleForm->addRow(QObject::tr("Transmit on:"), roleTx);
    roleForm->addRow(QObject::tr("Main receiver:"), roleMain);
    roleForm->addRow(QObject::tr("Sub receiver:"), roleSub);
    routeLay->addLayout(roleForm);
    vbox->addWidget(routeBox);

    const auto routeFill = [=](const QVariantMap& m) {
        const QString ant = m.value(QStringLiteral("ant")).toString();
        for (int p = 0; p < 3 && ant.size() == 3; ++p) {
            const QChar l = ant.at(p);
            for (int c = 0; c < 2; ++c) {
                QCheckBox* cb = (*antBoxes)[static_cast<std::size_t>(p)][static_cast<std::size_t>(c)];
                if (!cb) continue;
                const QSignalBlocker b(cb);
                cb->setChecked(l == QLatin1Char('B') || l == QLatin1Char(c == 0 ? 'M' : 'S'));
            }
        }
        const auto set = [&](QComboBox* box, const char* key) {
            const QSignalBlocker b(box);
            const int i = box->findData(m.value(QLatin1String(key)).toString());
            if (i >= 0) box->setCurrentIndex(i);
        };
        set(roleTx, "tx");
        set(roleMain, "main");
        set(roleSub, "sub");
    };
    const auto routeRefresh = [=] {
        if (orionConnected(model)) {
            askOrion(model, page, QStringLiteral("routing.get"), routeFill);
        }
    };
    const auto routeSend = [=](const QVariantMap& f) {
        if (!orionConnected(model)) return;
        model->invokeBackendExtension(QStringLiteral("orion"), QStringLiteral("routing.set"), 0, f);
        QTimer::singleShot(600, page, [=] { routeRefresh(); });
    };
    for (int p = 0; p < 3; ++p) {
        for (int c = 0; c < 2; ++c) {
            QCheckBox* cb = (*antBoxes)[static_cast<std::size_t>(p)][static_cast<std::size_t>(c)];
            QObject::connect(cb, &QCheckBox::toggled, page, [=](bool) {
                QString ant;
                for (int q = 0; q < 3; ++q) {
                    const bool m = (*antBoxes)[static_cast<std::size_t>(q)][0]->isChecked();
                    const bool s = (*antBoxes)[static_cast<std::size_t>(q)][1]->isChecked();
                    ant += QLatin1Char(m && s ? 'B' : m ? 'M' : s ? 'S' : 'N');
                }
                QVariantMap f;
                f.insert(QStringLiteral("ant"), ant);
                routeSend(f);
            });
        }
    }
    const auto roleSend = [=](const QString& key, QComboBox* box) {
        QVariantMap f;
        f.insert(key, box->currentData().toString());
        routeSend(f);
    };
    QObject::connect(roleTx, &QComboBox::activated, page,
                     [=](int) { roleSend(QStringLiteral("tx"), roleTx); });
    QObject::connect(roleMain, &QComboBox::activated, page,
                     [=](int) { roleSend(QStringLiteral("main"), roleMain); });
    QObject::connect(roleSub, &QComboBox::activated, page,
                     [=](int) { roleSend(QStringLiteral("sub"), roleSub); });

    // ---- the radio's AGC -------------------------------------------------------
    auto* agcBox = new QGroupBox(QObject::tr("AGC (the radio's own)"));
    auto* agcLay = new QVBoxLayout(agcBox);
    auto* agcIntro = new QLabel(QObject::tr(
        "The receiver's AGC. Programmable is the radio's own adjustable AGC: the "
        "threshold, hang time and decay rate below act only while it is selected. "
        "Each receiver keeps its own settings in the radio."));
    agcIntro->setWordWrap(true);
    agcLay->addWidget(agcIntro);
    auto* agcForm = new QFormLayout;
    auto* agcRx = new QComboBox;
    agcRx->setObjectName(QStringLiteral("orionAgcReceiver"));
    agcRx->addItem(QObject::tr("VFO A (main)"), QStringLiteral("M"));
    agcRx->addItem(QObject::tr("VFO B (sub)"), QStringLiteral("S"));
    auto* agcMode = new QComboBox;
    agcMode->setObjectName(QStringLiteral("orionAgcMode"));
    agcMode->addItem(QObject::tr("Fast"), QStringLiteral("F"));
    agcMode->addItem(QObject::tr("Medium"), QStringLiteral("M"));
    agcMode->addItem(QObject::tr("Slow"), QStringLiteral("S"));
    agcMode->addItem(QObject::tr("Programmable"), QStringLiteral("P"));
    agcMode->addItem(QObject::tr("Off"), QStringLiteral("O"));
    auto* agcThr = new QDoubleSpinBox;
    agcThr->setObjectName(QStringLiteral("orionAgcThreshold"));
    agcThr->setRange(0.1, 300.0);
    agcThr->setDecimals(1);
    agcThr->setSuffix(QObject::tr(" µV"));
    agcThr->setToolTip(QObject::tr("Signal level where the AGC starts to act. The radio rounds it."));
    auto* agcHang = new QDoubleSpinBox;
    agcHang->setObjectName(QStringLiteral("orionAgcHang"));
    agcHang->setRange(0.0, 10.0);
    agcHang->setDecimals(2);
    agcHang->setSingleStep(0.1);
    agcHang->setSuffix(QObject::tr(" s"));
    agcHang->setSpecialValueText(QObject::tr("off"));
    agcHang->setToolTip(QObject::tr("How long the gain holds after a signal drops. 0 turns hang off."));
    auto* agcDecay = new QSpinBox;
    agcDecay->setObjectName(QStringLiteral("orionAgcDecay"));
    agcDecay->setRange(5, 500);
    agcDecay->setSuffix(QObject::tr(" dB/s"));
    agcDecay->setToolTip(QObject::tr("How fast the gain recovers once the hang ends. The radio ignores values under 5."));
    agcForm->addRow(QObject::tr("Receiver:"), agcRx);
    agcForm->addRow(QObject::tr("Mode:"), agcMode);
    agcForm->addRow(QObject::tr("Threshold:"), agcThr);
    agcForm->addRow(QObject::tr("Hang:"), agcHang);
    agcForm->addRow(QObject::tr("Decay:"), agcDecay);
    agcLay->addLayout(agcForm);
    vbox->addWidget(agcBox);

    const auto agcFill = [=](const QVariantMap& m) {
        const QSignalBlocker b1(agcMode), b2(agcThr), b3(agcHang), b4(agcDecay);
        const int idx = agcMode->findData(m.value(QStringLiteral("letter")).toString());
        if (idx >= 0) agcMode->setCurrentIndex(idx);
        const double thr = m.value(QStringLiteral("threshold")).toDouble();
        const double hang = m.value(QStringLiteral("hang")).toDouble();
        const double decay = m.value(QStringLiteral("decay")).toDouble();
        if (thr > 0.0) agcThr->setValue(thr);
        if (hang >= 0.0) agcHang->setValue(hang);
        if (decay >= 5.0) agcDecay->setValue(static_cast<int>(decay));
        const bool prog = agcMode->currentData().toString() == QLatin1String("P");
        agcThr->setEnabled(prog);
        agcHang->setEnabled(prog);
        agcDecay->setEnabled(prog);
    };
    const auto agcRefresh = [=] {
        if (!orionConnected(model)) return;
        QVariantMap f;
        f.insert(QStringLiteral("rx"), agcRx->currentData().toString());
        askOrion(model, page, QStringLiteral("agc.get"), agcFill, f);
    };
    // One edit, sent after a short pause so a dragged spin box is one command.
    const auto agcSend = [=](const QString& key, std::function<QVariant()> value) {
        auto* t = new QTimer(page);
        t->setSingleShot(true);
        t->setInterval(300);
        QObject::connect(t, &QTimer::timeout, page, [=] {
            if (orionConnected(model)) {
                QVariantMap f;
                f.insert(QStringLiteral("rx"), agcRx->currentData().toString());
                f.insert(key, value());
                model->invokeBackendExtension(QStringLiteral("orion"),
                                              QStringLiteral("agc.set"), 0, f);
                // The radio's answer lands a moment later; show what it kept.
                QTimer::singleShot(600, page, [=] { agcRefresh(); });
            }
            t->deleteLater();
        });
        t->start();
    };
    QObject::connect(agcRx, &QComboBox::currentIndexChanged, page, [=](int) { agcRefresh(); });
    QObject::connect(agcMode, &QComboBox::currentIndexChanged, page, [=](int) {
        const bool prog = agcMode->currentData().toString() == QLatin1String("P");
        agcThr->setEnabled(prog);
        agcHang->setEnabled(prog);
        agcDecay->setEnabled(prog);
        agcSend(QStringLiteral("letter"), [=] { return agcMode->currentData(); });
    });
    QObject::connect(agcThr, &QDoubleSpinBox::editingFinished, page,
                     [=] { agcSend(QStringLiteral("threshold"), [=] { return agcThr->value(); }); });
    QObject::connect(agcHang, &QDoubleSpinBox::editingFinished, page,
                     [=] { agcSend(QStringLiteral("hang"), [=] { return agcHang->value(); }); });
    QObject::connect(agcDecay, &QSpinBox::editingFinished, page,
                     [=] { agcSend(QStringLiteral("decay"), [=] { return agcDecay->value(); }); });

    // ---- The RSP2's own gain ---------------------------------------------------
    // The gain the PANADAPTER sees. The pan's RFG control drives the
    // RADIO's receiver, which is a different thing entirely, so until now
    // nothing in the UI could change what the SDR itself was doing.
    auto* gainBox = new QGroupBox(QObject::tr("Panadapter receiver gain (RSP2)"));
    auto* gainLay = new QVBoxLayout(gainBox);
    auto* gainIntro = new QLabel(QObject::tr(
        "What the SDRplay's own front end does, which is what the panadapter and the "
        "skimmer see. The RFG control above the panadapter drives the RADIO's receiver "
        "instead. Lower gain reduction means more gain; if strong broadcast stations "
        "lift the whole noise floor, raise it."));
    gainIntro->setWordWrap(true);
    gainLay->addWidget(gainIntro);
    auto* gainForm = new QFormLayout;
    auto* grSpin = new QSpinBox;
    grSpin->setObjectName(QStringLiteral("orionSdrGainReduction"));
    grSpin->setRange(20, 59);
    grSpin->setSuffix(QObject::tr(" dB"));
    grSpin->setToolTip(QObject::tr("Tuner gain REDUCTION: higher is less gain."));
    auto* lnaSpin = new QSpinBox;
    lnaSpin->setObjectName(QStringLiteral("orionSdrLnaState"));
    lnaSpin->setRange(0, 8);
    lnaSpin->setToolTip(QObject::tr("LNA step: higher is more attenuation ahead of the mixer."));
    gainForm->addRow(QObject::tr("Gain reduction:"), grSpin);
    gainForm->addRow(QObject::tr("LNA state:"), lnaSpin);
    gainLay->addLayout(gainForm);
    auto* gainNote = new QLabel;
    gainNote->setWordWrap(true);
    gainLay->addWidget(gainNote);
    vbox->addWidget(gainBox);

    // ---- CW skimmer -----------------------------------------------------------
    auto* skimBox = new QGroupBox(QObject::tr("CW skimmer"));
    auto* skimLay = new QVBoxLayout(skimBox);
    auto* skimIntro = new QLabel(QObject::tr(
        "Decodes the CW segment of the band the radio is on, many signals at once, from "
        "the RSP2. Callsigns it finds (checked against the country file and repeated "
        "before they count) appear as violet spots on the panadapter and are served to "
        "cqrlog and Not1MM as a DX cluster on localhost (point their cluster window at "
        "localhost and the telnet port below)."));
    skimIntro->setWordWrap(true);
    skimLay->addWidget(skimIntro);
    auto* skimEnabled = new QCheckBox(QObject::tr("Skim the CW segment"));
    auto* skimCwOnly = new QCheckBox(QObject::tr("Pause outside CW"));
    skimCwOnly->setToolTip(QObject::tr("Stop decoding while the radio is in SSB, AM or FM; "
                                       "resume as soon as it is back in CW."));
    auto* skimRtty = new QCheckBox(QObject::tr("Skim RTTY (45.45 Bd, 170 Hz)"));
    skimRtty->setToolTip(QObject::tr("A second bank reads the band's RTTY window: 16 channels "
                                     "on a slowed-down copy of the RSP2 stream. Finds appear "
                                     "as spots and on the same telnet feed. Off by default; it "
                                     "pauses only while transmitting, not outside CW."));
    skimLay->addWidget(skimEnabled);
    skimLay->addWidget(skimCwOnly);
    skimLay->addWidget(skimRtty);
    auto* skimForm = new QFormLayout;
    auto* skimChannels = new QSpinBox;
    skimChannels->setRange(4, 64);
    auto* skimPort = new QSpinBox;
    skimPort->setRange(0, 65535);
    skimPort->setSpecialValueText(QObject::tr("off"));
    skimForm->addRow(QObject::tr("Decoder channels:"), skimChannels);
    skimForm->addRow(QObject::tr("Telnet port:"), skimPort);
    skimLay->addLayout(skimForm);
    auto* skimNote = new QLabel(QObject::tr(
        "The channel count changes at once; the port and the decoder choice take "
        "effect at the next connect. 24 channels use more than one CPU core."));
    skimNote->setWordWrap(true);
    skimLay->addWidget(skimNote);
    auto* skimStatus = new QLabel;
    skimStatus->setWordWrap(true);
    skimLay->addWidget(skimStatus);
    vbox->addWidget(skimBox);

    // ---- The operator, for the CW macros --------------------------------------
    // AetherSDR keeps the station callsign (Settings -> Radio Setup) but has
    // no setting for the operator's name, town or grid, and the CW window's
    // [my name] / [my qth] / [my grid] fields need all three.
    auto* meBox = new QGroupBox(QObject::tr("You, for the CW macros"));
    auto* meLay = new QVBoxLayout(meBox);
    auto* meIntro = new QLabel(QObject::tr(
        "What [my name], [my qth] and [my grid] send in a CW macro (the CW window, "
        "Tools -> CW window). Your callsign comes from the station callsign in Radio "
        "Setup."));
    meIntro->setWordWrap(true);
    meLay->addWidget(meIntro);
    auto* meForm = new QFormLayout;
    const auto meField = [&](const QString& label, const char* key, const QString& hint) {
        auto* e = new QLineEdit(AppSettings::instance().value(QLatin1String(key)).toString());
        e->setPlaceholderText(hint);
        const QString k = QLatin1String(key);
        QObject::connect(e, &QLineEdit::editingFinished, e, [e, k] {
            auto& s = AppSettings::instance();
            s.setValue(k, e->text().trimmed());
            s.save();
        });
        meForm->addRow(label, e);
    };
    meField(QObject::tr("Your name:"), "OrionCw/myName", QObject::tr("as you send it"));
    meField(QObject::tr("Your town:"), "OrionCw/myQth", QObject::tr("as you send it"));
    meField(QObject::tr("Your grid:"), "OrionCw/myGrid", QObject::tr("e.g. EN82"));
    meLay->addLayout(meForm);
    vbox->addWidget(meBox);

    // Station serial ports. Linux finds these by udev name; on Windows they
    // are COM ports the operator enters. Read at the next connect.
    auto* portsBox = new QGroupBox(QObject::tr("Station ports"));
    auto* portsLay = new QVBoxLayout(portsBox);
    auto* portsIntro = new QLabel(QObject::tr(
        "Serial ports for the station's other devices (for example COM10). Leave blank "
        "for the default: off on Windows. Applied the next time you connect."));
    portsIntro->setWordWrap(true);
    portsLay->addWidget(portsIntro);
    auto* portsForm = new QFormLayout;
    const auto portField = [&](const QString& label, const char* key, const QString& hint) {
        auto* e = new QLineEdit(AppSettings::instance().value(QLatin1String(key)).toString());
        e->setPlaceholderText(hint);
        const QString k = QLatin1String(key);
        QObject::connect(e, &QLineEdit::editingFinished, e, [e, k] {
            auto& s = AppSettings::instance();
            s.setValue(k, e->text().trimmed());
            s.save();
        });
        portsForm->addRow(label, e);
    };
    portField(QObject::tr("DCU-3 rotor:"), "OrionPorts/rotor", QObject::tr("e.g. COM10, or none"));
    portField(QObject::tr("WinKeyer:"), "OrionPorts/winkeyer", QObject::tr("e.g. COM3, or none"));
    portsLay->addLayout(portsForm);
    vbox->addWidget(portsBox);

    vbox->addStretch(1);

    QPointer<QWidget> pagePtr(page);

    const auto fillGain = [=](const QVariantMap& m) {
        {
            const QSignalBlocker b1(grSpin), b2(lnaSpin);
            grSpin->setValue(m.value(QStringLiteral("gainReductionDb"), 40).toInt());
            lnaSpin->setValue(m.value(QStringLiteral("lnaState"), 6).toInt());
        }
        gainNote->setText(m.value(QStringLiteral("available")).toBool()
                              ? QObject::tr("Applied to the receiver as you change it.")
                              : QObject::tr("Stored; it reaches the receiver at the next "
                                            "connect."));
    };
    const auto sendGain = [=] {
        if (!orionConnected(model)) return;
        QVariantMap fields;
        fields.insert(QStringLiteral("gainReductionDb"), grSpin->value());
        fields.insert(QStringLiteral("lnaState"), lnaSpin->value());
        model->invokeBackendExtension(QStringLiteral("orion"),
                                      QStringLiteral("sdr.gain.set"), 0, fields);
    };
    QObject::connect(grSpin, &QSpinBox::valueChanged, page, [=](int) { sendGain(); });
    QObject::connect(lnaSpin, &QSpinBox::valueChanged, page, [=](int) { sendGain(); });

    const auto fillSkimmer = [=](const QVariantMap& m) {
        {
            const QSignalBlocker b1(skimEnabled), b2(skimCwOnly), b4(skimChannels),
                b5(skimPort), b6(skimRtty);
            skimRtty->setChecked(m.value(QStringLiteral("rtty")).toBool());
            skimEnabled->setChecked(m.value(QStringLiteral("enabled")).toBool());
            skimCwOnly->setChecked(m.value(QStringLiteral("cwOnly"), true).toBool());
            skimChannels->setValue(m.value(QStringLiteral("channels"), 24).toInt());
            skimPort->setValue(m.value(QStringLiteral("port"), 7300).toInt());
        }
        QString text = QObject::tr("Status: %1").arg(m.value(QStringLiteral("status")).toString());
        if (!m.value(QStringLiteral("available")).toBool()) {
            text += QObject::tr(" (it runs with the RSP2 panadapter)");
        } else {
            text += QObject::tr("; %1 channel(s) decoding")
                        .arg(m.value(QStringLiteral("activeChannels")).toInt());
            if (m.value(QStringLiteral("rtty")).toBool()) {
                text += QObject::tr("; RTTY: %1 channel(s)")
                            .arg(m.value(QStringLiteral("rttyActiveChannels")).toInt());
            }
            const int port = m.value(QStringLiteral("serverPort")).toInt();
            text += port > 0 ? QObject::tr("; telnet feed on localhost:%1, %2 client(s)")
                                   .arg(port)
                                   .arg(m.value(QStringLiteral("serverClients")).toInt())
                             : QObject::tr("; telnet feed off");
        }
        skimStatus->setText(text);
    };

    const auto reseed = [=]() {
        const bool on = orionConnected(model);
        notConnected->setVisible(!on);
        audioBox->setEnabled(on);
        agcBox->setEnabled(on);
        routeBox->setEnabled(on);
        skimBox->setEnabled(on);
        gainBox->setEnabled(on);
        if (!on || !pagePtr) {
            return;
        }
        askOrion(model, page, QStringLiteral("audio.routing.get"), [=](const QVariantMap& m) {
            for (std::size_t i = 0; i < keys.size(); ++i) {
                QComboBox* c = (*combos)[i];
                if (!c) continue;
                const QSignalBlocker block(c);
                const int idx = c->findData(m.value(QLatin1String(keys[i])).toString());
                if (idx >= 0) c->setCurrentIndex(idx);
            }
        });
        askOrion(model, page, QStringLiteral("skimmer.get"), fillSkimmer);
        askOrion(model, page, QStringLiteral("sdr.gain.get"), fillGain);
        agcRefresh();
        routeRefresh();
    };

    for (std::size_t i = 0; i < keys.size(); ++i) {
        QComboBox* c = (*combos)[i];
        const char* key = keys[i];
        QObject::connect(c, &QComboBox::currentIndexChanged, page, [model, c, key](int) {
            if (!orionConnected(model)) return;
            QVariantMap fields;
            fields.insert(QLatin1String(key), c->currentData().toString());
            model->invokeBackendExtension(QStringLiteral("orion"),
                                          QStringLiteral("audio.routing.set"), 0, fields);
        });
    }

    const auto setSkimmer = [=](const QString& key, const QVariant& value) {
        if (!orionConnected(model)) return;
        QVariantMap fields;
        fields.insert(key, value);
        model->invokeBackendExtension(QStringLiteral("orion"), QStringLiteral("skimmer.set"),
                                      0, fields);
        askOrion(model, page, QStringLiteral("skimmer.get"), fillSkimmer);
    };
    QObject::connect(skimEnabled, &QCheckBox::toggled, page,
                     [=](bool on) { setSkimmer(QStringLiteral("enabled"), on); });
    QObject::connect(skimCwOnly, &QCheckBox::toggled, page,
                     [=](bool on) { setSkimmer(QStringLiteral("cwOnly"), on); });
    QObject::connect(skimRtty, &QCheckBox::toggled, page,
                     [=](bool on) { setSkimmer(QStringLiteral("rtty"), on); });
    QObject::connect(skimChannels, &QSpinBox::editingFinished, page,
                     [=] { setSkimmer(QStringLiteral("channels"), skimChannels->value()); });
    QObject::connect(skimPort, &QSpinBox::editingFinished, page,
                     [=] { setSkimmer(QStringLiteral("port"), skimPort->value()); });

    // The status line stays live while the page is open.
    auto* tick = new QTimer(page);
    tick->setInterval(2000);
    QObject::connect(tick, &QTimer::timeout, page, [=] {
        if (pagePtr && pagePtr->isVisible() && orionConnected(model)) {
            askOrion(model, page, QStringLiteral("skimmer.get"), fillSkimmer);
            routeRefresh();
        }
    });
    tick->start();

    QObject::connect(model, &RadioModel::connectionStateChanged, page,
                     [reseed](bool) { reseed(); });
    reseed();
    return page;
}

}  // namespace AetherSDR
