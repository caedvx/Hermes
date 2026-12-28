// SPDX-License-Identifier: AGPL-3.0-or-later
#include "proof_window.hpp"
#include "sets_screen.hpp"

#include "hermes/gym_store.hpp"
#include "hermes/ui/controls/text_field.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTemporaryDir>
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

namespace {

struct Gym {
    QTemporaryDir dir;
    hermes::GymStore store{dir.filePath("gym.db")};
};

void type(hermes::ui::TextField* field, const QString& text) {
    field->setText(text);
    emit field->edited(text);
    emit field->focusChanged(false);
}

}  // namespace

TEST_CASE("a new gym log shows no numbers nobody lifted") {
    Gym gym;
    SetsScreen screen(gym.store, "2026-12-28");
    CHECK(screen.weightField(0)->text().isEmpty());
    CHECK(screen.repsField(0)->text().isEmpty());
    CHECK(screen.lastText(0) == "\u2013");
}

TEST_CASE("what is typed is kept, and cleared when emptied") {
    Gym gym;
    {
        SetsScreen screen(gym.store, "2026-12-28");
        type(screen.weightField(5), "82,5");
        type(screen.repsField(5), "8");
        type(screen.repsField(6), "12");
        type(screen.weightField(7), "60");
        type(screen.weightField(7), "");
        CHECK(screen.weightField(5)->text() == "82.5");
    }
    SetsScreen again(gym.store, "2026-12-28");
    CHECK(again.weightField(5)->text() == "82.5");
    CHECK(again.repsField(5)->text() == "8");
    CHECK(again.repsField(6)->text() == "12");
    CHECK(again.weightField(6)->text().isEmpty());
    CHECK(again.weightField(7)->text().isEmpty());
}

TEST_CASE("text that is no number goes back to the number it had") {
    Gym gym;
    SetsScreen screen(gym.store, "2026-12-28");
    type(screen.weightField(0), "80");
    type(screen.weightField(0), "8..");
    CHECK(screen.weightField(0)->text() == "80");
}

TEST_CASE("the next session starts empty beside last time's numbers") {
    Gym gym;
    SetsScreen screen(gym.store, "2026-12-28");
    type(screen.weightField(0), "80");
    type(screen.repsField(0), "8");
    type(screen.repsField(1), "12");
    screen.setDay("2026-12-30");
    CHECK(screen.weightField(0)->text().isEmpty());
    CHECK(screen.lastText(0) == "80 \u00d7 8");
    CHECK(screen.lastText(1) == "12 reps");
    CHECK(screen.lastText(2) == "\u2013");
}

TEST_CASE("exercises can be named and added") {
    Gym gym;
    {
        SetsScreen screen(gym.store, "2026-12-28");
        type(screen.nameField(0), "Leg press");
        type(screen.nameField(1), "  ");
        CHECK(screen.nameField(1)->text() == "Bench press");
        screen.addExercise();
        type(screen.nameField(6), "Curl");
        type(screen.weightField(27), "15");
    }
    SetsScreen again(gym.store, "2026-12-28");
    CHECK(again.nameField(0)->text() == "Leg press");
    CHECK(again.nameField(6)->text() == "Curl");
    CHECK(again.weightField(27)->text() == "15");
}

TEST_CASE("the last row scrolls clear of the keyboard") {
    Gym gym;
    SetsScreen screen(gym.store, "2026-12-28");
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
