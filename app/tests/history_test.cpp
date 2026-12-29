// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/history/history_page.hpp"

#include "hermes/gym_store.hpp"

#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

using namespace hermes::gym;

namespace {
struct Gym {
    QTemporaryDir dir;
    hermes::GymStore store{dir.filePath("gym.db")};
};
}  // namespace

TEST_CASE("history lists the days, and a day opens with what was lifted") {
    Gym gym;
    HistoryScreen history(gym.store);
    history.setSize(QSizeF(390, 760));
    CHECK(history.page()->texts().contains("Workouts and runs you finish show up here."));
    gym.store.save("2026-12-17", 1, 1, {77'500, 8}, 1'000'000);
    for (int number = 1; number <= 3; ++number) gym.store.save("2026-12-24", 1, number, {80'000, 8}, 1'000'000 + number * 600'000);
    gym.store.save("2026-12-24", 2, 1, {60'000, 8}, 4'000'000);
    history.rebuild();
    CHECK(history.page()->texts().contains("4 sets"));
    CHECK(history.page()->texts().contains("2,400 kg"));
    history.showDay("2026-12-24");
    CHECK(history.page()->texts().contains("80 kg \u00d7 8, 8, 8"));
    CHECK(history.page()->texts().contains("2.5 kg more"));
    CHECK(history.page()->texts().contains("40"));
    REQUIRE(history.canGoBack());
    history.goBack();
    CHECK(history.page()->texts().contains("4 sets"));
}

