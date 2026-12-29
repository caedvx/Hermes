// SPDX-License-Identifier: AGPL-3.0-or-later
#include "look.hpp"
#include "voice.hpp"

#include "hermes/history/history_page.hpp"

#include "hermes/gym/parts.hpp"
#include "hermes/gym/settings_page.hpp"
#include "hermes/gym/toggle.hpp"
#include "hermes/gym/undo_bar.hpp"
#include "hermes/gym/units.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/history/sessions.hpp"
#include "hermes/rest_timer.hpp"
#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <functional>

using namespace hermes::gym;
using hermes::GymStore;
using hermes::SetKind;
using hermes::Sport;

namespace {

/// A Thursday; its week starts on Monday the 21st.
QDateTime noon() { return QDateTime(QDate(2026, 12, 24), QTime(12, 0)); }

/// Stands in for a run's page.
class SessionPage : public Page {
    Q_OBJECT
public:
    explicit SessionPage(QQuickItem* parent) : Page(parent) { new hermes::ui::Text("A run", hermes::ui::type::text(17), Qt::white, column()); }

signals:
    void changed();

protected:
    double lay(double) override { return 20; }
};

HistoryEntry run(const QString& day, double meters, std::int64_t minutes, const QString& name = "Run") {
    return {.day = day,
            .meters = meters,
            .activeMs = minutes * 60'000,
            .detail = name,
            .right = QString::number(meters / 1000, 'f', 2) + " km",
            .rightDetail = QString::number(minutes) + ":00",
            .open = [](QQuickItem* parent) { return new SessionPage(parent); }};
}

struct Gym {
    QTemporaryDir dir;
    GymStore store{dir.filePath("gym.db")};
    HistoryEntries runs;
    HistoryScreen history{store, [this] { return runs; }};
    Gym() {
        history.setClock(noon);
        history.setSize(QSizeF(390, 760));
    }
    ~Gym() { useUnit(store, Unit::Kilograms); }
    /// So many sets of 80 kg × 10, the first and the last that many minutes apart.
    void train(const QString& day, int sets, int minutes, std::int64_t exercise = 1) {
        const std::int64_t start = QDateTime(QDate::fromString(day, Qt::ISODate), QTime(10, 0)).toMSecsSinceEpoch();
        for (int i = 1; i <= sets; ++i) store.save(day, exercise, i, {80'000, 10}, start + (i == sets ? minutes * 60'000 : 0));
    }
    HistoryPage* list() { return qobject_cast<HistoryPage*>(history.page()); }
    QStringList texts() { return history.page()->texts(); }
    hermes::ui::ScrollView* view() { return history.page()->findChild<hermes::ui::ScrollView*>(QString(), Qt::FindDirectChildrenOnly); }
};

}  // namespace

