// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym_store.hpp"

#include "hermes/sql.hpp"

#include <QFile>
#include <QUuid>

#include <algorithm>

namespace hermes {

using sql::fail;
using sql::run;
using sql::transaction;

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

std::vector<GymExercise> readExercises(QSqlQuery query) {
    std::vector<GymExercise> all;
    while (query.next()) all.push_back({query.value(0).toLongLong(), query.value(1).toString(), query.value(2).toInt()});
    return all;
}

std::vector<GymWorkout> readWorkouts(QSqlQuery query) {
    std::vector<GymWorkout> all;
    while (query.next()) all.push_back({query.value(0).toLongLong(), query.value(1).toString()});
    return all;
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
        migrate();
    } catch (...) {
        QSqlDatabase::removeDatabase(connection_);
        throw;
    }
}

GymStore::~GymStore() { QSqlDatabase::removeDatabase(connection_); }

void GymStore::migrate() {
    transaction(connection_, [this] {
        QSqlQuery query = run(connection_, "PRAGMA user_version");
        const int version = query.next() ? query.value(0).toInt() : 0;
        query.finish();
        if (version < 1) {
            run(connection_, "CREATE TABLE IF NOT EXISTS gym_exercise(id INTEGER PRIMARY KEY, name TEXT NOT NULL)");
            run(connection_, "CREATE TABLE IF NOT EXISTS gym_set("
                             "day TEXT NOT NULL, exercise INTEGER NOT NULL REFERENCES gym_exercise(id), "
                             "number INTEGER NOT NULL, grams INTEGER, reps INTEGER, "
                             "PRIMARY KEY(exercise, day, number)) WITHOUT ROWID");
            run(connection_, "INSERT INTO gym_exercise(name) SELECT column1 FROM (VALUES('Squat'), ('Bench press'), "
                             "('Barbell row'), ('Overhead press'), ('Romanian deadlift'), ('Pull-up')) "
                             "WHERE NOT EXISTS (SELECT 1 FROM gym_exercise)");
            run(connection_, "ALTER TABLE gym_exercise ADD COLUMN position INTEGER NOT NULL DEFAULT 0");
            run(connection_, "ALTER TABLE gym_exercise ADD COLUMN sets INTEGER NOT NULL DEFAULT 4");
            run(connection_, "ALTER TABLE gym_exercise ADD COLUMN removed INTEGER NOT NULL DEFAULT 0");
            run(connection_, "UPDATE gym_exercise SET position = id");
            run(connection_, "CREATE TABLE setting(key TEXT PRIMARY KEY, value INTEGER NOT NULL) WITHOUT ROWID");
        }
        if (version < 2) {
            run(connection_, "CREATE TABLE gym_workout(id INTEGER PRIMARY KEY, name TEXT NOT NULL, "
                             "removed INTEGER NOT NULL DEFAULT 0)");
            run(connection_, "INSERT INTO gym_workout(name) VALUES('My workout')");
            run(connection_, "ALTER TABLE gym_exercise ADD COLUMN workout INTEGER NOT NULL DEFAULT 1");
            run(connection_, "PRAGMA user_version = 2");
        }
    });
}

std::vector<GymWorkout> GymStore::workouts() const {
    return readWorkouts(run(connection_, "SELECT id, name FROM gym_workout WHERE removed = 0 ORDER BY id"));
}

std::vector<GymWorkout> GymStore::removedWorkouts() const {
    return readWorkouts(run(connection_, "SELECT id, name FROM gym_workout WHERE removed = 1 ORDER BY name"));
}

std::int64_t GymStore::addWorkout(const QString& name) {
    return run(connection_, "INSERT INTO gym_workout(name) VALUES(?)", {name}).lastInsertId().toLongLong();
}

void GymStore::renameWorkout(std::int64_t workout, const QString& name) {
    run(connection_, "UPDATE gym_workout SET name = ? WHERE id = ?", {name, qlonglong(workout)});
}

void GymStore::removeWorkout(std::int64_t workout) {
    run(connection_, "UPDATE gym_workout SET removed = 1 WHERE id = ?", {qlonglong(workout)});
}

void GymStore::restoreWorkout(std::int64_t workout) {
    run(connection_, "UPDATE gym_workout SET removed = 0 WHERE id = ?", {qlonglong(workout)});
}

std::vector<GymExercise> GymStore::exercises(std::int64_t workout) const {
    return readExercises(run(connection_, "SELECT id, name, sets FROM gym_exercise WHERE workout = ? AND removed = 0 "
                                          "ORDER BY position, id", {qlonglong(workout)}));
}

std::vector<GymExercise> GymStore::removed(std::int64_t workout) const {
    return readExercises(run(connection_, "SELECT id, name, sets FROM gym_exercise WHERE workout = ? AND removed = 1 "
                                          "ORDER BY name", {qlonglong(workout)}));
}

