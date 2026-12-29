// SPDX-License-Identifier: AGPL-3.0-or-later
#include "look.hpp"
#include "voice.hpp"

#include "hermes/history/history_page.hpp"
#include "hermes/run/chart.hpp"
#include "hermes/run/edit_page.hpp"
#include "hermes/run/events.hpp"
#include "hermes/run/format.hpp"
#include "hermes/run/hold_button.hpp"
#include "hermes/run/records.hpp"
#include "hermes/run/run_page.hpp"
#include "hermes/run/run_screen.hpp"

#include "hermes/gym/parts.hpp"
#include "hermes/gym/undo_bar.hpp"
#include "hermes/ui/controls/text_area.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/theme/theme.hpp"

#include "hermes/fix_store.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/recorder.hpp"
#include "hermes/replay_source.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using namespace hermes;
using namespace hermes::run;

namespace {
struct Setup {
    QTemporaryDir dir;
    FixStore store{dir.filePath("proof.db")};
    ReplaySource source{syntheticTrack(5, 20), 1};
    Recorder recorder{store, source};
};

bool waitFor(const auto& done, int ms = 5000) {
    QElapsedTimer clock;
    for (clock.start(); !done() && clock.elapsed() < ms;) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return done();
}

/// A finished run through the synthetic loop, 3 m a second.
Recording ran(FixStore& store, std::int64_t startMs, std::size_t seconds) {
    const std::int64_t id = store.begin(startMs);
    std::vector<Fix> track = syntheticTrack(10'000, 1000);
    track.resize(seconds);
    for (const Fix& fix : track) store.append(id, fix);
    store.finish(id);
    return store.recording(id).value_or(Recording{id, startMs});
}

/// Straight along the equator at this speed, up and down one long hill.
std::vector<Fix> hilly(std::int64_t startMs, std::size_t seconds, double speed) {
    std::vector<Fix> track;
    for (std::size_t i = 0; i < seconds; ++i)
        track.push_back({.timeMs = startMs + static_cast<std::int64_t>(i) * 1000,
                         .lat = 0,
                         .lon = 0.5 + speed * static_cast<double>(i) / 111'195,
                         .accuracy = 5,
                         .altitude = 100 * std::sin(std::numbers::pi * static_cast<double>(i) / static_cast<double>(seconds))});
    return track;
}

Recording kept(FixStore& store, Sport sport, std::int64_t startMs, std::size_t seconds, double speed, const QString& title = {}) {
    return *store.recording(store.add({.startMs = startMs, .sport = sport, .title = title}, hilly(startMs, seconds, speed)));
}

struct Shown {
    QTemporaryDir dir;
    FixStore store{dir.filePath("proof.db")};
    QQuickWindow window;
    RunPage* page = nullptr;
    void open(const Recording& run) {
        window.resize(390, 780);
        page = new RunPage(store, run, "History", window.contentItem());
        page->setSize(QSizeF(390, 780));
    }
};
}  // namespace

TEST_CASE("refused location is explained and leads to the settings") {
    Setup s;
    s.source.refuseWith(LocationState::Denied);
    RunScreen screen(s.store, s.recorder);
    s.recorder.start();
    CHECK(screen.message() == "Location is off for Hermes");
    CHECK(screen.primary() == "Open settings");
}

TEST_CASE("approximate location is not enough and says so") {
    Setup s;
    s.source.refuseWith(LocationState::Approximate);
    RunScreen screen(s.store, s.recorder);
    s.recorder.start();
    CHECK(screen.message() == "Hermes needs precise location to draw your route");
    CHECK(screen.primary() == "Open settings");
}

TEST_CASE("location switched off during a recording is said without ending it") {
    Setup s;
    RunScreen screen(s.store, s.recorder);
    s.recorder.start();
    CHECK(screen.message().isEmpty());
    CHECK(screen.primary() == "Pause");
    s.source.setState(LocationState::ServicesOff);
    CHECK(screen.badge() == "Location is switched off on this phone");
    CHECK(s.recorder.active());
    s.source.setState(LocationState::Recording);
    CHECK(screen.message().isEmpty());
}

TEST_CASE("a recording left open is offered again") {
    Setup s;
    s.store.begin(0);
    RunScreen screen(s.store, s.recorder);
    CHECK(screen.message().startsWith("A run was cut off"));
    s.recorder.finish();
    CHECK(screen.primary() == "Start run");
}

TEST_CASE("a cut-off recording shows what was saved, and Start clears it") {
    Setup s;
    const auto cut = s.store.begin(0);
    for (const Fix& fix : syntheticTrack(5, 1000)) s.store.append(cut, fix);
    Recorder recorder(s.store, s.source);
    CHECK(recorder.report().fixes == 5);
    recorder.finish();
    recorder.start();
    CHECK(recorder.report().fixes == 0);
}

TEST_CASE("Finish is only offered when there is something to finish") {
    Setup s;
    s.source.refuseWith(LocationState::Denied);
    RunScreen screen(s.store, s.recorder);
    s.recorder.start();
    CHECK_FALSE(screen.offersFinish());
    s.source.refuseWith(LocationState::Recording);
    s.recorder.start();
    CHECK(screen.offersFinish());
}

TEST_CASE("after a refusal the same recording can go on once location is allowed") {
    Setup s;
    s.store.begin(0);
    RunScreen screen(s.store, s.recorder);
    s.source.refuseWith(LocationState::Denied);
    s.recorder.resume();
    CHECK(screen.message() == "Location is off for Hermes");
    s.source.refuseWith(LocationState::Recording);
    s.recorder.start();
    CHECK(screen.message().isEmpty());
    s.recorder.finish();
    CHECK_FALSE(s.store.unfinished().has_value());
}

TEST_CASE("times, distances and paces read as runners write them") {
    CHECK(progressText({.meters = 2419, .durationMs = 999'000, .movingMs = 754'000}) == "12:34, 2.41 km");
    CHECK(timeText(3'605'000) == "1:00:05");
    CHECK(paceText(5000, 1'635'000) == "5:27");
    CHECK(paceText(20, 60'000) == "–");
}

TEST_CASE("a run is told ahead of or behind another at the same distance") {
    std::vector<Fix> track = syntheticTrack(10'000, 1000);
    const Course before = course(track);
    const auto told = [&](double meters, std::int64_t ms) { return *against({.meters = meters, .movingMs = ms}, before, "Sun"); };
    const std::int64_t then = *timeAt(before, 1500);
    CHECK(told(1500, then - 12'000).value == "0:12");
    CHECK(told(1500, then - 12'000).name == "Ahead of Sun");
    CHECK(told(1500, then + 65'000).value == "1:05");
    CHECK(told(1500, then + 65'000).name == "Behind Sun");
    CHECK(told(1500, then).name == "Level with Sun");
    CHECK_FALSE(against({.meters = 90'000, .movingMs = 1}, before, "Sun").has_value());
    CHECK_FALSE(against({.meters = 20, .movingMs = 1}, before, "Sun").has_value());
}

TEST_CASE("pausing stops the numbers and finishing opens the run") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    ReplaySource source(syntheticTrack(400, 1000), 200);
    Recorder recorder(store, source);
    RunScreen screen(store, recorder);
    screen.setSize(QSizeF(390, 780));
    bool whole = false;
    QObject::connect(&screen, &RunScreen::immersed, [&](bool on) { whole = on; });
    screen.press();
    CHECK(whole);
    REQUIRE(waitFor([&] { return recorder.report().meters > 100; }));
    screen.press();
    CHECK(screen.badge() == "Paused");
    CHECK(screen.primary() == "Resume");
    const double meters = recorder.report().meters;
    const auto points = recorder.report().fixes;
    REQUIRE(waitFor([&] { return recorder.report().fixes > points + 10; }));
    CHECK(recorder.report().meters == meters);
    CHECK(screen.facts().front() == kmText(meters));
    screen.finish();
    CHECK_FALSE(whole);
    REQUIRE(screen.page());
    CHECK(screen.page()->texts().contains(kmText(meters)));
    screen.goBack();
    CHECK_FALSE(screen.canGoBack());
    CHECK(screen.primary() == "Start run");
    CHECK(screen.facts().contains(kmText(meters)));
}

TEST_CASE("only a long press finishes") {
    QQuickWindow window;
    window.resize(300, 100);
    HoldButton button("Hold to finish", window.contentItem());
    button.setSize(QSizeF(300, 72));
    int done = 0;
    QObject::connect(&button, &HoldButton::done, [&] { ++done; });
    const auto send = [&](QEvent::Type type, Qt::MouseButtons held) {
        QMouseEvent event(type, QPointF(50, 30), QPointF(50, 30), Qt::LeftButton, held, Qt::NoModifier);
        QCoreApplication::sendEvent(&window, &event);
    };
    send(QEvent::MouseButtonPress, Qt::LeftButton);
    waitFor([] { return false; }, 200);
    send(QEvent::MouseButtonRelease, Qt::NoButton);
    waitFor([] { return false; }, 1000);
    CHECK(done == 0);
    send(QEvent::MouseButtonPress, Qt::LeftButton);
    CHECK(waitFor([&] { return done == 1; }, 3000));
    send(QEvent::MouseButtonRelease, Qt::NoButton);
}

TEST_CASE("the history lists runs among the gym days, opens one and forgets a deleted one") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    GymStore gym(dir.filePath("gym.db"));
    const std::int64_t now = QDateTime::currentMSecsSinceEpoch();
    const Recording run = ran(store, now, 1200);
    gym.save(gymDay(QDateTime::currentDateTime().addDays(-3)), 1, 1, {80'000, 8});
    gym::HistoryScreen history(gym, [&store] { return historyEntries(store); });
    history.setSize(QSizeF(390, 780));
    const QStringList texts = history.page()->texts();
    const QString km = kmText(course(store.fixes(run.id)).total.meters) + " km";
    CHECK(texts.contains(km));
    CHECK(texts.contains("1 set"));
    CHECK(texts.indexOf(km) < texts.lastIndexOf("1 set"));
    history.page()->press("Today");
    CHECK(history.canGoBack());
    CHECK(history.page()->texts().contains("Every kilometre"));
    history.page()->press("Delete run");
    CHECK_FALSE(history.canGoBack());
    CHECK_FALSE(history.page()->texts().contains(km));
    CHECK(store.finished().empty());
}

TEST_CASE("a run cut off says when that was") {
    Setup s;
    const std::int64_t now = QDateTime::currentMSecsSinceEpoch();
    const std::int64_t cut = s.store.begin(now);
    s.store.append(cut, Fix{.timeMs = now, .accuracy = 5});
    Recorder recorder(s.store, s.source);
    RunScreen screen(s.store, recorder);
    CHECK(screen.message() == "A run was cut off today, " + QDateTime::fromMSecsSinceEpoch(now).toString("HH:mm"));
    CHECK(screen.primary() == "Resume");
}

TEST_CASE("the start is about the sport last recorded, and changes with the choice") {
    Setup s;
    const std::int64_t now = QDateTime::currentMSecsSinceEpoch();
    kept(s.store, Sport::Run, now - 7'200'000, 1200, 3);
    kept(s.store, Sport::Ride, now - 3'600'000, 1200, 8);
    RunScreen screen(s.store, s.recorder);
    CHECK(screen.sport() == Sport::Ride);
    CHECK(screen.primary() == "Start ride");
    CHECK(screen.facts().contains("Km/h"));
    CHECK(screen.facts().contains("28.8"));
    CHECK_FALSE(screen.facts().contains("Per km"));
    screen.choose(Sport::Run);
    CHECK(screen.primary() == "Start run");
    CHECK(screen.facts().contains("5:33"));
    screen.choose(Sport::Hike);
    CHECK(screen.primary() == "Start hike");
    CHECK_FALSE(screen.facts().contains("28.8"));
}

TEST_CASE("what was chosen is what gets recorded, with auto-pause only on runs and rides that want it") {
    Setup s;
    RunScreen screen(s.store, s.recorder);
    const auto recorded = [&](Sport sport) {
        screen.choose(sport);
        screen.press();
        CHECK(screen.primary() == "Pause");
        const auto made = s.store.unfinished();
        REQUIRE(made);
        s.store.finish(*made);
        const Recording run = s.store.recording(*made).value();
        s.recorder.finish();
        screen.goBack();
        CHECK(run.sport == sport);
        return run.autoPause;
    };
    CHECK(recorded(Sport::Ride));
    CHECK_FALSE(recorded(Sport::Hike));
    screen.setAutoPause(false);
    CHECK_FALSE(recorded(Sport::Run));
}

TEST_CASE("a hike shows its climb instead of its pace") {
    Setup s;
    ReplaySource source(hilly(0, 600, 1.2), 5000);
    Recorder recorder(s.store, source);
    RunScreen screen(s.store, recorder);
    screen.choose(Sport::Hike);
    screen.press();
    CHECK(screen.facts().contains("Climb"));
    CHECK_FALSE(screen.facts().contains("Per km"));
    recorder.finish();
}

TEST_CASE("standing still is told from a pause by hand and stops the clock") {
    Setup s;
    std::vector<Fix> track = hilly(0, 60, 3);
    for (int i = 0; i < 60; ++i) {
        Fix still = track.back();
        still.timeMs += 1000;
        track.push_back(still);
    }
    ReplaySource source(track, 100);
    Recorder recorder(s.store, source);
    RunScreen screen(s.store, recorder);
    screen.press();
    REQUIRE(waitFor([&] { return recorder.standing(); }));
    CHECK(screen.badge() == "Paused until you move");
    CHECK(screen.primary() == "Pause");
    CHECK(screen.facts()[1] == timeText(recorder.report().movingMs));
    screen.press();
    CHECK(screen.badge() == "Paused");
    recorder.finish();
}

TEST_CASE("three long facts stay on a narrow phone") {
    Setup s;
    kept(s.store, Sport::Hike, QDateTime::currentMSecsSinceEpoch() - 40'000'000, 12'000, 1.2);
    RunScreen screen(s.store, s.recorder);
    screen.setSize(QSizeF(320, 640));
    double most = 0;
    std::vector<QQuickItem*> open{&screen};
    while (!open.empty()) {
        QQuickItem* item = open.back();
        open.pop_back();
        if (const auto* text = qobject_cast<ui::Text*>(item); text && screen.facts().contains(text->text()) && !text->text().isEmpty())
            most = std::max(most, text->mapToItem(&screen, QPointF(text->implicitWidth(), 0)).x());
        for (QQuickItem* child : item->childItems()) open.push_back(child);
    }
    CHECK(most > 200);
    CHECK(most <= 300.5);
}

TEST_CASE("large text cuts nothing and covers nothing around a run") {
    atEveryScale([](double scale, const QSizeF& size) {
        QQuickWindow window;
        const auto look = [&](const QQuickItem* item, const char* name) {
            INFO(name << " at " << scale << " on " << size.width());
            CHECK(clashes(item).join("; ").toStdString() == "");
            if (scale == 1) CHECK(Reader(window).wrong().join("; ").toStdString() == "");
        };
        QTemporaryDir dir;
        FixStore store(dir.filePath("proof.db"));
        const std::int64_t now = QDateTime::currentMSecsSinceEpoch();
        const Recording climbed = kept(store, Sport::Hike, now - 90'000'000, 9'000, 1.4, "Up the long hill and down again");
        kept(store, Sport::Run, now - 86'400'000, 4'200, 3);
        ReplaySource source(hilly(1000, 4000, 3), 2000);
        Recorder recorder(store, source);
        RunScreen screen(store, recorder);
        screen.setParentItem(window.contentItem());
        screen.setSize(size);
        look(&screen, "start");
        screen.choose(Sport::Hike);
        look(&screen, "hike");
        screen.choose(Sport::Ride);
        look(&screen, "nothing yet");
        screen.choose(Sport::Run);
        screen.press();
        REQUIRE(waitFor([&] { return recorder.report().meters > 1000; }));
        look(&screen, "live");
        screen.press();
        look(&screen, "paused");
        screen.finish();
        screen.setVisible(false);
        RunPage page(store, climbed, "History", window.contentItem());
        page.setSize(size);
        look(&page, "page");
        emit page.action();
        look(&page, "edit");
    });
}

TEST_CASE("a run can be recorded and read by ear") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    ReplaySource source(hilly(1000, 4000, 3), 2000);
    Recorder recorder(store, source);
    QQuickWindow window;
    RunScreen screen(store, recorder, window.contentItem());
    screen.setSize(QSizeF(390, 760));
    const Reader reader(window);
    CHECK(reader.find("Run")->role() == QAccessible::Heading);
    REQUIRE(reader.act("Start run"));
    REQUIRE(waitFor([&] { return recorder.report().meters > 2500; }));
    CHECK(reader.names().filter(QRegularExpression("^[0-9.]+ km$")).size() == 1);
    REQUIRE(reader.act("Pause"));
    CHECK(recorder.paused());
    REQUIRE(reader.act("Finish"));
    CHECK_FALSE(recorder.active());
    // The run's page lies over the start, which is out of reach.
    CHECK_FALSE(reader.find("Start run"));
    CHECK(reader.names().first() == "Back, Run");
    CHECK(reader.names().filter(QRegularExpression("^Pace from .* per km over .* km$")).size() == 1);
    CHECK(reader.names().filter(QRegularExpression("^Kilometre [12], [0-9:]+(, fastest)?$")).size() == 2);
    REQUIRE(reader.act("Back, Run"));
    CHECK(reader.find("Start run"));
}

TEST_CASE("speeds, heights and titles read as people write them") {
    CHECK(speedText(8000, 1'000'000) == "28.8");
    CHECK(speedText(20, 1000) == "–");
    CHECK(speedText(8000, 0) == "–");
    CHECK(rateText(Sport::Ride, 8000, 1'000'000) == "28.8");
    CHECK(rateText(Sport::Walk, 5000, 3'000'000) == "10:00");
    CHECK(heightText(1239.6) == "1,240 m");
    const std::int64_t sunday = QDateTime(QDate(2026, 12, 27), QTime(10, 0)).toMSecsSinceEpoch();
    CHECK(titleOf({.startMs = sunday}) == "Sunday run");
    CHECK(titleOf({.startMs = sunday, .sport = Sport::Hike, .title = "  "}) == "Sunday hike");
    CHECK(titleOf({.startMs = sunday, .title = "Round the lake"}) == "Round the lake");
    CHECK(breakable("a short one", 14) == "a short one");
    CHECK(breakable(QString(40, 'x'), 14).size() == 66);
}

TEST_CASE("a ride's page speaks of speed, a run's of pace, both of climb") {
    Shown s;
    s.open(kept(s.store, Sport::Ride, 1'000'000, 1500, 8));
    const QStringList ride = s.page->texts();
    for (const char* each : {"Km/h", "28.8", "Climb", "Every kilometre", "Delete ride"}) CHECK(ride.contains(each));
    CHECK_FALSE(ride.contains("Per km"));
    // The best time over one kilometre, and not once more among the splits.
    CHECK(ride.count("2:05") == 1);
    s.open(kept(s.store, Sport::Run, 9'000'000, 1500, 3));
    const QStringList run = s.page->texts();
    for (const char* each : {"Per km", "5:33", "Climb"}) CHECK(run.contains(each));
}

TEST_CASE("the chart reads the values under a finger") {
    Shown s;
    s.open(kept(s.store, Sport::Run, 1'000'000, 1500, 3));
    Chart* chart = s.page->chart();
    REQUIRE(chart);
    CHECK(s.page->texts().contains("Pace"));
    CHECK(s.page->texts().contains("Altitude in grey"));
    QString words;
    QObject::connect(chart, &Chart::reading, [&](double, const QString& said) { words = said; });
    chart->read(2250);
    CHECK(words.startsWith("2.25 km, 5:3"));
    CHECK(words.endsWith(" m"));
    CHECK(s.page->texts().contains(words));
    chart->read(1e9);
    CHECK(words.startsWith("4.49 km"));
    chart->read(-5);
    CHECK(words.startsWith("0.00 km"));
    chart->leave();
    CHECK(s.page->texts().contains("Altitude in grey"));
}

TEST_CASE("values between samples lie between them, and lines are drawn at round ones") {
    const std::vector<Sample> samples{{0, 10}, {100, 20}, {100, 30}, {200, 40}};
    CHECK(valueAt(samples, 50) == 15);
    CHECK(valueAt(samples, 150) == 35);
    CHECK(valueAt(samples, -1) == 10);
    CHECK(valueAt(samples, 999) == 40);
    CHECK_FALSE(valueAt({}, 1).has_value());
    CHECK(ticks(280, 385, {10, 15, 30, 60}, 3) == std::vector<double>{300, 330, 360});
    CHECK(ticks(1, 7200, {500, 1000, 2000, 5000}, 5) == std::vector<double>{2000, 4000, 6000});
    CHECK(ticks(0, 1e9, {1}, 3).empty());
}

TEST_CASE("the best of all runs is marked, per sport, once there is something to beat") {
    Shown s;
    const Recording slow = kept(s.store, Sport::Run, 1'000'000, 2000, 3);
    s.open(slow);
    CHECK(s.page->texts().contains("Best efforts"));
    CHECK_FALSE(s.page->texts().contains("Your best"));
    const Recording quick = kept(s.store, Sport::Run, 90'000'000, 500, 4);
    kept(s.store, Sport::Ride, 180'000'000, 2000, 9);
    s.open(quick);
    CHECK(waitFor([&] { return s.page->texts().count("Your best") == 1; }));
    s.open(slow);
    // Alone in having gone 5 km, and beaten over one.
    CHECK_FALSE(s.page->texts().contains("Your best"));

    bool known = false;
    whenKnown(s.store, s.page, [&] { known = true; });
    REQUIRE(waitFor([&] { return known; }));
    const Records run = records(s.store, Sport::Run);
    CHECK(run.complete);
    REQUIRE(run.fastest.size() == efforts().size());
    CHECK(run.fastest[0]->recording == quick.id);
    CHECK(std::abs(run.fastest[0]->value - 250'000) < 2000);
    CHECK(run.fastest[1]->recording == slow.id);
    CHECK_FALSE(run.fastest[2].has_value());
    CHECK(run.farthest->recording == slow.id);
    CHECK(run.longest->recording == slow.id);
    CHECK(run.mostClimb.has_value());
    CHECK(run.farthest->day == gymDay(QDateTime::fromMSecsSinceEpoch(slow.startMs)));
    CHECK_FALSE(records(s.store, Sport::Walk).farthest.has_value());
}

TEST_CASE("title, note and sport are edited on a page of their own and kept as they are typed") {
    Shown s;
    const std::int64_t sunday = QDateTime(QDate(2026, 12, 20), QTime(10, 0)).toMSecsSinceEpoch();
    const Recording run = kept(s.store, Sport::Run, sunday, 1500, 3);
    s.open(run);
    CHECK(s.page->texts().contains("Sunday run"));
    int changes = 0;
    QObject::connect(s.page, &RunPage::changed, [&] { ++changes; });
    s.page->openEdit();
    RunEditPage* edit = s.page->editing();
    REQUIRE(edit);
    CHECK(edit->title()->text() == "Sunday run");
    emit edit->title()->edited("  With   Alma ");
    edit->note()->setText("Windy\nand cold");
    CHECK(s.store.recording(run.id)->title == "With Alma");
    CHECK(s.store.recording(run.id)->note == "Windy\nand cold");
    emit edit->sport()->chosen(static_cast<int>(Sport::Walk));
    s.page->closeEdit();
    CHECK_FALSE(s.page->editing());
    CHECK(changes == 1);
    const QStringList texts = s.page->texts();
    for (const char* each : {"With Alma", "Windy", "and cold", "Delete walk"}) CHECK(texts.contains(each));

    s.page->openEdit();
    emit s.page->editing()->title()->edited("");
    CHECK(s.store.recording(run.id)->title.isEmpty());
    // The phone's back key leaves the edit page and nothing more.
    for (const auto type : {QEvent::KeyPress, QEvent::KeyRelease}) {
        QKeyEvent key(type, Qt::Key_Back, Qt::NoModifier);
        QCoreApplication::sendEvent(&s.window, &key);
    }
    CHECK_FALSE(s.page->editing());
    CHECK(s.page->texts().contains("Sunday walk"));
}

TEST_CASE("the plain title is never stored as one's own") {
    Shown s;
    const Recording run = kept(s.store, Sport::Run, QDateTime(QDate(2026, 12, 20), QTime(10, 0)).toMSecsSinceEpoch(), 300, 3);
    s.open(run);
    s.page->openEdit();
    emit s.page->editing()->title()->edited("Sunday run");
    emit s.page->editing()->sport()->chosen(static_cast<int>(Sport::Ride));
    CHECK(s.page->editing()->title()->text() == "Sunday ride");
    CHECK(s.store.recording(run.id)->title.isEmpty());
}

TEST_CASE("a deleted run comes back with undo, and whoever lists runs hears of both") {
    Shown s;
    const Recording run = kept(s.store, Sport::Run, 1'000'000, 1500, 3);
    s.open(run);
    int changes = 0, backs = 0;
    QObject context;
    QObject::connect(&events(), &Events::changed, &context, [&] { ++changes; });
    QObject::connect(s.page, &gym::Page::back, [&] { ++backs; });
    s.page->press("Delete run");
    CHECK(backs == 1);
    CHECK(changes == 1);
    CHECK(s.store.finished().empty());
    delete s.page;
    REQUIRE(gym::takeUndo());
    CHECK(changes == 2);
    CHECK(s.store.finished().size() == 1);
}

TEST_CASE("the page offers the file, and sharing only when there is a way to") {
    Shown s;
    const Recording run = kept(s.store, Sport::Run, 1'000'000, 300, 3);
    qint64 asked = 0;
    QObject context;
    QObject::connect(&events(), &Events::sendGpx, &context, [&](qint64 id) { asked = id; });
    s.open(run);
    s.page->press("Send as GPX");
    CHECK(asked == run.id);
    std::int64_t shared = 0;
    RunPage::setShareRowMaker([&](const Recording& each, QQuickItem* parent) {
        shared = each.id;
        return new QQuickItem(parent);
    });
    s.open(run);
    RunPage::setShareRowMaker({});
    CHECK(shared == run.id);
}

TEST_CASE("a run without a single metre still has a page") {
    Shown s;
    s.open({.id = s.store.add({.startMs = 5}, {}), .startMs = 5});
    CHECK(s.page->texts().contains("0.00"));
    CHECK_FALSE(s.page->texts().contains("Every kilometre"));
    CHECK(s.page->chart() == nullptr);
}

TEST_CASE("the history names a run by its own title and keeps its sport") {
    Shown s;
    kept(s.store, Sport::Ride, 1'000'000, 300, 8, "To the lake");
    kept(s.store, Sport::Hike, 90'000'000, 300, 1);
    const auto all = historyEntries(s.store);
    REQUIRE(all.size() == 2);
    CHECK(all[0].detail == "Hike");
    CHECK(all[0].sport == Sport::Hike);
    CHECK(all[1].detail == "To the lake");
    CHECK(all[1].meters > 2000);
    CHECK_FALSE(all[1].picture.isNull());
}

TEST_CASE("three hundred runs list and open at once", "[.speed]") {
    Shown s;
    for (int i = 0; i < 300; ++i) kept(s.store, i % 3 ? Sport::Run : Sport::Ride, 1'000'000'000LL + i * 86'400'000LL, 2400, 3 + i % 5 * 0.2);
    QElapsedTimer clock;
    const auto told = [&](const char* what) { WARN(what << " " << clock.restart() << " ms"); };
    clock.start();
    auto all = historyEntries(s.store);
    told("first list");
    s.open(*s.store.recording(1));
    told("first page");
    bool known = false;
    whenKnown(s.store, s.page, [&] { known = true; });
    REQUIRE(waitFor([&] { return known; }, 60'000));
    told("all read");
    all = historyEntries(s.store);
    told("list");
    all = historyEntries(s.store);
    told("list again");
    records(s.store, Sport::Run);
    told("records");
    s.open(*s.store.recording(1));
    told("page");
}

TEST_CASE("pictures of a page read with a finger and of its edit page", "[.shot]") {
    const QString folder = qEnvironmentVariable("HERMES_SHOTS");
    if (folder.isEmpty()) return;
    ui::type::loadFonts();
    Shown s;
    s.window.setColor(ui::colors::Ground);
    std::vector<Fix> track = hilly(1'000'000, 3000, 3);
    for (std::size_t i = 0; i < track.size(); ++i) track[i].lon += 0.0006 * std::sin(static_cast<double>(i) / 150);
    s.open(*s.store.recording(s.store.add({.startMs = 1'000'000, .note = "Windy and cold"}, track)));
    s.window.resize(390, 1200);
    s.page->setSize(QSizeF(390, 1200));
    s.window.setTitle("HermesShot");
    s.window.show();
    waitFor([] { return false; }, 4000);
    s.page->chart()->read(4200);
    waitFor([] { return false; }, 500);
    CHECK(s.window.grabWindow().save(folder + "/read.png"));
    // Put away and taken out again, the map is still there; put away for good, it goes without a graphics context.
    s.window.hide();
    s.window.releaseResources();
    waitFor([] { return false; }, 300);
    s.window.show();
    waitFor([] { return false; }, 1500);
    CHECK(s.window.grabWindow().save(folder + "/again.png"));
    s.page->openEdit();
    waitFor([] { return false; }, 300);
    CHECK(s.window.grabWindow().save(folder + "/edit.png"));
    s.window.hide();
    waitFor([] { return false; }, 300);
}
