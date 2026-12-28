// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/track.hpp"

#include <catch2/catch_test_macros.hpp>

using hermes::Fix;

TEST_CASE("a fix without altitude says so") {
    CHECK_FALSE(Fix{.timeMs = 1, .lat = 55.0, .lon = 12.0, .accuracy = 5.0}.altitude.has_value());
}
