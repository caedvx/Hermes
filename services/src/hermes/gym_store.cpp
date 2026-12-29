// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym_store.hpp"

#include "hermes/effort.hpp"
#include "hermes/sql.hpp"

#include <QFile>
#include <QUuid>

#include <algorithm>
#include <tuple>
#include <utility>

namespace hermes {

using sql::fail;
using sql::run;
using sql::transaction;

namespace {

template <typename T>
QVariant orNull(const std::optional<T>& value) {
    return value ? QVariant(qlonglong(*value)) : QVariant(QMetaType::fromType<qlonglong>());
}

/// For many rows: read once from first to last, none is kept in between.
QSqlQuery stream(const QString& connection, const char* sql, const QVariantList& values) {
    QSqlQuery query(QSqlDatabase::database(connection));
    query.setForwardOnly(true);
    if (!query.prepare(QString::fromLatin1(sql))) fail(query.lastError());
    for (const QVariant& value : values) query.addBindValue(value);
    if (!query.exec()) fail(query.lastError());
    return query;
}

/// From the columns grams, reps, seconds and kind, the first of them at `at`.
GymSet setAt(const QSqlQuery& query, int at) {
    GymSet set;
    if (!query.isNull(at)) set.grams = query.value(at).toLongLong();
    if (!query.isNull(at + 1)) set.reps = query.value(at + 1).toInt();
    if (!query.isNull(at + 2)) set.seconds = query.value(at + 2).toInt();
    set.kind = static_cast<SetKind>(query.value(at + 3).toInt());
    return set;
}

GymSets read(QSqlQuery query) {
    GymSets sets;
    while (query.next()) sets[query.value(0).toInt()] = setAt(query, 1);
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
        }
        if (version < 4) {
            run(connection_, "ALTER TABLE gym_set ADD COLUMN seconds INTEGER");
            run(connection_, "ALTER TABLE gym_set ADD COLUMN kind INTEGER NOT NULL DEFAULT 0");
            run(connection_, "CREATE INDEX gym_set_day ON gym_set(day)");
            run(connection_, "ALTER TABLE gym_exercise ADD COLUMN kind INTEGER NOT NULL DEFAULT 0");
            run(connection_, "CREATE TABLE gym_day(day TEXT PRIMARY KEY, title TEXT NOT NULL DEFAULT '', "
                             "note TEXT NOT NULL DEFAULT '', uid TEXT) WITHOUT ROWID");
            run(connection_, "CREATE TABLE gym_removal(id INTEGER PRIMARY KEY, day TEXT NOT NULL, title TEXT NOT NULL, "
                             "note TEXT NOT NULL)");
            run(connection_, "CREATE TABLE gym_removed_set(removal INTEGER NOT NULL REFERENCES gym_removal(id), "
                             "exercise INTEGER NOT NULL REFERENCES gym_exercise(id), number INTEGER NOT NULL, "
                             "grams INTEGER, reps INTEGER, seconds INTEGER, kind INTEGER NOT NULL, time_ms INTEGER, "
                             "PRIMARY KEY(removal, exercise, number)) WITHOUT ROWID");
            run(connection_, "PRAGMA user_version = 4");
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
    const LibraryExercise* before = findExercise(this->name(exercise).toStdString());
    if (before && !findExercise(name.toStdString())) {
        run(connection_, "UPDATE gym_exercise SET name = ?, kind = ? WHERE id = ?",
            {name, static_cast<int>(kindOf(*before)), qlonglong(exercise)});
        return;
    }
    run(connection_, "UPDATE gym_exercise SET name = ? WHERE id = ?", {name, qlonglong(exercise)});
}

QString GymStore::name(std::int64_t exercise) const {
    QSqlQuery query = run(connection_, "SELECT name FROM gym_exercise WHERE id = ?", {qlonglong(exercise)});
    return query.next() ? query.value(0).toString() : QString();
}

void GymStore::save(const QString& day, std::int64_t exercise, int number, const GymSet& set, std::int64_t timeMs) {
    if (!set.grams && !set.reps && !set.seconds) {
        run(connection_, "DELETE FROM gym_set WHERE day = ? AND exercise = ? AND number = ?",
            {day, qlonglong(exercise), number});
        return;
    }
    run(connection_, "INSERT INTO gym_set(day, exercise, number, grams, reps, seconds, kind, time_ms) "
                     "VALUES(?, ?, ?, ?, ?, ?, ?, NULLIF(?, 0)) ON CONFLICT DO UPDATE SET grams = excluded.grams, "
                     "reps = excluded.reps, seconds = excluded.seconds, kind = excluded.kind",
        {day, qlonglong(exercise), number, orNull(set.grams), orNull(set.reps), orNull(set.seconds),
         static_cast<int>(set.kind), qlonglong(timeMs)});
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

std::int64_t GymStore::activeMs(const QString& day) const {
    constexpr std::int64_t LONGEST_MS = 6 * 3'600'000;
    const std::int64_t started = startedMs(day);
    const std::int64_t took = endedMs(day) - started;
    return started > 0 && took > 0 && took < LONGEST_MS ? took : 0;
}

std::int64_t liftedGrams(const QString& exercise, const GymSet& set) {
    if (set.kind == SetKind::WarmUp) return 0;
    const LibraryExercise* known = findExercise(exercise.toStdString());
    if (known && weightHelps(*known)) return 0;
    return std::max<std::int64_t>(0, set.grams.value_or(0)) * set.reps.value_or(0);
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
                                       "ON e.id = s.exercise WHERE s.day >= ? AND (s.reps > 0 OR s.seconds > 0) "
                                       "AND s.kind <> ? GROUP BY e.id", {fromDay, static_cast<int>(SetKind::WarmUp)});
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
    return read(run(connection_, "SELECT number, grams, reps, seconds, kind FROM gym_set WHERE exercise = ? AND day = ?",
                    {qlonglong(exercise), day}));
}

GymSets GymStore::lastBefore(const QString& day, std::int64_t exercise) const {
    return read(run(connection_, "SELECT number, grams, reps, seconds, kind FROM gym_set WHERE exercise = ? AND day = "
                                 "(SELECT MAX(day) FROM gym_set WHERE exercise = ? AND day < ?)",
                    {qlonglong(exercise), qlonglong(exercise), day}));
}

std::vector<GymDay> GymStore::history(int days) const {
    std::map<std::int64_t, QString> names;
    QSqlQuery exercises = run(connection_, "SELECT id, name FROM gym_exercise");
    while (exercises.next()) names[exercises.value(0).toLongLong()] = exercises.value(1).toString();

    struct Done {
        std::optional<std::int64_t> firstMs;
        std::int64_t exercise = 0;
        GymDay::Entry entry;
    };
    std::vector<GymDay> all;
    std::vector<Done> done;
    const auto closeDay = [&] {
        std::ranges::stable_sort(done, {}, [](const Done& each) { return std::pair(each.firstMs, each.exercise); });
        for (Done& each : done) all.back().entries.push_back(std::move(each.entry));
        done.clear();
    };
    QSqlQuery query = stream(connection_,
        "SELECT day, exercise, time_ms, grams, reps, seconds, kind FROM gym_set WHERE day >= "
        "(SELECT MIN(day) FROM (SELECT DISTINCT day FROM gym_set ORDER BY day DESC LIMIT ?)) "
        "ORDER BY day DESC, exercise, number", {days});
    while (query.next()) {
        if (const QString day = query.value(0).toString(); all.empty() || all.back().day != day) {
            if (!all.empty()) closeDay();
            all.push_back({day, {}});
        }
        const std::int64_t id = query.value(1).toLongLong();
        if (done.empty() || done.back().exercise != id) done.push_back({{}, id, {names[id], {}}});
        if (!query.isNull(2)) {
            const std::int64_t ms = query.value(2).toLongLong();
            done.back().firstMs = std::min(done.back().firstMs.value_or(ms), ms);
        }
        done.back().entry.sets.push_back(setAt(query, 3));
    }
    if (!all.empty()) closeDay();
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
            run(connection_, "DELETE FROM gym_removed_set");
            run(connection_, "DELETE FROM gym_removal");
            run(connection_, "DELETE FROM gym_set");
            run(connection_, "DELETE FROM gym_workout_exercise");
            run(connection_, "DELETE FROM gym_exercise_muscle");
            run(connection_, "DELETE FROM gym_exercise");
            run(connection_, "DELETE FROM gym_workout");
            run(connection_, "INSERT INTO gym_workout(id, name, removed) SELECT id, name, removed FROM saved.gym_workout");
            run(connection_, "INSERT INTO gym_exercise(id, name, kind) SELECT id, name, kind FROM saved.gym_exercise");
            run(connection_, "INSERT INTO gym_workout_exercise(workout, exercise, position, sets) "
                             "SELECT workout, exercise, position, sets FROM saved.gym_workout_exercise");
            run(connection_, "INSERT INTO gym_exercise_muscle(exercise, muscle) "
                             "SELECT exercise, muscle FROM saved.gym_exercise_muscle");
            run(connection_, "INSERT INTO gym_set(day, exercise, number, grams, reps, seconds, kind, time_ms) "
                             "SELECT day, exercise, number, grams, reps, seconds, kind, time_ms FROM saved.gym_set");
            run(connection_, "INSERT INTO gym_removal(id, day, title, note) SELECT id, day, title, note FROM saved.gym_removal");
            run(connection_, "INSERT INTO gym_removed_set(removal, exercise, number, grams, reps, seconds, kind, time_ms) "
                             "SELECT removal, exercise, number, grams, reps, seconds, kind, time_ms FROM saved.gym_removed_set");
            // A day may be shared already, so its uid outlives the restore. Of two, the one made first counts everywhere.
            run(connection_, "DELETE FROM gym_day WHERE uid IS NULL");
            run(connection_, "UPDATE gym_day SET title = '', note = ''");
            run(connection_, "INSERT INTO gym_day(day, title, note, uid) SELECT day, title, note, uid FROM saved.gym_day "
                             "WHERE true ON CONFLICT DO UPDATE SET title = excluded.title, note = excluded.note, "
                             "uid = COALESCE(MIN(uid, excluded.uid), uid, excluded.uid)");
            // All but the rest running when the backup was made. A restore must not show more of the way home than
            // this phone does, so the larger cut stays; 200 is what counts where none was chosen. Nor may it start
            // sharing, or share again what was taken back.
            run(connection_, "INSERT OR REPLACE INTO setting(key, value) SELECT key, CASE key WHEN 'friends_home_cut' "
                             "THEN MAX(value, COALESCE((SELECT value FROM main.setting WHERE key = 'friends_home_cut'), 200)) "
                             "ELSE CASE WHEN key LIKE 'friends_withdrawn/%' THEN MAX(value, COALESCE((SELECT value FROM main.setting AS own WHERE own.key = saved.setting.key), 0)) "
                             "ELSE value END END FROM saved.setting WHERE key NOT IN ('rest_end', 'friends_share_all', 'friends_cut_due')");
        });
    });
}

