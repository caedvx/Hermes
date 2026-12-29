// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/fix_store.hpp"

#include "hermes/sql.hpp"

#include <QSet>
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

QString newUid() { return QUuid::createUuidV7().toString(QUuid::WithoutBraces); }

/// A null string would be stored as no value at all.
QString text(const QString& value) { return value.isNull() ? QStringLiteral("") : value; }

Sport sportAt(const QSqlQuery& query, int column) {
    const int sport = query.value(column).toInt();
    return sport >= 0 && sport <= static_cast<int>(Sport::Hike) ? static_cast<Sport>(sport) : Sport::Run;
}

void runIn(const QString& connection, const char* schema, const char* sql) {
    run(connection, QString::fromLatin1(sql).arg(QLatin1StringView(schema)).toLatin1().constData());
}

QSet<QString> columns(const QString& connection, const char* schema) {
    QSet<QString> all;
    QSqlQuery query = run(connection, "SELECT name FROM pragma_table_info('recording', ?)", {QString::fromLatin1(schema)});
    while (query.next()) all.insert(query.value(0).toString());
    return all;
}

/// Brings the tables of any earlier version up to this one. Looks at the columns, since in a backup the version number
/// of the file is the gym log's.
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
        runIn(connection, schema, sql);
    const QSet<QString> there = columns(connection, schema);
    for (const auto& [name, sql] : {std::pair("sport", "ALTER TABLE %1.recording ADD COLUMN sport INTEGER NOT NULL DEFAULT 0"),
                                    {"auto_pause", "ALTER TABLE %1.recording ADD COLUMN auto_pause INTEGER NOT NULL DEFAULT 0"},
                                    {"title", "ALTER TABLE %1.recording ADD COLUMN title TEXT NOT NULL DEFAULT ''"},
                                    {"note", "ALTER TABLE %1.recording ADD COLUMN note TEXT NOT NULL DEFAULT ''"},
                                    {"uid", "ALTER TABLE %1.recording ADD COLUMN uid TEXT"},
                                    {"imported", "ALTER TABLE %1.recording ADD COLUMN imported INTEGER NOT NULL DEFAULT 0"},
                                    {"removed", "ALTER TABLE %1.recording ADD COLUMN removed INTEGER NOT NULL DEFAULT 0"}})
        if (!there.contains(QString::fromLatin1(name))) runIn(connection, schema, sql);
    runIn(connection, schema, "CREATE UNIQUE INDEX IF NOT EXISTS %1.recording_uid ON recording(uid)");
}

constexpr const char* RECORDING = "SELECT id, start_ms, sport, auto_pause, title, note, uid, imported FROM recording ";

Recording recordingAt(const QSqlQuery& query) {
    return {.id = query.value(0).toLongLong(),
            .startMs = query.value(1).toLongLong(),
            .sport = sportAt(query, 2),
            .autoPause = query.value(3).toBool(),
            .title = query.value(4).toString(),
            .note = query.value(5).toString(),
            .uid = query.value(6).toString(),
            .imported = query.value(7).toBool()};
}

std::int64_t insert(const QString& connection, const Recording& like, bool finished) {
    return run(connection, "INSERT INTO main.recording(start_ms, finished, sport, auto_pause, title, note, uid, imported) "
                           "VALUES(?, ?, ?, ?, ?, ?, ?, ?)",
               {qlonglong(like.startMs), finished, static_cast<int>(like.sport), like.autoPause, text(like.title),
                text(like.note), like.uid.isEmpty() ? newUid() : like.uid, like.imported})
        .lastInsertId().toLongLong();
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
        migrate();
    } catch (...) {
        QSqlDatabase::removeDatabase(connection_);
        throw;
    }
}

FixStore::~FixStore() { QSqlDatabase::removeDatabase(connection_); }

