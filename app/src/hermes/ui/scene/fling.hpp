// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QAbstractAnimation>
#include <QtGlobal>
#include <functional>
#include <vector>

namespace hermes::ui {

/// The physics of scrolling with a finger, kept apart from items so tests can check it frame by frame.
namespace fling {

/// Where the finger was (one axis, px) at an event's timestamp (ms).
struct Sample {
    qint64 ms = 0;
    double position = 0;
};

/// Samples older than this before the newest don't count towards the speed.
inline constexpr qint64 HORIZON_MS = 100;
/// A finger that rested this long before lifting has no speed left.
inline constexpr qint64 STOPPED_MS = 60;
/// Fastest fling, px/s.
inline constexpr double MAX_SPEED = 8000;
/// Inside the content a fling loses speed as e^(-t / DECAY_S): it coasts speed × DECAY_S px in all.
inline constexpr double DECAY_S = 0.4;
/// Below this (px/s) a coast inside the content ends.
inline constexpr double STOP_SPEED = 15;
/// Past an end, a critically damped spring of this stiffness pulls the content back.
inline constexpr double EDGE_STIFFNESS = 170;

/// The finger's speed in px/s at `releaseMs`: the slope of a straight line fitted through the recent samples
/// (least squares), so one jittery event doesn't decide the fling. 0 when the finger had stopped.
double velocity(const std::vector<Sample>& samples, qint64 releaseMs);

/// How far the content shows past an end when the finger has pulled `pull` px beyond it: less and less the
/// further it goes, never more than `dimension` (the viewport height). Keeps the sign of `pull`.
double rubberBand(double pull, double dimension);
/// The pull that shows `shown` px past an end: rubberBand undone, for a finger catching stretched content.
double pullFor(double shown, double dimension);

/// A coasting scroll position: inside [min, max] it slows down exponentially; past an end it springs back.
struct State {
    double position = 0;
    double velocity = 0;
};
/// Advances `state` by `dt` seconds. True while it is still moving.
bool step(State& state, double dt, double min, double max);

}  // namespace fling

/// Runs fling::step on Qt's animation clock, calling `apply` with the position every frame until it rests.
class Fling : public QAbstractAnimation {
    Q_OBJECT

public:
    Fling(std::function<void(double)> apply, QObject* parent);

    /// Coasts from `position` at `velocity` px/s, within [min, max] (it may start outside them).
    void start(double position, double velocity, double min, double max);
    /// The content changed size mid-coast.
    void setBounds(double min, double max);
    double position() const { return state_.position; }
    double velocity() const { return state_.velocity; }
    int duration() const override { return -1; }

protected:
    void updateCurrentTime(int ms) override;

private:
    std::function<void(double)> apply_;
    fling::State state_;
    double min_ = 0;
    double max_ = 0;
    int lastMs_ = 0;
};

}  // namespace hermes::ui
