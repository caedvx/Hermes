// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/track.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <vector>

using namespace hermes;
using Catch::Approx;

namespace {
Fix at(double lat, double lon, std::int64_t timeMs = 0) {
    return Fix{.timeMs = timeMs, .lat = lat, .lon = lon, .accuracy = 5.0};
}
}  // namespace

TEST_CASE("a fix without altitude says so") {
    CHECK_FALSE(Fix{.timeMs = 1, .lat = 55.0, .lon = 12.0, .accuracy = 5.0}.altitude.has_value());
}

TEST_CASE("one degree of latitude is about 111 km") {
    CHECK(metersBetween(at(0, 0), at(1, 0)) == Approx(111195.08).margin(1));
}

TEST_CASE("a gap is counted and no distance is drawn across it") {
    const std::vector fixes{at(0, 0, 0), at(0, 0.00003, 1000), at(0, 0.00006, 2000), at(0, 0.01, 14000)};
    const double twoSteps = metersBetween(fixes[0], fixes[1]) + metersBetween(fixes[1], fixes[2]);
    const TrackReport r = report(fixes);
    CHECK(r.longestGapMs == 12000);
    CHECK(r.gapsOver10s == 1);
    CHECK(r.meters == Approx(twoSteps));
    CHECK(r.durationMs == 14000);
    CHECK(r.fixes == 4);
}

TEST_CASE("exactly ten seconds is not a gap") {
    const std::vector fixes{at(0, 0, 0), at(0, 0.00003, 10000)};
    const TrackReport r = report(fixes);
    CHECK(r.gapsOver10s == 0);
    CHECK(r.meters > 3);
}

TEST_CASE("a clock that jumps back never gives negative time or distance") {
    const std::vector fixes{at(0, 0, 10000), at(0, 0.00003, 11000), at(0, 0.5, 3000), at(0, 0.00006, 15000)};
    const TrackReport r = report(fixes);
    CHECK(r.durationMs == 5000);
    CHECK(r.longestGapMs == 4000);
    CHECK(r.fixes == 3);
    CHECK(r.meters == Approx(metersBetween(fixes[0], fixes[3])).epsilon(0.001));
}

TEST_CASE("an empty track reports nothing") {
    CHECK(report({}).fixes == 0);
    CHECK(report({}).durationMs == 0);
}

TEST_CASE("the synthetic track is a steady closed loop") {
    const std::vector<Fix> track = syntheticTrack(10'000, 1000);
    REQUIRE(track.size() == 10'000);
    const TrackReport r = report(track);
    CHECK(r.fixes == 10'000);
    CHECK(r.gapsOver10s == 0);
    CHECK(r.meters / 9999 == Approx(3).margin(1));
    CHECK(metersBetween(track.front(), track.back()) < 20);
}

namespace {
/// A straight run north, one fix a second at this speed.
std::vector<Fix> straight(int seconds, double metersPerSecond, std::int64_t fromMs = 0, double fromMeters = 0) {
    std::vector<Fix> fixes;
    for (int i = 0; i <= seconds; ++i) fixes.push_back(at((fromMeters + metersPerSecond * i) / 111'195.08, 0, fromMs + i * 1000));
    return fixes;
}
}  // namespace

TEST_CASE("a paused stretch takes no time, no distance and no line") {
    auto fixes = straight(10, 3);
    for (const Fix& fix : straight(10, 3, 11'000, 33)) fixes.push_back(fix);
    for (const Fix& fix : straight(10, 3, 22'000, 66)) fixes.push_back(fix);
    const Course whole = course(fixes);
    CHECK(whole.total.movingMs == 32'000);
    CHECK(whole.lines.size() == 1);
    const Course paused = course(fixes, std::vector{Pause{.startMs = 10'000, .endMs = 22'000}});
    CHECK(paused.total.movingMs == 20'000);
    CHECK(paused.total.meters == Approx(60).margin(0.1));
    CHECK(paused.lines.size() == 2);
    CHECK(course(fixes, std::vector{Pause{.startMs = 10'000}}).total.movingMs == 10'000);
    CHECK(paused.total.durationMs == 32'000);
}

TEST_CASE("time without a signal is no running time") {
    auto fixes = straight(10, 3);
    for (const Fix& fix : straight(10, 3, 60'000, 180)) fixes.push_back(fix);
    const Course c = course(fixes);
    CHECK(c.total.movingMs == 20'000);
    CHECK(c.lines.size() == 2);
}

TEST_CASE("a point that is too vague or too far to have run to is skipped") {
    auto fixes = straight(20, 3);
    fixes[5].lat += 0.002;
    fixes[12].lon += 0.0002;
    fixes[12].accuracy = 60;
    const Course c = course(fixes);
    CHECK(c.total.meters == Approx(60).margin(0.1));
    CHECK(c.total.movingMs == 20'000);
    CHECK(c.total.fixes == 21);
}

TEST_CASE("a wrong first point does not spoil the run") {
    auto fixes = straight(60, 3);
    fixes[0].lat = 1;
    CHECK(course(fixes).total.meters > 140);
}

TEST_CASE("every full kilometre has its time") {
    auto fixes = straight(400, 2.5);
    for (const Fix& fix : straight(300, 5, 401'000, 1005)) fixes.push_back(fix);
    const Course c = course(fixes);
    const auto km = splits(c);
    REQUIRE(km.size() == 2);
    CHECK(km[0] == Approx(400'000).margin(500));
    CHECK(km[1] == Approx(200'000).margin(500));
    CHECK(*timeAt(c, 1000) == Approx(400'000).margin(500));
    CHECK_FALSE(timeAt(c, 9000).has_value());
    CHECK(*paceNow(c) == Approx(200'000).margin(500));
    CHECK_FALSE(paceNow(course(straight(30, 0.1))).has_value());
}
