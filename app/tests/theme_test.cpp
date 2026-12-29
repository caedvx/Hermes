// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/theme/theme.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

using namespace hermes::ui;

namespace {

double luminance(const QColor& color) {
    const auto linear = [](double c) { return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

double contrast(const QColor& a, const QColor& b) {
    const double first = luminance(a), second = luminance(b);
    return (std::max(first, second) + 0.05) / (std::min(first, second) + 0.05);
}

}  // namespace

TEST_CASE("every ink can be read on every ground, dark and light") {
    for (const bool light : {true, false}) {
        colors::useScheme(light);
        CHECK(colors::light() == light);
        for (const QColor& ground : {colors::Ground, colors::Panel, colors::Raised}) {
            CHECK(contrast(colors::Ink, ground) > 12);
            CHECK(contrast(colors::Ink2, ground) > 7);
            CHECK(contrast(colors::Ink3, ground) > 4.5);
            CHECK(contrast(colors::Ink, colors::pressed(ground)) > 9);
        }
        CHECK(contrast(colors::OnAction, colors::Action) > 11);
        CHECK(contrast(colors::OnAction, colors::ActionFoot) > 11);
        CHECK(contrast(colors::Action, colors::Ground) > 11);
        CHECK(contrast(colors::FigureMuscle, colors::Ground) > 1.9);
    }
    CHECK(colors::Ground == QColor(0x0C, 0x0D, 0x0E));
}
