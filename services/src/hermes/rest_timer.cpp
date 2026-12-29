// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/rest_timer.hpp"

#include "hermes/gym_store.hpp"

#include <QDateTime>

#include <algorithm>

namespace hermes {

namespace {
constexpr char LENGTH[] = "rest_seconds";
constexpr char END[] = "rest_end";
constexpr int LONGEST = 900;
}  // namespace

RestTimer::RestTimer(GymStore& store, std::function<std::int64_t()> nowMs)
    : store_(store),
      now_(nowMs ? std::move(nowMs) : [] { return QDateTime::currentMSecsSinceEpoch(); }),
      length_(static_cast<int>(store.setting(LENGTH, 120))) {
    timer_.setInterval(250);
    connect(&timer_, &QTimer::timeout, this, &RestTimer::tick);
    if (const std::int64_t end = store_.setting(END, 0); end > now_()) {
        end_ = end;
        timer_.start();
    }
}

void RestTimer::start() { setEnd(now_() + std::int64_t{length_} * 1000); }

void RestTimer::stop() { setEnd(0); }

void RestTimer::adjust(int seconds) {
    length_ = std::clamp(length_ + seconds, STEP, LONGEST);
    store_.set(LENGTH, length_);
    if (running()) return setEnd(std::max(now_() + 1000, end_ + std::int64_t{seconds} * 1000));
    over_ = false;
    emit changed();
}

void RestTimer::reload() {
    length_ = std::clamp(static_cast<int>(store_.setting(LENGTH, 120)), STEP, LONGEST);
    emit changed();
}

void RestTimer::tick() {
    if (!running()) return;
    if (now_() >= end_) {
        end_ = 0;
        over_ = true;
        timer_.stop();
    }
    emit changed();
}

int RestTimer::seconds() const {
    return running() ? static_cast<int>(std::max<std::int64_t>(0, end_ - now_() + 999) / 1000) : length_;
}

double RestTimer::part() const {
    return running() ? std::clamp(static_cast<double>(end_ - now_()) / (1000.0 * length_), 0.0, 1.0) : 0;
}

void RestTimer::setEnd(std::int64_t end) {
    end_ = end;
    over_ = false;
    store_.set(END, end);
    if (end > 0) {
        timer_.start();
    } else {
        timer_.stop();
    }
    emit scheduled(end);
    emit changed();
}

}  // namespace hermes
