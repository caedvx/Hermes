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
