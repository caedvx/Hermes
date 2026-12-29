// SPDX-License-Identifier: AGPL-3.0-or-later
#include "proof_window.hpp"

#include "hermes/coach.hpp"
#include "hermes/gym/coach_page.hpp"
#include "hermes/gym/exercise_page.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/gym_screen.hpp"
#include "hermes/gym/history_page.hpp"
#include "hermes/gym/home_page.hpp"
#include "hermes/gym/list_pages.hpp"
#include "hermes/gym/ruler.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/gym/workout_page.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/rest_timer.hpp"
#include "hermes/ui/controls/text_field.hpp"

#include <QEventLoop>
#include <QFile>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimer>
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

/// A finger through a real window, so everything between it and the item has its say.
void swipe(QQuickWindow& window, QPointF from, QPointF by) {
    const auto send = [&](QEvent::Type type, QPointF at, Qt::MouseButtons held) {
        QMouseEvent event(type, at, at, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, Qt::NoModifier);
        QCoreApplication::sendEvent(&window, &event);
    };
    send(QEvent::MouseButtonPress, from, Qt::LeftButton);
    for (int i = 1; i <= 10; ++i) send(QEvent::MouseMove, from + by * i / 10, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, from + by, Qt::NoButton);
}

/// Lets a page finish sliding in.
void settle() {
    QEventLoop loop;
    QTimer::singleShot(400, &loop, &QEventLoop::quit);
    loop.exec();
}

