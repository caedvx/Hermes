// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/effort.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <cmath>
#include <limits>
#include <numbers>
#include <random>

using namespace hermes;
using Catch::Approx;

namespace {
constexpr double DEGREE_M = 111'195.08;

Fix at(double north, double east) { return Fix{.lat = north / DEGREE_M, .lon = east / DEGREE_M}; }

/// Marks every `step` metres, this many seconds each.
void run(Course& c, int steps, double step, double seconds, std::optional<double> altitude = {}) {
    if (c.marks.empty()) c.marks.push_back({.altitude = altitude});
    for (int i = 0; i < steps; ++i)
        c.marks.push_back({c.marks.back().meters + step, c.marks.back().movingMs + std::llround(seconds * 1000), altitude});
    c.total.meters = c.marks.back().meters;
}

std::size_t points(const Lines& lines) {
    std::size_t all = 0;
    for (const auto& line : lines) all += line.size();
    return all;
}
}  // namespace

TEST_CASE("the best kilometre is found anywhere, also between two marks") {
    Course c;
    CHECK_FALSE(bestOver(c, 1000));
    run(c, 100, 7, 3);
    run(c, 200, 7, 2);
    run(c, 100, 7, 3);
    CHECK(*bestOver(c, 1000) == Approx(1000.0 / 7 * 2000).margin(2));
    CHECK(*bestOver(c, 1407) == 400'000 + 3000);
    CHECK(*bestOver(c, 2800) == 1'000'000);
    CHECK_FALSE(bestOver(c, 2801));
    CHECK_FALSE(bestOver(c, 0));
    CHECK_FALSE(bestOver(c, -5));
}

TEST_CASE("standing at either end is not part of the best stretch") {
    Course c;
    run(c, 10, 0, 1);
    run(c, 100, 10, 2);
    run(c, 10, 0, 1);
    CHECK(*bestOver(c, 1000) == 200'000);
    CHECK(*bestOver(c, 500) == 100'000);
}

TEST_CASE("two marks are enough for a best") {
    Course c;
    run(c, 1, 100, 20);
    CHECK(*bestOver(c, 50) == 10'000);
}

TEST_CASE("pace along the way follows the running") {
    Course c;
    CHECK(paceSamples(c, 100).empty());
    run(c, 1000, 1, 0.5);
    run(c, 1000, 1, 0.25);
    CHECK(paceSamples(c, 0).empty());
    CHECK(paceSamples(c, 1).size() == 1);
    const auto samples = paceSamples(c, 100);
    REQUIRE(samples.size() > 10);
    CHECK(samples.size() <= 100);
    CHECK(samples.front().meters == 0);
    CHECK(samples.back().meters == Approx(2000));
    for (const Sample& each : samples) {
        if (each.meters < 940) CHECK(each.value == Approx(500'000));
        if (each.meters > 1060) CHECK(each.value == Approx(250'000));
    }
}

TEST_CASE("altitude along the way needs enough points that have one") {
    Course c;
    run(c, 100, 10, 1, 50);
    const auto samples = altitudeSamples(c, 40);
    REQUIRE(samples.size() > 10);
    CHECK(samples.size() <= 40);
    for (const Sample& each : samples) CHECK(each.value == Approx(50));
    Course few;
    run(few, 100, 10, 1);
    CHECK(altitudeSamples(few, 40).empty());
    few.marks[4].altitude = few.marks[5].altitude = 3;
    CHECK(altitudeSamples(few, 40).empty());
    CHECK(altitudeSamples({}, 40).empty());
}

TEST_CASE("neither end shows, nor a pass by the same door") {
    // Out east past the door again and off to the north.
    std::vector<Fix> line;
    for (int x = 0; x <= 1000; x += 10) line.push_back(at(0, x));
    for (int x = 1000; x >= -1000; x -= 10) line.push_back(at(50, x));
    for (int y = 60; y <= 2000; y += 10) line.push_back(at(y, -1000));
    const Lines kept = withoutEnds({line}, 205);
    REQUIRE(kept.size() == 2);
    for (const auto& each : kept)
        for (const Fix& fix : each) {
            CHECK(metersBetween(fix, line.front()) > 205);
            CHECK(metersBetween(fix, line.back()) > 205);
        }
    CHECK(kept[0].front() == at(0, 210));
    CHECK(kept[1].back() == at(1790, -1000));
}

TEST_CASE("the ends are those of the whole route, and a long stroke past the door is cut") {
    const Lines lines{{at(0, 0), at(0, 500), at(0, 900)}, {at(0, 1500), at(0, -1500), at(-900, -1500)}, {at(3000, 0), at(3000, 600), at(4000, 600)}};
    const Lines kept = withoutEnds(lines, 200);
    REQUIRE(kept.size() == 3);
    CHECK(kept[0] == std::vector{at(0, 500), at(0, 900)});
    CHECK(kept[1] == std::vector{at(0, -1500), at(-900, -1500)});
    CHECK(kept[2] == std::vector{at(3000, 0), at(3000, 600)});
}

TEST_CASE("a short route leaves nothing behind") {
    CHECK(withoutEnds({}, 200).empty());
    CHECK(withoutEnds({{}, {}}, 200).empty());
    CHECK(withoutEnds({{at(0, 0)}}, 200).empty());
    CHECK(withoutEnds({{at(0, 0), at(0, 100), at(0, 250)}}, 200).empty());
    const Lines line{{at(0, 0), at(0, 100)}};
    CHECK(withoutEnds(line, 0) == line);
}

TEST_CASE("a simplified route keeps its shape in few points") {
    const Lines route{syntheticTrack(50'000, 1000)};
    const Lines less = simplified(route, 500);
    REQUIRE(less.size() == 1);
    CHECK(less[0].size() <= 500);
    CHECK(less[0].size() > 400);
    CHECK(less[0].front() == route[0].front());
    CHECK(less[0].back() == route[0].back());
    for (std::size_t i = 0; i < route[0].size(); i += 500) {
        double nearest = 1e9;
        for (std::size_t k = 1; k < less[0].size(); ++k)
            for (int part = 0; part <= 20; ++part) {
                Fix on = less[0][k - 1];
                on.lat += (less[0][k].lat - on.lat) * part / 20;
                on.lon += (less[0][k].lon - on.lon) * part / 20;
                nearest = std::min(nearest, metersBetween(on, route[0][i]));
            }
        CHECK(nearest < 30);
    }
}

TEST_CASE("corners stay, points on a straight go") {
    std::vector<Fix> line;
    for (int x = 0; x < 100; ++x) line.push_back(at(0, x));
    for (int y = 0; y <= 100; ++y) line.push_back(at(y, 100));
    CHECK(simplified({line}, 3) == Lines{{at(0, 0), at(0, 100), at(100, 100)}});
    CHECK(simplified({line}, 500) == Lines{line});
}

TEST_CASE("a route in many pieces still fits") {
    Lines lines;
    for (int i = 0; i < 100; ++i) lines.push_back({at(i * 100, 0), at(i * 100, 10 + i), at(i * 100, 200 + i)});
    CHECK(points(simplified(lines, 220)) <= 220);
    CHECK(simplified(lines, 220).size() == 100);
    const Lines few = simplified(lines, 21);
    CHECK(points(few) <= 21);
    CHECK(few.size() == 10);
    CHECK(points(simplified(lines, 2)) == 2);
    CHECK(points(simplified(lines, 1)) <= 1);
    CHECK(simplified(lines, 0).empty());
    CHECK(simplified({}, 10).empty());
    CHECK(points(simplified({std::vector(50'000, at(1, 1))}, 100)) <= 100);
}

TEST_CASE("the known example of an encoded line") {
    const Lines line{{Fix{.lat = 38.5, .lon = -120.2}, Fix{.lat = 40.7, .lon = -120.95}, Fix{.lat = 43.252, .lon = -126.453}}};
    CHECK(encodeLines(line) == "_p~iF~ps|U_ulLnnqC_mqNvxq`@");
    const Lines back = decodeLines("_p~iF~ps|U_ulLnnqC_mqNvxq`@");
    REQUIRE(back.size() == 1);
    REQUIRE(back[0].size() == 3);
    CHECK(back[0][2].lat == Approx(43.252));
    CHECK(back[0][2].lon == Approx(-126.453));
}

TEST_CASE("lines survive the way there and back") {
    const Lines lines{syntheticTrack(500, 1000), {}, {at(-5000, -7000), at(3, 4)}};
    const Lines back = decodeLines(encodeLines(lines));
    REQUIRE(back.size() == 2);
    REQUIRE(back[0].size() == 500);
    for (std::size_t i = 0; i < 500; ++i) CHECK(metersBetween(back[0][i], lines[0][i]) < 1);
    CHECK(encodeLines(back) == encodeLines(lines));
    CHECK(encodeLines({}).empty());
    CHECK(decodeLines("").empty());
    CHECK(decodeLines("   ").empty());
}

TEST_CASE("garbage never becomes a place that is not on earth") {
    std::mt19937 random(5);
    for (int round = 0; round < 3000; ++round) {
        std::string text(random() % 60, ' ');
        for (char& each : text) each = static_cast<char>(round % 2 ? random() % 256 : 60 + random() % 70);
        for (const auto& line : decodeLines(text)) {
            CHECK_FALSE(line.empty());
            for (const Fix& fix : line) REQUIRE((std::abs(fix.lat) <= 90 && std::abs(fix.lon) <= 180));
        }
    }
    CHECK(decodeLines(std::string(100'000, '~')).empty());
    CHECK(decodeLines("_p~iF").empty());
    CHECK(decodeLines("_p~iF~ps|U_ulL")[0].size() == 1);
    CHECK(encodeLines({{Fix{.lat = std::numeric_limits<double>::quiet_NaN()}}}).empty());
}

TEST_CASE("the most that could be lifted once") {
    CHECK(oneRepMax(100'000, 1) == 100'000);
    CHECK(oneRepMax(90'000, 10) == 120'000);
    CHECK(oneRepMax(60'000, 12) == 84'000);
    CHECK(oneRepMax(20'000, 5) == 23'333);
    CHECK_FALSE(oneRepMax(60'000, 13));
    CHECK_FALSE(oneRepMax(60'000, 0));
    CHECK_FALSE(oneRepMax(60'000, -1));
    CHECK_FALSE(oneRepMax(0, 5));
    CHECK_FALSE(oneRepMax(-5000, 5));
}
