// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/fix_store.hpp"

#include "hermes/sql.hpp"

#include <QUuid>

namespace hermes {

using sql::fail;
using sql::run;

namespace {

QVariant orNull(const std::optional<double>& value) {
    return value ? QVariant(*value) : QVariant(QMetaType::fromType<double>());
}

std::optional<double> optionalAt(const QSqlQuery& query, int column) {
    if (query.isNull(column)) return std::nullopt;
    return query.value(column).toDouble();
}

void makeTables(const QString& connection, const char* schema) {
    for (const char* sql : {"CREATE TABLE IF NOT EXISTS %1.recording("
                            "id INTEGER PRIMARY KEY, start_ms INTEGER NOT NULL, finished INTEGER NOT NULL DEFAULT 0)",
                            "CREATE TABLE IF NOT EXISTS %1.fix("
                            "recording INTEGER NOT NULL REFERENCES recording(id), seq INTEGER NOT NULL, "
                            "time_ms INTEGER NOT NULL, lat REAL NOT NULL, lon REAL NOT NULL, accuracy REAL NOT NULL, "
                            "altitude REAL, speed REAL, PRIMARY KEY(recording, seq)) WITHOUT ROWID",
                            "CREATE TABLE IF NOT EXISTS %1.pause("
                            "id INTEGER PRIMARY KEY, recording INTEGER NOT NULL REFERENCES recording(id), "
                            "start_ms INTEGER NOT NULL, end_ms INTEGER)"})
        run(connection, QString::fromLatin1(sql).arg(QLatin1StringView(schema)).toLatin1().constData());
}

template <typename Act>
void withAttached(const QString& connection, const QString& path, Act act) {
    run(connection, "ATTACH ? AS saved", {path});
    try {
        act();
    } catch (...) {
        QSqlQuery(QSqlDatabase::database(connection)).exec("DETACH saved");
        throw;
    }
    run(connection, "DETACH saved");
}

}  // namespace

FixStore::FixStore(const QString& path) : connection_(QUuid::createUuid().toString()) {
    try {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connection_);
        db.setDatabaseName(path);
        if (!db.open()) fail(db.lastError());
        run(connection_, "PRAGMA journal_mode=WAL");
        run(connection_, "PRAGMA synchronous=NORMAL");
        makeTables(connection_, "main");
    } catch (...) {
        QSqlDatabase::removeDatabase(connection_);
        throw;
    }
}

FixStore::~FixStore() { QSqlDatabase::removeDatabase(connection_); }

std::int64_t FixStore::begin(std::int64_t startMs, Sport, bool) {
    return run(connection_, "INSERT INTO recording(start_ms) VALUES(?)", {qlonglong(startMs)}).lastInsertId().toLongLong();
}

void FixStore::append(std::int64_t recording, const Fix& fix) {
    run(connection_,
        "INSERT INTO fix SELECT ?, COALESCE(MAX(seq), 0) + 1, ?, ?, ?, ?, ?, ? FROM fix WHERE recording = ?",
        {qlonglong(recording), qlonglong(fix.timeMs), fix.lat, fix.lon, fix.accuracy, orNull(fix.altitude),
         orNull(fix.speed), qlonglong(recording)});
}

void FixStore::finish(std::int64_t recording) {
    run(connection_, "UPDATE recording SET finished = 1 WHERE id = ?", {qlonglong(recording)});
}

std::optional<std::int64_t> FixStore::unfinished() const {
    QSqlQuery query = run(connection_, "SELECT id FROM recording WHERE finished = 0 ORDER BY id DESC LIMIT 1");
    if (!query.next()) return std::nullopt;
    return query.value(0).toLongLong();
}

std::vector<Fix> FixStore::fixes(std::int64_t recording) const {
    QSqlQuery query = run(connection_,
                          "SELECT time_ms, lat, lon, accuracy, altitude, speed FROM fix WHERE recording = ? ORDER BY seq",
                          {qlonglong(recording)});
    std::vector<Fix> result;
    while (query.next())
        result.push_back(Fix{.timeMs = query.value(0).toLongLong(),
                             .lat = query.value(1).toDouble(),
                             .lon = query.value(2).toDouble(),
                             .accuracy = query.value(3).toDouble(),
                             .altitude = optionalAt(query, 4),
                             .speed = optionalAt(query, 5)});
    return result;
}

void FixStore::beginPause(std::int64_t recording, std::int64_t startMs) {
    run(connection_, "INSERT INTO pause(recording, start_ms) VALUES(?, ?)", {qlonglong(recording), qlonglong(startMs)});
}

