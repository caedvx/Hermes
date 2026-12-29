// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/figure.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace hermes::gym;
using hermes::Muscle;

namespace {

/// Places on the figure from the front, in its own pixels.
constexpr QPoint CHEST{125, 186};
constexpr QPoint THIGH{114, 495};

int redness(const QImage& image, QPoint at) {
    const QColor colour = image.pixelColor(at);
    return colour.red() - (colour.green() + colour.blue()) / 2;
}

}  // namespace

TEST_CASE("a muscle is redder the more sets it did, and nothing else colours it") {
    for (const FigureLook look : {FigureLook::Sculpted, FigureLook::Flat}) {
        const QImage idle = paintFigure(0, {{}, look});
        const QImage some = paintFigure(0, {{{Muscle::Chest, 3}}, look});
        const QImage many = paintFigure(0, {{{Muscle::Chest, 10}}, look});
        CHECK(redness(some, CHEST) > redness(idle, CHEST) + 20);
        CHECK(redness(many, CHEST) > redness(some, CHEST) + 20);
        CHECK(many.pixelColor(THIGH) == idle.pixelColor(THIGH));
    }
}

TEST_CASE("the figure stands on nothing, and turns") {
    const QImage front = paintFigure(0, {});
    CHECK(front.size() == QSize(FIGURE_WIDE, FIGURE_HIGH));
    CHECK(front.pixelColor(2, 2).alpha() == 0);
    CHECK(front.pixelColor(CHEST).alpha() == 255);
    CHECK(paintFigure(18, {}) != front);
    CHECK(paintFigure(36, {}) == front);
    CHECK(paintFigure(-18, {}) == paintFigure(18, {}));
}

TEST_CASE("a turned figure comes to rest facing or turned away") {
    CHECK(restAngle(30, 1) == 0);
    CHECK(restAngle(80, 1) == 180);
    CHECK(restAngle(150, -1) == 180);
    CHECK(restAngle(120, -1) == 0);
    CHECK(restAngle(-100, -1) == -180);
}