ExerciseKind GymStore::kind(std::int64_t exercise) const {
    QSqlQuery query = run(connection_, "SELECT name, kind FROM gym_exercise WHERE id = ?", {qlonglong(exercise)});
    if (!query.next()) return ExerciseKind::Weighted;
    if (const LibraryExercise* known = findExercise(query.value(0).toString().toStdString())) return kindOf(*known);
    return static_cast<ExerciseKind>(query.value(1).toInt());
}

void GymStore::setKind(std::int64_t exercise, ExerciseKind kind) {
    run(connection_, "UPDATE gym_exercise SET kind = ? WHERE id = ?", {static_cast<int>(kind), qlonglong(exercise)});
}

GymBest GymStore::best(std::int64_t exercise) const {
    GymBest best;
    const LibraryExercise* known = findExercise(name(exercise).toStdString());
    const bool helped = known && weightHelps(*known);
    QSqlQuery query = stream(connection_, "SELECT day, grams, reps, seconds, kind FROM gym_set "
                                          "WHERE exercise = ? AND kind <> ? ORDER BY day, number",
                             {qlonglong(exercise), static_cast<int>(SetKind::WarmUp)});
    while (query.next()) {
        const GymSet set = setAt(query, 1);
        const std::int64_t grams = set.grams.value_or(0);
        const int reps = set.reps.value_or(0);
        const int seconds = set.seconds.value_or(0);
        const auto keep = [&](std::optional<GymBest::One>& one, auto rank) {
            if (!one || rank(set) > rank(one->set)) one = {query.value(0).toString(), set};
        };
        if (reps > 0) keep(best.mostReps, [&](const GymSet& each) {
            return std::pair(each.reps, helped ? -each.grams.value_or(0) : each.grams.value_or(0));
        });
        if (seconds > 0) keep(best.longest, [](const GymSet& each) { return std::pair(each.seconds, each.grams.value_or(0)); });
        if (helped || grams <= 0 || (reps <= 0 && seconds <= 0)) continue;
        keep(best.heaviest, [](const GymSet& each) { return std::tuple(each.grams, each.reps, each.seconds); });
        if (reps <= 0) continue;
        if (const auto most = oneRepMax(grams, reps); most && *most > best.oneRepMax) {
            best.oneRepMax = *most;
            best.strongest = {query.value(0).toString(), set};
        }
    }
    return best;
}