std::int64_t GymStore::addExercise(std::int64_t workout, const QString& name) {
    return run(connection_, "INSERT INTO gym_exercise(workout, name, position) "
                            "SELECT ?, ?, COALESCE(MAX(position), 0) + 1 FROM gym_exercise", {qlonglong(workout), name})
        .lastInsertId().toLongLong();
}

void GymStore::remove(std::int64_t exercise) {
    run(connection_, "UPDATE gym_exercise SET removed = 1 WHERE id = ?", {qlonglong(exercise)});
}

void GymStore::restore(std::int64_t exercise) {
    run(connection_, "UPDATE gym_exercise SET removed = 0, "
                     "position = (SELECT MAX(position) + 1 FROM gym_exercise) WHERE id = ?", {qlonglong(exercise)});
}

void GymStore::move(std::int64_t exercise, int by) {
    QSqlQuery query = run(connection_, "SELECT workout FROM gym_exercise WHERE id = ?", {qlonglong(exercise)});
    if (!query.next()) return;
    std::vector<GymExercise> all = exercises(query.value(0).toLongLong());
    query.finish();
    const auto at = std::ranges::find(all, exercise, &GymExercise::id);
    if (at == all.end()) return;
    const auto to = std::clamp<std::ptrdiff_t>(at - all.begin() + by, 0, std::ssize(all) - 1);
    const GymExercise moved = *at;
    all.erase(at);
    all.insert(all.begin() + to, moved);
    order(all);
}

void GymStore::order(const std::vector<GymExercise>& exercises) {
    transaction(connection_, [&] {
        int position = 0;
        for (const GymExercise& each : exercises)
            run(connection_, "UPDATE gym_exercise SET position = ? WHERE id = ?", {++position, qlonglong(each.id)});
    });
}

void GymStore::setSets(std::int64_t exercise, int count) {
    run(connection_, "UPDATE gym_exercise SET sets = ? WHERE id = ?", {count, qlonglong(exercise)});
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

std::vector<GymDay> GymStore::history(int days) const {
    std::vector<GymDay> all;
    QSqlQuery query = run(connection_,
        "SELECT s.day, s.exercise, e.name, s.grams, s.reps FROM gym_set s JOIN gym_exercise e ON e.id = s.exercise "
        "WHERE s.day IN (SELECT DISTINCT day FROM gym_set ORDER BY day DESC LIMIT ?) "
        "ORDER BY s.day DESC, e.workout, e.position, e.id, s.number", {days});
    std::int64_t exercise = 0;
    while (query.next()) {
        const QString day = query.value(0).toString();
        const std::int64_t id = query.value(1).toLongLong();
        const bool fresh = all.empty() || all.back().day != day;
        if (fresh) all.push_back({day, {}});
        if (fresh || id != exercise) all.back().entries.push_back({query.value(2).toString(), {}});
        exercise = id;
        GymSet set;
        if (!query.isNull(3)) set.grams = query.value(3).toLongLong();
        if (!query.isNull(4)) set.reps = query.value(4).toInt();
        all.back().entries.back().sets.push_back(set);
    }
    return all;
}

std::int64_t GymStore::setting(const char* key, std::int64_t otherwise) const {
    QSqlQuery query = run(connection_, "SELECT value FROM setting WHERE key = ?", {QString::fromLatin1(key)});
    return query.next() ? query.value(0).toLongLong() : otherwise;
}

void GymStore::set(const char* key, std::int64_t value) {
    run(connection_, "INSERT OR REPLACE INTO setting(key, value) VALUES(?, ?)", {QString::fromLatin1(key), qlonglong(value)});
}

std::int64_t GymStore::changes() const {
    QSqlQuery query = run(connection_, "SELECT total_changes()");
    query.next();
    return query.value(0).toLongLong();
}

void GymStore::copyTo(const QString& path) const {
    QFile::remove(path);
    run(connection_, "VACUUM INTO ?", {path});
}

void GymStore::replaceFrom(const QString& path) {
    const auto withSaved = [&](auto act) {
        run(connection_, "ATTACH ? AS saved", {path});
        try {
            act();
        } catch (...) {
            run(connection_, "DETACH saved");
            throw;
        }
        run(connection_, "DETACH saved");
    };
    // Opening an empty file as a log would make it a new one, so look first.
    withSaved([this] { run(connection_, "SELECT id, name FROM saved.gym_exercise LIMIT 1"); });
    { const GymStore upToDate(path); }
    withSaved([this] {
        transaction(connection_, [this] {
            run(connection_, "DELETE FROM gym_set");
            run(connection_, "DELETE FROM gym_exercise");
            run(connection_, "DELETE FROM gym_workout");
            run(connection_, "INSERT INTO gym_workout(id, name, removed) SELECT id, name, removed FROM saved.gym_workout");
            run(connection_, "INSERT INTO gym_exercise(id, workout, name, position, sets, removed) "
                             "SELECT id, workout, name, position, sets, removed FROM saved.gym_exercise");
            run(connection_, "INSERT INTO gym_set(day, exercise, number, grams, reps) "
                             "SELECT day, exercise, number, grams, reps FROM saved.gym_set");
        });
    });
}

}  // namespace hermes
