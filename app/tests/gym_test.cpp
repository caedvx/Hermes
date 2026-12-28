// SPDX-License-Identifier: AGPL-3.0-or-later
#include "proof_window.hpp"

#include "hermes/coach.hpp"
#include "hermes/gym/body_map.hpp"
#include "hermes/gym/coach_page.hpp"
#include "hermes/gym/exercise_page.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/gym_screen.hpp"
#include "hermes/gym/history_page.hpp"
#include "hermes/gym/list_pages.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/rest_timer.hpp"
#include "hermes/ui/controls/text_field.hpp"

#include <QFile>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

using namespace hermes::gym;
using hermes::proof::keyboardEdge;

namespace {

const QString TODAY = QStringLiteral("2026-12-28");

struct Gym {
    QTemporaryDir dir;
    hermes::GymStore store{dir.filePath("gym.db")};
    hermes::RestTimer rest{store};
    hermes::Account account{dir.filePath("account.json"), QUrl("http://127.0.0.1:1")};
    hermes::Coach coach{store, account};
    GymScreen screen{store, rest, account, coach, TODAY};
    Gym() { screen.setSize(QSizeF(390, 760)); }
    ExercisePage& exercise() { return dynamic_cast<ExercisePage&>(*screen.page()); }
    QStringList names(std::int64_t workout) const {
        QStringList all;
        for (const auto& each : store.exercises(workout)) all << each.name;
        return all;
    }
};

void type(hermes::ui::TextField* field, const QString& text) {
    field->setText(text);
    emit field->edited(text);
}

}  // namespace

