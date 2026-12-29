// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/recorder.hpp"

#include "hermes/fix_store.hpp"

#include <QDateTime>

namespace hermes {

Recorder::Recorder(FixStore& store, LocationSource& source) : store_(store), source_(source) {
    connect(&source_, &LocationSource::stateChanged, this, &Recorder::sourceChanged);
    connect(&source_, &LocationSource::fix, this, &Recorder::add);
    if (const auto cutOff = store_.unfinished()) load(*cutOff);
}

void Recorder::load(std::int64_t recording) {
    fixes_ = store_.fixes(recording);
    pauses_ = store_.pauses(recording);
    if (const auto kept = store_.recording(recording)) {
        sport_ = kept->sport;
        autoPause_ = kept->autoPause;
    }
    work();
}

void Recorder::prepare(Sport sport, bool autoPause) {
    nextSport_ = sport;
    nextAutoPause_ = autoPause;
    if (!recording_) sport_ = sport, autoPause_ = autoPause;
}

void Recorder::start() {
    if (!recording_) {
        sport_ = nextSport_;
        autoPause_ = nextAutoPause_;
        fixes_.clear();
        pauses_.clear();
        work();
    }
    source_.start();
}

void Recorder::resume() {
    if (recording_) return;
    recording_ = store_.unfinished();
    if (!recording_) return;
    load(*recording_);
    source_.start();
    emit changed();
}

std::optional<std::int64_t> Recorder::finish() {
    std::optional<std::int64_t> kept = recording_ ? recording_ : store_.unfinished();
    if (kept && course_.marks.size() < 2) {
        store_.remove(*kept);
        kept.reset();
    }
    if (kept) store_.finish(*kept);
    recording_.reset();
    source_.stop();
    emit changed();
    return kept;
}

void Recorder::pause() {
    if (!recording_ || paused()) return;
    // Counted in the source's own time, which need not be this device's.
    pauses_.push_back({.startMs = lastMs()});
    store_.beginPause(*recording_, lastMs());
    work();
    emit changed();
}

void Recorder::unpause() {
    if (!recording_ || !paused()) return;
    pauses_.back().endMs = lastMs();
    store_.endPause(*recording_, lastMs());
    work();
    emit changed();
}

bool Recorder::interrupted() const { return !recording_ && store_.unfinished().has_value(); }

void Recorder::sourceChanged(LocationState state) {
    if (state == LocationState::Recording && !recording_)
        recording_ = store_.begin(QDateTime::currentMSecsSinceEpoch(), sport_, autoPause_);
    emit changed();
}

void Recorder::add(const Fix& fix) {
    if (!recording_) return;
    store_.append(*recording_, fix);
    fixes_.push_back(fix);
    work();
    emit changed();
}

}  // namespace hermes
