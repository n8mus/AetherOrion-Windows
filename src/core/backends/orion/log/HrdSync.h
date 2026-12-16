// SPDX-License-Identifier: GPL-2.0-or-later
// Ham Radio Deluxe in the seat cqrlog holds on Linux: the Windows station's
// logger. Ported from Orion Control for Windows (src/log/HrdSync). Same public
// shape as CqrlogSync, so the logbook wires either one the same way.
//
//  HRD -> here: HRD Logbook keeps its log in an Access file. It is READ
//    through the Microsoft Access ODBC driver, read-only, and never written.
//    Incremental on COL_PRIMARY_KEY (watermark OrionLog/hrdSyncKey); rows go
//    through LogDb::importAdif, which skips near-duplicates and stamps them as
//    already uploaded. The file can be read while HRD is closed.
//  here -> HRD: on request only, through HRD's TCP command port ("db add"),
//    which answers only while HRD Logbook is open.
#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>

namespace AetherSDR {
class CtyDatParser;
}

namespace AetherSDR::orion::logbook {

class LogDb;
struct Qso;

class HrdSync : public QObject {
    Q_OBJECT
public:
    HrdSync(LogDb* db, const CtyDatParser* cty, QObject* parent = nullptr);

    void start();                    // first pull soon + periodic re-pulls
    void pullSoon(int delayMs = 3000);

    void checkMissing();             // -> missingReady
    void sendMissing(const QList<qint64>& ids);   // -> pushedToCqrlog

    // HRD's Access file: OrionLog/hrdMdb, else HRD's default location.
    static QString mdbPath();
    // One QSO as an HRD command-port line ("db add {...}").
    static QByteArray dbAddCommand(const Qso& q);
    // Sends command lines to HRD's port over one connection, each after HRD
    // answered the one before. done(how many HRD says it added, why it
    // stopped - empty when all went).
    static void addToHrd(const QList<QByteArray>& lines, QObject* owner,
                         const QString& host, quint16 port,
                         std::function<void(int, const QString&)> done);

signals:
    void pulled(int added);
    void missingReady(const QList<qint64>& ids, const QString& error);
    void pushedToCqrlog(int sent);   // name shared with CqrlogSync

private:
    void pull();

    LogDb* db_;
    const CtyDatParser* cty_;
    QTimer timer_;
    bool busy_ = false;              // a read of HRD's file is in flight
    qint64 lastKey_ = 0;
    QDateTime lastSeen_;
    bool sending_ = false;
};

} // namespace AetherSDR::orion::logbook
