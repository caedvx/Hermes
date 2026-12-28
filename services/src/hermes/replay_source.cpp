// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/replay_source.hpp"

#include <algorithm>
#include <utility>

namespace hermes {

ReplaySource::ReplaySource(std::vector<Fix> fixes, double speed) : fixes_(std::move(fixes)), speed_(speed) {
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, &ReplaySource::next);
}

void ReplaySource::start() { setState(answer_); }

void ReplaySource::stop() { setState(LocationState::Stopped); }

void ReplaySource::setState(LocationState state) {
    if (state == state_) return;
    state_ = state;
    if (state == LocationState::Recording) {
        schedule();
    } else {
        timer_.stop();
    }
    emit stateChanged(state);
}

void ReplaySource::schedule() {
    if (at_ >= fixes_.size()) return;
    const std::int64_t wait = at_ == 0 ? 0 : fixes_[at_].timeMs - fixes_[at_ - 1].timeMs;
    timer_.start(static_cast<int>(std::max(0.0, static_cast<double>(wait) / speed_)));
}

void ReplaySource::next() {
    const Fix current = fixes_[at_++];
    schedule();
    emit fix(current);
}

}  // namespace hermes
