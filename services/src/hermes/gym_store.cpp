// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym_store.hpp"

#include "hermes/sql.hpp"

#include <QUuid>

namespace hermes {

using sql::fail;
using sql::run;

namespace {

template <typename T>
QVariant orNull(const std::optional<T>& value) {
    return value ? QVariant(qlonglong(*value)) : QVariant(QMetaType::fromType<qlonglong>());
}

GymSets read(QSqlQuery query) {
    GymSets sets;
    while (query.next()) {
        GymSet& set = sets[query.value(0).toInt()];
        if (!query.isNull(1)) set.grams = query.value(1).toLongLong();
        if (!query.isNull(2)) set.reps = query.value(2).toInt();
    }
    return sets;
}

}  // namespace

QString gymDay(const QDateTime& now) { return now.addSecs(-4 * 3600).date().toString(Qt::ISODate); }

GymStore::GymStore(const QString& path) : connection_(QUuid::createUuid().toString()) {
    try {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connection_);
        db.setDatabaseName(path);
        if (!db.open()) fail(db.lastError());
        run(connection_, "PRAGMA journal_mode=WAL");
        run(connection_, "PRAGMA synchronous=NORMAL");
        run(connection_, "CREATE TABLE IF NOT EXISTS gym_exercise(id INTEGER PRIMARY KEY, name TEXT NOT NULL)");
        run(connection_, "CREATE TABLE IF NOT EXISTS gym_set("
                         "day TEXT NOT NULL, exercise INTEGER NOT NULL REFERENCES gym_exercise(id), "
                         "number INTEGER NOT NULL, grams INTEGER, reps INTEGER, "
                         "PRIMARY KEY(exercise, day, number)) WITHOUT ROWID");
        run(connection_, "INSERT INTO gym_exercise(name) SELECT column1 FROM (VALUES('Squat'), ('Bench press'), "
                         "('Barbell row'), ('Overhead press'), ('Romanian deadlift'), ('Pull-up')) "
                         "WHERE NOT EXISTS (SELECT 1 FROM gym_exercise)");
    } catch (...) {
        QSqlDatabase::removeDatabase(connection_);
        throw;
    }
}

GymStore::~GymStore() { QSqlDatabase::removeDatabase(connection_); }

std::vector<GymExercise> GymStore::exercises() const {
    std::vector<GymExercise> all;
    QSqlQuery query = run(connection_, "SELECT id, name FROM gym_exercise ORDER BY id");
    while (query.next()) all.push_back({query.value(0).toLongLong(), query.value(1).toString()});
    return all;
}

std::int64_t GymStore::addExercise(const QString& name) {
    return run(connection_, "INSERT INTO gym_exercise(name) VALUES(?)", {name}).lastInsertId().toLongLong();
}

void GymStore::rename(std::int64_t exercise, const QString& name) {
    run(connection_, "UPDATE gym_exercise SET name = ? WHERE id = ?", {name, qlonglong(exercise)});
}

QString GymStore::name(std::int64_t exercise) const {
    QSqlQuery query = run(connection_, "SELECT name FROM gym_exercise WHERE id = ?", {qlonglong(exercise)});
    return query.next() ? query.value(0).toString() : QString();
}

void GymStore::save(const QString& day, std::int64_t exercise, int number, const GymSet& set) {
    if (set == GymSet{}) {
        run(connection_, "DELETE FROM gym_set WHERE day = ? AND exercise = ? AND number = ?",
            {day, qlonglong(exercise), number});
        return;
    }
    run(connection_, "INSERT OR REPLACE INTO gym_set(day, exercise, number, grams, reps) VALUES(?, ?, ?, ?, ?)",
        {day, qlonglong(exercise), number, orNull(set.grams), orNull(set.reps)});
}

GymSets GymStore::sets(const QString& day, std::int64_t exercise) const {
    return read(run(connection_, "SELECT number, grams, reps FROM gym_set WHERE exercise = ? AND day = ?",
                    {qlonglong(exercise), day}));
}

GymSets GymStore::lastBefore(const QString& day, std::int64_t exercise) const {
    return read(run(connection_, "SELECT number, grams, reps FROM gym_set WHERE exercise = ? AND day = "
                                 "(SELECT MAX(day) FROM gym_set WHERE exercise = ? AND day < ?)",
                    {qlonglong(exercise), qlonglong(exercise), day}));
}

}  // namespace hermes
