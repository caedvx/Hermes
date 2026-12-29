// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/stage.hpp"

#include "hermes/gym_store.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace hermes::gym {

namespace {
constexpr char LOOK[] = "figure_flat";

QColor mixed(const QColor& one, const QColor& other, double part) {
    const auto of = [part](int a, int b) { return static_cast<int>(std::lround(a * part + b * (1 - part))); };
    return {of(one.red(), other.red()), of(one.green(), other.green()), of(one.blue(), other.blue())};
}
}

QColor levelTop() { return mixed(ui::colors::Bar, ui::colors::Tile, 0.63); }
QColor levelFoot() { return mixed(ui::colors::Tile, ui::colors::Ground, 0.74); }

const QImage& stageLight() {
    static QImage light;
    static QColor painted;
    if (painted == ui::colors::Ground) return light;
    painted = ui::colors::Ground;
    light = [] {
        constexpr int WIDE = 390;
        constexpr int HIGH = 520;
        const QColor middle = ui::colors::light() ? ui::colors::Panel : mixed(ui::colors::Bar, ui::colors::Ground, 0.67);
        const QColor edge = ui::colors::Ground;
        QImage image(WIDE, HIGH, QImage::Format_RGB32);
        std::minstd_rand random(1);
        std::uniform_real_distribution<double> noise(0, 1);
        for (int y = 0; y < HIGH; ++y) {
            auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < WIDE; ++x) {
                const double away = std::hypot((x - WIDE * 0.5) / (WIDE * 0.62), (y - HIGH * 0.5) / (HIGH * 0.5));
                const double part = 0.5 + 0.5 * std::cos(std::numbers::pi * std::min(1.0, away));
                // Rounded up or down by chance, which hides the few steps between two dark greys.
                const auto of = [&](int from, int to) { return static_cast<int>(from + (to - from) * part + noise(random)); };
                line[x] = qRgb(of(edge.red(), middle.red()), of(edge.green(), middle.green()), of(edge.blue(), middle.blue()));
            }
        }
        return image;
    }();
    return light;
}

FigureLook figureLook(const GymStore& store) { return store.setting(LOOK, 0) ? FigureLook::Flat : FigureLook::Sculpted; }

void setFigureLook(GymStore& store, FigureLook look) { store.set(LOOK, look == FigureLook::Flat ? 1 : 0); }

}  // namespace hermes::gym