TEST_CASE("the bars and the total count time, sets or kilometres") {
    Gym gym;
    gym.train("2026-12-22", 4, 50);
    gym.train("2026-12-20", 3, 40);
    gym.train("2026-12-16", 5, 60);
    gym.runs = {run("2026-12-23", 7'210, 39), run("2026-12-18", 5'180, 30), run("2026-12-15", 10'000, 55)};
    gym.history.rebuild();
    // The same as the last bar.
    CHECK(gym.list()->head().mid(0, 3) == QStringList{"History", "1 h 29 min", "this week"});
    // The week from the 21st: 39 + 50; the one before: 40 + 30 + 60 + 55.
    CHECK(gym.list()->head().contains("1:29"));
    CHECK(gym.list()->head().contains("3:05"));
    CHECK(gym.list()->head().contains("Now"));
    CHECK(gym.list()->head().contains("2 Nov"));

    gym.history.page()->press("Gym");
    CHECK(gym.list()->head().contains("4 sets"));
    CHECK(gym.list()->head().contains("4"));
    CHECK(gym.list()->head().contains("8"));
    CHECK_FALSE(gym.texts().contains("Run"));

    gym.history.page()->press("Cardio");
    CHECK(gym.list()->head().contains("7.2 km"));
    CHECK(gym.list()->head().contains("7.2"));
    CHECK(gym.list()->head().contains("15.2"));
    CHECK(gym.texts().count("Run") == 3);
    CHECK_FALSE(gym.texts().contains("4 sets"));
}

TEST_CASE("weeks start on Monday, and a day lasts until four in the morning") {
    const auto day = [](int month, int date) { return QDate(2026, month, date); };
    CHECK(mondayOf(day(12, 21)) == day(12, 21));
    CHECK(mondayOf(day(12, 27)) == day(12, 21));
    CHECK(mondayOf(day(12, 28)) == day(12, 28));
    CHECK(weekText(day(12, 14), day(12, 24)) == "14 to 20 Dec");
    CHECK(weekText(day(11, 30), day(12, 24)) == "30 Nov to 6 Dec");
    CHECK(weekText(day(12, 21), day(12, 24)) == "this week");

    Gym gym;
    gym.train("2026-12-27", 3, 30);
    gym.history.setClock([] { return QDateTime(QDate(2026, 12, 28), QTime(3, 59)); });
    gym.list()->selectWeek(0);
    CHECK(gym.list()->head().contains("30 min"));
    CHECK(gym.texts().contains("Today"));
    gym.history.setClock([] { return QDateTime(QDate(2026, 12, 28), QTime(4, 0)); });
    gym.list()->selectWeek(0);
    CHECK(gym.list()->head().contains("Nothing"));
    CHECK(gym.texts().contains("Yesterday"));
}

TEST_CASE("warm-ups count towards nothing, and sets without a time still count as a session") {
    Gym gym;
    gym.store.save("2026-12-23", 1, 1, {40'000, 10, {}, SetKind::WarmUp});
    gym.store.save("2026-12-23", 1, 2, {80'000, 8});
    gym.store.save("2026-12-23", 1, 3, {60'000, 10, {}, SetKind::Drop});
    gym.store.save("2026-12-22", 1, 1, {40'000, 10, {}, SetKind::WarmUp});
    gym.history.rebuild();
    CHECK(gym.list()->head().contains("2 sessions"));
    CHECK(gym.texts().contains("2 sets"));
    CHECK(gym.texts().contains("1,240 kg"));
    CHECK(gym.texts().contains("Warm-up"));
    gym.history.page()->press("Gym");
    CHECK(gym.list()->head().contains("2 sets"));
}

TEST_CASE("a tapped week says its total, and the list goes there") {
    Gym gym;
    for (int i = 0; i < 40; ++i) gym.runs.push_back(run(QDate(2026, 12, 24).addDays(-i).toString(Qt::ISODate), 5'000, 30, QString("Run %1").arg(i)));
    gym.history.rebuild();
    CHECK_FALSE(gym.texts().contains("Run 39"));
    // The week of the 30th of November: seven runs, the newest on the 6th of December.
    gym.history.page()->press("30");
    CHECK(gym.list()->head().contains("3 h 30 min"));
    CHECK(gym.list()->head().contains("30 Nov to 6 Dec"));
    QElapsedTimer waited;
    waited.start();
    while (gym.view()->offset() < 18 * 76 && waited.elapsed() < 3000) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    CHECK(gym.texts().contains("Run 18"));
    gym.history.page()->press("30");
    CHECK(gym.list()->head().contains("this week"));
}

TEST_CASE("sessions stand under their month with their own title or what was done") {
    Gym gym;
    gym.train("2026-12-22", 2, 20, 1);
    gym.train("2026-12-22", 2, 20, 2);
    // In no workout any more.
    const std::int64_t workout = gym.store.workouts().front().id;
    for (const char* name : {"Barbell Curl", "Dumbbell Curl"}) {
        const std::int64_t gone = gym.store.addExercise(workout, name);
        gym.train("2026-12-21", 2, 20, gone);
        gym.store.remove(workout, gone);
    }
    gym.train("2026-11-30", 2, 20);
    gym.store.setDetails("2026-11-30", "Leg day with a rather long name that never ends", "");
    gym.runs = {run("2025-12-30", 5'000, 30, "Along the shore")};
    gym.history.rebuild();
    const QStringList texts = gym.texts();
    CHECK(texts.contains("My workout"));
    CHECK(texts.contains("Barbell Curl +1"));
    CHECK(texts.contains("Leg day with a rather long name that never ends"));
    CHECK(texts.contains("Along the shore"));
    CHECK(texts.contains("December"));
    CHECK(texts.contains("November"));
    CHECK(texts.contains("December 2025"));
}

TEST_CASE("an empty history says what will show up") {
    Gym gym;
    CHECK(gym.texts() == QStringList{"Workouts and runs you finish show up here."});
    CHECK(gym.list()->head() == QStringList{"History"});
    gym.train("2026-12-22", 2, 20);
    gym.history.rebuild();
    gym.history.page()->press("Cardio");
    CHECK(gym.texts() == QStringList{"Runs, rides and walks you finish show up here."});
    CHECK(gym.list()->head() == QStringList{"History"});
    gym.store.removeDay("2026-12-22");
    gym.runs = {run("2026-12-20", 5'000, 30)};
    gym.history.rebuild();
    CHECK(gym.list()->filter() == HistoryFilter::Cardio);
    gym.history.page()->press("Gym");
    CHECK(gym.texts() == QStringList{"Workouts you finish show up here."});
}

TEST_CASE("a change made in a session is in the list, which stays where it was") {
    Gym gym;
    for (int i = 0; i < 60; ++i) gym.runs.push_back(run(QDate(2026, 12, 24).addDays(-i).toString(Qt::ISODate), 5'000, 30, QString("Run %1").arg(i)));
    gym.history.rebuild();
    gym.view()->scrollTo(1500);
    gym.history.page()->press("Run 19");
    REQUIRE(gym.history.canGoBack());
    auto* page = qobject_cast<SessionPage*>(gym.history.page());
    REQUIRE(page);
    gym.runs[19].detail = "Renamed";
    emit page->changed();
    CHECK(gym.history.canGoBack());
    gym.history.goBack();
    CHECK(gym.view()->offset() == 1500);
    CHECK(gym.texts().contains("Renamed"));
    // Taken back after the page has gone.
    gym.runs[19].detail = "Run 19";
    emit page->changed();
    CHECK(gym.texts().contains("Run 19"));
    CHECK(gym.view()->offset() == 1500);
}

TEST_CASE("a deleted day leaves the list and comes back with undo") {
    QQuickWindow window;
    Gym gym;
    gym.train("2026-12-22", 4, 50);
    gym.train("2026-12-20", 3, 40);
    gym.history.setParentItem(window.contentItem());
    gym.history.rebuild();
    gym.history.page()->press("4 sets");
    REQUIRE(gym.history.canGoBack());
    gym.history.page()->press("Edit");
    gym.history.page()->press("Delete session");
    CHECK_FALSE(gym.history.canGoBack());
    CHECK_FALSE(gym.texts().contains("4 sets"));
    CHECK(gym.texts().contains("3 sets"));
    REQUIRE(takeUndo());
    CHECK(gym.texts().contains("4 sets"));
    CHECK(gym.list()->head().contains("50 min"));
    gym.history.setParentItem(nullptr);
}

TEST_CASE("weights in the list and the records follow the unit") {
    Gym gym;
    gym.store.save("2026-12-23", 1, 1, {100'000, 10});
    useUnit(gym.store, Unit::Pounds);
    gym.history.rebuild();
    CHECK(gym.texts().contains("2,205 lb"));
    gym.history.showRecords();
    CHECK(gym.texts().contains("220.5 lb \u00d7 10"));
}

TEST_CASE("six hundred sessions open at once and scroll with few rows") {
    Gym gym;
    const QDate last(2026, 12, 24);
    for (int i = 0; i < 300; ++i)
        for (int exercise = 1; exercise <= 5; ++exercise) gym.train(last.addDays(-2 * i).toString(Qt::ISODate), 4, 55, exercise);
    for (int i = 0; i < 300; ++i) gym.runs.push_back(run(last.addDays(-2 * i - 1).toString(Qt::ISODate), 5'000 + i, 30));
    QElapsedTimer time;
    time.start();
    gym.history.rebuild();
    const auto opened = time.elapsed();
    qInfo("opened in %lld ms", static_cast<long long>(opened));
    CHECK(opened < 1000);
    CHECK(gym.list()->made() < 30);
    const double end = gym.view()->maxOffset();
    CHECK(end > 600 * 76 - 760);
    qint64 worst = 0;
    for (double y = 0; y < end; y += 90) {
        time.restart();
        gym.view()->scrollTo(y);
        worst = std::max(worst, time.nsecsElapsed());
    }
    qInfo("worst step %.2f ms", static_cast<double>(worst) / 1e6);
    CHECK(worst < 100'000'000);
    CHECK(gym.list()->made() < 40);
    gym.view()->scrollTo(end);
    CHECK(gym.texts().contains("5.30 km"));
    CHECK_FALSE(gym.texts().contains("Today"));
}

TEST_CASE("records name the best of every sport and exercise and lead to where they come from") {
    Gym gym;
    gym.history.showRecords();
    CHECK(gym.texts() == QStringList{"Records", "Your best runs and lifts show up here."});
    gym.history.goBack();

    gym.store.save("2026-12-01", 1, 1, {100'000, 5}, 1);
    gym.store.save("2026-12-08", 1, 1, {105'000, 3}, 2);
    gym.store.save("2026-12-15", 1, 1, {60'000, 12}, 3);
    const std::int64_t pull = gym.store.exercise("Pull Up");
    REQUIRE(pull);
    gym.store.save("2026-12-15", pull, 1, {{}, 14}, 4);
    gym.history.setCardioRecords([] {
        CardioRecords all;
        all.list.push_back({Sport::Ride, "Farthest", "80.2 km", "2026-06-01", {}});
        all.list.push_back({Sport::Run, "5 km", "24:31", "2026-12-23", [](const QString&, QQuickItem* parent) { return new SessionPage(parent); }});
        return all;
    });
    gym.history.showRecords();
    const QStringList texts = gym.texts();
    CHECK(texts.indexOf("Running") < texts.indexOf("Cycling"));
    CHECK(texts.contains("24:31"));
    CHECK(texts.contains("Yesterday"));
    CHECK(texts.contains("105 kg \u00d7 3"));
    CHECK(texts.contains("14 reps"));
    CHECK_FALSE(texts.contains("Hiking"));
    gym.history.page()->press("5 km");
    CHECK(gym.texts().contains("A run"));
    gym.history.goBack();
    CHECK(gym.texts().contains("Records"));

    gym.history.page()->press("Barbell Squat");
    CHECK(gym.texts().contains("Heaviest set"));
    CHECK(gym.texts().contains("Most reps"));
    CHECK(gym.texts().contains("Best of each session"));
    CHECK(gym.texts().contains("Last sessions"));
    CHECK(gym.texts().contains("100 kg \u00d7 5"));
    gym.history.page()->press("Heaviest set");
    REQUIRE(gym.history.canGoBack());
    gym.history.goBack();
    CHECK(gym.texts().contains("Last sessions"));
    gym.history.goBack();
    gym.history.goBack();
    CHECK_FALSE(gym.history.canGoBack());
}

TEST_CASE("large text cuts nothing and covers nothing in the history") {
    atEveryScale([](double scale, const QSizeF& size) {
        QQuickWindow window;
        Gym gym;
        gym.history.setParentItem(window.contentItem());
        gym.runs = {run("2026-12-23", 12'340, 98, "Morning run by the long water"), run("2026-12-20", 104'300, 226, "Ride")};
        for (const char* day : {"2026-12-01", "2026-12-08", "2026-12-15", "2026-12-22"}) gym.train(day, 5, 192, 2);
        gym.train("2026-12-22", 4, 70, 3);
        gym.history.setSize(size);
        gym.history.setClock(noon);
        const auto look = [&](const char* name) {
            INFO(name << " at " << scale << " on " << size.width());
            // An elided title is as it was at the usual size.
            QStringList wrong = clashes(gym.history.page());
            if (scale <= 1) wrong.removeIf([](const QString& each) { return each.startsWith(QStringLiteral("cut")); });
            CHECK(wrong.join("; ").toStdString() == "");
            gym.history.page()->setOpacity(1);
            if (scale == 1) CHECK(Reader(window).wrong().join("; ").toStdString() == "");
        };
        look("list");
        gym.history.page()->press("Gym");
        look("gym");
        gym.history.page()->press("Records");
        look("records");
        gym.history.showExercise(2);
        look("exercise");
        gym.history.showDay("2026-12-22");
        look("day");
        gym.history.page()->press("Edit");
        look("edit");
    });
}

TEST_CASE("the history can be read by ear") {
    QQuickWindow window;
    Gym gym;
    gym.history.setParentItem(window.contentItem());
    for (int day = 1; day <= 24; ++day) gym.train(QStringLiteral("2026-12-%1").arg(day, 2, 10, QLatin1Char('0')), 3, 40, 2);
    gym.history.rebuild();
    const Reader reader(window);
    CHECK(reader.names().first() == "History");
    CHECK(reader.find("History")->role() == QAccessible::Heading);
    CHECK(reader.find("All")->state().selected);
    REQUIRE(reader.act("Gym"));
    CHECK(gym.list()->filter() == HistoryFilter::Gym);
    CHECK(reader.find("Gym")->state().selected);

    // The list goes on under a reader's hand, and what it reaches comes into view.
    QAccessibleInterface* last = nullptr;
    for (QAccessibleInterface* each : reader.all())
        if (each->text(QAccessible::Name).contains("Bench") || each->role() == QAccessible::Button) last = each;
    REQUIRE(last);
    last->actionInterface()->doAction(QAccessibleActionInterface::showOnScreenAction());
    CHECK(gym.view()->offset() > 0);
    const double before = gym.view()->offset();
    last->parent()->actionInterface()->doAction(QAccessibleActionInterface::increaseAction());
    CHECK(gym.view()->offset() > before);

    gym.history.showExercise(2);
    gym.history.page()->setOpacity(1);
    CHECK_FALSE(reader.find("All"));
    CHECK(reader.names().filter("From ").filter(" at most").size() == 1);
}

TEST_CASE("many exercises stand under their body part") {
    Gym gym;
    int number = 0;
    for (const auto& each : hermes::exerciseLibrary()) {
        if (++number % 12) continue;
        const auto id = gym.store.addExercise(1, QString::fromUtf8(each.name.data(), static_cast<qsizetype>(each.name.size())));
        gym.store.save("2026-12-01", id, 1, {20'000, 10, 30});
    }
    gym.store.save("2026-12-01", gym.store.addExercise(1, "Carrying my own sister upstairs again and again"), 1, {50'000, 3});
    gym.history.showRecords();
    CHECK(gym.texts().contains("Chest"));
    CHECK(gym.texts().contains("Legs"));
    CHECK(gym.texts().contains("Your own"));
}

TEST_CASE("the settings hold at once") {
    Gym gym;
    hermes::RestTimer rest(gym.store);
    SettingsPage page(gym.store, rest, "Off", nullptr);
    page.setSize(QSizeF(390, 760));
    CHECK_FALSE(page.texts().contains("Friends"));

    page.press("lb");
    CHECK(unit() == Unit::Pounds);
    page.press("kg");
    CHECK(unit() == Unit::Kilograms);

    CHECK(gym.store.setting("auto_pause", 1) == 1);
    page.press("Pause automatically");
    CHECK(gym.store.setting("auto_pause", 1) == 0);
    SettingsPage again(gym.store, rest, "Off", nullptr);
    again.setSize(QSizeF(390, 760));
    again.press("Pause automatically");
    CHECK(gym.store.setting("auto_pause", 0) == 1);

    int imports = 0;
    int exports = 0;
    QObject::connect(&page, &SettingsPage::importRuns, [&] { ++imports; });
    QObject::connect(&page, &SettingsPage::exportAll, [&] { ++exports; });
    page.press("Import runs");
    page.press("Export everything");
    CHECK(imports == 1);
    CHECK(exports == 1);
    CHECK(page.texts().contains("The file shows where you live"));
    page.setNotice("3 runs added\n1 was here already");
    CHECK(page.texts().contains("3 runs added"));
    CHECK(page.texts().contains("1 was here already"));
    page.setNotice("Exported");
    CHECK_FALSE(page.texts().contains("3 runs added"));
}

TEST_CASE("showing where routes start takes a second tap") {
    Gym gym;
    hermes::RestTimer rest(gym.store);
    SettingsPage page(gym.store, rest, "Active", nullptr);
    page.setSize(QSizeF(390, 760));
    bool all = false;
    int cut = 200;
    page.setSharing({[&] { return all; }, [&](bool on) { all = on; }, [&] { return cut; }, [&](int meters) { cut = meters; }});
    CHECK(page.texts().contains("So friends do not see where you live."));
    page.press("Share every session");
    CHECK(all);
    page.press("1 km");
    CHECK(cut == 1000);
    page.press("Off");
    CHECK(cut == 1000);
    CHECK_FALSE(page.texts().contains("So friends do not see where you live."));
    // Another choice in between takes the first tap back.
    page.press("500 m");
    CHECK(cut == 500);
    page.press("Off");
    CHECK(cut == 500);
    page.press("Off");
    CHECK(cut == 0);
}

namespace {
void shoot(QQuickItem* item, const QSizeF& size, const QString& name, double scrolled = 0, const std::function<void()>& open = {}) {
    static QQuickWindow window;
    window.setTitle(qEnvironmentVariable("HERMES_TITLE"));
    window.setColor(hermes::ui::colors::Ground);
    if (!window.isVisible()) window.resize(900, 764);
    window.show();
    item->setParentItem(window.contentItem());
    item->setSize(size);
    if (open) open();
    const auto settle = [] {
        QElapsedTimer time;
        time.start();
        while (time.elapsed() < 700) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    };
    settle();
    Page* page = qobject_cast<Page*>(item);
    if (auto* history = qobject_cast<HistoryScreen*>(item)) page = history->page();
    page->findChild<hermes::ui::ScrollView*>(QString(), Qt::FindDirectChildrenOnly)->scrollTo(scrolled);
    settle();
    const QImage all = window.grabWindow();
    const double ratio = all.width() / static_cast<double>(window.width());
    all.copy(QRectF(QPointF(), size * ratio).toRect()).save(qEnvironmentVariable("HERMES_SHOTS") + "/" + name + ".png");
    item->setParentItem(nullptr);
}

/// A thumb like those of the runs.
QImage loop() {
    QImage image(156, 156, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(hermes::ui::colors::AccentMark, 9));
    painter.drawEllipse(36, 44, 84, 66);
    return image;
}
}  // namespace

TEST_CASE("pictures of the pages", "[.shot]") {
    hermes::ui::type::loadFonts();
    Gym gym;
    const QDate last(2026, 12, 24);
    for (int i = 0; i < 40; ++i) {
        const QString day = last.addDays(-3 * i).toString(Qt::ISODate);
        for (int exercise = 1; exercise <= 6; ++exercise)
            for (int set = 1; set <= 4; ++set)
                gym.store.save(day, exercise, set, {40'000 + exercise * 10'000 - i * 500 - (i % 3) * 1'500, 10 - set}, QDateTime(last.addDays(-3 * i), QTime(10, 0)).toMSecsSinceEpoch() + exercise * 600'000);
        gym.runs.push_back(run(last.addDays(-3 * i - 1).toString(Qt::ISODate), 5'000 + 700 * (i % 5), 30 + i % 7));
        gym.runs.back().picture = loop();
    }
    int number = 0;
    for (const auto& each : hermes::exerciseLibrary()) {
        if (++number % 12) continue;
        const auto id = gym.store.addExercise(1, QString::fromUtf8(each.name.data(), static_cast<qsizetype>(each.name.size())));
        gym.store.save("2026-12-01", id, 1, {20'000, 10});
    }
    gym.store.setDetails("2026-12-21", "Heavy legs with the whole group before Christmas dinner", "");
    gym.history.setCardioRecords([] {
        const auto open = [](const QString&, QQuickItem* parent) { return new SessionPage(parent); };
        CardioRecords all{{{Sport::Run, "1 km", "4:21", "2026-12-20", open}, {Sport::Run, "5 km", "24:31", "2026-12-20", open},
                           {Sport::Run, "Half marathon", "1:58:12", "2026-06-07", open}, {Sport::Run, "Farthest", "21.4 km", "2026-06-07", open},
                           {Sport::Ride, "Farthest", "80.2 km", "2025-08-01", open}}, false};
        return all;
    });
    gym.history.rebuild();
    const QSizeF phone(390, 764);
    const QSizeF small(320, 560);
    shoot(&gym.history, phone, "history");
    shoot(&gym.history, small, "history-small", 700);
    shoot(&gym.history, QSizeF(900, 700), "history-wide", 300, [&] { gym.list()->selectWeek(3); });
    shoot(&gym.history, small, "history-cardio", 0, [&] { gym.list()->setFilter(HistoryFilter::Cardio); });
    const auto records = [&] { gym.history.showRecords(); };
    const auto exercise = [&] { gym.history.showExercise(1); };
    shoot(&gym.history, phone, "records", 0, records);
    shoot(&gym.history, small, "records-gym", 560, records);
    shoot(&gym.history, phone, "exercise", 0, exercise);
    shoot(&gym.history, small, "exercise-small", 330, exercise);

    gym.store.removeWorkout(gym.store.addWorkout("Push"));
    hermes::RestTimer rest(gym.store);
    SettingsPage page(gym.store, rest, "Active", nullptr);
    int cut = 200;
    page.setSharing({[] { return true; }, [](bool) {}, [&] { return cut; }, [&](int meters) { cut = meters; }});
    page.setNotice("12 runs added, 3 were here already.\nbroken.gpx: this is no GPX file");
    shoot(&page, phone, "settings");
    shoot(&page, phone, "settings-2", 560);
    shoot(&page, small, "settings-small", 640, [&] { page.press("Off"); });
    shoot(&page, small, "settings-end", 5000);
}

#include "history_test.moc"
