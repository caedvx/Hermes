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
        }
        if (version < 3) {
            run(connection_, "CREATE TABLE gym_workout_exercise(workout INTEGER NOT NULL REFERENCES gym_workout(id), "
                             "exercise INTEGER NOT NULL REFERENCES gym_exercise(id), position INTEGER NOT NULL, "
                             "sets INTEGER NOT NULL DEFAULT 4, PRIMARY KEY(workout, exercise)) WITHOUT ROWID");
            run(connection_, "INSERT INTO gym_workout_exercise(workout, exercise, position, sets) "
                             "SELECT workout, id, position, sets FROM gym_exercise WHERE removed = 0");
            for (const char* column : {"workout", "position", "sets", "removed"})
                run(connection_, QByteArray("ALTER TABLE gym_exercise DROP COLUMN ").append(column).constData());
            run(connection_, "ALTER TABLE gym_set ADD COLUMN time_ms INTEGER");
            run(connection_, "CREATE TABLE gym_exercise_muscle(exercise INTEGER NOT NULL REFERENCES gym_exercise(id), "
                             "muscle INTEGER NOT NULL, PRIMARY KEY(exercise, muscle)) WITHOUT ROWID");
            // The starting exercises take the library's names, which is how their muscles are known.
            for (const auto& [old, known] : {std::pair("Squat", "Barbell Squat"), {"Bench press", "Barbell Bench Press"},
                                             {"Barbell row", "Barbell Row"}, {"Overhead press", "Overhead Press"},
                                             {"Romanian deadlift", "Romanian Deadlift"}, {"Pull-up", "Pull Up"}})
                run(connection_, "UPDATE gym_exercise SET name = ? WHERE name = ? AND NOT EXISTS "
                                 "(SELECT 1 FROM gym_exercise WHERE name = ? COLLATE NOCASE AND name <> ?)", {known, old, known, old});
            run(connection_, "PRAGMA user_version = 3");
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
    return readExercises(run(connection_, "SELECT e.id, e.name, w.sets FROM gym_workout_exercise w "
                                          "JOIN gym_exercise e ON e.id = w.exercise WHERE w.workout = ? "
                                          "ORDER BY w.position, e.id", {qlonglong(workout)}));
}

std::int64_t GymStore::exerciseNamed(const QString& name) {
    QSqlQuery query = run(connection_, "SELECT id FROM gym_exercise WHERE name = ? COLLATE NOCASE ORDER BY id", {name});
    if (query.next()) return query.value(0).toLongLong();
    return run(connection_, "INSERT INTO gym_exercise(name) VALUES(?)", {name}).lastInsertId().toLongLong();
}

std::int64_t GymStore::setWorkout(std::int64_t workout, const QString& name, const std::vector<PlannedExercise>& exercises) {
    std::int64_t id = workout;
    transaction(connection_, [&] {
        if (id == 0) {
            id = run(connection_, "INSERT INTO gym_workout(name) VALUES(?)", {name}).lastInsertId().toLongLong();
        } else if (run(connection_, "UPDATE gym_workout SET name = ? WHERE id = ? AND removed = 0", {name, qlonglong(id)})
                       .numRowsAffected() == 0) {
            id = 0;
            return;
        }
        run(connection_, "DELETE FROM gym_workout_exercise WHERE workout = ?", {qlonglong(id)});
        int position = 0;
        for (const PlannedExercise& each : exercises)
            run(connection_, "INSERT OR IGNORE INTO gym_workout_exercise(workout, exercise, position, sets) VALUES(?, ?, ?, ?)",
                {qlonglong(id), qlonglong(exerciseNamed(each.name)), ++position, each.sets});
    });
    return id;
}

std::int64_t GymStore::addExercise(std::int64_t workout, const QString& name) {
    std::int64_t id = 0;
    transaction(connection_, [&] {
        id = exerciseNamed(name);
        run(connection_, "INSERT OR IGNORE INTO gym_workout_exercise(workout, exercise, position) "
                         "SELECT ?, ?, COALESCE(MAX(position), 0) + 1 FROM gym_workout_exercise WHERE workout = ?",
            {qlonglong(workout), qlonglong(id), qlonglong(workout)});
    });
    return id;
}

