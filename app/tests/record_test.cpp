// SPDX-License-Identifier: AGPL-3.0-or-later
#include "record_screen.hpp"

#include "hermes/fix_store.hpp"
#include "hermes/recorder.hpp"
#include "hermes/replay_source.hpp"

#include <QTemporaryDir>
#include <catch2/catch_test_macros.hpp>

using namespace hermes;
using hermes::proof::RecordScreen;

namespace {
struct Setup {
    QTemporaryDir dir;
    FixStore store{dir.filePath("proof.db")};
    ReplaySource source{syntheticTrack(5, 20), 1};
    Recorder recorder{store, source};
};
}  // namespace

TEST_CASE("refused location is explained and leads to the settings") {
    Setup s;
    s.source.refuseWith(LocationState::Denied);
    RecordScreen screen(s.recorder);
    s.recorder.start();
    CHECK(screen.title() == "Location is off for Hermes");
    CHECK(screen.offersSettings());
}

TEST_CASE("approximate location is not enough and says so") {
    Setup s;
    s.source.refuseWith(LocationState::Approximate);
    RecordScreen screen(s.recorder);
    s.recorder.start();
    CHECK(screen.title() == "Hermes needs precise location to draw your route");
    CHECK(screen.offersSettings());
}

TEST_CASE("location switched off during a recording is said without ending it") {
    Setup s;
    RecordScreen screen(s.recorder);
    s.recorder.start();
    CHECK(screen.title() == "Recording");
    CHECK_FALSE(screen.offersSettings());
    s.source.setState(LocationState::ServicesOff);
    CHECK(screen.title() == "Location is switched off on this phone");
    CHECK(s.recorder.active());
    s.source.setState(LocationState::Recording);
    CHECK(screen.title() == "Recording");
}

TEST_CASE("a recording left open is offered again") {
    Setup s;
    s.store.begin(0);
    RecordScreen screen(s.recorder);
    CHECK(screen.title() == "A recording was cut off");
    s.recorder.finish();
    CHECK(screen.title() == "Ready");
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
    RecordScreen screen(s.recorder);
    s.recorder.start();
    CHECK_FALSE(screen.offersFinish());
    s.source.refuseWith(LocationState::Recording);
    s.recorder.start();
    CHECK(screen.offersFinish());
}

TEST_CASE("after a refusal the same recording can go on once location is allowed") {
    Setup s;
    s.store.begin(0);
    RecordScreen screen(s.recorder);
    s.source.refuseWith(LocationState::Denied);
    s.recorder.resume();
    CHECK(screen.title() == "Location is off for Hermes");
    s.source.refuseWith(LocationState::Recording);
    s.recorder.start();
    CHECK(screen.title() == "Recording");
    s.recorder.finish();
    CHECK_FALSE(s.store.unfinished().has_value());
}

TEST_CASE("the notification says time and distance") {
    CHECK(hermes::proof::progressText({.meters = 2413, .durationMs = 754'000}) == "12:34, 2.41 km");
    CHECK(hermes::proof::progressText({.meters = 0, .durationMs = 3'605'000}) == "1:00:05, 0.00 km");
}
