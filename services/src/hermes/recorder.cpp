// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/recorder.hpp"

#include "hermes/fix_store.hpp"

#include <QDateTime>

namespace hermes {

Recorder::Recorder(FixStore& store, LocationSource& source) : store_(store), source_(source) {
    connect(&source_, &LocationSource::stateChanged, this, &Recorder::sourceChanged);
    connect(&source_, &LocationSource::fix, this, &Recorder::add);
    if (const auto cutOff = store_.unfinished()) fixes_ = store_.fixes(*cutOff);
}

void Recorder::start() {
    if (!recording_) fixes_.clear();
    source_.start();
}

void Recorder::resume() {
    if (recording_) return;
    recording_ = store_.unfinished();
    if (!recording_) return;
    fixes_ = store_.fixes(*recording_);
    source_.start();
    emit changed();
}

void Recorder::finish() {
    if (const auto open = recording_ ? recording_ : store_.unfinished()) store_.finish(*open);
    recording_.reset();
    source_.stop();
    emit changed();
}

bool Recorder::interrupted() const { return !recording_ && store_.unfinished().has_value(); }

void Recorder::sourceChanged(LocationState state) {
    if (state == LocationState::Recording && !recording_)
        recording_ = store_.begin(QDateTime::currentMSecsSinceEpoch());
    emit changed();
}

void Recorder::add(const Fix& fix) {
    if (!recording_) return;
    store_.append(*recording_, fix);
    fixes_.push_back(fix);
    emit changed();
}

}  // namespace hermes
