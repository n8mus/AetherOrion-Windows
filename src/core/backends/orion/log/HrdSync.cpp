// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/backends/orion/log/HrdSync.h"

#include "core/AppSettings.h"
#include "core/CtyDatParser.h"
#include "core/backends/orion/log/Adif.h"
#include "core/backends/orion/log/LogDb.h"

#include <QBuffer>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QPointer>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTcpSocket>
#include <QThread>
#include <QTimeZone>
#include <QUuid>

#include <cstdlib>
#include <memory>

namespace AetherSDR::orion::logbook {

namespace {

// Open HRD's Access file on a private, read-only connection. The caller owns the name and must
// removeDatabase() it after the handle is gone.
bool openMdb(const QString& conn, QString* err) {
    QSqlDatabase db = QSqlDatabase::addDatabase("QODBC", conn);
    db.setDatabaseName(
        QString("DRIVER={Microsoft Access Driver (*.mdb, *.accdb)};"
                "DBQ=%1;ReadOnly=1;")
            .arg(QDir::toNativeSeparators(HrdSync::mdbPath())));
    db.setConnectOptions("SQL_ATTR_ACCESS_MODE=SQL_MODE_READ_ONLY");
    if (db.open()) return true;
    if (err) *err = db.lastError().text();
    return false;
}

// Access hands DATETIME back as a zone-less local QDateTime; HRD stores
// UTC wall time in it, so keep the digits and call them UTC.
QDateTime utcOf(const QVariant& v) {
    const QDateTime t = v.toDateTime();
    if (!t.isValid()) return {};
    return QDateTime(t.date(), t.time(), QTimeZone::utc());
}

QString str(const QSqlQuery& q, int i) {
    return q.value(i).isNull() ? QString() : q.value(i).toString().trimmed();
}

const char* kPullCols =
    "COL_PRIMARY_KEY, COL_TIME_ON, COL_CALL, COL_FREQ, COL_BAND, COL_MODE,"
    " COL_SUBMODE, COL_RST_SENT, COL_RST_RCVD, COL_NAME, COL_QTH,"
    " COL_GRIDSQUARE, COL_COUNTRY, COL_CQZ, COL_ITUZ, COL_QSL_RCVD,"
    " COL_LOTW_QSL_RCVD, COL_EQSL_QSL_RCVD, COL_SIG, COL_SIG_INFO,"
    " COL_COMMENT";

// One pull: HRD rows past the watermark as ADIF.
struct PullResult {
    QByteArray adif;
    qint64 maxKey = 0;
    int rows = 0;
    QString err;
};

PullResult readNewRows(qint64 afterKey) {
    PullResult out;
    out.maxKey = afterKey;
    const QString conn = "hrd-pull-" + QUuid::createUuid().toString();
    {
        if (!openMdb(conn, &out.err)) {
            QSqlDatabase::removeDatabase(conn);
            return out;
        }
        QSqlQuery q(QSqlDatabase::database(conn));
        q.setForwardOnly(true);
        if (!q.exec(QString("SELECT %1 FROM TABLE_HRD_CONTACTS_V01"
                            " WHERE COL_PRIMARY_KEY > %2"
                            " ORDER BY COL_PRIMARY_KEY")
                        .arg(QLatin1String(kPullCols))
                        .arg(afterKey))) {
            out.err = q.lastError().text();
        } else {
            while (q.next()) {
                ++out.rows;
                const qint64 key = q.value(0).toLongLong();
                if (key > out.maxKey) out.maxKey = key;
                const QDateTime ts = utcOf(q.value(1));
                const QString call = str(q, 2).toUpper();
                if (!ts.isValid() || call.isEmpty()) continue;
                AdifRecord r;
                r.insert("CALL", call);
                r.insert("QSO_DATE", ts.toString("yyyyMMdd"));
                r.insert("TIME_ON", ts.toString("HHmmss"));
                const qint64 hz = q.value(3).toLongLong();   // HRD: Hz
                if (hz > 0) r.insert("FREQ", QString::number(hz / 1e6, 'f', 6));
                const auto put = [&](const char* k, int i) {
                    const QString v = str(q, i);
                    if (!v.isEmpty()) r.insert(QLatin1String(k), v);
                };
                put("BAND", 4);
                put("MODE", 5);
                put("SUBMODE", 6);
                put("RST_SENT", 7);
                put("RST_RCVD", 8);
                put("NAME", 9);
                put("QTH", 10);
                put("GRIDSQUARE", 11);
                put("COUNTRY", 12);
                if (q.value(13).toInt() > 0) put("CQZ", 13);
                if (q.value(14).toInt() > 0) put("ITUZ", 14);
                put("QSL_RCVD", 15);
                put("LOTW_QSL_RCVD", 16);
                put("EQSL_QSL_RCVD", 17);
                put("SIG", 18);
                put("SIG_INFO", 19);
                put("COMMENT", 20);
                out.adif += Adif::writeRecord(r).toUtf8();
            }
        }
    }
    QSqlDatabase::removeDatabase(conn);
    return out;
}

// HRD's whole log as CALL|BAND -> epoch seconds (the compare side).
QHash<QString, QList<qint64>> readAllKeys(QString* err) {
    QHash<QString, QList<qint64>> have;
    const QString conn = "hrd-check-" + QUuid::createUuid().toString();
    {
        if (!openMdb(conn, err)) {
            QSqlDatabase::removeDatabase(conn);
            return have;
        }
        QSqlQuery q(QSqlDatabase::database(conn));
        q.setForwardOnly(true);
        if (!q.exec("SELECT COL_CALL, COL_BAND, COL_TIME_ON"
                    " FROM TABLE_HRD_CONTACTS_V01")) {
            if (err) *err = q.lastError().text();
        } else {
            while (q.next()) {
                const QDateTime ts = utcOf(q.value(2));
                if (!ts.isValid()) continue;
                have[str(q, 0).toUpper() + '|' + str(q, 1).toUpper()]
                    << ts.toSecsSinceEpoch();
            }
        }
    }
    QSqlDatabase::removeDatabase(conn);
    return have;
}

quint16 hrdPort() {
    return quint16(AppSettings::instance().value("OrionUp/hrd/port", 7826).toUInt());
}
QString hrdHost() {
    const QString ip =
        AppSettings::instance().value("OrionUp/hrd/ip").toString().trimmed();
    return ip.isEmpty() ? QStringLiteral("127.0.0.1") : ip;
}
} // namespace

HrdSync::HrdSync(LogDb* db, const CtyDatParser* cty, QObject* parent)
    : QObject(parent), db_(db), cty_(cty) {
    lastKey_ = AppSettings::instance().value("OrionLog/hrdSyncKey", 0).toLongLong();
    timer_.setInterval(2 * 60 * 1000);
    connect(&timer_, &QTimer::timeout, this, [this] { pull(); });
}

QString HrdSync::mdbPath() {
    const QString set =
        AppSettings::instance().value("OrionLog/hrdMdb").toString().trimmed();
    if (!set.isEmpty()) return set;
    const QString roaming =
        QDir::fromNativeSeparators(qEnvironmentVariable("APPDATA"));
    return roaming + "/HRDLLC/HRD Logbook/HRD My Logbook.mdb";
}

void HrdSync::start() {
    // Same switch as the cqrlog pull: "Bring in QSOs logged in ..."
    if (AppSettings::instance().value("OrionLog/cqrlogSync", true).toString()
            .compare("false", Qt::CaseInsensitive) == 0) return;
    if (!QFileInfo::exists(mdbPath())) return;   // no HRD on this PC
    timer_.start();
    pullSoon(8000);                              // let startup settle first
}

void HrdSync::pullSoon(int delayMs) {
    QTimer::singleShot(delayMs, this, [this] { pull(); });
}

void HrdSync::pull() {
    if (busy_ || !db_) return;
    // Cheap gate: nothing to read unless HRD's file changed since we last
    // looked (HRD writes it on every saved contact).
    const QFileInfo fi(mdbPath());
    if (!fi.exists()) return;
    if (lastKey_ > 0 && fi.lastModified() == lastSeen_) return;
    lastSeen_ = fi.lastModified();

    busy_ = true;
    const qint64 after = lastKey_;
    QPointer<HrdSync> self(this);
    QThread* t = QThread::create([self, after] {
        const PullResult r = readNewRows(after);
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, r] {
            if (!self) return;
            self->busy_ = false;
            if (!r.err.isEmpty()) {
                qWarning() << "HRD: can't read its log:" << r.err;
                return;
            }
            if (r.maxKey <= self->lastKey_) return;
            int added = 0;
            if (!r.adif.isEmpty()) {
                QBuffer buf;
                buf.setData(r.adif);
                buf.open(QIODevice::ReadOnly);
                added = self->db_->importAdif(buf, self->cty_);
            }
            self->lastKey_ = r.maxKey;
            AppSettings::instance().setValue("OrionLog/hrdSyncKey",
                                             QString::number(self->lastKey_));
            AppSettings::instance().save();
            qInfo() << "HRD:" << r.rows << "row(s) read," << added << "new to the station log";
            if (added > 0) emit self->pulled(added);
        }, Qt::QueuedConnection);
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start(QThread::LowPriority);
}

void HrdSync::checkMissing() {
    if (busy_ || !db_) return;
    if (!QFileInfo::exists(mdbPath())) {
        emit missingReady({}, "HRD Logbook's log file not found");
        return;
    }
    busy_ = true;
    // The console side is read here, on our own thread, before the worker
    // starts: LogDb's connection belongs to this thread.
    const QList<Qso> mine = db_->allQsos();
    QPointer<HrdSync> self(this);
    QThread* t = QThread::create([self, mine] {
        QString err;
        const auto have = readAllKeys(&err);
        QList<qint64> missing;
        if (err.isEmpty()) {
            for (const Qso& q : mine) {
                const qint64 secs = q.tsUtc.toUTC().toSecsSinceEpoch();
                bool found = false;
                const QString call = q.call.trimmed().toUpper() + '|';
                for (const QString& band : {q.band.trimmed().toUpper(),
                                            LogDb::bandForHz(q.freqHz)})
                    for (const qint64 h : have.value(call + band))
                        if (std::llabs(h - secs) <= 600) found = true;
                if (!found) missing << q.id;
            }
        }
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, missing, err] {
            if (!self) return;
            self->busy_ = false;
            emit self->missingReady(missing,
                                    err.isEmpty() ? QString()
                                                  : "can't read HRD's log: " + err);
        }, Qt::QueuedConnection);
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start(QThread::LowPriority);
}

QByteArray HrdSync::dbAddCommand(const Qso& q) {
    AdifRecord r = LogDb::toAdif(q);
    const QString band = LogDb::bandForHz(q.freqHz);
    if (!band.isEmpty()) r["BAND"] = band;
    // HRD wants the frequency in Hz digits, no decimal point.
    if (r.contains("FREQ"))
        r["FREQ"] = QString::number(q.freqHz);
    QString cmd = "db add {";
    for (auto it = r.constBegin(); it != r.constEnd(); ++it) {
        QString v = it.value();
        v.replace('"', '\'');            // a quote would end the value early
        v.replace('\r', ' ').replace('\n', ' ');   // one command, one line
        cmd += it.key() + "=\"" + v + "\" ";
    }
    cmd += "}\r";
    return cmd.toUtf8();
}

namespace {

// One conversation with HRD's command port: every line over the SAME
// connection, each after HRD's "[c]" for the one before. HRD hangs up on a
// client that leaves early, and often on a new connection that follows
// another closely (both found on the air), so: wait, stay, and redial when
// it drops us before answering anything.
struct HrdTalk {
    QList<QByteArray> lines;
    int next = 0;
    int added = 0;
    int redials = 0;
    bool answered = false;           // on the current connection
    QByteArray reply;
    QString host;
    quint16 port = 0;
    std::function<void(int, const QString&)> done;
};

void dial(QObject* owner, std::shared_ptr<HrdTalk> talk) {
    auto* sock = new QTcpSocket(owner);
    auto* limit = new QTimer(sock);
    talk->answered = false;
    talk->reply.clear();
    auto close = [sock, limit] {
        limit->stop();
        sock->disconnect();
        sock->disconnectFromHost();
        sock->deleteLater();
    };
    auto write = [sock, limit, talk] {
        talk->reply.clear();
        limit->start(15000);
        sock->write(talk->lines.at(talk->next));
    };
    QObject::connect(sock, &QTcpSocket::connected, sock, write);
    QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, talk, close, write] {
        talk->reply += sock->readAll();
        if (!talk->reply.contains("[c]")) return;
        talk->answered = true;
        if (talk->lines.at(talk->next).startsWith("db add")) {
            if (!talk->reply.contains("Added")) {
                const QString why = QString::fromUtf8(talk->reply).remove("[c]").simplified();
                close();
                talk->done(talk->added, why);
                return;
            }
            ++talk->added;
        }
        if (++talk->next < talk->lines.size()) {
            write();
            return;
        }
        close();
        talk->done(talk->added, QString());
    });
    QObject::connect(sock, &QTcpSocket::errorOccurred, sock,
                     [sock, owner, talk, close](QAbstractSocket::SocketError e) {
        const QString why = sock->errorString();
        const bool hungUp = e == QAbstractSocket::RemoteHostClosedError
                            && !talk->answered && talk->reply.isEmpty();
        close();
        if (hungUp && ++talk->redials <= 20) {
            QTimer::singleShot(500, owner, [owner, talk] { dial(owner, talk); });
            return;
        }
        talk->done(talk->added, e == QAbstractSocket::ConnectionRefusedError
                       ? QStringLiteral("HRD Logbook is not open - start it and try again")
                       : why);
    });
    QObject::connect(limit, &QTimer::timeout, sock, [talk, close] {
        close();
        talk->done(talk->added, QStringLiteral("no answer from HRD Logbook"));
    });
    limit->setSingleShot(true);
    limit->start(15000);
    sock->connectToHost(talk->host, talk->port);
}

} // namespace

