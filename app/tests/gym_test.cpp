// SPDX-License-Identifier: AGPL-3.0-or-later
#include "look.hpp"
#include "voice.hpp"

#include "hermes/coach.hpp"
#include "hermes/gym/coach_page.hpp"
#include "hermes/gym/day_page.hpp"
#include "hermes/gym/exercise_page.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/gym_screen.hpp"
#include "hermes/gym/home_page.hpp"
#include "hermes/gym/list_pages.hpp"
#include "hermes/gym/ruler.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/gym/undo_bar.hpp"
#include "hermes/gym/units.hpp"
#include "hermes/gym/workout_page.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/rest_timer.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_area.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <memory>
#include <utility>

using namespace hermes::gym;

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
    for (const char* each : {"Terms", "Privacy policy"}) CHECK(gym.screen.page()->texts().contains(each));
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
    CHECK(screen.page()->texts().contains("Let an AI read your gym log?"));
    CHECK_FALSE(screen.page()->texts().contains("Plan a new leg day"));
    coach.ask("Hello", TODAY);
    CHECK_FALSE(coach.waiting());
    screen.page()->press("Allow");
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

// ---------------------------------------------------------------- units

namespace {
struct Pounds {
    explicit Pounds(Gym& gym) : gym(gym) { useUnit(gym.store, Unit::Pounds); }
    ~Pounds() { useUnit(gym.store, Unit::Kilograms); }
    Gym& gym;
};
constexpr auto WARM = hermes::SetKind::WarmUp;
constexpr auto DROP = hermes::SetKind::Drop;

template <typename Item>
Item* inside(QQuickItem* from, int index = 0) {
    std::vector<Item*> found;
    const auto walk = [&](auto self, QQuickItem* at) -> void {
        for (QQuickItem* child : at->childItems()) {
            if (!child->isVisible()) continue;
            if (auto* item = qobject_cast<Item*>(child)) found.push_back(item);
            self(self, child);
        }
    };
    walk(walk, from);
    return index < std::ssize(found) ? found[static_cast<std::size_t>(index)] : nullptr;
}
}  // namespace

TEST_CASE("every half pound reads back as it was typed") {
    Gym gym;
    const Pounds pounds(gym);
    for (int half = 0; half <= 2 * 1500; ++half) {
        const QString typed = QString::number(half / 2.0, 'g', 7);
        REQUIRE(weightNumber(parseWeight(typed).value()) == typed);
    }
    CHECK(weightText(parseWeight("100").value()) == "100 lb");
    CHECK(parseWeight("62,5") == parseWeight("62.5"));
    CHECK_FALSE(parseWeight("heavy").has_value());
    CHECK_FALSE(parseWeight("-5").has_value());
}

