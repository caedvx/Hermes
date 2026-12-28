// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/scene/fling.hpp"

#include <algorithm>
#include <cmath>

#include "hermes/ui/theme/theme.hpp"

namespace hermes::ui {

namespace fling {

double velocity(const std::vector<Sample>& samples, qint64 releaseMs) {
    if (samples.empty() || releaseMs - samples.back().ms > STOPPED_MS) return 0;
    const qint64 newest = samples.back().ms;
    // Times relative to the newest sample, in seconds, keep the sums small.
    double n = 0, st = 0, sp = 0, stt = 0, stp = 0;
    for (const Sample& s : samples) {
        if (newest - s.ms > HORIZON_MS) continue;
        const double t = static_cast<double>(s.ms - newest) / 1000;
        n += 1;
        st += t;
        sp += s.position;
        stt += t * t;
        stp += t * s.position;
    }
    const double spread = n * stt - st * st;
    if (n < 2 || spread <= 0) return 0;
    return std::clamp((n * stp - st * sp) / spread, -MAX_SPEED, MAX_SPEED);
}

double rubberBand(double pull, double dimension) {
    if (dimension <= 0) return 0;
    // 0.55 makes the first pixels follow at about half speed, then it stiffens.
    const double far = std::abs(pull) * 0.55 / dimension;
    return std::copysign((1 - 1 / (far + 1)) * dimension, pull);
}

double pullFor(double shown, double dimension) {
    if (dimension <= 0) return 0;
    const double part = std::min(std::abs(shown) / dimension, 0.99);
    return std::copysign((1 / (1 - part) - 1) * dimension / 0.55, shown);
}

bool step(State& state, double dt, double min, double max) {
    const double k = EDGE_STIFFNESS;
    const double damping = 2 * std::sqrt(k);
    // Small fixed steps keep it stable however long a frame took.
    while (dt > 0) {
        const double h = std::min(dt, 0.004);
        dt -= h;
        const double edge = std::clamp(state.position, min, max);
        if (state.position == edge) {
            state.velocity *= std::exp(-h / DECAY_S);
        } else {
            state.velocity += (-k * (state.position - edge) - damping * state.velocity) * h;
        }
        state.position += state.velocity * h;
    }
    const double edge = std::clamp(state.position, min, max);
    if (state.position != edge) {
        if (std::abs(state.position - edge) < 0.5 && std::abs(state.velocity) < STOP_SPEED) {
            state = {edge, 0};
            return false;
        }
        return true;
    }
    if (std::abs(state.velocity) < STOP_SPEED) {
        state.velocity = 0;
        return false;
    }
    return true;
}

}  // namespace fling

Fling::Fling(std::function<void(double)> apply, QObject* parent) : QAbstractAnimation(parent), apply_(std::move(apply)) {}

void Fling::start(double position, double velocity, double min, double max) {
    stop();
    state_ = {position, velocity};
    min_ = min;
    max_ = max;
    lastMs_ = 0;
    QAbstractAnimation::start();
}

void Fling::setBounds(double min, double max) {
    min_ = min;
    max_ = max;
}

void Fling::updateCurrentTime(int ms) {
    // HERMES_SLOWMO stretches time, as for Spring.
    const double slow = motion::ms(1000) / 1000.0;
    const double dt = (ms - lastMs_) / 1000.0 / slow;
    lastMs_ = ms;
    const bool moving = fling::step(state_, dt, min_, max_);
    apply_(state_.position);
    if (!moving) stop();
}

}  // namespace hermes::ui