void GymStore::remove(std::int64_t workout, std::int64_t exercise) {
    run(connection_, "DELETE FROM gym_workout_exercise WHERE workout = ? AND exercise = ?",
        {qlonglong(workout), qlonglong(exercise)});
}

void GymStore::move(std::int64_t workout, std::int64_t exercise, int by) {
    std::vector<GymExercise> all = exercises(workout);
    const auto at = std::ranges::find(all, exercise, &GymExercise::id);
    if (at == all.end()) return;
    const auto to = std::clamp<std::ptrdiff_t>(at - all.begin() + by, 0, std::ssize(all) - 1);
    const GymExercise moved = *at;
    all.erase(at);
    all.insert(all.begin() + to, moved);
    order(workout, all);
}

void GymStore::order(std::int64_t workout, const std::vector<GymExercise>& exercises) {
    transaction(connection_, [&] {
        int position = 0;
        for (const GymExercise& each : exercises)
            run(connection_, "UPDATE gym_workout_exercise SET position = ? WHERE workout = ? AND exercise = ?",
                {++position, qlonglong(workout), qlonglong(each.id)});
    });
}

void GymStore::setSets(std::int64_t workout, std::int64_t exercise, int count) {
    run(connection_, "UPDATE gym_workout_exercise SET sets = ? WHERE workout = ? AND exercise = ?",
        {count, qlonglong(workout), qlonglong(exercise)});
}

std::vector<QString> GymStore::ownExercises() const {
    std::vector<QString> own;
    QSqlQuery query = run(connection_, "SELECT name FROM gym_exercise ORDER BY name");
    while (query.next())
        if (const QString name = query.value(0).toString(); !findExercise(name.toStdString())) own.push_back(name);
    return own;
}

void GymStore::setMuscles(std::int64_t exercise, const std::vector<Muscle>& main) {
    transaction(connection_, [&] {
        run(connection_, "DELETE FROM gym_exercise_muscle WHERE exercise = ?", {qlonglong(exercise)});
        for (const Muscle muscle : main)
            run(connection_, "INSERT INTO gym_exercise_muscle(exercise, muscle) VALUES(?, ?)",
                {qlonglong(exercise), static_cast<int>(muscle)});
    });
}

void GymStore::rename(std::int64_t exercise, const QString& name) {
    run(connection_, "UPDATE gym_exercise SET name = ? WHERE id = ?", {name, qlonglong(exercise)});
}

QString GymStore::name(std::int64_t exercise) const {
    QSqlQuery query = run(connection_, "SELECT name FROM gym_exercise WHERE id = ?", {qlonglong(exercise)});
    return query.next() ? query.value(0).toString() : QString();
}

void GymStore::save(const QString& day, std::int64_t exercise, int number, const GymSet& set, std::int64_t timeMs) {
    if (set == GymSet{}) {
        run(connection_, "DELETE FROM gym_set WHERE day = ? AND exercise = ? AND number = ?",
            {day, qlonglong(exercise), number});
        return;
    }
    run(connection_, "INSERT INTO gym_set(day, exercise, number, grams, reps, time_ms) VALUES(?, ?, ?, ?, ?, NULLIF(?, 0)) "
                     "ON CONFLICT DO UPDATE SET grams = excluded.grams, reps = excluded.reps",
        {day, qlonglong(exercise), number, orNull(set.grams), orNull(set.reps), qlonglong(timeMs)});
}

std::vector<Muscle> GymStore::muscles(std::int64_t exercise) const {
    const std::string known = name(exercise).toStdString();
    if (const LibraryExercise* found = findExercise(known)) return found->main;
    std::vector<Muscle> own;
    QSqlQuery query = run(connection_, "SELECT muscle FROM gym_exercise_muscle WHERE exercise = ? ORDER BY muscle",
                          {qlonglong(exercise)});
    while (query.next()) own.push_back(static_cast<Muscle>(query.value(0).toInt()));
    return own.empty() ? likelyMuscles(known) : own;
}

std::int64_t GymStore::startedMs(const QString& day) const {
    QSqlQuery query = run(connection_, "SELECT MIN(time_ms) FROM gym_set WHERE day = ?", {day});
    return query.next() ? query.value(0).toLongLong() : 0;
}