TEST_CASE("large text cuts nothing and covers nothing in the gym part") {
    atEveryScale([](double scale, const QSizeF& size) {
        QQuickWindow window;
        Gym gym;
        gym.screen.setParentItem(window.contentItem());
        gym.screen.setSize(size);
        for (int number = 1; number <= 3; ++number)
            for (const char* day : {"2026-12-20", "2026-12-23"}) gym.store.save(day, 2, number, {82'500, 10}, 1'000 * number);
        gym.store.save(TODAY, 1, 1, {102'500, 12}, 1'000);
        const auto look = [&](const char* name) {
            INFO(name << " at " << scale << " on " << size.width());
            gym.screen.page()->setOpacity(1);
            gym.screen.page()->setX(0);
            CHECK(clashes(gym.screen.page()).join("; ").toStdString() == "");
            CHECK(clashes(&gym.screen).join("; ").toStdString() == "");
            // The main button never scrolls out of sight.
            for (const auto* each : gym.screen.findChildren<hermes::ui::Button*>())
                if (each->isVisible() && each->kind() == hermes::ui::Button::Kind::Primary && !dynamic_cast<AccountPage*>(gym.screen.page()))
                    CHECK(each->mapRectToItem(&gym.screen, QRectF(QPointF(), each->size())).bottom() <= size.height());
            if (scale == 1) CHECK(Reader(window).wrong().join("; ").toStdString() == "");
        };
        gym.screen.showHome();
        look("start");
        gym.screen.showWorkout(1);
        look("workout");
        gym.screen.showExercise(1, 1);
        look("exercise");
        gym.rest.start();
        look("rest");
        gym.exercise().select(1);
        look("correcting");
        gym.screen.showEdit(1);
        look("edit");
        gym.screen.showLibrary(1, true);
        look("library");
        gym.screen.showSettings();
        look("settings");
        gym.rest.stop();
        gym.screen.showSettings();
        look("settings without a rest");
        gym.screen.showSummary(1);
        look("summary");
        gym.screen.showAccount();
        look("account");
    });
}

TEST_CASE("a workout can be done by ear") {
    QQuickWindow window;
    Gym gym;
    gym.screen.setParentItem(window.contentItem());
    const Reader reader(window);
    const auto faded = [&] { gym.screen.page()->setOpacity(1); };
    const auto up = QAccessibleActionInterface::increaseAction();
    const auto down = QAccessibleActionInterface::decreaseAction();
    gym.screen.showWorkout(1);
    faded();
    const QStringList names = gym.names(1);
    REQUIRE(reader.act("Place of " + names[0], up));
    CHECK(gym.names(1)[1] == names[0]);
    REQUIRE(reader.act("Place of " + names[0], down));
    CHECK(gym.names(1) == names);
    CHECK(reader.find("Place of " + names[0])->text(QAccessible::Value) == QString("1 of %1").arg(names.size()));

    REQUIRE(reader.act("Start"));
    faded();
    CHECK(gym.exercise().exercise() == gym.store.exercises(1)[0].id);
    CHECK(reader.names().first() == "Back, " + names[0]);
    CHECK(reader.find("Set 1, now"));
    QAccessibleInterface* weight = reader.find("Weight");
    REQUIRE(weight);
    CHECK(weight->role() == QAccessible::Slider);
    CHECK(weight->valueInterface()->currentValue().toString() == weightText(0));
    REQUIRE(reader.act("Weight", up));
    CHECK(*gym.exercise().entry().grams > 0);
    CHECK(weight->valueInterface()->currentValue().toString() == weightText(*gym.exercise().entry().grams));
    QAccessibleInterface* typed = reader.find("Weight in kg");
    REQUIRE(typed);
    CHECK(typed->state().editable);
    CHECK(typed->textInterface()->text(0, 99) == gym.exercise().weightField()->text());
    CHECK_FALSE(weight->textInterface());
    REQUIRE(reader.act("Reps", down));
    CHECK(gym.exercise().entry().reps == 7);

    REQUIRE(reader.act("Finish set 1"));
    CHECK(gym.rest.running());
    CHECK(reader.names().filter("Rest, 2:00 left").size() == 1);
    CHECK_FALSE(reader.find("Weight"));
    const int before = gym.rest.seconds();
    REQUIRE(reader.act("15 seconds more"));
    CHECK(gym.rest.seconds() > before + 10);
    REQUIRE(reader.act("Skip rest"));
    CHECK_FALSE(gym.rest.running());
    CHECK(reader.find("Set 2, now"));
    CHECK(reader.names().filter("Set 1, ").first().contains("7"));
}

TEST_CASE("switches, choices and the figure say what they are") {
    QQuickWindow window;
    Gym gym;
    gym.screen.setParentItem(window.contentItem());
    const Reader reader(window);
    const auto faded = [&] { gym.screen.page()->setOpacity(1); };
    gym.screen.showSettings();
    faded();
    CHECK(reader.find("Settings")->role() == QAccessible::Heading);
    QAccessibleInterface* pause = reader.find("Pause automatically");
    REQUIRE(pause);
    CHECK(pause->role() == QAccessible::Switch);
    CHECK(pause->state().checked);
    REQUIRE(reader.act("Pause automatically"));
    CHECK_FALSE(pause->state().checked);
    CHECK(gym.store.setting("auto_pause", 1) == 0);
    CHECK(reader.find("Sculpted")->state().selected);
    REQUIRE(reader.act("Flat"));
    CHECK(reader.find("Flat")->state().selected);
    CHECK_FALSE(reader.find("Sculpted")->state().selected);
    CHECK(reader.find("Rest between sets, 2:00"));
    REQUIRE(reader.act("More, rest between sets"));
    CHECK(reader.find("Rest between sets, 2:15"));

    gym.screen.showHome();
    faded();
    const QStringList figures = reader.names().filter("Muscles from");
    REQUIRE(figures.size() == 1);
    CHECK(figures.first().contains("Target: "));
    CHECK(reader.names().filter("sets in 7 days").size() == 6);
    CHECK_FALSE(reader.find("10+ sets"));

    gym.screen.showEdit(1);
    faded();
    const QString name = gym.names(1).front();
    const int sets = gym.store.exercises(1).front().sets;
    REQUIRE(reader.act("One set more, " + name));
    CHECK(gym.store.exercises(1).front().sets == sets + 1);
    REQUIRE(reader.act("Remove, " + name));
    CHECK_FALSE(gym.names(1).contains(name));
}

TEST_CASE("help from a machine is not weight lifted") {
    Gym gym;
    const auto machine = gym.store.addExercise(1, "Assisted Pull Up Machine");
    gym.store.save(TODAY, machine, 1, {30'000, 10}, 1'000'000);
    gym.store.save(TODAY, 1, 1, {50'000, 10}, 1'000'000 + 25 * 60'000);
    gym.screen.showSummary(1);
    const QStringList texts = gym.screen.page()->texts();
    CHECK(texts.contains("500"));
    CHECK(texts.contains("25"));
    CHECK(texts.contains("min"));
}

TEST_CASE("the unit is kept, and kilograms stay readable whatever was typed in pounds") {
    Gym gym;
    {
        const Pounds pounds(gym);
        readUnit(gym.store);
        CHECK(unit() == Unit::Pounds);
        CHECK(weightText(100'000) == "220.5 lb");
    }
    readUnit(gym.store);
    CHECK(unitName() == "kg");
    CHECK(weightText(45'359) == "45.36 kg");
    CHECK(weightText(61'250) == "61.25 kg");
}

TEST_CASE("plates for a bar of 45 pounds") {
    const auto grams = [](double pounds) { return std::llround(pounds * 453.59237); };
    CHECK(poundPlatesPerSide(grams(135)) == std::vector<double>{45});
    CHECK(poundPlatesPerSide(grams(230)) == std::vector<double>{45, 45, 2.5});
    CHECK(poundPlatesPerSide(grams(185)) == std::vector<double>{45, 25});
    CHECK(poundPlatesPerSide(grams(45)).empty());
    CHECK(poundPlatesPerSide(grams(136)).empty());
    CHECK(poundPlatesPerSide(0).empty());
}

TEST_CASE("a set in pounds: typed, slid by five, and stored to the pound") {
    Gym gym;
    const Pounds pounds(gym);
    gym.screen.showExercise(1, 1);
    type(gym.exercise().weightField(), "135");
    CHECK(gym.screen.page()->texts().contains("Each side 45"));
    CHECK(gym.screen.page()->texts().contains("lb"));
    gym.exercise().finishSet();
    CHECK(gym.store.sets(TODAY, 1).at(1).grams == 61'235);
    CHECK(gym.screen.page()->texts().contains("135 \u00d7 8"));
    gym.rest.stop();
    Ruler* ruler = gym.exercise().weightRuler();
    ruler->tapAt(ruler->width() - 20);
    CHECK(weightNumber(*gym.exercise().entry().grams) == "140");
    ruler->tapAt(20);
    ruler->tapAt(20);
    CHECK(weightNumber(*gym.exercise().entry().grams) == "130");
}

TEST_CASE("a set stored in kilograms keeps its grams when it is corrected in pounds") {
    Gym gym;
    gym.store.save(TODAY, 1, 1, {82'500, 8});
    const Pounds pounds(gym);
    gym.screen.showExercise(1, 1);
    gym.exercise().select(1);
    CHECK(gym.exercise().weightField()->text() == "182");
    type(gym.exercise().repsField(), "9");
    gym.screen.page()->press("Save set 1");
    CHECK(gym.store.sets(TODAY, 1).at(1) == hermes::GymSet{82'500, 9});
}

TEST_CASE("the summary adds up in the unit in use") {
    Gym gym;
    const Pounds pounds(gym);
    gym.store.save(TODAY, 1, 1, {45'359, 10});
    gym.screen.showSummary(1);
    CHECK(gym.screen.page()->texts().contains("1,000"));
    CHECK(gym.screen.page()->texts().contains("lb lifted"));
}

// ---------------------------------------------------------------- kinds of sets

TEST_CASE("a warm-up comes on top of the planned sets") {
    Gym gym;
    gym.store.save("2026-12-25", 1, 1, {80'000, 8});
    gym.screen.showExercise(1, 1);
    gym.screen.page()->press("Set 1");
    gym.screen.page()->press("Warm-up");
    gym.exercise().change(40'000, 10);
    gym.screen.page()->press("Finish warm-up");
    CHECK(gym.store.sets(TODAY, 1).at(1) == hermes::GymSet{40'000, 10, {}, WARM});
    CHECK(gym.rest.running());
    gym.rest.stop();
    CHECK(gym.screen.page()->texts().contains("Finish set 1"));
    CHECK(gym.screen.page()->texts().contains("Warm"));
    CHECK(gym.screen.page()->texts().contains("Set 4"));
    CHECK(gym.exercise().entry() == hermes::GymSet{80'000, 8});
    for (int i = 0; i < 3; ++i) gym.exercise().finishSet();
    CHECK(gym.exercise().current() == 5);
    gym.screen.showWorkout(1);
    CHECK(gym.screen.page()->texts().contains("3 of 4 sets done"));
    gym.screen.showHome();
    CHECK(gym.screen.page()->texts().contains("Set 4 of 4, just started"));
}

TEST_CASE("last time's warm-ups are offered again, and can be left out") {
    Gym gym;
    gym.store.save("2026-12-25", 1, 1, {40'000, 10, {}, WARM});
    gym.store.save("2026-12-25", 1, 2, {80'000, 8});
    gym.store.save("2026-12-25", 1, 3, {82'500, 6});
    gym.screen.showExercise(1, 1);
    CHECK(gym.exercise().entry() == hermes::GymSet{40'000, 10, {}, WARM});
    gym.exercise().finishSet();
    CHECK(gym.exercise().entry() == hermes::GymSet{80'000, 8});
    gym.exercise().finishSet();
    CHECK(gym.exercise().entry() == hermes::GymSet{82'500, 6});

    gym.store.save(TODAY, 1, 1, {});
    gym.store.save(TODAY, 1, 2, {});
    gym.screen.showExercise(1, 1);
    gym.exercise().select(2);
    gym.screen.page()->press("Finish set 1");
    CHECK(gym.exercise().current() == 3);
    for (int i = 0; i < 3; ++i) gym.exercise().finishSet();
    CHECK(gym.store.sets(TODAY, 1).size() == 4);
    CHECK(gym.screen.page()->texts().contains("Then " + gym.store.exercises(1)[1].name));
}

TEST_CASE("a drop set counts and starts no rest") {
    Gym gym;
    gym.screen.showExercise(1, 1);
    gym.exercise().change(80'000, 8);
    gym.exercise().finishSet();
    gym.rest.stop();
    gym.exercise().setKind(DROP);
    gym.exercise().change(60'000, 10);
    gym.screen.page()->press("Finish drop set");
    CHECK_FALSE(gym.rest.running());
    CHECK(gym.store.sets(TODAY, 1).at(2).kind == DROP);
    CHECK(gym.screen.page()->texts().contains("Finish set 3"));
    // The next full set starts from the last full one.
    CHECK(gym.exercise().entry() == hermes::GymSet{80'000, 8});
}

TEST_CASE("the kind of a finished set can be corrected") {
    Gym gym;
    gym.screen.showExercise(1, 1);
    gym.exercise().finishSet();
    gym.rest.stop();
    gym.exercise().select(1);
    gym.exercise().setKind(WARM);
    CHECK(gym.store.sets(TODAY, 1).at(1).kind == hermes::SetKind::Normal);
    gym.screen.page()->press("Save warm-up");
    CHECK(gym.store.sets(TODAY, 1).at(1).kind == WARM);
}

TEST_CASE("marking every set a warm-up never runs out of sets") {
    Gym gym;
    gym.store.setSets(1, 1, 1);
    gym.screen.showExercise(1, 1);
    for (int i = 1; i <= 14; ++i) {
        gym.exercise().setKind(WARM);
        gym.exercise().finishSet();
        CHECK(gym.exercise().current() == i + 1);
    }
}

TEST_CASE("warm-ups are left out of sums and comparisons") {
    using Sets = hermes::GymSets;
    const Sets now{{1, {100'000, 1, {}, WARM}}, {2, {80'000, 8}}, {3, {80'000, 8}}};
    CHECK(setsText(now) == "80 kg \u00d7 8, 8");
    CHECK(gainText(now, Sets{{1, {80'000, 8}}, {2, {80'000, 7}}}) == "1 rep more");
    CHECK(setsText(Sets{{1, {40'000, 10, {}, WARM}}}) == "40 kg \u00d7 10");
    CHECK(gainText(Sets{{1, {40'000, 10, {}, WARM}}}, now).isEmpty());
    Gym gym;
    for (const auto& [number, set] : now) gym.store.save(TODAY, 1, number, set);
    gym.screen.showSummary(1);
    CHECK(gym.screen.page()->texts().contains("1,280"));
    CHECK(gym.screen.page()->texts().contains("2"));
}

// ---------------------------------------------------------------- kinds of exercises

namespace {
std::int64_t own(Gym& gym, const char* name, hermes::ExerciseKind kind) {
    const auto workout = gym.store.addWorkout("Own");
    const auto id = gym.store.addExercise(workout, name);
    gym.store.setKind(id, kind);
    gym.screen.showExercise(workout, id);
    return id;
}
}  // namespace

TEST_CASE("without a weight the reps are the big number, and weight can be added") {
    Gym gym;
    const auto id = own(gym, "Tree climb", hermes::ExerciseKind::Bodyweight);
    CHECK_FALSE(gym.exercise().weightField()->isVisible());
    CHECK(gym.exercise().repsField()->isVisible());
    type(gym.exercise().repsField(), "12");
    gym.exercise().finishSet();
    CHECK(gym.screen.page()->texts().contains("12 reps"));
    gym.rest.stop();
    gym.screen.page()->press("Add weight");
    CHECK(gym.exercise().weightField()->isVisible());
    CHECK(gym.exercise().repsField()->y() < gym.exercise().weightField()->y());
    CHECK(gym.screen.page()->texts().contains("kg added"));
    type(gym.exercise().weightField(), "10");
    gym.exercise().finishSet();
    CHECK(gym.store.sets(TODAY, id).at(2) == hermes::GymSet{10'000, 12});
    gym.rest.stop();
    CHECK(gym.exercise().weightField()->isVisible());
}

TEST_CASE("a hold is one tap to start and one to stop and store") {
    Gym gym;
    const auto id = own(gym, "Rock hold", hermes::ExerciseKind::Timed);
    gym.store.save("2026-12-25", id, 1, {{}, {}, 50});
    gym.screen.showExercise(gym.store.workouts().back().id, id);
    CHECK(gym.screen.page()->texts().contains("Last time 0:50"));
    CHECK(gym.exercise().repsField()->text() == "0:00");
    gym.screen.page()->press("Start set 1");
    CHECK(gym.exercise().holding());
    gym.exercise().select(3);
    CHECK(gym.exercise().current() == 1);
    QEventLoop loop;
    QTimer::singleShot(1300, &loop, &QEventLoop::quit);
    loop.exec();
    CHECK(gym.exercise().repsField()->text() == "0:01");
    gym.screen.page()->press("Stop and save");
    CHECK(gym.store.sets(TODAY, id).at(1) == hermes::GymSet{{}, {}, 1});
    CHECK(gym.rest.running());
    CHECK(gym.exercise().current() == 2);
}

TEST_CASE("seconds are set by hand, and a false start is taken back") {
    Gym gym;
    const auto id = own(gym, "Rock hold", hermes::ExerciseKind::Timed);
    gym.screen.page()->press("Start set 1");
    gym.screen.page()->press("Start over");
    CHECK_FALSE(gym.exercise().holding());
    CHECK(gym.store.sets(TODAY, id).empty());
    type(gym.exercise().repsField(), "1:05");
    gym.screen.page()->press("Finish set 1");
    CHECK(gym.store.sets(TODAY, id).at(1).seconds == 65);
    gym.rest.stop();
    gym.exercise().select(1);
    type(gym.exercise().repsField(), "70");
    gym.screen.page()->press("Save set 1");
    CHECK(gym.store.sets(TODAY, id).at(1).seconds == 70);
    gym.exercise().select(2);
    gym.exercise().repsRuler()->slideBy(-100);
    CHECK(gym.exercise().entry().seconds == 10);
    CHECK(gym.screen.page()->texts().contains("Finish set 2"));
}

TEST_CASE("time is read as minutes and seconds or seconds alone") {
    CHECK(parseSeconds("0:45") == 45);
    CHECK(parseSeconds("90") == 90);
    CHECK(parseSeconds("2:05") == 125);
    for (const char* text : {"", "1:75", "abc", "-4", "1:2:3", "99999"}) CHECK_FALSE(parseSeconds(text).has_value());
}

TEST_CASE("an exercise of one's own gets its kind when made and on its edit page") {
    Gym gym;
    gym.screen.showLibrary(1, true);
    auto& library = dynamic_cast<PickPage&>(*gym.screen.page());
    type(library.searchField(), "Rock hold");
    library.press("Add \u201cRock hold\u201d as your own");
    gym.screen.page()->press("Time");
    gym.screen.page()->press("Abs");
    gym.screen.page()->press("Add to My workout");
    const auto id = gym.store.exercise("Rock hold");
    CHECK(gym.store.kind(id) == hermes::ExerciseKind::Timed);
    gym.screen.showEdit(1);
    emit dynamic_cast<EditPage&>(*gym.screen.page()).openOwn(id);
    gym.screen.page()->press("Reps");
    gym.screen.page()->press("Save");
    CHECK(gym.store.kind(id) == hermes::ExerciseKind::Bodyweight);
    CHECK(gym.store.muscles(id) == std::vector{hermes::Muscle::Abs});
    CHECK(dynamic_cast<EditPage*>(gym.screen.page()));
}

// ---------------------------------------------------------------- a new best

TEST_CASE("a set that beats the best says so while the rest runs") {
    Gym gym;
    gym.store.save("2026-12-20", 1, 1, {90'000, 5});
    gym.store.save("2026-12-25", 1, 1, {80'000, 8});
    gym.screen.showExercise(1, 1);
    gym.exercise().change(85'000, 5);
    gym.exercise().finishSet();
    for (const QString& each : gym.screen.page()->texts()) CHECK_FALSE((each.contains("yet") || each.contains("Best")));
    gym.exercise().change(92'500, 1);
    gym.exercise().finishSet();
    CHECK(gym.screen.page()->texts().contains("Heaviest yet"));
    gym.rest.stop();
    CHECK_FALSE(gym.screen.page()->texts().contains("Heaviest yet"));
    gym.exercise().change(90'000, 9);
    gym.exercise().finishSet();
    CHECK(gym.screen.page()->texts().contains("Best estimated max, 117 kg"));
}

TEST_CASE("the first session of an exercise and warm-ups beat nothing") {
    Gym gym;
    gym.screen.showExercise(1, 1);
    gym.exercise().change(80'000, 8);
    gym.exercise().finishSet();
    gym.exercise().change(100'000, 8);
    gym.exercise().finishSet();
    CHECK_FALSE(gym.screen.page()->texts().contains("Heaviest yet"));
    const auto best = gym.store.best(1);
    CHECK(bestText(hermes::ExerciseKind::Weighted, {200'000, 5, {}, WARM}, best).isEmpty());
    CHECK(bestText(hermes::ExerciseKind::Weighted, {200'000, 5}, {}).isEmpty());
}

TEST_CASE("a best at the end of an exercise or of the workout is not lost") {
    Gym gym;
    const auto exercises = gym.store.exercises(1);
    for (const auto& each : exercises) {
        gym.store.setSets(1, each.id, 1);
        gym.store.save("2026-12-25", each.id, 1, {60'000, 8});
    }
    gym.screen.showExercise(1, 1);
    gym.exercise().change(70'000, 8);
    gym.exercise().finishSet();
    CHECK(gym.exercise().exercise() == exercises[1].id);
    CHECK(gym.screen.page()->texts().contains("Heaviest yet"));
    for (int i = 0; i < 4; ++i) gym.exercise().finishSet();
    gym.exercise().change(70'000, 8);
    gym.exercise().finishSet();
    CHECK(gym.screen.page()->texts().contains("My workout done"));
    CHECK(gym.screen.page()->texts().contains("Heaviest yet"));
}

TEST_CASE("the longest hold and the most reps are bests too") {
    hermes::GymBest best;
    best.longest = {QStringLiteral("2026-12-25"), {{}, {}, 60}};
    best.mostReps = {QStringLiteral("2026-12-25"), {0, 12}};
    CHECK(bestText(hermes::ExerciseKind::Timed, {{}, {}, 61}, best) == "Longest yet");
    CHECK(bestText(hermes::ExerciseKind::Timed, {{}, {}, 60}, best).isEmpty());
    CHECK(bestText(hermes::ExerciseKind::Bodyweight, {0, 13}, best) == "Most reps yet");
    CHECK(bestText(hermes::ExerciseKind::Weighted, {0, 13}, best).isEmpty());
}

// ---------------------------------------------------------------- a past day

namespace {
struct Past {
    static constexpr auto DAY = "2026-12-20";
    Gym gym;
    QQuickWindow window;
    int changed = 0;
    int backs = 0;
    DayPage* page = nullptr;
    Past() {
        gym.store.save(DAY, 1, 1, {40'000, 10, {}, WARM}, 1'000'000);
        gym.store.save(DAY, 1, 2, {80'000, 8}, 1'600'000);
        gym.store.save(DAY, 1, 3, {80'000, 7}, 2'200'000);
        gym.store.save(DAY, 2, 1, {30'000, 10}, 2'800'000);
        window.resize(390, 760);
        open();
    }
    ~Past() {
        takeUndo();
        delete page;
    }
    void open() {
        delete page;
        page = new DayPage(gym.store, DAY, "History", window.contentItem());
        page->setSize(QSizeF(390, 760));
        QObject::connect(page, &DayPage::changed, page, [this] { ++changed; });
        QObject::connect(page, &Page::back, page, [this] { ++backs; });
    }
    /// Those of the sets, below the title.
    hermes::ui::TextField* field(int index) { return inside<hermes::ui::TextField>(page, index + 1); }
};
}  // namespace

TEST_CASE("a past day shows every exercise with all its sets") {
    Past past;
    const QStringList texts = past.page->texts();
    CHECK(texts.contains(past.gym.store.name(1)));
    CHECK(texts.contains(past.gym.store.name(2)));
    CHECK(texts.contains("Warm-up 40 kg \u00d7 10"));
    CHECK(texts.contains("80 kg \u00d7 8, 7"));
    CHECK(texts.contains("3"));
    CHECK(texts.contains("1,500"));
}

TEST_CASE("a day nobody trained shows nothing and breaks nothing") {
    Gym gym;
    DayPage page(gym.store, "2020-01-01", "History", nullptr);
    page.setSize(QSizeF(320, 640));
    CHECK(page.texts().contains("0"));
    emit page.action();
    CHECK(page.texts().contains("Delete session"));
}

TEST_CASE("the numbers of a past set are corrected, nonsense is not stored") {
    Past past;
    past.page->press("Edit");
    REQUIRE(past.field(2));
    CHECK(past.field(2)->text() == "80");
    type(past.field(2), "82,5");
    type(past.field(3), "9");
    type(past.field(3), "x");
    type(past.field(3), "0");
    CHECK(past.gym.store.sets(Past::DAY, 1).at(2) == hermes::GymSet{82'500, 9});
    CHECK(past.changed == 0);
    past.page->press("Done");
    CHECK(past.changed == 1);
    CHECK(past.page->texts().contains("82.5 \u00d7 9, 80 \u00d7 7"));
}

TEST_CASE("a past set changes its kind, and one is added") {
    Past past;
    past.page->press("Edit");
    past.page->press("Set 2");
    past.page->press("Drop set");
    CHECK(past.gym.store.sets(Past::DAY, 1).at(3).kind == DROP);
    past.page->press("Add set");
    CHECK(past.gym.store.sets(Past::DAY, 1).at(4) == hermes::GymSet{80'000, 7});
    CHECK(past.changed == 2);
}

TEST_CASE("a past set is removed and brought back, and the day keeps its length") {
    Past past;
    past.gym.store.save(Past::DAY, 2, 1, {});
    past.open();
    past.page->press("Edit");
    emit inside<Key>(past.page, 2)->struck();
    CHECK(past.gym.store.sets(Past::DAY, 1).size() == 2);
    REQUIRE(takeUndo());
    CHECK(past.gym.store.sets(Past::DAY, 1).at(3) == hermes::GymSet{80'000, 7});
    CHECK(past.gym.store.endedMs(Past::DAY) == 2'200'000);
    CHECK(past.page->texts().contains("Set 2"));
}

TEST_CASE("a day emptied by hand closes") {
    Past past;
    past.page->press("Edit");
    for (int i = 0; i < 4; ++i) emit inside<Key>(past.page)->struck();
    CHECK(past.page->texts().contains("Add set"));
    past.page->press("Done");
    CHECK(past.backs == 1);
}

TEST_CASE("a past day gets a title and a note, told when the typing ends") {
    Past past;
    past.page->press("Edit");
    type(inside<hermes::ui::TextField>(past.page), "Heavy day");
    inside<hermes::ui::TextArea>(past.page)->setText("Slept well.\nLeft shoulder fine.");
    CHECK(past.gym.store.title(Past::DAY) == "Heavy day");
    CHECK(past.gym.store.note(Past::DAY) == "Slept well.\nLeft shoulder fine.");
    CHECK(past.changed == 0);
    past.page->press("History");
    CHECK(past.changed == 1);
    CHECK(past.backs == 1);
    past.open();
    CHECK(past.page->texts().contains("Heavy day"));
    CHECK(past.page->texts().contains("Slept well."));
}

TEST_CASE("a deleted day comes back, and whoever shows the list hears of it") {
    Past past;
    int restored = 0;
    past.page->setRestored([&] { ++restored; });
    past.page->press("Edit");
    past.page->press("Delete session");
    CHECK(past.gym.store.sets(Past::DAY, 1).empty());
    CHECK(past.changed == 1);
    CHECK(past.backs == 1);
    delete std::exchange(past.page, nullptr);
    REQUIRE(takeUndo());
    CHECK(restored == 1);
    CHECK(past.gym.store.sets(Past::DAY, 1).size() == 3);
}

// ---------------------------------------------------------------- sharing

TEST_CASE("the share line stands under a finished session and a past day, or nowhere") {
    Past past;
    Gym& gym = past.gym;
    QStringList asked;
    const auto make = [&](const QString& day, QQuickItem* parent) {
        asked << day;
        return new hermes::ui::Text("Share this", hermes::ui::type::text(16), hermes::ui::colors::Ink, parent);
    };
    CHECK_FALSE(past.page->texts().contains("Share this"));
    DayPage::setShareRow(make);
    past.open();
    DayPage::setShareRow({});
    CHECK(past.page->texts().contains("Share this"));
    gym.store.save(TODAY, 1, 1, {80'000, 8});
    gym.screen.showSummary(1);
    CHECK_FALSE(gym.screen.page()->texts().contains("Share this"));
    gym.screen.setShareRow(make);
    gym.screen.showSummary(1);
    CHECK(gym.screen.page()->texts().contains("Share this"));
    CHECK(asked == QStringList{Past::DAY, TODAY});
}

TEST_CASE("the end of a session is told once, and again only for other sets") {
    Gym gym;
    QStringList ended;
    QObject::connect(&gym.screen, &GymScreen::sessionEnded, [&](const QString& day) { ended << day; });
    const auto close = [&] {
        gym.screen.showSummary(1);
        gym.screen.goBack();
    };
    close();
    CHECK(ended.empty());
    gym.store.save(TODAY, 1, 1, {80'000, 8});
    close();
    close();
    CHECK(ended == QStringList{TODAY});
    gym.store.save(TODAY, 1, 1, {80'000, 9});
    close();
    CHECK(ended.size() == 2);
}

TEST_CASE("sets corrected in the history show on the exercise left open") {
    Gym gym;
    QQuickWindow window;
    gym.screen.setParentItem(window.contentItem());
    gym.screen.showExercise(1, 1);
    gym.exercise().finishSet();
    gym.rest.stop();
    gym.screen.setVisible(false);
    gym.store.save(TODAY, 1, 1, {});
    gym.screen.setVisible(true);
    CHECK(gym.exercise().current() == 1);
    CHECK(gym.screen.page()->texts().contains("Finish set 1"));
    gym.screen.setParentItem(nullptr);
}

// ---------------------------------------------------------------- settings

TEST_CASE("the settings pass on what they are asked, and a new unit shows at once") {
    Gym gym;
    gym.store.save("2026-12-25", 1, 1, {100'000, 8});
    int asked = 0;
    QObject::connect(&gym.screen, &GymScreen::importRuns, [&] { ++asked; });
    QObject::connect(&gym.screen, &GymScreen::exportAll, [&] { asked += 10; });
    gym.screen.showSettings();
    CHECK_FALSE(gym.screen.page()->texts().contains("Share every session"));
    gym.screen.setSharing({[] { return false; }, [](bool) {}, [] { return 200; }, [](int) {}});
    gym.screen.showSettings();
    CHECK(gym.screen.page()->texts().contains("Share every session"));
    emit dynamic_cast<SettingsPage&>(*gym.screen.page()).importRuns();
    emit dynamic_cast<SettingsPage&>(*gym.screen.page()).exportAll();
    CHECK(asked == 11);
    gym.screen.page()->press("lb");
    gym.screen.goBack();
    gym.screen.showWorkout(1);
    CHECK(gym.screen.page()->texts().contains("4 sets, last 220.5 lb \u00d7 8"));
    gym.screen.showExercise(1, 1);
    CHECK(gym.exercise().weightField()->text() == "220.5");
}

// ---------------------------------------------------------------- help

namespace {
/// A signed in account whose server gives the same answer every time.
struct Talk {
    QTemporaryDir dir;
    QTcpServer tcp;
    QByteArray body = R"({"reply":"Here are two.","workouts":[)"
                      R"({"id":1,"name":"My workout","exercises":[{"name":"Front Squat","sets":3},{"name":"Pull Up","sets":1}]},)"
                      R"({"id":0,"name":"Pull","exercises":[{"name":"Pull Up","sets":4},{"name":"Barbell Row","sets":4}]}]})";
    hermes::GymStore store{dir.filePath("gym.db")};
    hermes::RestTimer rest{store};
    std::unique_ptr<hermes::Account> account;
    std::unique_ptr<hermes::Coach> coach;
    std::unique_ptr<GymScreen> screen;
    Talk() {
        tcp.listen(QHostAddress::LocalHost);
        QObject::connect(&tcp, &QTcpServer::newConnection, &tcp, [this] {
            QTcpSocket* socket = tcp.nextPendingConnection();
            auto request = std::make_shared<QByteArray>();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket, request] {
                *request += socket->readAll();
                const qsizetype head = request->indexOf("\r\n\r\n");
                const qsizetype at = request->toLower().indexOf("content-length: ");
                if (head < 0 || request->size() < head + 4 + request->mid(at + 16, request->indexOf('\r', at) - at - 16).toInt()) return;
                socket->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        QFile file(dir.filePath("account.json"));
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(R"({"token":"t","email":"a@example.com","premium":true})");
        file.close();
        account = std::make_unique<hermes::Account>(file.fileName(), QUrl(QStringLiteral("http://127.0.0.1:%1").arg(tcp.serverPort())));
        coach = std::make_unique<hermes::Coach>(store, *account);
        coach->setAllowed(true);
        screen = std::make_unique<GymScreen>(store, rest, *account, *coach, TODAY);
        screen->setSize(QSizeF(390, 500));
    }
    void ask() {
        coach->ask("Help me", TODAY);
        QElapsedTimer clock;
        clock.start();
        while (coach->waiting() && clock.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        REQUIRE(coach->problem().isEmpty());
    }
    CoachPage* chat() { return dynamic_cast<CoachPage*>(screen->page()); }
    QStringList texts() { return screen->page()->texts(); }
};
}  // namespace

TEST_CASE("an accepted suggestion stays in the chat, where it was scrolled to") {
    Talk talk;
    talk.screen->showHelp();
    for (int i = 0; i < 3; ++i) talk.ask();
    talk.chat()->setPlace(180);
    const CoachPage* chat = talk.chat();
    const auto before = talk.store.exercises(1);
    talk.screen->page()->press("Change My workout");
    CHECK(talk.chat() == chat);
    CHECK(talk.chat()->place() == 180);
    CHECK(talk.texts().contains("Changed My workout"));
    CHECK(talk.store.exercises(1).size() == 2);
    // What fell out is still told after the change.
    CHECK(talk.texts().contains("Taken out"));
    talk.screen->page()->press("Undo");
    CHECK(talk.store.exercises(1) == before);
    CHECK_FALSE(talk.texts().contains("Changed My workout"));
    CHECK(talk.texts().count("Change My workout") == 3);
    CHECK(talk.chat()->place() == 180);
    CHECK(talk.chat()->field()->isEnabled());
}

TEST_CASE("only the last answer says who wrote it, and it can be reported once") {
    Talk talk;
    talk.screen->showHelp();
    for (int i = 0; i < 2; ++i) talk.ask();
    CHECK(talk.texts().contains("Written by an AI, which can be wrong."));
    CHECK(talk.texts().count("Report answer") == 1);
    talk.screen->page()->press("Report answer");
    CHECK(talk.texts().contains("Reported"));
    CHECK(talk.coach->reported(3));
}

TEST_CASE("the policy, the terms and the licences open from the settings, and the AI is switched off there") {
    Gym gym;
    gym.store.set("ai_allowed", 1);
    gym.screen.showSettings();
    for (const char* each : {"Privacy policy", "Terms", "Licences and source code"}) CHECK(gym.screen.page()->texts().contains(each));
    gym.screen.page()->press("Let an AI read my gym log");
    CHECK(gym.store.setting("ai_allowed", 1) == 0);
}

TEST_CASE("a workout opened from help leads back to the same place in the talk") {
    Talk talk;
    talk.screen->showHelp();
    for (int i = 0; i < 3; ++i) talk.ask();
    talk.chat()->setPlace(150);
    talk.chat()->field()->setText("And then");
    talk.screen->page()->press("Add workout");
    CHECK(talk.texts().contains("Added Pull"));
    talk.screen->page()->press("Open");
    CHECK(talk.texts().contains("Pull Up"));
    talk.screen->page()->press("Start");
    REQUIRE(dynamic_cast<ExercisePage*>(talk.screen->page()));
    talk.screen->page()->press("Finish set 1");
    talk.screen->goBack();
    REQUIRE(dynamic_cast<WorkoutPage*>(talk.screen->page()));
    talk.screen->page()->press("AI help");
    REQUIRE(talk.chat());
    CHECK(talk.chat()->place() == 150);
    CHECK(talk.chat()->field()->text() == "And then");
    CHECK(talk.texts().contains("Added Pull"));
    talk.screen->goBack();
    CHECK(dynamic_cast<HomePage*>(talk.screen->page()));
}

TEST_CASE("asking from within a workout leads back to it, and that to the start") {
    Talk talk;
    talk.screen->showWorkout(1);
    talk.screen->page()->press("Ask for changes");
    talk.ask();
    talk.screen->page()->press("Add workout");
    talk.screen->page()->press("Open");
    talk.screen->goBack();
    REQUIRE(talk.chat());
    talk.screen->goBack();
    REQUIRE(dynamic_cast<WorkoutPage*>(talk.screen->page()));
    CHECK(talk.texts().contains("My workout"));
    talk.screen->page()->press("Today");
    CHECK(dynamic_cast<HomePage*>(talk.screen->page()));
}

TEST_CASE("training that began from help ends at the start as always") {
    Talk talk;
    talk.screen->showHelp();
    talk.ask();
    talk.screen->page()->press("Change My workout");
    talk.screen->page()->press("Open");
    talk.screen->page()->press("Start");
    for (int i = 0; i < 4; ++i) dynamic_cast<ExercisePage&>(*talk.screen->page()).finishSet();
    CHECK(talk.texts().contains("My workout done"));
    talk.screen->page()->press("Done");
    CHECK(dynamic_cast<HomePage*>(talk.screen->page()));
    CHECK_FALSE(talk.screen->canGoBack());
}

TEST_CASE("an answer that came while away is what help opens at") {
    Talk talk;
    talk.screen->showHelp();
    talk.ask();
    talk.chat()->setPlace(0);
    talk.screen->showHome();
    talk.ask();
    talk.screen->showHelp();
    CHECK(talk.chat()->place() > 100);
}

// ---------------------------------------------------------------- pictures, by hand

TEST_CASE("pictures of the screens no argument opens", "[.shot]") {
    const QString folder = qEnvironmentVariable("SHOTS");
    REQUIRE_FALSE(folder.isEmpty());
    for (const QSize size : {QSize(390, 844), QSize(320, 640)}) {
        Gym gym;
        for (int set = 1; set <= 6; ++set) {
            gym.store.save("2026-12-20", 1, set, {set == 1 ? 40'000 : 77'500 + 2'500 * set, 12 - set, {}, set == 1 ? WARM : set == 6 ? DROP : hermes::SetKind::Normal}, set * 500'000);
            gym.store.save("2026-12-13", 1, set, {80'000, 8});
        }
        Talk talk;
        const auto plank = gym.store.addExercise(1, "Plank");
        const auto pull = gym.store.addExercise(1, "Pull Up");
        const auto rock = gym.store.addExercise(1, "Hold the very long and heavy rock above the head");
        gym.store.setKind(rock, hermes::ExerciseKind::Timed);
        gym.store.save("2026-12-20", plank, 1, {{}, {}, 75});
        gym.store.save("2026-12-20", rock, 1, {{}, {}, 45});
        gym.store.save("2026-12-20", pull, 1, {0, 9});
        gym.store.save("2026-12-20", pull, 2, {0, 8});
        QQuickWindow window;
        window.resize(size);
        if (qEnvironmentVariableIsSet("SHOT_WIDE") && qEnvironmentVariableIntValue("SHOT_WIDE") != size.width()) continue;
        window.setColor(hermes::ui::colors::Ground);
        window.setTitle(QStringLiteral("HermesShot"));
        window.show();
        const auto shoot = [&](const char* name) {
            settle();
            REQUIRE(window.grabWindow().save(QStringLiteral("%1/%2-%3.png").arg(folder, QLatin1StringView(name)).arg(size.width())));
        };
        gym.screen.setParentItem(window.contentItem());
        gym.screen.setSize(size);
        gym.screen.showExercise(1, 1);
        shoot("warm");
        gym.exercise().finishSet();
        gym.rest.stop();
        gym.screen.page()->press("Set 1");
        shoot("choice");
        gym.exercise().change(90'000, 8);
        gym.exercise().finishSet();
        shoot("best");
        gym.rest.stop();
        gym.screen.showExercise(1, plank);
        shoot("timed");
        gym.exercise().act();
        shoot("holding");
        gym.screen.showExercise(1, pull);
        shoot("reps");
        gym.screen.page()->press("Add weight");
        shoot("added");
        gym.screen.showEdit(1);
        shoot("edit");
        gym.screen.showOwn(1, rock);
        shoot("own");
        gym.screen.setVisible(false);
        talk.screen->setParentItem(window.contentItem());
        talk.screen->setSize(size);
        talk.screen->showHelp();
        talk.ask();
        shoot("talk");
        talk.screen->page()->press("Change My workout");
        talk.screen->page()->press("Add workout");
        shoot("accepted");
        talk.screen->setParentItem(nullptr);
        gym.screen.setVisible(true);
        useUnit(gym.store, Unit::Pounds);
        gym.screen.showExercise(1, 1);
        shoot("pounds");
        gym.screen.showSummary(1);
        shoot("summary");
        useUnit(gym.store, Unit::Kilograms);
        gym.screen.setParentItem(nullptr);
        gym.store.setDetails("2026-12-20", "Heavy day with the new shoes on", "Slept badly, still felt strong. Next time start the bench at 85.");
        DayPage day(gym.store, "2026-12-20", "History", window.contentItem());
        day.setSize(size);
        shoot("day");
        emit day.action();
        shoot("dayedit");
        day.press("Set 1");
        shoot("daychoice");
    }
}
