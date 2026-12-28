// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/scene/pressable.hpp"

#include <QCursor>
#include <QLineF>
#include <QMouseEvent>
#include <QMetaMethod>
#include <QTimer>

#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/scene/touch_drag.hpp"
#include "hermes/ui/theme/theme.hpp"

namespace hermes::ui {

Pressable::Pressable(QQuickItem* parent) : QQuickItem(parent) {
    setAcceptHoverEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setCursor(Qt::PointingHandCursor);
}

void Pressable::setEnabled(bool enabled) {
    QQuickItem::setEnabled(enabled);
    setCursor(enabled ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (!enabled) {
        setHovered(false);
        setPressed(false);
    }
}

void Pressable::hoverEnterEvent(QHoverEvent*) { setHovered(true); }
void Pressable::hoverLeaveEvent(QHoverEvent*) { setHovered(false); }

void Pressable::mousePressEvent(QMouseEvent* event) {
    setPressed(true);
    held_ = false;
    if (VerticalDrag::eligible(event) && wantsHold()) startHold(event);
    event->accept();
}

void Pressable::mouseMoveEvent(QMouseEvent* event) {
    // Wandering off past the slop is not a hold (a scroller above usually takes the pointer by then anyway).
    if (hold_ && hold_->isActive() && QLineF(event->scenePosition(), holdAt_).length() > DRAG_SLOP) endHold();
}

void Pressable::mouseReleaseEvent(QMouseEvent* event) {
    endHold();
    if (held_) {
        held_ = false;
        setKeepMouseGrab(false);
        setPressed(false);
        return;
    }
    const bool inside = contains(event->position());
    setPressed(false);
    if (inside) emit clicked();
}

void Pressable::mouseUngrabEvent() {
    endHold();
    if (held_) setKeepMouseGrab(false);
    held_ = false;
    setPressed(false);
}

bool Pressable::wantsHold() const { return isSignalConnected(QMetaMethod::fromSignal(&Pressable::pressAndHold)); }

void Pressable::startHold(const QMouseEvent* event) {
    holdAt_ = event->scenePosition();
    if (!hold_) {
        hold_ = new QTimer(this);
        hold_->setSingleShot(true);
        connect(hold_, &QTimer::timeout, this, &Pressable::fireHold);
    }
    hold_->start(static_cast<int>(touch::HOLD_MS));
}

void Pressable::endHold() {
    if (hold_) hold_->stop();
}

void Pressable::fireHold() {
    held_ = true;
    // Keep the pointer: a scroller above must not turn the rest of this touch into a scroll.
    setKeepMouseGrab(true);
    setPressed(false);
    // The hint: the item dips a little and springs back as the hold lands.
    if (!holdHint_) holdHint_ = new Tween(1, [this](double s) { setScale(s); }, this);
    holdHint_->jump(0.97);
    holdHint_->to(1, motion::MOVE);
    emit pressAndHold(holdAt_);
    held(holdAt_);
}

void Pressable::setHovered(bool hovered) {
    if (hovered_ == hovered) return;
    hovered_ = hovered;
    emit hoveredChanged(hovered);
}

void Pressable::setPressed(bool pressed) {
    if (pressed_ == pressed) return;
    pressed_ = pressed;
    emit pressedChanged(pressed);
}

}  // namespace hermes::ui