void HrdSync::addToHrd(const QList<QByteArray>& lines, QObject* owner,
                       const QString& host, quint16 port,
                       std::function<void(int, const QString&)> done) {
    auto talk = std::make_shared<HrdTalk>();
    talk->lines = lines;
    talk->host = host;
    talk->port = port;
    talk->done = std::move(done);
    dial(owner, talk);
}

void HrdSync::sendMissing(const QList<qint64>& ids) {
    if (!db_ || ids.isEmpty() || sending_) return;
    QList<QByteArray> lines;
    for (const qint64 id : ids) {
        const Qso q = db_->qso(id);
        if (q.id >= 0) lines << dbAddCommand(q);
    }
    if (lines.isEmpty()) return;
    const int total = lines.size();
    lines << QByteArrayLiteral("db refresh\r");   // HRD redraws its list
    sending_ = true;
    addToHrd(lines, this, hrdHost(), hrdPort(), [this, total](int added, const QString& why) {
        sending_ = false;
        qInfo() << "HRD: added" << added << "of" << total << why;
        if (added == total) {
            emit pushedToCqrlog(added);
            return;
        }
        emit missingReady({}, QString("Added %1 of %2 to HRD, then stopped: %3")
                                  .arg(added).arg(total).arg(why));
    });
}

} // namespace AetherSDR::orion::logbook
