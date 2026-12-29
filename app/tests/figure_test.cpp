// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/figure.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QQuickWindow>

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

bool waitFor(const auto& done) {
    QElapsedTimer clock;
    for (clock.start(); !done() && clock.elapsed() < 60'000;) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return done();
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

TEST_CASE("a muscle that is a target stands apart from one that is trained, whatever it did") {
    for (const FigureLook look : {FigureLook::Sculpted, FigureLook::Flat}) {
        const QImage both = paintFigure(0, {{{Muscle::Chest, 10}, {Muscle::Quads, 10}}, look, {Muscle::Quads}});
        CHECK(redness(both, CHEST) > 60);
        CHECK(redness(both, THIGH) < -20);
        CHECK(both == paintFigure(0, {{{Muscle::Chest, 10}}, look, {Muscle::Quads}}));
    }
}

TEST_CASE("the figure stands on nothing, and turns") {
    const QImage front = paintFigure(0, {});
    CHECK(front.size() == QSize(FIGURE_WIDE, FIGURE_HIGH));
    CHECK(front.pixelColor(2, 2).alpha() == 0);
    CHECK(front.pixelColor(CHEST).alpha() == 255);
    CHECK(paintFigure(FIGURE_FRAMES / 2, {}) != front);
    CHECK(paintFigure(FIGURE_FRAMES, {}) == front);
    CHECK(paintFigure(-1, {}) == paintFigure(FIGURE_FRAMES - 1, {}));
}

TEST_CASE("on a light ground the figure is lighter, and its edge is soft and free of the black it was cut from") {
    const QImage dark = paintFigure(36, {});
    hermes::ui::colors::useScheme(true);
    const FigureColours colours{{{Muscle::Chest, 10}}, FigureLook::Sculpted};
    hermes::ui::colors::useScheme(false);
    CHECK(FigureColours{{{Muscle::Chest, 10}}, FigureLook::Sculpted} != colours);
    const QImage light = paintFigure(36, colours);
    int soft = 0;
    int black = 0;
    double sums[2] = {};
    for (int y = 0; y < FIGURE_HIGH; ++y)
        for (int x = 0; x < FIGURE_WIDE; ++x) {
            const QColor at = light.pixelColor(x, y);
            sums[0] += dark.pixelColor(x, y).lightness();
            sums[1] += at.lightness();
            if (at.alpha() == 0 || at.alpha() == 255) continue;
            ++soft;
            if (at.alpha() > 60 && at.lightness() < 60) ++black;
        }
    CHECK(sums[1] > 1.2 * sums[0]);
    CHECK(soft > 2000);
    CHECK(black < soft / 50);
}

TEST_CASE("a turned figure comes to rest facing or turned away") {
    CHECK(restAngle(30, 1) == 0);
    CHECK(restAngle(80, 1) == 180);
    CHECK(restAngle(150, -1) == 180);
    CHECK(restAngle(120, -1) == 0);
    CHECK(restAngle(-100, -1) == -180);
}

TEST_CASE("a figure in view is painted from every side ahead, so a finger never waits for it") {
    QQuickWindow window;
    window.resize(400, 900);
    Figure figure(window.contentItem());
    figure.setSize(QSizeF(FIGURE_WIDE, FIGURE_HIGH));
    const FigureColours colours{{{Muscle::Chest, 10}}, FigureLook::Sculpted};
    figure.setColours(colours);
    REQUIRE(waitFor([&] { return figure.ready(); }));

    const auto send = [&](QEvent::Type type, double x, Qt::MouseButtons held) {
        QMouseEvent event(type, QPointF(x, 300), QPointF(x, 300), Qt::LeftButton, held, Qt::NoModifier);
        QCoreApplication::sendEvent(&window, &event);
    };
    send(QEvent::MouseButtonPress, 20, Qt::LeftButton);
    QImage before = figure.image();
    for (int x = 40; x <= 180; x += 20) {
        send(QEvent::MouseMove, x, Qt::LeftButton);
        CHECK(figure.image() != before);
        before = figure.image();
    }
    CHECK(before == paintFigure(figure.frame(), colours));
    send(QEvent::MouseButtonRelease, 180, Qt::NoButton);

    figure.setColours({{{Muscle::Quads, 10}}, FigureLook::Sculpted});
    CHECK_FALSE(figure.ready());
    REQUIRE(waitFor([&] { return figure.ready(); }));
    CHECK(figure.image() == paintFigure(figure.frame(), {{{Muscle::Quads, 10}}, FigureLook::Sculpted}));
}

TEST_CASE("a figure nobody can turn or see keeps only the side it shows") {
    QQuickWindow window;
    Figure still(window.contentItem());
    still.setTurnable(false);
    still.setColours({});
    REQUIRE(waitFor([&] { return !still.image().isNull(); }));
    CHECK(still.painted() == 1);

    Figure figure(window.contentItem());
    figure.setColours({});
    REQUIRE(waitFor([&] { return figure.ready(); }));
    CHECK(figure.painted() == FIGURE_FRAMES);
    figure.setVisible(false);
    CHECK(figure.painted() == 1);
    figure.setVisible(true);
    CHECK(waitFor([&] { return figure.ready(); }));
}

TEST_CASE("a figure still being painted shows the nearest side it has") {
    QQuickWindow window;
    Figure figure(window.contentItem());
    figure.setColours({});
    REQUIRE(waitFor([&] { return !figure.image().isNull(); }));
    REQUIRE_FALSE(figure.ready());
    figure.showBack(true, false);
    const QImage before = figure.image();
    REQUIRE(waitFor([&] { return figure.image() != before; }));
    REQUIRE(waitFor([&] { return figure.ready(); }));
    CHECK(figure.image() == paintFigure(FIGURE_FRAMES / 2, {}));
}