void FixStore::migrate() {
    sql::transaction(connection_, [this] {
        makeTables(connection_, "main");
        std::vector<std::int64_t> nameless;
        QSqlQuery query = run(connection_, "SELECT id FROM recording WHERE uid IS NULL OR uid = ''");
        while (query.next()) nameless.push_back(query.value(0).toLongLong());
        query.finish();
        for (const std::int64_t id : nameless)
            run(connection_, "UPDATE recording SET uid = ? WHERE id = ?", {newUid(), qlonglong(id)});

        run(connection_, "CREATE TABLE IF NOT EXISTS summary(recording INTEGER PRIMARY KEY, version INTEGER NOT NULL, "
                         "meters REAL NOT NULL, duration_ms INTEGER NOT NULL, moving_ms INTEGER NOT NULL, climb REAL NOT NULL, "
                         "longest_gap_ms INTEGER NOT NULL, gaps INTEGER NOT NULL, fixes INTEGER NOT NULL)");
        // In the database itself, so that no way of changing a recording can forget it.
        for (const char* sql : {"CREATE TRIGGER IF NOT EXISTS summary_fix AFTER INSERT ON fix "
                                "BEGIN DELETE FROM summary WHERE recording = NEW.recording; END",
                                "CREATE TRIGGER IF NOT EXISTS summary_pause AFTER INSERT ON pause "
                                "BEGIN DELETE FROM summary WHERE recording = NEW.recording; END",
                                "CREATE TRIGGER IF NOT EXISTS summary_pause_end AFTER UPDATE ON pause "
                                "BEGIN DELETE FROM summary WHERE recording = NEW.recording; END",
                                "CREATE TRIGGER IF NOT EXISTS summary_recording AFTER UPDATE ON recording "
                                "WHEN OLD.sport <> NEW.sport OR OLD.auto_pause <> NEW.auto_pause "
                                "BEGIN DELETE FROM summary WHERE recording = NEW.id; END",
                                "CREATE TRIGGER IF NOT EXISTS summary_gone AFTER DELETE ON recording "
                                "BEGIN DELETE FROM summary WHERE recording = OLD.id; END"})
            run(connection_, sql);
    });
}

std::int64_t FixStore::begin(std::int64_t startMs, Sport sport, bool autoPause) {
    return insert(connection_, {.startMs = startMs, .sport = sport, .autoPause = autoPause}, false);
}

void FixStore::append(std::int64_t recording, const Fix& fix) {
    run(connection_,
        "INSERT INTO fix SELECT ?, COALESCE(MAX(seq), 0) + 1, ?, ?, ?, ?, ?, ? FROM fix WHERE recording = ?",
        {qlonglong(recording), qlonglong(fix.timeMs), fix.lat, fix.lon, fix.accuracy, orNull(fix.altitude),
         orNull(fix.speed), qlonglong(recording)});
}

void FixStore::finish(std::int64_t recording) {
    run(connection_, "UPDATE recording SET finished = 1 WHERE id = ?", {qlonglong(recording)});
    summary(recording);
}

std::optional<std::int64_t> FixStore::unfinished() const {
    QSqlQuery query = run(connection_, "SELECT id FROM recording WHERE finished = 0 AND removed = 0 ORDER BY id DESC LIMIT 1");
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
    QSqlQuery query = run(connection_, QByteArray(RECORDING).append("WHERE finished = 1 AND removed = 0 ORDER BY start_ms DESC, id DESC").constData());
    std::vector<Recording> result;
    while (query.next()) result.push_back(recordingAt(query));
    return result;
}

std::optional<Recording> FixStore::recording(std::int64_t id) const {
    QSqlQuery query = run(connection_, QByteArray(RECORDING).append("WHERE id = ? AND removed = 0").constData(), {qlonglong(id)});
    return query.next() ? std::optional(recordingAt(query)) : std::nullopt;
}