void FixStore::endPause(std::int64_t recording, std::int64_t endMs) {
    run(connection_, "UPDATE pause SET end_ms = ? WHERE recording = ? AND end_ms IS NULL", {qlonglong(endMs), qlonglong(recording)});
}

std::vector<Pause> FixStore::pauses(std::int64_t recording) const {
    QSqlQuery query = run(connection_, "SELECT start_ms, end_ms FROM pause WHERE recording = ? ORDER BY id", {qlonglong(recording)});
    std::vector<Pause> result;
    while (query.next()) {
        Pause& pause = result.emplace_back(Pause{.startMs = query.value(0).toLongLong()});
        if (!query.isNull(1)) pause.endMs = query.value(1).toLongLong();
    }
    return result;
}

std::vector<Recording> FixStore::finished() const {
    QSqlQuery query = run(connection_, "SELECT id, start_ms FROM recording WHERE finished = 1 ORDER BY start_ms DESC, id DESC");
    std::vector<Recording> result;
    while (query.next()) result.push_back({query.value(0).toLongLong(), query.value(1).toLongLong()});
    return result;
}

void FixStore::remove(std::int64_t recording) {
    // The recording goes last: cut short, what is left is an empty run and not points without one.
    for (const char* sql : {"DELETE FROM fix WHERE recording = ?", "DELETE FROM pause WHERE recording = ?", "DELETE FROM recording WHERE id = ?"})
        run(connection_, sql, {qlonglong(recording)});
}

std::int64_t FixStore::changes() const {
    QSqlQuery query = run(connection_, "SELECT total_changes()");
    query.next();
    return query.value(0).toLongLong();
}

void FixStore::copyInto(const QString& path) const {
    withAttached(connection_, path, [this] {
        sql::transaction(connection_, [this] {
            makeTables(connection_, "saved");
            run(connection_, "INSERT INTO saved.recording(id, start_ms, finished) "
                             "SELECT id, start_ms, 1 FROM main.recording WHERE finished = 1");
            run(connection_, "INSERT INTO saved.fix SELECT * FROM main.fix WHERE recording IN (SELECT id FROM saved.recording)");
            run(connection_, "INSERT INTO saved.pause(recording, start_ms, end_ms) SELECT recording, start_ms, end_ms "
                             "FROM main.pause WHERE recording IN (SELECT id FROM saved.recording) ORDER BY id");
        });
    });
}

void FixStore::addFrom(const QString& path) {
    withAttached(connection_, path, [this] {
        QSqlQuery has = run(connection_, "SELECT count(*) FROM saved.sqlite_master WHERE type = 'table' AND name IN ('recording', 'fix', 'pause')");
        has.next();
        if (has.value(0).toInt() < 3) return;
        has.finish();
        sql::transaction(connection_, [this] {
            // The numbers there may stand for other runs here; the moment it started tells a run.
            std::vector<Recording> missing;
            QSqlQuery query = run(connection_, "SELECT id, start_ms FROM saved.recording WHERE finished = 1 "
                                               "AND start_ms NOT IN (SELECT start_ms FROM main.recording) ORDER BY start_ms");
            while (query.next()) missing.push_back({query.value(0).toLongLong(), query.value(1).toLongLong()});
            query.finish();
            for (const Recording& each : missing) {
                const std::int64_t id = begin(each.startMs);
                run(connection_, "INSERT INTO main.fix SELECT ?, seq, time_ms, lat, lon, accuracy, altitude, speed "
                                 "FROM saved.fix WHERE recording = ?", {qlonglong(id), qlonglong(each.id)});
                run(connection_, "INSERT INTO main.pause(recording, start_ms, end_ms) SELECT ?, start_ms, end_ms "
                                 "FROM saved.pause WHERE recording = ? ORDER BY id", {qlonglong(id), qlonglong(each.id)});
                finish(id);
            }
        });
    });
}

std::optional<Recording> FixStore::recording(std::int64_t id) const {
    for (const Recording& each : finished())
        if (each.id == id) return each;
    return std::nullopt;
}

TrackReport FixStore::summary(std::int64_t recording) { return report(fixes(recording), pauses(recording)); }
void FixStore::setDetails(std::int64_t, Sport, const QString&, const QString&) {}
void FixStore::restore(std::int64_t) {}

std::int64_t FixStore::add(const Recording& like, const std::vector<Fix>& fixes, const std::vector<Pause>&) {
    const std::int64_t id = begin(like.startMs);
    for (const Fix& fix : fixes) append(id, fix);
    finish(id);
    return id;
}

}  // namespace hermes
