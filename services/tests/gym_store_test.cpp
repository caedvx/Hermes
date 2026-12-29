// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym_store.hpp"

#include "hermes/sql.hpp"

#include <QFile>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

using namespace hermes;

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