std::vector<GymExercise> GymStore::trained() const {
    return readExercises(run(connection_,
        "SELECT e.id, e.name, 4 FROM (SELECT exercise, MAX(day) AS day FROM gym_set GROUP BY exercise) latest "
        "JOIN gym_exercise e ON e.id = latest.exercise ORDER BY latest.day DESC, "
        "(SELECT MAX(s.time_ms) FROM gym_set s WHERE s.exercise = latest.exercise AND s.day = latest.day) DESC, e.id"));
}

QString GymStore::title(const QString& day) const {
    QSqlQuery query = run(connection_, "SELECT title FROM gym_day WHERE day = ?", {day});
    return query.next() ? query.value(0).toString() : QString();
}

QString GymStore::note(const QString& day) const {
    QSqlQuery query = run(connection_, "SELECT note FROM gym_day WHERE day = ?", {day});
    return query.next() ? query.value(0).toString() : QString();
}

void GymStore::setDetails(const QString& day, const QString& title, const QString& note) {
    run(connection_, "INSERT INTO gym_day(day, title, note) VALUES(?, COALESCE(?, ''), COALESCE(?, '')) "
                     "ON CONFLICT DO UPDATE SET title = excluded.title, note = excluded.note", {day, title, note});
}

QString GymStore::uid(const QString& day) {
    const auto stored = [&] {
        QSqlQuery query = run(connection_, "SELECT uid FROM gym_day WHERE day = ?", {day});
        return query.next() ? query.value(0).toString() : QString();
    };
    if (const QString known = stored(); !known.isEmpty()) return known;
    run(connection_, "INSERT INTO gym_day(day, uid) VALUES(?, ?) ON CONFLICT DO UPDATE SET uid = COALESCE(uid, excluded.uid)",
        {day, QUuid::createUuidV7().toString(QUuid::WithoutBraces)});
    return stored();
}

