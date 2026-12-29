// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym_store.hpp"

#include "hermes/sql.hpp"

#include <QFile>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <utility>

using namespace hermes;

namespace {

void runIn(const QString& path, const std::vector<const char*>& statements) {
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "direct");
        db.setDatabaseName(path);
        REQUIRE(db.open());
        for (const char* each : statements) sql::run("direct", each);
    }
    QSqlDatabase::removeDatabase("direct");
}

int count(const QString& path, const char* statement) {
    int found = -1;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "direct");
        db.setDatabaseName(path);
        REQUIRE(db.open());
        QSqlQuery query = sql::run("direct", statement);
        if (query.next()) found = query.value(0).toInt();
    }
    QSqlDatabase::removeDatabase("direct");
    return found;
}

/// A log as version 3 of the tables left it on phones.
void makeVersion3(const QString& path) {
    runIn(path, {
        "CREATE TABLE gym_exercise(id INTEGER PRIMARY KEY, name TEXT NOT NULL)",
        "CREATE TABLE gym_set(day TEXT NOT NULL, exercise INTEGER NOT NULL REFERENCES gym_exercise(id), "
        "number INTEGER NOT NULL, grams INTEGER, reps INTEGER, time_ms INTEGER, "
        "PRIMARY KEY(exercise, day, number)) WITHOUT ROWID",
        "CREATE TABLE setting(key TEXT PRIMARY KEY, value INTEGER NOT NULL) WITHOUT ROWID",
        "CREATE TABLE gym_workout(id INTEGER PRIMARY KEY, name TEXT NOT NULL, removed INTEGER NOT NULL DEFAULT 0)",
        "CREATE TABLE gym_workout_exercise(workout INTEGER NOT NULL REFERENCES gym_workout(id), "
        "exercise INTEGER NOT NULL REFERENCES gym_exercise(id), position INTEGER NOT NULL, "
        "sets INTEGER NOT NULL DEFAULT 4, PRIMARY KEY(workout, exercise)) WITHOUT ROWID",
        "CREATE TABLE gym_exercise_muscle(exercise INTEGER NOT NULL REFERENCES gym_exercise(id), "
        "muscle INTEGER NOT NULL, PRIMARY KEY(exercise, muscle)) WITHOUT ROWID",
        "INSERT INTO gym_workout(name, removed) VALUES('Back', 0), ('Old', 1)",
        "INSERT INTO gym_exercise(name) VALUES('Barbell Row'), ('Rope climb')",
        "INSERT INTO gym_workout_exercise VALUES(1, 2, 1, 3), (1, 1, 2, 5)",
        "INSERT INTO gym_exercise_muscle VALUES(2, 4)",
        "INSERT INTO gym_set VALUES('2026-12-27', 1, 1, 60000, 8, 1000), ('2026-12-27', 1, 2, 62500, NULL, 2000), "
        "('2026-12-28', 2, 1, NULL, 3, NULL)",
        "INSERT INTO setting VALUES('workout', 1)", "PRAGMA user_version = 3"});
}

void checkVersion3(const GymStore& store) {
    CHECK(store.workouts() == std::vector<GymWorkout>{{1, "Back"}});
    CHECK(store.removedWorkouts() == std::vector<GymWorkout>{{2, "Old"}});
    CHECK(store.exercises(1) == std::vector<GymExercise>{{2, "Rope climb", 3}, {1, "Barbell Row", 5}});
    CHECK(store.muscles(2) == std::vector{Muscle::Lats});
    CHECK(store.sets("2026-12-27", 1) == GymSets{{1, {60'000, 8}}, {2, {62'500, std::nullopt}}});
    CHECK(store.sets("2026-12-28", 2) == GymSets{{1, {std::nullopt, 3}}});
    CHECK(store.startedMs("2026-12-27") == 1000);
    CHECK(store.endedMs("2026-12-27") == 2000);
    CHECK(store.history(10).size() == 2);
}

}  // namespace

TEST_CASE("a new gym log has a routine to start from, and starts it once") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    std::int64_t first = 0;
    {
        GymStore store(path);
        REQUIRE(store.exercises(1).size() == 6);
        first = store.exercises(1).front().id;
        store.rename(first, "Front squat");
        store.addExercise(1, "Curl");
    }
    const auto exercises = GymStore(path).exercises(1);
    REQUIRE(exercises.size() == 7);
    CHECK(exercises.front() == GymExercise{first, "Front squat"});
    CHECK(exercises.back().name == "Curl");
}

