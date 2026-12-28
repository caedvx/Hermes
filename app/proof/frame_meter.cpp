// SPDX-License-Identifier: AGPL-3.0-or-later
#include "frame_meter.hpp"

#include <QQuickWindow>

#include <algorithm>
#include <cmath>
#include <utility>

namespace hermes::proof {

FrameStats statsOf(std::vector<double> intervalsMs) {
    if (intervalsMs.empty()) return {};
    std::ranges::sort(intervalsMs);
    const auto at = [&](double share) {
        const auto rank = static_cast<std::size_t>(std::ceil(share * static_cast<double>(intervalsMs.size())));
        return intervalsMs[rank - 1];
    };
    return {at(0.5), at(0.95), intervalsMs.back(), static_cast<int>(intervalsMs.size())};
}

FrameMeter::FrameMeter(QQuickWindow& window) {
    // frameSwapped comes from the render thread; a queued call would time the event loop instead.
    connect(&window, &QQuickWindow::frameSwapped, this, &FrameMeter::swapped, Qt::DirectConnection);
}

void FrameMeter::start() {
    const std::scoped_lock lock(mutex_);
    intervals_.clear();
    clock_.invalidate();
    running_ = true;
}

std::vector<double> FrameMeter::take() {
    const std::scoped_lock lock(mutex_);
    return std::exchange(intervals_, {});
}

void FrameMeter::stop() {
    const std::scoped_lock lock(mutex_);
    running_ = false;
}

void FrameMeter::swapped() {
    const std::scoped_lock lock(mutex_);
    if (!running_) return;
    if (clock_.isValid()) intervals_.push_back(static_cast<double>(clock_.nsecsElapsed()) / 1e6);
    clock_.start();
}

}  // namespace hermes::proof
