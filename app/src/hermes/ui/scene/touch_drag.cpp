// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/scene/touch_drag.hpp"

#include <QMouseEvent>
#include <QPointingDevice>
#include <QQuickItem>
#include <cmath>

#include "hermes/ui/theme/theme.hpp"

namespace hermes::ui {

bool VerticalDrag::eligible(const QMouseEvent* event) {
    // A touch reaches mouse-only items as a mouse event Qt made from the finger.
    if (event->source() != Qt::MouseEventNotSynthesized) return true;
    const QPointingDevice* device = event->pointingDevice();
    if (device && device->type() == QInputDevice::DeviceType::TouchScreen) return true;
    return isPhone();
}

void VerticalDrag::press(const QMouseEvent* event) {
    pressed_ = true;
    dragging_ = false;
    pressAt_ = event->scenePosition();
    samples_.clear();
}

void VerticalDrag::reset() {
    if (owner_) owner_->setKeepMouseGrab(false);
    owner_ = nullptr;
    pressed_ = false;
    dragging_ = false;
    samples_.clear();
}

bool VerticalDrag::passedSlop(const QMouseEvent* event) const {
    if (!pressed_ || dragging_) return false;
    const QPointF d = event->scenePosition() - pressAt_;
    return std::abs(d.y()) > DRAG_SLOP && std::abs(d.y()) > std::abs(d.x());
}

void VerticalDrag::begin(QMouseEvent* event, QQuickItem* owner) {
    dragging_ = true;
    // The slop itself doesn't move anything: the drag starts at its edge, so the content doesn't jump.
    const double dy = event->scenePosition().y() - pressAt_.y();
    startY_ = pressAt_.y() + std::copysign(DRAG_SLOP, dy);
    lastY_ = startY_;
    samples_.clear();
    samples_.push_back({static_cast<qint64>(event->timestamp()), startY_});
    event->setExclusiveGrabber(event->point(0), owner);
    // An outer scroller must not take the pointer back mid-drag.
    owner->setKeepMouseGrab(true);
    owner_ = owner;
}

double VerticalDrag::moveBy(const QMouseEvent* event) {
    const double y = event->scenePosition().y();
    const double dy = y - lastY_;
    lastY_ = y;
    samples_.push_back({static_cast<qint64>(event->timestamp()), y});
    // Only the recent past counts towards the speed.
    if (samples_.size() > 32) samples_.erase(samples_.begin(), samples_.begin() + 16);
    return dy;
}

double VerticalDrag::releaseSpeed(const QMouseEvent* event) const {
    return fling::velocity(samples_, static_cast<qint64>(event->timestamp()));
}

}  // namespace hermes::ui