TEST_CASE("a set reads back as typed, half filled too") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    {
        GymStore store(path);
        store.save("2026-12-28", 1, 1, {82'500, 5});
        store.save("2026-12-28", 1, 2, {80'000, std::nullopt});
        store.save("2026-12-28", 1, 2, {85'000, std::nullopt});
        store.save("2026-12-28", 1, 3, {std::nullopt, 12});
    }
    const GymSets sets = GymStore(path).sets("2026-12-28", 1);
    CHECK(sets == GymSets{{1, {82'500, 5}}, {2, {85'000, std::nullopt}}, {3, {std::nullopt, 12}}});
}

TEST_CASE("last time is the latest earlier day that exercise was done") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    CHECK(store.lastBefore("2026-12-28", 1).empty());
    store.save("2026-12-20", 1, 1, {70'000, 8});
    store.save("2026-12-24", 1, 1, {80'000, 8});
    store.save("2026-12-26", 2, 1, {60'000, 8});
    store.save("2026-12-28", 1, 1, {90'000, 8});
    CHECK(store.lastBefore("2026-12-28", 1) == GymSets{{1, {80'000, 8}}});
}

TEST_CASE("a cleared set does not count as a session") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    store.save("2026-12-20", 1, 1, {70'000, 8});
    store.save("2026-12-24", 1, 1, {80'000, 8});
    store.save("2026-12-24", 1, 1, {});
    CHECK(store.lastBefore("2026-12-28", 1) == GymSets{{1, {70'000, 8}}});
}

TEST_CASE("a session that runs past midnight stays on its day") {
    CHECK(gymDay(QDateTime(QDate(2026, 12, 29), QTime(0, 30))) == "2026-12-28");
    CHECK(gymDay(QDateTime(QDate(2026, 12, 29), QTime(4, 0))) == "2026-12-29");
}

TEST_CASE("a log from the first gym version keeps its names and sets") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "old");
        db.setDatabaseName(path);
        REQUIRE(db.open());
        sql::run("old", "CREATE TABLE gym_exercise(id INTEGER PRIMARY KEY, name TEXT NOT NULL)");
        sql::run("old", "CREATE TABLE gym_set(day TEXT NOT NULL, exercise INTEGER NOT NULL REFERENCES gym_exercise(id), "
                        "number INTEGER NOT NULL, grams INTEGER, reps INTEGER, PRIMARY KEY(exercise, day, number)) "
                        "WITHOUT ROWID");
        sql::run("old", "INSERT INTO gym_exercise(name) VALUES('Curl'), ('Dip')");
        sql::run("old", "INSERT INTO gym_set VALUES('2026-12-28', 2, 1, 20000, 9)");
    }
    QSqlDatabase::removeDatabase("old");
    GymStore store(path);
    CHECK(store.workouts() == std::vector<GymWorkout>{{1, "My workout"}});
    CHECK(store.exercises(1) == std::vector<GymExercise>{{1, "Curl", 4}, {2, "Dip", 4}});
    CHECK(store.sets("2026-12-28", 2) == GymSets{{1, {20'000, 9}}});
}

TEST_CASE("the routine can be reordered, cut and brought back") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    const auto ids = [](const std::vector<GymExercise>& all) {
        std::vector<std::int64_t> out;
        for (const GymExercise& each : all) out.push_back(each.id);
        return out;
    };
    {
        GymStore store(path);
        store.move(1, 3, -1);
        store.move(1, 1, -1);
        store.move(1, 6, 5);
        store.remove(1, 2);
        store.setSets(1, 1, 6);
    }
    GymStore store(path);
    CHECK(ids(store.exercises(1)) == std::vector<std::int64_t>{1, 3, 4, 5, 6});
    CHECK(store.exercises(1).front().sets == 6);
    CHECK(store.addExercise(1, "barbell bench press") == 2);
    CHECK(ids(store.exercises(1)) == std::vector<std::int64_t>{1, 3, 4, 5, 6, 2});
}

TEST_CASE("history shows the newest day first, removed exercises too") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    store.save("2026-12-24", 1, 1, {80'000, 8});
    store.save("2026-12-28", 1, 1, {80'000, 8});
    store.save("2026-12-28", 1, 2, {85'000, 6});
    store.save("2026-12-28", 2, 1, {60'000, 8});
    store.remove(1, 2);
    CHECK(store.history(10) == std::vector<GymDay>{
        {"2026-12-28", {{"Barbell Squat", {{80'000, 8}, {85'000, 6}}}, {"Barbell Bench Press", {{60'000, 8}}}}},
        {"2026-12-24", {{"Barbell Squat", {{80'000, 8}}}}}});
    CHECK(store.history(1).size() == 1);
}

TEST_CASE("a backup brings everything back into an empty log") {
    QTemporaryDir dir;
    const QString backup = dir.filePath("backup.db");
    {
        GymStore store(dir.filePath("gym.db"));
        const std::int64_t before = store.changes();
        store.rename(1, "Leg press");
        store.addExercise(store.addWorkout("Arms"), "Curl");
        store.save("2026-12-28", 1, 1, {80'000, 8});
        CHECK(store.changes() > before);
        store.copyTo(backup);
        store.copyTo(backup);
    }
    GymStore fresh(dir.filePath("new.db"));
    fresh.replaceFrom(backup);
    CHECK(fresh.name(1) == "Leg press");
    CHECK(fresh.workouts().back().name == "Arms");
    CHECK(fresh.exercises(2).front().name == "Curl");
    CHECK(fresh.sets("2026-12-28", 1) == GymSets{{1, {80'000, 8}}});
}

TEST_CASE("a file that is no gym log changes nothing") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    store.save("2026-12-28", 1, 1, {80'000, 8});
    QFile photo(dir.filePath("photo.jpg"));
    REQUIRE(photo.open(QIODevice::WriteOnly));
    photo.write(QByteArray(5000, 'x'));
    photo.close();
    CHECK_THROWS_AS(store.replaceFrom(photo.fileName()), std::runtime_error);
    CHECK(store.exercises(1).size() == 6);
    CHECK(store.sets("2026-12-28", 1).size() == 1);
    store.copyTo(dir.filePath("still-works.db"));
}

TEST_CASE("workouts keep their own exercises, and come back with them") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    const std::int64_t legs = store.addWorkout("Leg");
    store.renameWorkout(legs, "Legs");
    const std::int64_t press = store.addExercise(legs, "Leg press");
    const std::int64_t curl = store.addExercise(legs, "Leg curl");
    store.move(legs, curl, -1);
    CHECK(store.exercises(legs) == std::vector<GymExercise>{{curl, "Leg curl"}, {press, "Leg press"}});
    CHECK(store.exercises(1).size() == 6);
    store.removeWorkout(legs);
    CHECK(store.workouts().size() == 1);
    CHECK(store.removedWorkouts() == std::vector<GymWorkout>{{legs, "Legs"}});
    store.restoreWorkout(legs);
    CHECK(store.workouts().back() == GymWorkout{legs, "Legs"});
    CHECK(store.exercises(legs).size() == 2);
}

TEST_CASE("an empty file is no backup") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    store.addWorkout("Legs");
    QFile empty(dir.filePath("empty.db"));
    REQUIRE(empty.open(QIODevice::WriteOnly));
    empty.close();
    CHECK_THROWS_AS(store.replaceFrom(empty.fileName()), std::runtime_error);
    CHECK(store.workouts().size() == 2);
}

TEST_CASE("a log from the workouts version keeps workouts, order, set counts and sets") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "v2");
        db.setDatabaseName(path);
        REQUIRE(db.open());
        for (const char* sql : {
                 "CREATE TABLE gym_workout(id INTEGER PRIMARY KEY, name TEXT NOT NULL, removed INTEGER NOT NULL DEFAULT 0)",
                 "CREATE TABLE gym_exercise(id INTEGER PRIMARY KEY, name TEXT NOT NULL, position INTEGER NOT NULL DEFAULT 0, "
                 "sets INTEGER NOT NULL DEFAULT 4, removed INTEGER NOT NULL DEFAULT 0, workout INTEGER NOT NULL DEFAULT 1)",
                 "CREATE TABLE gym_set(day TEXT NOT NULL, exercise INTEGER NOT NULL REFERENCES gym_exercise(id), number INTEGER "
                 "NOT NULL, grams INTEGER, reps INTEGER, PRIMARY KEY(exercise, day, number)) WITHOUT ROWID",
                 "CREATE TABLE setting(key TEXT PRIMARY KEY, value INTEGER NOT NULL) WITHOUT ROWID",
                 "INSERT INTO gym_workout(name) VALUES('Back'), ('Legs')",
                 "INSERT INTO gym_exercise(name, position, sets, removed, workout) VALUES('Barbell Row', 2, 3, 0, 1), "
                 "('Pull Up', 1, 4, 0, 1), ('Barbell Squat', 3, 5, 0, 2), ('Lunge', 4, 4, 1, 2)",
                 "INSERT INTO gym_set VALUES('2026-12-28', 1, 1, 60000, 8), ('2026-12-28', 4, 1, 20000, 10)",
                 "INSERT INTO setting VALUES('workout', 2)", "PRAGMA user_version = 2"})
            sql::run("v2", sql);
    }
    QSqlDatabase::removeDatabase("v2");
    GymStore store(path);
    CHECK(store.workouts() == std::vector<GymWorkout>{{1, "Back"}, {2, "Legs"}});
    CHECK(store.exercises(1) == std::vector<GymExercise>{{2, "Pull Up", 4}, {1, "Barbell Row", 3}});
    CHECK(store.exercises(2) == std::vector<GymExercise>{{3, "Barbell Squat", 5}});
    CHECK(store.sets("2026-12-28", 1) == GymSets{{1, {60'000, 8}}});
    CHECK(store.history(5).front().entries.size() == 2);
    CHECK(store.setting("workout", 0) == 2);
}

TEST_CASE("an exercise in two workouts has one history") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    const std::int64_t legs = store.addWorkout("Legs");
    const std::int64_t squat = store.addExercise(1, "Barbell Squat");
    CHECK(store.addExercise(legs, "Barbell Squat") == squat);
    CHECK(store.addExercise(legs, "Barbell Squat") == squat);
    CHECK(store.exercises(legs).size() == 1);
    store.save("2026-12-24", squat, 1, {100'000, 5}, 1000);
    CHECK(store.lastDay(legs) == "2026-12-24");
    store.remove(1, squat);
    CHECK(store.exercises(legs).size() == 1);
    CHECK(store.lastBefore("2026-12-28", squat).size() == 1);
}

TEST_CASE("sets are counted for the muscles they train") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    const std::int64_t crunch = store.addExercise(1, "Cable Crunch");
    const std::int64_t own = store.addExercise(1, "Rope climb");
    CHECK(store.ownExercises() == std::vector<QString>{"Rope climb"});
    store.setMuscles(own, {Muscle::Lats, Muscle::Forearms});
    store.save("2026-12-20", crunch, 1, {30'000, 12});
    store.save("2026-12-28", crunch, 1, {30'000, 12});
    store.save("2026-12-28", crunch, 2, {30'000, 12});
    store.save("2026-12-28", own, 1, {std::nullopt, 3});
    CHECK(store.muscleSets("2026-12-28") == std::map<Muscle, double>{{Muscle::Lats, 1}, {Muscle::Forearms, 1},
                                                                    {Muscle::Abs, 2}, {Muscle::Obliques, 1}});
    CHECK(store.muscleSets("2026-12-20").at(Muscle::Abs) == 3);
}

TEST_CASE("every exercise knows its main muscles") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    const std::int64_t own = store.addExercise(1, "Rope climb");
    CHECK(store.muscles(own).empty());
    store.setMuscles(own, {Muscle::Lats, Muscle::Forearms});
    CHECK(store.muscles(own) == std::vector<Muscle>{Muscle::Lats, Muscle::Forearms});
    CHECK(store.muscles(store.addExercise(1, "Cable Crunch")) == std::vector<Muscle>{Muscle::Abs});
}

TEST_CASE("the first set's time starts the session and correcting a set does not move it") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    CHECK(store.startedMs("2026-12-28") == 0);
    store.save("2026-12-28", 2, 1, {80'000, 8}, 5000);
    store.save("2026-12-28", 1, 1, {80'000, 8}, 9000);
    store.save("2026-12-28", 2, 1, {85'000, 8}, 12'000);
    CHECK(store.startedMs("2026-12-28") == 5000);
    CHECK(store.history(1).front().entries.front().name == "Barbell Bench Press");
}

TEST_CASE("a log from the version before set kinds keeps every row, opened as often as wanted") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    makeVersion3(path);
    for (int twice = 0; twice < 2; ++twice) {
        GymStore store(path);
        checkVersion3(store);
        CHECK(store.setting("workout", 0) == 1);
    }
    {
        GymStore store(path);
        CHECK(store.kind(2) == ExerciseKind::Weighted);
        store.setKind(2, ExerciseKind::Timed);
        store.save("2026-12-28", 2, 2, {std::nullopt, std::nullopt, 40, SetKind::WarmUp});
        store.setDetails("2026-12-28", "Climbing", "");
    }
    GymStore store(path);
    CHECK(store.kind(2) == ExerciseKind::Timed);
    CHECK(store.sets("2026-12-28", 2).size() == 2);
    CHECK(store.title("2026-12-28") == "Climbing");
}

TEST_CASE("bringing a log up to date either happens whole or not at all") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    makeVersion3(path);
    runIn(path, {"CREATE INDEX gym_set_day ON gym_set(number)"});
    CHECK_THROWS_AS(GymStore(path), std::runtime_error);
    CHECK(count(path, "PRAGMA user_version") == 3);
    CHECK(count(path, "SELECT count(*) FROM pragma_table_info('gym_set')") == 6);
    CHECK(count(path, "SELECT count(*) FROM gym_set") == 3);
    runIn(path, {"DROP INDEX gym_set_day"});
    checkVersion3(GymStore(path));
}

TEST_CASE("a set may have only a time, and keeps its kind") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    const GymSet hold{std::nullopt, std::nullopt, 45};
    const GymSet warm{40'000, 10, std::nullopt, SetKind::WarmUp};
    const GymSet drop{60'000, 12, std::nullopt, SetKind::Drop};
    {
        GymStore store(path);
        store.save("2026-12-28", 1, 1, hold);
        store.save("2026-12-28", 1, 2, {40'000, 10});
        store.save("2026-12-28", 1, 2, warm);
        store.save("2026-12-28", 1, 3, drop);
        store.save("2026-12-28", 1, 4, hold);
        store.save("2026-12-28", 1, 4, {std::nullopt, std::nullopt, std::nullopt, SetKind::Drop});
    }
    const GymStore store(path);
    CHECK(store.sets("2026-12-28", 1) == GymSets{{1, hold}, {2, warm}, {3, drop}});
    CHECK(store.lastBefore("2026-12-29", 1) == store.sets("2026-12-28", 1));
    CHECK(store.history(1).front().entries.front().sets == std::vector{hold, warm, drop});
}

TEST_CASE("warm-ups work no muscle, drop sets and holds do") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    const std::int64_t crunch = store.addExercise(1, "Crunch");
    const std::int64_t plank = store.addExercise(1, "Side Plank");
    store.save("2026-12-28", crunch, 1, {std::nullopt, 20, std::nullopt, SetKind::WarmUp});
    store.save("2026-12-28", crunch, 2, {std::nullopt, 20});
    store.save("2026-12-28", crunch, 3, {std::nullopt, 20, std::nullopt, SetKind::Drop});
    store.save("2026-12-28", crunch, 4, {10'000, std::nullopt});
    store.save("2026-12-28", plank, 1, {std::nullopt, std::nullopt, 30});
    CHECK(store.muscleSets("2026-12-28") == std::map<Muscle, double>{{Muscle::Abs, 2.5}, {Muscle::Obliques, 1}});
}

TEST_CASE("the user's own exercises have a kind, library ones their own") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    const std::int64_t own = store.addExercise(1, "Rope climb");
    const std::int64_t plank = store.addExercise(1, "plank");
    CHECK(store.kind(own) == ExerciseKind::Weighted);
    CHECK(store.kind(plank) == ExerciseKind::Timed);
    CHECK(store.kind(999) == ExerciseKind::Weighted);
    store.setKind(own, ExerciseKind::Bodyweight);
    store.setKind(plank, ExerciseKind::Weighted);
    CHECK(store.kind(own) == ExerciseKind::Bodyweight);
    CHECK(store.kind(plank) == ExerciseKind::Timed);
    store.rename(own, "Rope");
    CHECK(store.kind(own) == ExerciseKind::Bodyweight);
}

TEST_CASE("a library exercise keeps its kind under a name of the user's own") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    const std::int64_t plank = store.addExercise(1, "Plank");
    store.rename(plank, "Morning hold");
    CHECK(store.kind(plank) == ExerciseKind::Timed);
}

TEST_CASE("the best of a weighted exercise leaves warm-ups and unfinished sets out") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    CHECK(store.best(1) == GymBest{});
    store.save("2026-12-20", 1, 1, {200'000, 5, std::nullopt, SetKind::WarmUp});
    CHECK(store.best(1) == GymBest{});
    store.save("2026-12-28", 1, 1, {110'000, 2});
    store.save("2026-12-26", 1, 1, {110'000, 2});
    store.save("2026-12-24", 1, 1, {110'000, 1});
    store.save("2026-12-24", 1, 2, {100'000, 6, std::nullopt, SetKind::Drop});
    store.save("2026-12-24", 1, 3, {40'000, 20});
    store.save("2026-12-24", 1, 4, {300'000, std::nullopt});
    store.save("2026-12-24", 2, 1, {250'000, 9});
    const GymBest best = store.best(1);
    CHECK(best.heaviest == GymBest::One{"2026-12-26", {110'000, 2}});
    CHECK(best.strongest == GymBest::One{"2026-12-24", {100'000, 6, std::nullopt, SetKind::Drop}});
    CHECK(best.oneRepMax == 120'000);
    CHECK(best.mostReps == GymBest::One{"2026-12-24", {40'000, 20}});
    CHECK_FALSE(best.longest);
}

TEST_CASE("without a weight only the reps count, and holds have a longest") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    const std::int64_t pull = store.exercise("Pull Up");
    store.save("2026-12-20", pull, 1, {std::nullopt, 12});
    store.save("2026-12-24", pull, 1, {std::nullopt, 12});
    store.save("2026-12-24", pull, 2, {0, 11});
    GymBest best = store.best(pull);
    CHECK(best.mostReps == GymBest::One{"2026-12-20", {std::nullopt, 12}});
    CHECK_FALSE(best.heaviest);
    CHECK_FALSE(best.strongest);
    store.save("2026-12-28", pull, 1, {10'000, 5});
    CHECK(store.best(pull).heaviest == GymBest::One{"2026-12-28", {10'000, 5}});

    const std::int64_t plank = store.addExercise(1, "Plank");
    store.save("2026-12-20", plank, 1, {std::nullopt, std::nullopt, 60});
    store.save("2026-12-24", plank, 1, {std::nullopt, std::nullopt, 90});
    store.save("2026-12-28", plank, 1, {std::nullopt, std::nullopt, 90});
    store.save("2026-12-28", plank, 2, {std::nullopt, std::nullopt, 300, SetKind::WarmUp});
    best = store.best(plank);
    CHECK(best.longest == GymBest::One{"2026-12-24", {std::nullopt, std::nullopt, 90}});
    CHECK_FALSE(best.mostReps);
}

TEST_CASE("where weight is help only the reps have a best, and less help is better") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    for (const char* name : {"Assisted Pull Up Machine", "Assisted Dip Machine"}) {
        const std::int64_t assisted = store.addExercise(1, name);
        store.save("2026-12-24", assisted, 1, {40'000, 10});
        store.save("2026-12-26", assisted, 1, {20'000, 10});
        store.save("2026-12-28", assisted, 1, {60'000, 6});
        const GymBest best = store.best(assisted);
        CHECK(best.mostReps == GymBest::One{"2026-12-26", {20'000, 10}});
        CHECK_FALSE(best.heaviest);
        CHECK_FALSE(best.strongest);
        CHECK(best.oneRepMax == 0);
    }
}

TEST_CASE("trained exercises come latest first, out of a workout too") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    CHECK(store.trained().empty());
    store.save("2026-12-28", 1, 1, {80'000, 8}, 1000);
    store.save("2026-12-28", 2, 1, {80'000, 8}, 5000);
    store.save("2026-12-20", 3, 1, {80'000, 8}, 9000);
    store.save("2026-12-24", 4, 1, {80'000, 8});
    store.remove(1, 4);
    std::vector<std::int64_t> ids;
    for (const GymExercise& each : store.trained()) ids.push_back(each.id);
    CHECK(ids == std::vector<std::int64_t>{2, 1, 4, 3});
    CHECK(store.trained().front().name == "Barbell Bench Press");
}

TEST_CASE("a removed day is in no list until it is brought back") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    const GymSet warm{40'000, 10, std::nullopt, SetKind::WarmUp};
    {
        GymStore store(path);
        store.save("2026-12-24", 1, 1, {70'000, 8}, 1000);
        store.save("2026-12-28", 1, 1, warm, 5000);
        store.save("2026-12-28", 1, 2, {90'000, 8}, 6000);
        store.save("2026-12-28", 2, 1, {60'000, 8}, 7000);
        store.setDetails("2026-12-28", "Heavy", "Slept well");
        store.removeDay("2026-12-28");
        store.removeDay("2026-12-28");
        CHECK(store.sets("2026-12-28", 1).empty());
        CHECK(store.lastBefore("2026-12-29", 1) == GymSets{{1, {70'000, 8}}});
        CHECK(store.history(10).size() == 1);
        CHECK(store.startedMs("2026-12-28") == 0);
        CHECK(store.endedMs("2026-12-28") == 0);
        CHECK(store.lastDay(1) == "2026-12-24");
        CHECK(store.trained().size() == 1);
        CHECK(store.muscleSets("2026-12-28").empty());
        CHECK(store.best(1).heaviest->set.grams == 70'000);
        CHECK(store.title("2026-12-28").isEmpty());
    }
    GymStore store(path);
    store.restoreDay("2026-12-24");
    for (int twice = 0; twice < 2; ++twice) {
        store.restoreDay("2026-12-28");
        CHECK(store.sets("2026-12-28", 1) == GymSets{{1, warm}, {2, {90'000, 8}}});
        CHECK(store.sets("2026-12-28", 2).size() == 1);
        CHECK(store.startedMs("2026-12-28") == 5000);
        CHECK(store.endedMs("2026-12-28") == 7000);
        CHECK(store.title("2026-12-28") == "Heavy");
        CHECK(store.note("2026-12-28") == "Slept well");
        CHECK(store.history(10).size() == 2);
    }
}

TEST_CASE("a set saved on a removed day stands alone, and bringing the old ones back loses nothing") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    const QString day = "2026-12-28";
    store.save(day, 1, 1, {70'000, 8});
    store.save(day, 1, 2, {75'000, 8});
    store.setDetails(day, "Old", "Old note");
    store.removeDay(day);
    store.save(day, 1, 2, {100'000, 3});
    CHECK(store.sets(day, 1) == GymSets{{2, {100'000, 3}}});
    CHECK(store.title(day).isEmpty());
    store.setDetails(day, "New", "");

    SECTION("the old sets come back around it") {
        store.restoreDay(day);
        CHECK(store.sets(day, 1) == GymSets{{1, {70'000, 8}}, {2, {100'000, 3}}, {3, {75'000, 8}}});
        CHECK(store.title(day) == "New");
        CHECK(store.note(day) == "Old note");
    }
    SECTION("removed again, the last removal is the first undone") {
        store.removeDay(day);
        store.restoreDay(day);
        CHECK(store.sets(day, 1) == GymSets{{2, {100'000, 3}}});
        CHECK(store.title(day) == "New");
    }
}

TEST_CASE("a day has the user's words, sets or none") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    CHECK(store.title("2026-12-28").isEmpty());
    CHECK(store.note("2026-12-28").isEmpty());
    store.setDetails("2026-12-28", "Leg day", QString(20'000, u'å'));
    CHECK(store.title("2026-12-28") == "Leg day");
    CHECK(store.note("2026-12-28").size() == 20'000);
    store.setDetails("2026-12-28", QString(), "");
    CHECK(store.title("2026-12-28").isEmpty());
    CHECK(store.note("2026-12-28").isEmpty());
    CHECK(store.history(5).empty());
}

TEST_CASE("a day has one name for sharing, whatever happens to it") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    const QString backup = dir.filePath("backup.db");
    const QString early = dir.filePath("early.db");
    const QString day = "2026-12-28";
    QString uid;
    {
        GymStore store(path);
        store.save(day, 1, 1, {70'000, 8});
        store.copyTo(early);
        uid = store.uid(day);
        CHECK(QRegularExpression("^[0-9a-f]{8}-[0-9a-f]{4}-7[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$").match(uid).hasMatch());
        CHECK(store.uid("2026-12-27") != uid);
        store.setDetails(day, "Legs", "");
        store.setDetails(day, "", "");
        store.rename(1, "Squat");
        store.removeDay(day);
        CHECK(store.uid(day) == uid);
        store.save(day, 1, 1, {80'000, 8});
        CHECK(store.uid(day) == uid);
        store.restoreDay(day);
        CHECK(store.uid(day) == uid);
        store.copyTo(backup);
    }
    GymStore store(path);
    CHECK(store.uid(day) == uid);
    store.replaceFrom(early);
    CHECK(store.uid(day) == uid);
    GymStore other(dir.filePath("other.db"));
    CHECK(other.uid(day) != uid);
    other.replaceFrom(backup);
    CHECK(other.uid(day) == uid);
}

TEST_CASE("a shared day is found by its uid, and known as removed once it is") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    const QString day = "2026-12-28";
    const QString uid = store.uid(day);
    CHECK(store.dayOf(uid).isEmpty());
    store.save(day, 1, 1, {70'000, 8});
    store.save("2026-12-24", 1, 1, {70'000, 8});
    CHECK(store.dayOf(uid) == day);
    CHECK_FALSE(store.removed(uid));
    store.removeDay("2026-12-24");
    CHECK_FALSE(store.removed(uid));
    store.removeDay(day);
    CHECK(store.dayOf(uid).isEmpty());
    CHECK(store.removed(uid));

    SECTION("brought back") { store.restoreDay(day); }
    SECTION("trained again") { store.save(day, 2, 1, {60'000, 8}); }
    CHECK(store.dayOf(uid) == day);
    CHECK_FALSE(store.removed(uid));
    for (const QString& unknown : {QString(), QString(""), QString("nothing")}) {
        CHECK(store.dayOf(unknown).isEmpty());
        CHECK_FALSE(store.removed(unknown));
    }
}

TEST_CASE("a day emptied set by set counts as removed too") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    store.save("2026-12-28", 1, 1, {70'000, 8});
    const QString uid = store.uid("2026-12-28");
    store.save("2026-12-28", 1, 1, {});
    CHECK(store.removed(uid));
}

TEST_CASE("a backup carries kinds, times, words and removed days") {
    QTemporaryDir dir;
    const QString backup = dir.filePath("backup.db");
    const GymSet warm{std::nullopt, std::nullopt, 45, SetKind::WarmUp};
    {
        GymStore store(dir.filePath("gym.db"));
        const std::int64_t own = store.addExercise(1, "Tuck hold");
        store.setKind(own, ExerciseKind::Timed);
        store.save("2026-12-24", own, 1, warm, 1000);
        store.save("2026-12-28", own, 1, {std::nullopt, std::nullopt, 60}, 9000);
        store.setDetails("2026-12-24", "Easy", "Short");
        store.setDetails("2026-12-28", "Gone", "");
        store.removeDay("2026-12-28");
        store.copyTo(backup);
    }
    runIn(backup, {"CREATE TABLE recording(id INTEGER PRIMARY KEY, start_ms INTEGER NOT NULL)",
                   "INSERT INTO recording VALUES(1, 5000)"});
    GymStore fresh(dir.filePath("new.db"));
    fresh.save("2026-12-20", 1, 1, {70'000, 8});
    fresh.setDetails("2026-12-20", "Mine", "");
    fresh.removeDay("2026-12-20");
    fresh.replaceFrom(backup);
    const std::int64_t own = fresh.exercise("Tuck hold");
    CHECK(fresh.kind(own) == ExerciseKind::Timed);
    CHECK(fresh.sets("2026-12-24", own) == GymSets{{1, warm}});
    CHECK(fresh.title("2026-12-24") == "Easy");
    CHECK(fresh.note("2026-12-24") == "Short");
    CHECK(fresh.history(10).size() == 1);
    fresh.restoreDay("2026-12-20");
    CHECK(fresh.history(10).size() == 1);
    fresh.restoreDay("2026-12-28");
    CHECK(fresh.sets("2026-12-28", own) == GymSets{{1, {std::nullopt, std::nullopt, 60}}});
    CHECK(fresh.title("2026-12-28") == "Gone");
    CHECK(count(backup, "SELECT start_ms FROM recording") == 5000);
}

TEST_CASE("a backup brings the settings back, but not a rest that was running") {
    QTemporaryDir dir;
    const QString backup = dir.filePath("backup.db");
    {
        GymStore store(dir.filePath("gym.db"));
        store.set("friends_home_cut", 500);
        store.set("pounds", 1);
        store.set("rest_seconds", 90);
        store.set("rest_end", 111);
        store.set("ended_session", 222);
        store.copyTo(backup);
    }
    GymStore fresh(dir.filePath("new.db"));
    fresh.set("friends_home_cut", 100);
    fresh.set("figure_flat", 1);
    fresh.set("rest_end", 999);
    fresh.replaceFrom(backup);
    CHECK(fresh.setting("friends_home_cut", 200) == 500);
    CHECK(fresh.setting("pounds", 0) == 1);
    CHECK(fresh.setting("rest_seconds", 120) == 90);
    CHECK(fresh.setting("figure_flat", 0) == 1);
    CHECK(fresh.setting("rest_end", 0) == 999);
    CHECK(fresh.setting("ended_session", 0) == 222);
}

TEST_CASE("a backup neither turns sharing on nor forgets what was taken back") {
    QTemporaryDir dir;
    const QString backup = dir.filePath("backup.db");
    {
        GymStore store(dir.filePath("gym.db"));
        store.set("friends_share_all", 1);
        store.set("friends_cut_due", 1);
        store.set("friends_withdrawn/a", 0);
        store.set("friends_withdrawn/b", 1);
        store.copyTo(backup);
    }
    GymStore store(dir.filePath("new.db"));
    store.set("friends_withdrawn/a", 1);
    store.replaceFrom(backup);
    CHECK(store.setting("friends_share_all", 0) == 0);
    CHECK(store.setting("friends_cut_due", 0) == 0);
    CHECK(store.setting("friends_withdrawn/a", 0) == 1);
    CHECK(store.setting("friends_withdrawn/b", 0) == 1);
}

TEST_CASE("a backup never makes the cut around shared routes smaller") {
    const char* cut = "friends_home_cut";
    const auto restored = [&](std::optional<int> phone, std::optional<int> saved) {
        QTemporaryDir own;
        const QString backup = own.filePath("backup.db");
        {
            GymStore store(own.filePath("gym.db"));
            if (saved) store.set(cut, *saved);
            store.copyTo(backup);
        }
        GymStore store(own.filePath("new.db"));
        if (phone) store.set(cut, *phone);
        store.replaceFrom(backup);
        return store.setting(cut, 200);
    };
    CHECK(restored(500, 100) == 500);
    CHECK(restored(100, 500) == 500);
    CHECK(restored(0, 100) == 100);
    CHECK(restored({}, 0) == 200);
    CHECK(restored({}, 400) == 400);
    CHECK(restored(300, {}) == 300);
}

TEST_CASE("a backup from an older version is brought up to date") {
    QTemporaryDir dir;
    const QString backup = dir.filePath("backup.db");
    makeVersion3(backup);
    runIn(backup, {"CREATE TABLE recording(id INTEGER PRIMARY KEY, start_ms INTEGER NOT NULL)",
                   "INSERT INTO recording VALUES(1, 5000)"});
    GymStore store(dir.filePath("gym.db"));
    for (int twice = 0; twice < 2; ++twice) {
        store.replaceFrom(backup);
        checkVersion3(store);
    }
    CHECK(count(backup, "SELECT start_ms FROM recording") == 5000);
}

TEST_CASE("every kind of change counts as one, and looking does not") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    std::int64_t before = store.changes();
    const auto grew = [&] {
        const std::int64_t now = store.changes();
        return now > std::exchange(before, now);
    };
    const QString day = "2026-12-28";
    const std::int64_t own = store.addExercise(1, "Rope climb");
    CHECK(grew());
    store.save(day, own, 1, {std::nullopt, std::nullopt, 30});
    CHECK(grew());
    store.save(day, own, 1, {std::nullopt, std::nullopt, 30, SetKind::Drop});
    CHECK(grew());
    store.setKind(own, ExerciseKind::Timed);
    CHECK(grew());
    store.setDetails(day, "Legs", "");
    CHECK(grew());
    const QString uid = store.uid(day);
    CHECK(grew());
    store.removeDay(day);
    CHECK(grew());
    store.restoreDay(day);
    CHECK(grew());
    CHECK(store.uid(day) == uid);
    store.best(own);
    store.trained();
    store.history(10);
    store.title(day);
    store.removeDay("2020-01-01");
    store.restoreDay("2020-01-01");
    CHECK_FALSE(grew());
}

TEST_CASE("two years of training are read in a moment", "[.speed]") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    { const GymStore made(path); }
    runIn(path, {"WITH RECURSIVE n(i) AS (SELECT 0 UNION ALL SELECT i + 1 FROM n WHERE i < 7999) "
                 "INSERT INTO gym_set(day, exercise, number, grams, reps, time_ms) SELECT date('2024-12-01', (i / 20) || ' days'), "
                 "1 + i % 20 / 4, 1 + i % 4, 50000 + i, 5 + i % 7, 1000 + i FROM n"});
    const GymStore store(path);
    const auto fastest = [](const char* what, auto act) {
        qint64 least = 1'000'000'000;
        for (int i = 0; i < 20; ++i) {
            QElapsedTimer timer;
            timer.start();
            act();
            least = std::min(least, timer.nsecsElapsed());
        }
        WARN(what << ": " << double(least) / 1e6 << " ms");
    };
    fastest("history", [&] { CHECK(store.history(1000).size() == 400); });
    fastest("best", [&] { CHECK(store.best(1).heaviest); });
    fastest("trained", [&] { CHECK(store.trained().size() == 5); });
    fastest("started", [&] { CHECK(store.startedMs("2025-06-01") > 0); });
    fastest("muscles", [&] { CHECK_FALSE(store.muscleSets("2024-12-01").empty()); });
}
