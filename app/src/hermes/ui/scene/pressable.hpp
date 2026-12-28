// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointF>
#include <QQuickItem>

class QTimer;

namespace hermes::ui {

class Tween;

/// Base for anything clickable: tracks hover and press, shows a pointing-hand cursor, and emits clicked() when a
/// left press is released inside. Subclasses redraw in hoveredChanged/pressedChanged.
///
/// A finger (or the mouse in the phone layout) held still for touch::HOLD_MS emits pressAndHold() instead, and
/// the release that follows is not a click. Only items someone listens to for holds wait for one (wantsHold()).
class Pressable : public QQuickItem {
    Q_OBJECT

public:
    explicit Pressable(QQuickItem* parent = nullptr);

    bool hovered() const { return hovered_; }
    bool pressed() const { return pressed_; }
    void setEnabled(bool enabled);

signals:
    void clicked();
    /// A finger held still on the item for touch::HOLD_MS (the phone's right click). `scenePos` is where.
    void pressAndHold(QPointF scenePos);
    void hoveredChanged(bool hovered);
    void pressedChanged(bool pressed);

protected:
    void hoverEnterEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    /// The second of two quick taps is a tap too.
    void mouseDoubleClickEvent(QMouseEvent* event) override { mousePressEvent(event); }
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;

    /// Whether a long press means something here; by default, when pressAndHold() is connected.
    virtual bool wantsHold() const;
    /// Runs as pressAndHold() is emitted, for subclasses.
    virtual void held(QPointF scenePos) { Q_UNUSED(scenePos); }

private:
    void setHovered(bool hovered);
    void setPressed(bool pressed);
    void startHold(const QMouseEvent* event);
    void endHold();
    void fireHold();

    bool hovered_ = false;
    bool pressed_ = false;
    QTimer* hold_ = nullptr;
    Tween* holdHint_ = nullptr;
    QPointF holdAt_;
    /// The hold fired: the release that ends this press is not a click.
    bool held_ = false;
};

}  // namespace hermes::ui
