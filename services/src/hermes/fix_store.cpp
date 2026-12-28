// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/fix_store.hpp"

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

#include <stdexcept>

namespace hermes {

namespace {

[[noreturn]] void fail(const QSqlError& error) { throw std::runtime_error(error.text().toStdString()); }

QSqlQuery run(const QString& connection, const char* sql, const QVariantList& values = {}) {
    QSqlQuery query(QSqlDatabase::database(connection));
    if (!query.prepare(QString::fromLatin1(sql))) fail(query.lastError());
    for (const QVariant& value : values) query.addBindValue(value);
    if (!query.exec()) fail(query.lastError());
    return query;
}

QVariant orNull(const std::optional<double>& value) {
    return value ? QVariant(*value) : QVariant(QMetaType::fromType<double>());
}

std::optional<double> optionalAt(const QSqlQuery& query, int column) {
    if (query.isNull(column)) return std::nullopt;
    return query.value(column).toDouble();
}

}  // namespace

FixStore::FixStore(const QString& path) : connection_(QUuid::createUuid().toString()) {
    try {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connection_);
        db.setDatabaseName(path);
        if (!db.open()) fail(db.lastError());
        run(connection_, "PRAGMA journal_mode=WAL");
        run(connection_, "PRAGMA synchronous=NORMAL");
        run(connection_, "CREATE TABLE IF NOT EXISTS recording("
                         "id INTEGER PRIMARY KEY, start_ms INTEGER NOT NULL, finished INTEGER NOT NULL DEFAULT 0)");
        run(connection_, "CREATE TABLE IF NOT EXISTS fix("
                         "recording INTEGER NOT NULL REFERENCES recording(id), seq INTEGER NOT NULL, "
                         "time_ms INTEGER NOT NULL, lat REAL NOT NULL, lon REAL NOT NULL, accuracy REAL NOT NULL, "
                         "altitude REAL, speed REAL, PRIMARY KEY(recording, seq)) WITHOUT ROWID");
    } catch (...) {
        QSqlDatabase::removeDatabase(connection_);
        throw;
    }
}

FixStore::~FixStore() { QSqlDatabase::removeDatabase(connection_); }

std::int64_t FixStore::begin(std::int64_t startMs) {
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

}  // namespace hermes
