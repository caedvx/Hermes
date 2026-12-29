// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym_store.hpp"
#include "hermes/rest_timer.hpp"

#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

using namespace hermes;

TEST_CASE("rest counts down to its end and says it is over") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    std::int64_t now = 1'000'000;
    RestTimer rest(store, [&] { return now; });
    std::vector<qint64> scheduled;
    QObject::connect(&rest, &RestTimer::scheduled, [&](qint64 end) { scheduled.push_back(end); });
    CHECK(rest.seconds() == 120);
    rest.start();
    now += 30'000;
    CHECK(rest.seconds() == 90);
    CHECK(rest.part() == 0.75);
    rest.adjust(15);
    CHECK(rest.seconds() == 105);
    now += 105'000;
    rest.tick();
    CHECK_FALSE(rest.running());
    CHECK(rest.part() == 0);
    CHECK(rest.length() == 135);
    CHECK(rest.over());
    CHECK(rest.seconds() == 135);
    CHECK(scheduled == std::vector<qint64>{1'120'000, 1'135'000});
    rest.start();
    rest.stop();
    CHECK(scheduled.back() == 0);
    CHECK_FALSE(rest.over());
}

TEST_CASE("rest and its length survive the app being killed") {
    QTemporaryDir dir;
    GymStore store(dir.filePath("gym.db"));
    std::int64_t now = 1'000'000;
    const auto clock = [&] { return now; };
    {
        RestTimer rest(store, clock);
        rest.adjust(-30);
        rest.start();
    }
    now += 60'000;
    CHECK(RestTimer(store, clock).running());
    CHECK(RestTimer(store, clock).seconds() == 30);
    now += 60'000;
    CHECK_FALSE(RestTimer(store, clock).running());
    CHECK(RestTimer(store, clock).seconds() == 90);
}

TEST_CASE("a restored rest length counts at once") {
    QTemporaryDir dir;
    hermes::GymStore store(dir.filePath("gym.db"));
    hermes::RestTimer rest(store);
    store.set("rest_seconds", 45);
    rest.reload();
    CHECK(rest.length() == 45);
}
