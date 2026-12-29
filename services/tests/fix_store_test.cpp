// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/fix_store.hpp"
#include "hermes/gym_store.hpp"

#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

using namespace hermes;

TEST_CASE("fixes read back exactly as they were stored") {
    QTemporaryDir dir;
    const QString path = dir.filePath("proof.db");
    std::vector<Fix> track = syntheticTrack(10, 1000);
    track[3].altitude.reset();
    track[4].speed.reset();
    std::int64_t id = 0;
    {
        FixStore store(path);
        id = store.begin(0);
        for (const Fix& fix : track) store.append(id, fix);
        CHECK(store.fixes(id) == track);
    }
    CHECK(FixStore(path).fixes(id) == track);
}

TEST_CASE("a recording is unfinished until it is finished") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    CHECK_FALSE(store.unfinished().has_value());
    const std::int64_t id = store.begin(0);
    CHECK(store.unfinished() == id);
    store.finish(id);
    CHECK_FALSE(store.unfinished().has_value());
}

TEST_CASE("runs are listed newest first, with their pauses, until they are deleted") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    const std::int64_t first = store.begin(1000);
    store.append(first, Fix{.timeMs = 1000});
    store.beginPause(first, 5000);
    CHECK(store.pauses(first) == std::vector{Pause{.startMs = 5000}});
    store.endPause(first, 9000);
    store.beginPause(first, 12'000);
    CHECK(store.pauses(first) == std::vector{Pause{.startMs = 5000, .endMs = 9000}, Pause{.startMs = 12'000}});
    store.finish(first);
    const std::int64_t second = store.begin(2000);
    CHECK(store.finished() == std::vector{Recording{first, 1000}});
    store.finish(second);
    CHECK(store.finished() == std::vector{Recording{second, 2000}, Recording{first, 1000}});
    store.remove(first);
    CHECK(store.finished() == std::vector{Recording{second, 2000}});
    CHECK(store.fixes(first).empty());
    CHECK(store.pauses(first).empty());
}

TEST_CASE("a database that cannot be opened is reported") {
    CHECK_THROWS_AS(FixStore("/nonexistent/folder/proof.db"), std::runtime_error);
}

TEST_CASE("one backup file holds the gym log and the runs, and brings back what is missing") {
    QTemporaryDir dir;
    const QString backup = dir.filePath("backup.db");
    const std::vector<Fix> track = syntheticTrack(20, 1000);
    GymStore gym(dir.filePath("gym.db"));
    gym.save("2026-12-28", 1, 1, {80'000, 8});
    FixStore store(dir.filePath("proof.db"));
    const std::int64_t before = store.changes();
    const std::int64_t first = store.begin(1000);
    for (const Fix& fix : track) store.append(first, fix);
    store.beginPause(first, 5000);
    store.endPause(first, 9000);
    store.finish(first);
    CHECK(store.changes() > before);
    store.begin(9000);
    for (int twice = 0; twice < 2; ++twice) {
        gym.copyTo(backup);
        store.copyInto(backup);
    }

    GymStore newGym(dir.filePath("new-gym.db"));
    newGym.replaceFrom(backup);
    CHECK(newGym.sets("2026-12-28", 1).size() == 1);
    FixStore other(dir.filePath("new-proof.db"));
    const std::int64_t own = other.begin(5000);
    other.append(own, track.front());
    other.finish(own);
    for (int twice = 0; twice < 2; ++twice) {
        other.addFrom(backup);
        const auto runs = other.finished();
        REQUIRE(runs.size() == 2);
        CHECK(runs[0] == Recording{own, 5000});
        CHECK(runs[1].startMs == 1000);
        CHECK(other.fixes(runs[1].id) == track);
        CHECK(other.pauses(runs[1].id) == std::vector{Pause{.startMs = 5000, .endMs = 9000}});
        CHECK(other.fixes(own).size() == 1);
    }
    CHECK_FALSE(other.unfinished().has_value());
}

TEST_CASE("a backup from before runs were in it leaves the runs alone") {
    QTemporaryDir dir;
    const QString backup = dir.filePath("backup.db");
    GymStore(dir.filePath("gym.db")).copyTo(backup);
    FixStore store(dir.filePath("proof.db"));
    store.finish(store.begin(1000));
    store.addFrom(backup);
    CHECK(store.finished().size() == 1);
}
