// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/track.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <limits>
#include <random>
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

namespace {
/// Metres north and east of a made-up spot at sea, one fix a second.
struct Walker {
    std::vector<Fix> fixes = {};
    double noise = 0;
    bool withSpeed = false;
    double north = 0;
    std::mt19937 random{7};

    Walker& go(int seconds, double metersPerSecond, double climb = 0) {
        std::normal_distribution<double> jitter(0, 1);
        for (int i = 0; i < seconds; ++i) {
            if (!fixes.empty()) north += metersPerSecond;
            Fix fix = at((north + noise * jitter(random)) / 111'195.08, noise * jitter(random) / 111'195.08,
                         static_cast<std::int64_t>(fixes.size()) * 1000);
            fix.altitude = height += climb;
            if (withSpeed) fix.speed = metersPerSecond;
            fixes.push_back(fix);
        }
        return *this;
    }
    double height = 20;
};

Course still(const Walker& walker, Sport sport = Sport::Run) { return course(walker.fixes, {}, sport, true); }
}  // namespace

TEST_CASE("each sport has its own speed that nobody reaches") {
    const auto meters = [](double speed, Sport sport) { return course(straight(8, speed), {}, sport).total.meters; };
    CHECK(meters(11, Sport::Run) == Approx(88).margin(0.1));
    CHECK(meters(13, Sport::Run) == 0);
    CHECK(meters(29, Sport::Ride) == Approx(232).margin(0.1));
    CHECK(meters(31, Sport::Ride) == 0);
    for (const Sport slow : {Sport::Walk, Sport::Hike}) {
        CHECK(meters(3.9, slow) == Approx(31.2).margin(0.1));
        CHECK(meters(4.5, slow) == 0);
    }
}