TEST_CASE("fingers reach the ruler, the handles and the figure through the window") {
    Gym gym;
    QQuickWindow window;
    window.resize(390, 760);
    gym.screen.setParentItem(window.contentItem());
    gym.screen.showExercise(1, 1);
    settle();
    gym.exercise().change(60'000, 8);
    const Ruler* ruler = gym.exercise().weightRuler();
    swipe(window, ruler->mapToScene(QPointF(200, 40)), QPointF(-88, 12));
    CHECK(gym.exercise().entry().grams > 60'000);
    const auto grams = gym.exercise().entry().grams;
    swipe(window, ruler->mapToScene(QPointF(300, 40)), QPointF(0, 0));
    CHECK(gym.exercise().entry().grams == *grams + 2'500);

    const QStringList before = gym.names(1);
    gym.screen.showWorkout(1);
    settle();
    // The first row's handle: below the header, the title and the line under it.
    swipe(window, QPointF(360, 52 + 66 + 34), QPointF(0, 80));
    CHECK(gym.names(1).at(1) == before.at(0));

    gym.screen.showHome();
    settle();
    const Figure* figure = nullptr;
    for (QQuickItem* each : gym.screen.page()->childItems().front()->childItems().front()->childItems())
        if (auto* found = qobject_cast<Figure*>(each)) figure = found;
    REQUIRE(figure);
    const bool back = figure->back();
    swipe(window, figure->mapToScene(QPointF(60, 150)), QPointF(110, 5));
    CHECK(figure->back() != back);
    gym.screen.setParentItem(nullptr);
}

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

TEST_CASE("sets are added beside the others and taken away in the editor") {
    Gym gym;
    gym.screen.showExercise(1, 1);
    gym.exercise().addSet();
    CHECK(gym.store.exercises(1).front().sets == 5);
    CHECK(gym.screen.page()->texts().contains("Set 5"));
    gym.store.setSets(1, 1, 1);
    gym.screen.showEdit(1);
    CHECK(gym.screen.page()->texts().contains("1"));
}

TEST_CASE("the last set of an exercise leads to the next one, with a rest between") {
    Gym gym;
    const auto exercises = gym.store.exercises(1);
    gym.screen.showExercise(1, exercises[0].id);
    for (int i = 0; i < 4; ++i) gym.exercise().finishSet();
    CHECK(gym.store.sets(TODAY, exercises[0].id).size() == 4);
    CHECK(gym.exercise().resting());
    CHECK(gym.screen.page()->texts().contains("Then " + exercises[1].name));
    gym.screen.page()->press("Skip rest");
    CHECK_FALSE(gym.exercise().resting());
    CHECK(gym.screen.page()->texts().contains("Finish set 1"));
}

TEST_CASE("the rest shows what comes next, and a set tapped meanwhile can be corrected") {
    Gym gym;
    gym.store.save("2026-12-25", 1, 1, {80'000, 8});
    gym.store.save("2026-12-25", 1, 2, {82'500, 6});
    gym.screen.showExercise(1, 1);
    gym.exercise().finishSet();
    CHECK(gym.screen.page()->texts().contains("Then 82.5 kg \u00d7 6"));
    CHECK(gym.screen.page()->texts().contains("Last time 82.5 \u00d7 6"));
    CHECK_FALSE(gym.screen.page()->texts().contains("Finish set 2"));
    gym.screen.page()->press("80 \u00d7 8");
    CHECK(gym.rest.running());
    gym.exercise().change(80'000, 9);
    gym.screen.page()->press("Save set 1");
    CHECK(gym.store.sets(TODAY, 1).at(1).reps == 9);
    CHECK(gym.exercise().resting());
}

TEST_CASE("the last set of the workout ends in what was done") {
    Gym gym;
    for (const auto& each : gym.store.exercises(1)) {
        gym.store.setSets(1, each.id, 1);
        gym.store.save("2026-12-25", each.id, 1, {60'000, 8});
    }
    gym.screen.showExercise(1, 1);
    gym.exercise().change(62'500, 8);
    for (int i = 0; i < 6; ++i) gym.exercise().finishSet();
    CHECK_FALSE(gym.rest.running());
    CHECK(gym.screen.page()->texts().contains("My workout done"));
    CHECK(gym.screen.page()->texts().contains("2.5 kg more"));
    gym.screen.page()->press("Done");
    CHECK_FALSE(gym.screen.canGoBack());
}

TEST_CASE("the ruler sets the number by whole steps, and keeps an odd weight from last time in reach") {
    Gym gym;
    gym.store.save("2026-12-25", 1, 1, {81'300, 8});
    gym.screen.showExercise(1, 1);
    Ruler* ruler = gym.exercise().weightRuler();
    CHECK(gym.exercise().entry().grams == 81'300);
    ruler->slideBy(-44);
    CHECK(gym.exercise().entry().grams.value() % 2'500 == 0);
    ruler->letGo();
    const auto grams = gym.exercise().entry().grams.value();
    ruler->tapAt(ruler->width() - 20);
    CHECK(gym.exercise().entry().grams == grams + 2'500);
    ruler->slideBy(1e6);
    CHECK(gym.exercise().entry().grams == 0);
    gym.exercise().repsRuler()->slideBy(1e6);
    CHECK(gym.exercise().entry().reps == 1);
    gym.exercise().change(81'300, 8);
    ruler->slideBy(2);
    CHECK(gym.exercise().entry().grams == 81'300);
}

TEST_CASE("a row dragged by its handle changes the order for good") {
    Gym gym;
    const QStringList before = gym.names(1);
    gym.screen.showWorkout(1);
    auto& page = dynamic_cast<WorkoutPage&>(*gym.screen.page());
    page.drag(0, 68);
    page.drag(1, 68);
    page.drop();
    CHECK(gym.names(1) == QStringList{before[1], before[2], before[0], before[3], before[4], before[5]});
}

TEST_CASE("the workout opens at the first exercise with sets left") {
    Gym gym;
    const auto exercises = gym.store.exercises(1);
    for (int number = 1; number <= 4; ++number) gym.store.save(TODAY, exercises[0].id, number, {60'000, 8});
    gym.screen.showWorkout(1);
    CHECK(gym.screen.page()->texts().contains("60 kg \u00d7 8, 8, 8, 8"));
    gym.screen.page()->press("Resume");
    CHECK(gym.exercise().current() == 1);
    gym.screen.page()->press("Finish set 1");
    CHECK(gym.store.sets(TODAY, exercises[1].id).size() == 1);
}

TEST_CASE("the start offers the workout whose turn it is") {
    Gym gym;
    const auto legs = gym.store.addWorkout("Legs");
    const auto squat = gym.store.addExercise(legs, "Front Squat");
    const auto pull = gym.store.addWorkout("Pull");
    const auto row = gym.store.addExercise(pull, "Rope climb");
    gym.store.save("2026-12-24", row, 1, {0, 8});
    gym.store.save("2026-12-26", squat, 1, {60'000, 8});
    CHECK(nextWorkout(gym.store, TODAY) == pull);
    gym.screen.showHome();
    CHECK(gym.screen.page()->texts().contains("Start Pull"));
    gym.screen.page()->press("Legs");
    gym.screen.page()->press("Start Legs");
    gym.screen.page()->press("Finish set 1");
    CHECK(gym.store.sets(TODAY, squat).size() == 1);
    CHECK(nextWorkout(gym.store, TODAY) == legs);
    gym.screen.showHome();
    CHECK(gym.screen.page()->texts().contains("Front Squat"));
    CHECK(gym.screen.page()->texts().contains("Set 2 of 4, just started"));
}

TEST_CASE("the figure's look is remembered") {
    Gym gym;
    CHECK(figureLook(gym.store) == FigureLook::Sculpted);
    gym.screen.showSettings();
    gym.screen.page()->press("Flat");
    CHECK(figureLook(gym.store) == FigureLook::Flat);
}

TEST_CASE("sets read as one line, and only what got better is praised") {
    using Sets = hermes::GymSets;
    CHECK(setsText(Sets{{1, {80'000, 8}}, {2, {80'000, 7}}}) == "80 kg \u00d7 8, 7");
    CHECK(setsText(Sets{{1, {0, 9}}, {2, {0, 8}}}) == "9, 8 reps");
    CHECK(setsText(Sets{{1, {80'000, 8}}, {2, {82'500, 6}}}) == "80 \u00d7 8, 82.5 \u00d7 6");
    CHECK(gainText(Sets{{1, {82'500, 5}}}, Sets{{1, {80'000, 8}}}) == "2.5 kg more");
    CHECK(gainText(Sets{{1, {80'000, 9}}, {2, {80'000, 8}}}, Sets{{1, {80'000, 8}}}) == "1 rep more");
    CHECK(gainText(Sets{{1, {80'000, 7}}}, Sets{{1, {80'000, 8}}}).isEmpty());
    CHECK(gainText(Sets{{1, {80'000, 7}}}, {}).isEmpty());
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
    CHECK(gym.screen.page()->texts().contains("New workout"));
    gym.screen.showSettings();
    gym.screen.page()->press("Bring back Push");
    CHECK(gym.store.workouts().front().name == "Push");
}

TEST_CASE("the start shows the last seven days' sets on the figure") {
    Gym gym;
    gym.store.save("2026-12-22", 1, 1, {80'000, 8});
    gym.store.save("2026-12-22", 1, 2, {80'000, 8});
    gym.store.save("2026-12-21", 1, 1, {80'000, 8});
    gym.screen.showHome();
    CHECK(gym.screen.page()->texts().contains("Monday"));
    CHECK(gym.screen.page()->texts().contains("2"));
    CHECK_FALSE(gym.screen.page()->texts().contains("3"));
    CHECK(muscleLevel(0) == 0);
    CHECK(muscleLevel(1) < muscleLevel(4));
    CHECK(muscleLevel(10) == 1);
    CHECK(muscleLevel(30) == 1);
}

TEST_CASE("a workout targets the muscles of its unfinished exercises") {
    Gym gym;
    const auto exercises = gym.store.exercises(1);
    std::set<hermes::Muscle> all;
    for (const auto& each : exercises)
        for (const hermes::Muscle muscle : gym.store.muscles(each.id)) all.insert(muscle);
    REQUIRE_FALSE(all.empty());
    CHECK(targets(gym.store, TODAY, 1) == all);
    for (const auto& each : exercises) {
        CHECK_FALSE(targets(gym.store, TODAY, 1).empty());
        for (int set = 1; set <= each.sets; ++set) gym.store.save(TODAY, each.id, set, {80'000, 8});
    }
    CHECK(targets(gym.store, TODAY, 1).empty());
    CHECK(targets(gym.store, "2026-12-30", 1) == all);
}

TEST_CASE("a new day starts empty beside last time's numbers") {
    Gym gym;
    gym.store.save(TODAY, 1, 1, {80'000, 8});
    gym.screen.setDay("2026-12-30");
    CHECK_FALSE(gym.screen.canGoBack());
    gym.screen.showExercise(1, 1);
    CHECK(gym.exercise().current() == 1);
    CHECK(gym.exercise().entry() == hermes::GymSet{80'000, 8});
}

TEST_CASE("help needs premium, training needs no account") {
    Gym gym;
    gym.screen.showWorkout(1);
    CHECK(gym.screen.page()->texts().contains("Premium"));
    gym.screen.page()->press("Ask for changes");
    CHECK(gym.screen.page()->texts().contains("Mail me a code"));
    CHECK_FALSE(gym.screen.page()->texts().contains("What do you need?"));
}

TEST_CASE("help is one tap from the start, and back leads to where it was opened") {
    Gym gym;
    gym.screen.page()->press("Ask");
    CHECK(gym.screen.page()->texts().contains("Mail me a code"));
    gym.screen.goBack();
    CHECK(gym.screen.page()->texts().contains("Monday"));
    gym.screen.showWorkout(1);
    gym.screen.page()->press("Ask for changes");
    gym.screen.goBack();
    CHECK(gym.screen.page()->texts().contains("My workout"));
    CHECK(gym.screen.page()->texts().contains("Ask for changes"));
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
    screen.showWorkout(1);
    screen.page()->press("Ask for changes");
    screen.page()->press("Plan a new leg day");
    CHECK(screen.page()->texts().contains("Thinking"));
    account.signOut();
    CHECK(screen.page()->texts().contains("Mail me a code"));
}

TEST_CASE("a weight changed today carries on to the next set") {
    Gym gym;
    gym.store.save("2026-12-25", 1, 1, {80'000, 8});
    gym.store.save("2026-12-25", 1, 2, {80'000, 6});
    gym.screen.showExercise(1, 1);
    gym.exercise().change(82'500, 8);
    gym.exercise().finishSet();
    CHECK(gym.exercise().entry() == hermes::GymSet{82'500, 6});
}

TEST_CASE("history lists the days, and a day opens with what was lifted") {
    Gym gym;
    HistoryScreen history(gym.store);
    history.setSize(QSizeF(390, 760));
    CHECK(history.page()->texts().contains("Workouts and runs you finish show up here."));
    gym.store.save("2026-12-17", 1, 1, {77'500, 8}, 1'000'000);
    for (int number = 1; number <= 3; ++number) gym.store.save("2026-12-24", 1, number, {80'000, 8}, 1'000'000 + number * 600'000);
    gym.store.save("2026-12-24", 2, 1, {60'000, 8}, 4'000'000);
    history.rebuild();
    CHECK(history.page()->texts().contains("4 sets"));
    CHECK(history.page()->texts().contains("2,400 kg"));
    history.showDay("2026-12-24");
    CHECK(history.page()->texts().contains("80 kg \u00d7 8, 8, 8"));
    CHECK(history.page()->texts().contains("2.5 kg more"));
    CHECK(history.page()->texts().contains("40"));
    REQUIRE(history.canGoBack());
    history.goBack();
    CHECK(history.page()->texts().contains("4 sets"));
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
