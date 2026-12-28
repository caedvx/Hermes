// SPDX-License-Identifier: AGPL-3.0-or-later
#include "proof_window.hpp"
#include "sets_screen.hpp"

#include "hermes/ui/controls/text_field.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <catch2/catch_test_macros.hpp>

using namespace hermes::proof;

TEST_CASE("a field under the keyboard moves up until it is clear of it") {
    CHECK(offsetToClear(0, 600, 648, 420.0) == 240);
    CHECK(offsetToClear(100, 600, 648, 420.0) == 340);
}

TEST_CASE("a field that is already clear, or no keyboard, moves nothing") {
    CHECK(offsetToClear(30, 200, 248, 420.0) == 30);
    CHECK(offsetToClear(30, 600, 648, std::nullopt) == 30);
}

TEST_CASE("a field above the top edge comes back into view") { CHECK(offsetToClear(300, -40, 8, 420.0) == 248); }

TEST_CASE("weights are read with a comma or a point") {
    CHECK(parseGrams("82,5") == 82'500);
    CHECK(parseGrams("82.5") == 82'500);
    CHECK(parseGrams(" 80 ") == 80'000);
    CHECK(parseGrams("0") == 0);
}

TEST_CASE("what is not a weight is refused") {
    for (const char* text : {"", "-5", "abc", "1.2.3", "nan", "inf", "100000"}) CHECK_FALSE(parseGrams(text).has_value());
}

TEST_CASE("a field left empty goes back to the number it had") {
    SetsScreen screen;
    hermes::ui::TextField* field = screen.weightField(0);
    REQUIRE(screen.grams(0) != 82'500);
    emit field->edited("82,5");
    CHECK(screen.grams(0) == 82'500);
    emit field->edited("");
    CHECK(screen.grams(0) == 82'500);
    field->setText("");
    emit field->focusChanged(false);
    CHECK(field->text() == "82.5");
}

TEST_CASE("the last row scrolls clear of the keyboard") {
    SetsScreen screen;
    screen.setSize(QSizeF(390, 700));
    screen.setKeyboardTop(420);
    hermes::ui::TextField* last = screen.weightField(23);
    emit last->focusChanged(true);
    const auto bottom = [&] { return last->mapToItem(&screen, QPointF(0, last->height())).y(); };
    QElapsedTimer clock;
    clock.start();
    while (bottom() > 408 && clock.elapsed() < 2000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    CHECK(bottom() <= 408);
    CHECK(bottom() > 200);
}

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
