// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym_store.hpp"

#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

using namespace hermes;

TEST_CASE("a new gym log has a routine to start from, and starts it once") {
    QTemporaryDir dir;
    const QString path = dir.filePath("gym.db");
    std::int64_t first = 0;
    {
        GymStore store(path);
        REQUIRE(store.exercises().size() == 6);
        first = store.exercises().front().id;
        store.rename(first, "Front squat");
        store.addExercise("Curl");
    }
    const auto exercises = GymStore(path).exercises();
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