bool GymStore::removed(const QString& uid) const {
    return run(connection_, "SELECT 1 FROM gym_day d WHERE d.uid = ? "
                            "AND NOT EXISTS (SELECT 1 FROM gym_set s WHERE s.day = d.day)", {uid}).next();
}

QString GymStore::dayOf(const QString& uid) const {
    QSqlQuery query = run(connection_, "SELECT day FROM gym_day d WHERE uid = ? AND EXISTS "
                                       "(SELECT 1 FROM gym_set s WHERE s.day = d.day)", {uid});
    return query.next() ? query.value(0).toString() : QString();
}

void GymStore::removeDay(const QString& day) {
    transaction(connection_, [&] {
        QSqlQuery made = run(connection_, "INSERT INTO gym_removal(day, title, note) "
                                          "SELECT day, MAX(title), MAX(note) FROM (SELECT day, title, note FROM gym_day "
                                          "WHERE day = ? AND (title <> '' OR note <> '') "
                                          "UNION ALL SELECT day, '', '' FROM gym_set WHERE day = ?) GROUP BY day", {day, day});
        if (made.numRowsAffected() == 0) return;
        run(connection_, "INSERT INTO gym_removed_set(removal, exercise, number, grams, reps, seconds, kind, time_ms) "
                         "SELECT ?, exercise, number, grams, reps, seconds, kind, time_ms FROM gym_set WHERE day = ?",
            {made.lastInsertId(), day});
        run(connection_, "DELETE FROM gym_set WHERE day = ?", {day});
        run(connection_, "UPDATE gym_day SET title = '', note = '' WHERE day = ?", {day});
    });
}