TrackReport FixStore::summary(std::int64_t recording) {
    QSqlQuery query = run(connection_, "SELECT meters, duration_ms, moving_ms, climb, longest_gap_ms, gaps, fixes "
                                       "FROM summary WHERE recording = ? AND version = ?", {qlonglong(recording), COURSE_VERSION});
    if (query.next())
        return {.meters = query.value(0).toDouble(),
                .durationMs = query.value(1).toLongLong(),
                .movingMs = query.value(2).toLongLong(),
                .climbMeters = query.value(3).toDouble(),
                .longestGapMs = query.value(4).toLongLong(),
                .gapsOver10s = query.value(5).toInt(),
                .fixes = static_cast<std::size_t>(query.value(6).toULongLong())};
    query = run(connection_, "SELECT sport, auto_pause, finished FROM recording WHERE id = ?", {qlonglong(recording)});
    if (!query.next()) return {};
    const TrackReport total = course(fixes(recording), pauses(recording), sportAt(query, 0), query.value(1).toBool()).total;
    const bool finished = query.value(2).toBool();
    query.finish();
    if (!finished) return total;
    keep(recording, total);
    return total;
}

void FixStore::keep(std::int64_t recording, const TrackReport& total) {
    const std::int64_t before = totalChanges();
    run(connection_, "INSERT OR REPLACE INTO summary VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?)",
        {qlonglong(recording), COURSE_VERSION, total.meters, qlonglong(total.durationMs), qlonglong(total.movingMs),
         total.climbMeters, qlonglong(total.longestGapMs), total.gapsOver10s, qulonglong(total.fixes)});
    aside_ += totalChanges() - before;
}

void FixStore::setDetails(std::int64_t recording, Sport sport, const QString& title, const QString& note) {
    run(connection_, "UPDATE recording SET sport = ?, title = ?, note = ? WHERE id = ?",
        {static_cast<int>(sport), text(title), text(note), qlonglong(recording)});
}

void FixStore::remove(std::int64_t recording) {
    QSqlQuery query = run(connection_, "SELECT sport, auto_pause FROM recording WHERE id = ? AND finished = 0", {qlonglong(recording)});
    const bool open = query.next();
    const bool moved = !open || course(fixes(recording), pauses(recording), sportAt(query, 0), query.value(1).toBool()).marks.size() > 1;
    query.finish();
    if (moved) {
        run(connection_, "UPDATE recording SET removed = 1, finished = 1 WHERE id = ?", {qlonglong(recording)});
        return;
    }
    sql::transaction(connection_, [&] {
        for (const char* sql : {"DELETE FROM fix WHERE recording = ?", "DELETE FROM pause WHERE recording = ?", "DELETE FROM recording WHERE id = ?"})
            run(connection_, sql, {qlonglong(recording)});
    });
}

void FixStore::restore(std::int64_t recording) {
    run(connection_, "UPDATE recording SET removed = 0 WHERE id = ?", {qlonglong(recording)});
}

bool FixStore::removed(const QString& uid) const {
    // The same one can have come back from a file.
    QSqlQuery query = run(connection_, "SELECT COUNT(*) > 0 AND MIN(removed) = 1 FROM recording WHERE uid = ?", {uid});
    return query.next() && query.value(0).toBool();
}

std::int64_t FixStore::add(const Recording& like, const std::vector<Fix>& fixes, const std::vector<Pause>& pauses) {
    std::int64_t id = 0;
    sql::transaction(connection_, [&] {
        id = insert(connection_, like, true);
        QSqlQuery query(QSqlDatabase::database(connection_));
        if (!query.prepare("INSERT INTO fix VALUES(?, ?, ?, ?, ?, ?, ?, ?)")) fail(query.lastError());
        qlonglong seq = 0;
        for (const Fix& fix : fixes) {
            int at = 0;
            for (const QVariant& value : {QVariant(qlonglong(id)), QVariant(++seq), QVariant(qlonglong(fix.timeMs)), QVariant(fix.lat),
                                          QVariant(fix.lon), QVariant(fix.accuracy), orNull(fix.altitude), orNull(fix.speed)})
                query.bindValue(at++, value);
            if (!query.exec()) fail(query.lastError());
        }
        for (const Pause& pause : pauses)
            run(connection_, "INSERT INTO pause(recording, start_ms, end_ms) VALUES(?, ?, ?)",
                {qlonglong(id), qlonglong(pause.startMs),
                 pause.endMs ? QVariant(qlonglong(*pause.endMs)) : QVariant(QMetaType::fromType<qlonglong>())});
        keep(id, course(fixes, pauses, like.sport, like.autoPause).total);
    });
    return id;
}

