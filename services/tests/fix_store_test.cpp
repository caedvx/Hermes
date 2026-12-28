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

TEST_CASE("a database that cannot be opened is reported") {
    CHECK_THROWS_AS(FixStore("/nonexistent/folder/proof.db"), std::runtime_error);
}
