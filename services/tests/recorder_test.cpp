// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/fix_store.hpp"
#include "hermes/recorder.hpp"
#include "hermes/replay_source.hpp"

#include <QDeadlineTimer>
#include <QCoreApplication>
#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

using namespace hermes;

namespace {
void waitForFixes(const Recorder& recorder, std::size_t count) {
    for (QDeadlineTimer limit(5000); recorder.report().fixes < count && !limit.hasExpired();)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    REQUIRE(recorder.report().fixes == count);
}
}  // namespace

TEST_CASE("switching location off does not end the recording") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    ReplaySource source(syntheticTrack(10, 20), 1);
    Recorder recorder(store, source);
    recorder.start();
    waitForFixes(recorder, 5);
    source.setState(LocationState::ServicesOff);
    CHECK(recorder.active());
    CHECK(recorder.state() == LocationState::ServicesOff);
    source.setState(LocationState::Recording);
    waitForFixes(recorder, 10);
    CHECK(recorder.active());
    CHECK(recorder.state() == LocationState::Recording);
    CHECK(store.fixes(*store.unfinished()).size() == 10);
}

TEST_CASE("a refused permission starts nothing") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    for (const LocationState refusal : {LocationState::Denied, LocationState::Approximate}) {
        ReplaySource source(syntheticTrack(5, 20), 1);
        source.refuseWith(refusal);
        Recorder recorder(store, source);
        recorder.start();
        CHECK_FALSE(recorder.active());
        CHECK(recorder.state() == refusal);
        CHECK_FALSE(store.unfinished().has_value());
    }
}

TEST_CASE("a recording cut off by a crash goes on, with the lost time as a gap") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    const std::int64_t id = store.begin(0);
    store.append(id, Fix{.timeMs = 1000, .accuracy = 5});

    ReplaySource source({Fix{.timeMs = 61'000, .accuracy = 5}}, 1);
    Recorder recorder(store, source);
    CHECK_FALSE(recorder.active());
    recorder.resume();
    waitForFixes(recorder, 2);
    CHECK(store.unfinished() == id);
    CHECK(recorder.report().longestGapMs == 60'000);
    recorder.finish();
    CHECK_FALSE(recorder.active());
    CHECK_FALSE(store.unfinished().has_value());
}

TEST_CASE("a second start does not open a second recording") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    ReplaySource source(syntheticTrack(5, 20), 1);
    Recorder recorder(store, source);
    recorder.start();
    const auto id = store.unfinished();
    recorder.start();
    CHECK(store.unfinished() == id);
    recorder.finish();
    CHECK_FALSE(store.unfinished().has_value());
}

TEST_CASE("a recording left open by a crash can be finished without going on") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    store.begin(0);
    ReplaySource source({}, 1);
    Recorder recorder(store, source);
    CHECK(recorder.interrupted());
    recorder.finish();
    CHECK_FALSE(recorder.interrupted());
    CHECK_FALSE(store.unfinished().has_value());
}

TEST_CASE("a pause stops the count, also across a crash, until it is ended") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    ReplaySource source(syntheticTrack(30, 1000), 100);
    double before = 0;
    {
        Recorder recorder(store, source);
        recorder.start();
        waitForFixes(recorder, 5);
        CHECK_FALSE(recorder.paused());
        recorder.pause();
        before = recorder.report().meters;
        CHECK(recorder.paused());
        waitForFixes(recorder, 12);
        CHECK(recorder.report().meters == before);
        source.stop();
    }
    Recorder recorder(store, source);
    recorder.resume();
    CHECK(recorder.paused());
    recorder.unpause();
    CHECK_FALSE(recorder.paused());
    waitForFixes(recorder, 20);
    CHECK(recorder.report().meters > before);
}

TEST_CASE("finishing keeps a run and drops one that never moved") {
    QTemporaryDir dir;
    FixStore store(dir.filePath("proof.db"));
    ReplaySource source(syntheticTrack(10, 1000), 100);
    Recorder recorder(store, source);
    recorder.start();
    CHECK_FALSE(recorder.finish().has_value());
    CHECK(store.finished().empty());
    ReplaySource moving(syntheticTrack(10, 1000), 100);
    Recorder second(store, moving);
    second.start();
    waitForFixes(second, 5);
    const auto id = second.finish();
    REQUIRE(id.has_value());
    CHECK(store.finished().front().id == *id);
}
