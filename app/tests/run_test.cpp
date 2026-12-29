// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/history/history_page.hpp"
#include "hermes/run/format.hpp"
#include "hermes/run/hold_button.hpp"
#include "hermes/run/run_page.hpp"
#include "hermes/run/run_screen.hpp"

#include "hermes/fix_store.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/recorder.hpp"
#include "hermes/replay_source.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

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
    return {id, startMs};
}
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
    auto* remove = history.page()->findChild<HoldButton*>();
    if (!remove)
        for (QQuickItem* each : history.page()->childItems()) {
            std::vector<QQuickItem*> open{each};
            while (!open.empty() && !remove) {
                QQuickItem* item = open.back();
                open.pop_back();
                remove = qobject_cast<HoldButton*>(item);
                for (QQuickItem* child : item->childItems()) open.push_back(child);
            }
        }
    REQUIRE(remove);
    emit remove->done();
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
