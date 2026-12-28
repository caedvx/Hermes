// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frame_meter.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace hermes::proof;

TEST_CASE("frame statistics show the usual frame and the worst one") {
    std::vector<double> intervals(95, 8.0);
    intervals.insert(intervals.begin() + 40, 5, 40.0);
    const FrameStats stats = statsOf(intervals);
    CHECK(stats.medianMs == 8);
    CHECK(stats.p95Ms == 8);
    CHECK(stats.worstMs == 40);
    CHECK(stats.frames == 100);
}

TEST_CASE("one more slow frame shows in the 95th percentile") {
    std::vector<double> intervals(94, 8.0);
    intervals.insert(intervals.end(), 6, 40.0);
    CHECK(statsOf(intervals).p95Ms == 40);
}

TEST_CASE("no frames give empty statistics") { CHECK(statsOf({}).frames == 0); }