std::int64_t GymStore::endedMs(const QString& day) const {
    QSqlQuery query = run(connection_, "SELECT MAX(time_ms) FROM gym_set WHERE day = ?", {day});
    return query.next() ? query.value(0).toLongLong() : 0;
}

std::int64_t GymStore::exercise(const QString& name) const {
    QSqlQuery query = run(connection_, "SELECT id FROM gym_exercise WHERE name = ? COLLATE NOCASE", {name});
    return query.next() ? query.value(0).toLongLong() : 0;
}

QString GymStore::lastDay(std::int64_t workout) const {
    QSqlQuery query = run(connection_, "SELECT MAX(s.day) FROM gym_set s JOIN gym_workout_exercise w "
                                       "ON w.exercise = s.exercise WHERE w.workout = ?", {qlonglong(workout)});
    return query.next() ? query.value(0).toString() : QString();
}

std::map<Muscle, double> GymStore::muscleSets(const QString& fromDay) const {
    std::map<std::int64_t, std::vector<Muscle>> own;
    QSqlQuery muscles = run(connection_, "SELECT exercise, muscle FROM gym_exercise_muscle");
    while (muscles.next())
        own[muscles.value(0).toLongLong()].push_back(static_cast<Muscle>(muscles.value(1).toInt()));
    std::map<Muscle, double> all;
    QSqlQuery query = run(connection_, "SELECT e.id, e.name, COUNT(*) FROM gym_set s JOIN gym_exercise e "
                                       "ON e.id = s.exercise WHERE s.day >= ? AND s.reps > 0 GROUP BY e.id", {fromDay});
    while (query.next()) {
        const double sets = query.value(2).toDouble();
        const std::string name = query.value(1).toString().toStdString();
        if (const LibraryExercise* known = findExercise(name)) {
            for (const Muscle muscle : known->main) all[muscle] += sets;
            for (const Muscle muscle : known->assisting) all[muscle] += sets / 2;
        } else if (const auto found = own.find(query.value(0).toLongLong()); found != own.end()) {
            for (const Muscle muscle : found->second) all[muscle] += sets;
        } else {
            for (const Muscle muscle : likelyMuscles(name)) all[muscle] += sets;
        }
    }
    return all;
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
        "ORDER BY s.day DESC, (SELECT MIN(o.time_ms) FROM gym_set o WHERE o.day = s.day AND o.exercise = s.exercise), "
        "e.id, s.number", {days});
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
            run(connection_, "DELETE FROM gym_workout_exercise");
            run(connection_, "DELETE FROM gym_exercise_muscle");
            run(connection_, "DELETE FROM gym_exercise");
            run(connection_, "DELETE FROM gym_workout");
            run(connection_, "INSERT INTO gym_workout(id, name, removed) SELECT id, name, removed FROM saved.gym_workout");
            run(connection_, "INSERT INTO gym_exercise(id, name) SELECT id, name FROM saved.gym_exercise");
            run(connection_, "INSERT INTO gym_workout_exercise(workout, exercise, position, sets) "
                             "SELECT workout, exercise, position, sets FROM saved.gym_workout_exercise");
            run(connection_, "INSERT INTO gym_exercise_muscle(exercise, muscle) "
                             "SELECT exercise, muscle FROM saved.gym_exercise_muscle");
            run(connection_, "INSERT INTO gym_set(day, exercise, number, grams, reps, time_ms) "
                             "SELECT day, exercise, number, grams, reps, time_ms FROM saved.gym_set");
        });
    });
}

ExerciseKind GymStore::kind(std::int64_t exercise) const {
    const LibraryExercise* known = findExercise(name(exercise).toStdString());
    return known ? kindOf(*known) : ExerciseKind::Weighted;
}
void GymStore::setKind(std::int64_t, ExerciseKind) {}
GymBest GymStore::best(std::int64_t) const { return {}; }
std::vector<GymExercise> GymStore::trained() const { return {}; }
QString GymStore::title(const QString&) const { return {}; }
QString GymStore::note(const QString&) const { return {}; }
void GymStore::setDetails(const QString&, const QString&, const QString&) {}
QString GymStore::uid(const QString& day) { return day; }
void GymStore::removeDay(const QString&) {}
void GymStore::restoreDay(const QString&) {}

}  // namespace hermes