std::int64_t FixStore::totalChanges() const {
    QSqlQuery query = run(connection_, "SELECT total_changes()");
    query.next();
    return query.value(0).toLongLong();
}

std::int64_t FixStore::changes() const { return totalChanges() - aside_; }

void FixStore::copyInto(const QString& path) const {
    const std::int64_t before = totalChanges();
    withAttached(connection_, path, [this] {
        sql::transaction(connection_, [this] {
            makeTables(connection_, "saved");
            run(connection_, "INSERT INTO saved.recording(id, start_ms, finished, sport, auto_pause, title, note, uid, imported) "
                             "SELECT id, start_ms, 1, sport, auto_pause, title, note, uid, imported "
                             "FROM main.recording WHERE finished = 1 AND removed = 0");
            run(connection_, "INSERT INTO saved.fix SELECT * FROM main.fix WHERE recording IN (SELECT id FROM saved.recording)");
            run(connection_, "INSERT INTO saved.pause(recording, start_ms, end_ms) SELECT recording, start_ms, end_ms "
                             "FROM main.pause WHERE recording IN (SELECT id FROM saved.recording) ORDER BY id");
        });
    });
    aside_ += totalChanges() - before;
}

void FixStore::addFrom(const QString& path) {
    withAttached(connection_, path, [this] {
        QSqlQuery has = run(connection_, "SELECT count(*) FROM saved.sqlite_master WHERE type = 'table' AND name IN ('recording', 'fix', 'pause')");
        has.next();
        if (has.value(0).toInt() < 3) return;
        has.finish();
        const QSet<QString> there = columns(connection_, "saved");
        const auto column = [&there](const char* name, const char* otherwise) {
            return QByteArray(there.contains(QString::fromLatin1(name)) ? name : otherwise);
        };
        const QByteArray missing = "SELECT id, start_ms, " + column("sport", "0") + ", " + column("auto_pause", "0") + ", " +
                                   column("title", "''") + ", " + column("note", "''") + ", " + column("uid", "''") + ", " +
                                   column("imported", "0") + " FROM saved.recording WHERE finished = 1 AND " +
                                   column("removed", "0") + " = 0 AND start_ms NOT IN (SELECT start_ms FROM main.recording) "
                                   "ORDER BY start_ms";
        sql::transaction(connection_, [&] {
            if (there.contains(QStringLiteral("uid")))
                run(connection_, "UPDATE main.recording SET removed = 0 WHERE removed = 1 AND uid <> '' AND uid IN "
                                 "(SELECT uid FROM saved.recording WHERE finished = 1 AND " + column("removed", "0") + " = 0)");
            // The numbers there may stand for other runs here; its uid tells a run, or the moment it started.
            QSet<QString> here;
            QSqlQuery query = run(connection_, "SELECT uid FROM main.recording");
            while (query.next()) here.insert(query.value(0).toString());
            query = run(connection_, missing.constData());
            std::vector<Recording> fresh;
            while (query.next())
                if (Recording each = recordingAt(query); !here.contains(each.uid)) {
                    if (!each.uid.isEmpty()) here.insert(each.uid);
                    fresh.push_back(std::move(each));
                }
            query.finish();
            for (const Recording& each : fresh) {
                const std::int64_t id = insert(connection_, each, true);
                run(connection_, "INSERT INTO main.fix SELECT ?, seq, time_ms, lat, lon, accuracy, altitude, speed "
                                 "FROM saved.fix WHERE recording = ?", {qlonglong(id), qlonglong(each.id)});
                run(connection_, "INSERT INTO main.pause(recording, start_ms, end_ms) SELECT ?, start_ms, end_ms "
                                 "FROM saved.pause WHERE recording = ? ORDER BY id", {qlonglong(id), qlonglong(each.id)});
            }
        });
    });
}

}  // namespace hermes
