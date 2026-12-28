// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointF>
#include <vector>

#include "hermes/ui/scene/fling.hpp"

class QMouseEvent;
class QQuickItem;

namespace hermes::ui {

/// How far (dp) a finger may wander before a press becomes a drag; until then a tap still clicks.
inline constexpr double DRAG_SLOP = 10;

/// Follows one finger for an item that scrolls or slides vertically while its children keep their taps: it remembers
/// the press, says when the finger has moved far enough (and up or down enough) to be a drag, takes the pointer from
/// the child under it, and samples the finger for the fling speed.
class VerticalDrag {
public:
    /// Fingers always drag; the mouse only in the phone layout (the desktop keeps click-and-select).
    static bool eligible(const QMouseEvent* event);

    void press(const QMouseEvent* event);
    /// Forgets the press (released, or another item took the pointer) and lets go of the pointer.
    void reset();
    bool pressed() const { return pressed_; }
    bool dragging() const { return dragging_; }

    /// While pressed and not yet dragging: true when the finger has moved past the slop, more up/down than sideways.
    bool passedSlop(const QMouseEvent* event) const;
    /// Starts the drag: the pointer now goes to `owner` (the child under the finger gets an ungrab, so no click).
    void begin(QMouseEvent* event, QQuickItem* owner);
    /// The finger's vertical travel since the last call (or since the slop was passed), and samples it.
    double moveBy(const QMouseEvent* event);
    /// Total vertical travel since the drag began.
    double travel() const { return lastY_ - startY_; }
    /// The finger's speed in px/s as it lifts (positive = moving down the screen).
    double releaseSpeed(const QMouseEvent* event) const;

private:
    QQuickItem* owner_ = nullptr;
    bool pressed_ = false;
    bool dragging_ = false;
    QPointF pressAt_;
    double startY_ = 0;
    double lastY_ = 0;
    std::vector<fling::Sample> samples_;
};

}  // namespace hermes::ui