void GymStore::restoreDay(const QString& day) {
    transaction(connection_, [&] {
        QSqlQuery latest = run(connection_, "SELECT id, title, note FROM gym_removal WHERE day = ? ORDER BY id DESC LIMIT 1", {day});
        if (!latest.next()) return;
        const QVariant removal = latest.value(0);
        const QVariant title = latest.value(1);
        const QVariant note = latest.value(2);
        latest.finish();
        // Sets saved since then keep their numbers; an old one whose number is taken goes to the end.
        QSqlQuery old = run(connection_, "SELECT exercise, number FROM gym_removed_set WHERE removal = ? ORDER BY exercise, number", {removal});
        while (old.next()) {
            const QVariant exercise = old.value(0);
            const QVariant number = old.value(1);
            run(connection_, "INSERT INTO gym_set(day, exercise, number, grams, reps, seconds, kind, time_ms) "
                             "SELECT ?, exercise, CASE WHEN EXISTS (SELECT 1 FROM gym_set WHERE exercise = ? AND day = ? AND number = ?) "
                             "THEN (SELECT MAX(number) + 1 FROM gym_set WHERE exercise = ? AND day = ?) ELSE number END, "
                             "grams, reps, seconds, kind, time_ms FROM gym_removed_set WHERE removal = ? AND exercise = ? AND number = ?",
                {day, exercise, day, number, exercise, day, removal, exercise, number});
        }
        old.finish();
        run(connection_, "INSERT INTO gym_day(day, title, note) VALUES(?, ?, ?) ON CONFLICT DO UPDATE SET "
                         "title = CASE title WHEN '' THEN excluded.title ELSE title END, "
                         "note = CASE note WHEN '' THEN excluded.note ELSE note END", {day, title, note});
        run(connection_, "DELETE FROM gym_removed_set WHERE removal = ?", {removal});
        run(connection_, "DELETE FROM gym_removal WHERE id = ?", {removal});
    });
}

QString workoutNames(const GymStore& gym, std::set<QString> done) {
    QStringList names;
    auto workouts = gym.workouts();
    while (!done.empty() && !workouts.empty()) {
        std::size_t best = 0;
        std::size_t most = 0;
        std::size_t size = 0;
        for (std::size_t i = 0; i < workouts.size(); ++i) {
            const auto exercises = gym.exercises(workouts[i].id);
            const auto common = static_cast<std::size_t>(
                std::ranges::count_if(exercises, [&](const GymExercise& each) { return done.contains(each.name.toLower()); }));
            if (common > most || (common == most && common > 0 && exercises.size() < size)) {
                best = i;
                most = common;
                size = exercises.size();
            }
        }
        if (most == 0 || (!names.isEmpty() && most * 2 < size)) break;
        names << workouts[best].name;
        for (const GymExercise& each : gym.exercises(workouts[best].id)) done.erase(each.name.toLower());
        workouts.erase(workouts.begin() + static_cast<std::ptrdiff_t>(best));
    }
    return names.join(QStringLiteral(", "));
}

}  // namespace hermes