TEST_CASE("standing still is noticed and not measured, from where it began") {
    for (const bool withSpeed : {true, false}) {
        CAPTURE(withSpeed);
        Walker walker{.withSpeed = withSpeed};
        walker.go(61, 3).go(60, 0).go(60, 3);
        const Course c = still(walker);
        REQUIRE(c.standing.size() == 1);
        CHECK(c.standing[0].startMs == Approx(60'000).margin(2000));
        REQUIRE(c.standing[0].endMs);
        CHECK(*c.standing[0].endMs == Approx(120'000).margin(2000));
        CHECK(c.total.meters == Approx(360).margin(7));
        CHECK(c.total.movingMs == Approx(120'000).margin(3000));
        CHECK(c.total.durationMs == 180'000);
        CHECK(c.lines.size() == 2);
        const Course plain = course(walker.fixes);
        CHECK(plain.standing.empty());
        CHECK(plain.total.movingMs == 180'000);
    }
}

TEST_CASE("a short stop is no standing, and a stop still going on has no end") {
    for (const bool withSpeed : {true, false}) {
        CAPTURE(withSpeed);
        Walker walker{.withSpeed = withSpeed};
        walker.go(61, 3).go(7, 0);
        CHECK(still(walker).standing.empty());
        Walker further = walker;
        CHECK(still(further.go(60, 3)).standing.empty());
        walker.go(6, 0);
        const Course c = still(walker);
        REQUIRE(c.standing.size() == 1);
        CHECK_FALSE(c.standing[0].endMs);
        CHECK(c.total.meters == Approx(180).margin(4));
    }
}

TEST_CASE("a ride counts as standing below one metre a second, a run below half of one") {
    for (const bool withSpeed : {true, false}) {
        Walker walker{.withSpeed = withSpeed};
        walker.go(30, 3).go(60, 0.8).go(30, 3);
        CHECK(still(walker).standing.empty());
        CHECK(still(walker, Sport::Ride).standing.size() == 1);
    }
}

TEST_CASE("a slow hiker with a trembling signal never stands") {
    for (const bool withSpeed : {true, false}) {
        CAPTURE(withSpeed);
        Walker walker{.noise = 1, .withSpeed = withSpeed};
        CHECK(still(walker.go(3600, 0.8), Sport::Hike).standing.empty());
    }
}

TEST_CASE("a trembling signal does not end a stop") {
    for (const bool withSpeed : {true, false}) {
        CAPTURE(withSpeed);
        Walker walker{.noise = 1.2, .withSpeed = withSpeed};
        walker.go(120, 3).go(180, 0);
        for (std::size_t i = 150; withSpeed && i < 290; i += 20) walker.fixes[i].speed = walker.fixes[i + 1].speed = 1.5;
        walker.go(120, 3);
        const Course c = still(walker);
        REQUIRE(c.standing.size() == 1);
        REQUIRE(c.standing[0].endMs);
        CHECK(c.standing[0].startMs == Approx(120'000).margin(6000));
        CHECK(*c.standing[0].endMs == Approx(300'000).margin(4000));
    }
}

TEST_CASE("a wild point does not end a stop") {
    Walker walker;
    walker.go(30, 3).go(60, 0);
    walker.fixes[60].lat += 0.01;
    walker.fixes[70].lat += 0.0005;
    walker.fixes[70].accuracy = 80;
    CHECK(still(walker).standing.size() == 1);
}

TEST_CASE("standing still during a pause is subtracted once") {
    Walker walker{.withSpeed = true};
    walker.go(61, 3).go(60, 0).go(60, 3);
    const std::vector pauses{Pause{.startMs = 80'000, .endMs = 130'000}, Pause{.startMs = 70'000, .endMs = 90'000}};
    const Course c = course(walker.fixes, pauses, Sport::Run, true);
    CHECK(c.total.movingMs == 61'000 + 50'000);
    CHECK(c.total.meters == Approx(180 + 150).margin(0.5));
}

TEST_CASE("a pause that begins at a vague point is not run through") {
    auto fixes = straight(30, 3);
    fixes[10].accuracy = 90;
    CHECK(course(fixes, std::vector{Pause{.startMs = 10'000, .endMs = 20'000}}).total.movingMs == 19'000);
}

TEST_CASE("only real climbs count") {
    Walker flat;
    flat.go(1200, 3);
    std::mt19937 random(3);
    std::uniform_real_distribution<double> wobble(-2, 2);
    for (Fix& fix : flat.fixes) *fix.altitude += wobble(random);
    CHECK(course(flat.fixes).total.climbMeters == 0);

    Walker hills;
    hills.go(60, 3).go(100, 3, 0.2).go(60, 3).go(100, 3, -0.2).go(60, 3).go(50, 3, 0.2).go(60, 3).go(10, 3, -0.2).go(10, 3, 0.2).go(60, 3);
    CHECK(course(hills.fixes).total.climbMeters == Approx(30).margin(1.5));
    for (Fix& fix : hills.fixes) *fix.altitude += wobble(random);
    const Course c = course(hills.fixes);
    CHECK(c.total.climbMeters == Approx(30).margin(4));
    REQUIRE(c.marks.size() == hills.fixes.size());
    for (std::size_t i = 100; i < 140; ++i) CHECK(*c.marks[i].altitude == Approx(20 + 0.2 * static_cast<double>(i - 59)).margin(1.5));
}

TEST_CASE("height won during a pause is no climb, and points without altitude are fine") {
    Walker walker;
    walker.go(60, 3).go(100, 0, 1).go(60, 3);
    const std::vector pause{Pause{.startMs = 59'000, .endMs = 160'000}};
    CHECK(course(walker.fixes, pause).total.climbMeters == 0);

    Walker uphill;
    uphill.go(300, 3, 0.2);
    for (std::size_t i = 0; i < 300; i += 3) uphill.fixes[i].altitude.reset();
    const Course c = course(uphill.fixes);
    CHECK(c.total.climbMeters == Approx(60).margin(1));
    CHECK_FALSE(c.marks[3].altitude);
    CHECK(c.marks[4].altitude);
    CHECK(course(straight(100, 3)).total.climbMeters == 0);
}

TEST_CASE("a climb with many stops on the way is one climb") {
    Walker walker{.withSpeed = true};
    for (int i = 0; i < 20; ++i) walker.go(40, 3, 0.05).go(30, 0);
    CHECK(still(walker).total.climbMeters == Approx(40).margin(3));
}

TEST_CASE("a point that is no number is left out") {
    auto fixes = straight(20, 3);
    fixes[5].lat = std::numeric_limits<double>::quiet_NaN();
    fixes[6].altitude = std::numeric_limits<double>::quiet_NaN();
    const Course c = course(fixes);
    CHECK(c.total.meters == Approx(60).margin(0.1));
    CHECK(c.total.climbMeters == 0);
}

TEST_CASE("four hours take no time to work out", "[.speed]") {
    for (const bool withSpeed : {true, false}) {
        Walker walker{.noise = 1, .withSpeed = withSpeed};
        for (int i = 0; i < 16; ++i) walker.go(840, 3, 0.05).go(60, 0);
        const auto from = std::chrono::steady_clock::now();
        const Course c = still(walker);
        const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - from;
        WARN(c.standing.size() << " stops, " << took.count() << " ms");
        CHECK(took.count() < 20);
    }
}