TEST_CASE("weights are read with a comma or a point") {
    CHECK(parseGrams("82,5") == 82'500);
    CHECK(parseGrams("82.5") == 82'500);
    CHECK(parseGrams(" 80 ") == 80'000);
    CHECK(parseGrams("0") == 0);
}

TEST_CASE("what is not a weight is refused") {
    for (const char* text : {"", "-5", "abc", "1.2.3", "nan", "inf", "100000"}) CHECK_FALSE(parseGrams(text).has_value());
}

TEST_CASE("a day is named by how near it is") {
    CHECK(dayText("2026-12-28", TODAY) == "Today");
    CHECK(dayText("2026-12-27", TODAY) == "Yesterday");
    CHECK(dayText("2026-12-24", TODAY) == "Thu 24 Dec");
}

TEST_CASE("one tap finishes a set with last time's numbers and starts the rest") {
    Gym gym;
    gym.store.save("2026-12-25", 1, 1, {80'000, 8});
    gym.store.save("2026-12-25", 1, 2, {82'500, 6});
    gym.screen.showExercise(1, 1);
    CHECK(gym.exercise().entry() == hermes::GymSet{80'000, 8});
    gym.screen.page()->press("Finish set 1");
    CHECK(gym.store.sets(TODAY, 1) == hermes::GymSets{{1, {80'000, 8}}});
    CHECK(gym.rest.running());
    CHECK(gym.exercise().current() == 2);
    CHECK(gym.exercise().entry() == hermes::GymSet{82'500, 6});
}

TEST_CASE("looking at an exercise stores nothing") {
    Gym gym;
    gym.store.save("2026-12-25", 1, 1, {80'000, 8});
    gym.screen.showExercise(1, 1);
    gym.exercise().change(90'000, 5);
    gym.screen.goBack();
    CHECK(gym.store.sets(TODAY, 1).empty());
}

TEST_CASE("typed numbers count when the set is finished, nonsense does not") {
    Gym gym;
    gym.screen.showExercise(1, 1);
    type(gym.exercise().weightField(), "62,5");
    type(gym.exercise().repsField(), "10");
    type(gym.exercise().repsField(), "");
    gym.exercise().finishSet();
    CHECK(gym.store.sets(TODAY, 1).at(1) == hermes::GymSet{62'500, 10});
}

TEST_CASE("a finished set can be corrected without a new rest") {
    Gym gym;
    gym.screen.showExercise(1, 1);
    gym.exercise().change(60'000, 8);
    gym.exercise().finishSet();
    gym.rest.stop();
    gym.exercise().select(1);
    gym.exercise().change(65'000, 8);
    gym.screen.page()->press("Save set 1");
    CHECK(gym.store.sets(TODAY, 1).at(1).grams == 65'000);
    CHECK_FALSE(gym.rest.running());
    gym.exercise().select(1);
    gym.screen.page()->press("Clear set 1");
    CHECK(gym.store.sets(TODAY, 1).empty());
}

TEST_CASE("sets are added and taken away, never one with numbers in it") {
    Gym gym;
    gym.screen.showExercise(1, 1);
    gym.exercise().addSet();
    CHECK(gym.store.exercises(1).front().sets == 5);
    for (int i = 0; i < 5; ++i) gym.exercise().finishSet();
    gym.exercise().removeSet();
    CHECK(gym.store.exercises(1).front().sets == 5);
}

TEST_CASE("a finished exercise leads to the next one") {
    Gym gym;
    const auto exercises = gym.store.exercises(1);
    gym.screen.showExercise(1, exercises[0].id);
    for (int i = 0; i < 4; ++i) gym.exercise().finishSet();
    CHECK(gym.exercise().current() == 0);
    gym.screen.page()->press("Next exercise");
    CHECK(gym.screen.page()->texts().contains(exercises[1].name));
}

TEST_CASE("the workout opens at the first exercise with sets left") {
    Gym gym;
    const auto exercises = gym.store.exercises(1);
    for (int number = 1; number <= 4; ++number) gym.store.save(TODAY, exercises[0].id, number, {60'000, 8});
    gym.screen.showWorkout(1);
    CHECK(gym.screen.page()->texts().contains("4 of 24 sets done today"));
    gym.screen.page()->press("Continue");
    CHECK(gym.screen.page()->texts().contains(exercises[1].name));
}

TEST_CASE("a workout is built from the library without naming anything") {
    Gym gym;
    gym.screen.showLibrary(gym.store.addWorkout("Leg day"), false);
    gym.screen.page()->press("Legs");
    CHECK_FALSE(gym.screen.page()->texts().contains("Barbell Bench Press"));
    gym.screen.page()->press("Seated Leg Press Machine");
    gym.screen.page()->press("Front Squat");
    CHECK(gym.names(2) == QStringList{"Seated Leg Press Machine", "Front Squat"});
    gym.screen.page()->press("Seated Leg Press Machine");
    CHECK(gym.names(2) == QStringList{"Front Squat"});
    gym.screen.goBack();
    CHECK(gym.screen.page()->texts().contains("Front Squat"));
}

TEST_CASE("search finds words in any order, and offers what is missing") {
    Gym gym;
    gym.screen.showLibrary(1, false);
    auto& library = dynamic_cast<PickPage&>(*gym.screen.page());
    type(library.searchField(), "press bench");
    CHECK(library.texts().contains("Barbell Bench Press"));
    CHECK_FALSE(library.texts().contains("Seated Leg Press Machine"));
    type(library.searchField(), "Sled drag");
    library.press("Add \u201cSled drag\u201d as your own");
    gym.screen.page()->press("Quads");
    gym.screen.page()->press("Add to My workout");
    CHECK(gym.names(1).contains("Sled drag"));
    const auto own = gym.store.exercises(1).back();
    gym.store.save(TODAY, own.id, 1, {40'000, 10});
    CHECK(gym.store.muscleSets(TODAY) == std::map<hermes::Muscle, double>{{hermes::Muscle::Quads, 1.0}});
}

TEST_CASE("a workout is renamed, removed and brought back") {
    Gym gym;
    gym.screen.showEdit(1);
    type(dynamic_cast<EditPage&>(*gym.screen.page()).nameField(), "Push");
    type(dynamic_cast<EditPage&>(*gym.screen.page()).nameField(), " ");
    CHECK(gym.store.workouts().front().name == "Push");
    gym.screen.page()->press("Remove workout");
    CHECK(gym.store.workouts().empty());
    gym.screen.page()->press("Bring back Push");
    CHECK(gym.store.workouts().front().name == "Push");
}

TEST_CASE("the start shows today's muscles, most trained first") {
    Gym gym;
    gym.store.save(TODAY, 1, 1, {80'000, 8});
    gym.screen.showHome();
    CHECK(gym.screen.page()->texts().contains("Quads"));
    CHECK(muscleLevel(0) == 0);
    CHECK(muscleLevel(1) < muscleLevel(4));
    CHECK(muscleLevel(8) == 1);
    CHECK(muscleLevel(30) == 1);
}

TEST_CASE("a new day starts empty beside last time's numbers") {
    Gym gym;
    gym.store.save(TODAY, 1, 1, {80'000, 8});
    gym.screen.setDay("2026-12-30");
    CHECK_FALSE(gym.screen.canGoBack());
    gym.screen.showExercise(1, 1);
    CHECK(gym.exercise().current() == 1);
    CHECK(gym.screen.page()->texts().contains("80 \u00d7 8"));
}

TEST_CASE("help needs premium, training needs no account") {
    Gym gym;
    CHECK(gym.screen.page()->texts().contains("Premium"));
    gym.screen.page()->press("Ask for help");
    CHECK(gym.screen.page()->texts().contains("Mail me a code"));
    CHECK_FALSE(gym.screen.page()->texts().contains("What do you need?"));
}

TEST_CASE("a premium account opens help") {
    QTemporaryDir dir;
    QFile file(dir.filePath("account.json"));
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(R"({"token":"t","email":"a@example.com","premium":true})");
    file.close();
    hermes::GymStore store(dir.filePath("gym.db"));
    hermes::RestTimer rest(store);
    hermes::Account account(file.fileName(), QUrl("http://127.0.0.1:1"));
    hermes::Coach coach(store, account);
    GymScreen screen(store, rest, account, coach, TODAY);
    screen.setSize(QSizeF(390, 760));
    screen.page()->press("Ask for help");
    screen.page()->press("Plan a new leg day");
    CHECK(screen.page()->texts().contains("Thinking"));
    account.signOut();
    CHECK(screen.page()->texts().contains("Mail me a code"));
}

TEST_CASE("history lists what was lifted") {
    Gym gym;
    HistoryPage history(gym.store);
    history.setWidth(390);
    CHECK(history.texts().contains("Sets you finish show up here."));
    for (int number = 1; number <= 3; ++number) gym.store.save("2026-12-24", 1, number, {80'000, 8});
    gym.store.save("2026-12-24", 2, 1, {60'000, 8});
    gym.store.save("2026-12-24", 2, 2, {60'000, 7});
    history.rebuild();
    CHECK(history.texts().contains("3 \u00d7 8 at 80 kg"));
    CHECK(history.texts().contains("60 \u00d7 8, 60 \u00d7 7"));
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
