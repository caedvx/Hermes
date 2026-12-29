// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/fix_store.hpp"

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
