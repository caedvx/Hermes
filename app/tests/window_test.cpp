// SPDX-License-Identifier: AGPL-3.0-or-later
#include "proof_window.hpp"

#include <catch2/catch_test_macros.hpp>

using hermes::proof::keyboardEdge;

TEST_CASE("the keyboard's edge is found however the phone makes room for it") {
    // Laid over the window.
    CHECK(keyboardEdge(800, 24, QRectF(0, 500, 390, 300)) == 500);
    // The safe area grew, or the window shrank and the keyboard is below it.
    CHECK(keyboardEdge(800, 300, QRectF(0, 800, 390, 300)) == 500);
    CHECK(keyboardEdge(500, 0, QRectF(0, 500, 390, 300)) == 500);
    CHECK(keyboardEdge(800, 300, {}) == 500);
    // The safe area is already gone while the keyboard stays.
    CHECK(keyboardEdge(800, 16, QRectF(0, 490, 360, 310)) == 490);
}
