// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include "hermes/ui/scene/touch_drag.hpp"

namespace hermes::ui {

class Fling;
class Spring;
class Tween;
class ScrollBar;

/// A vertical scroll container with a smooth wheel and a scroll indicator. Put children in content();
/// it moves up as the view scrolls. Clips to its own bounds.
///
/// Coordinates: content y = 0 shows `paddingTop` below the view's top (room for a header); the last
/// content pixel can scroll up to `paddingBottom` above the view's bottom (the keyboard).
/// offset() is how far the content has moved up, 0..maxOffset().
///
/// A finger (or, in the phone layout, the mouse) drags the content 1:1 and flings it when let go; past an end it
/// stretches (overscroll() is how far) and springs back. Children keep their taps: a press only becomes a drag once
/// it has moved DRAG_SLOP, and then the child under it loses the press without a click.
class ScrollView : public QQuickItem {
    Q_OBJECT

public:
    /// One mouse-wheel notch (96 px).
    static constexpr double WHEEL_STEP = 96;

    explicit ScrollView(QQuickItem* parent = nullptr);

    /// Parent your items here. It is as wide as the view minus the side gutters.
    QQuickItem* content() const { return content_; }
    void setContentHeight(double height);
    double contentHeight() const { return contentHeight_; }

    void setPadding(double top, double bottom);
    double paddingTop() const { return paddingTop_; }
    double paddingBottom() const { return paddingBottom_; }
    /// Space left and right of the content (the scrollbar stays at the view's edge).
    void setGutter(double gutter);
    double gutter() const { return gutter_; }

    double offset() const { return offset_; }
    /// How far the content shows past an end while stretched by a drag or a fling: negative above the top,
    /// positive below the bottom, 0 at rest.
    double overscroll() const { return overscroll_; }
    /// A finger is dragging the content.
    bool dragging() const { return drag_.dragging(); }
    /// The content is coasting after a fling (or springing back from an end).
    bool flinging() const;
    double maxOffset() const;
    /// Height of the part of the view not covered by the paddings.
    double viewportHeight() const;
    /// Moves the content so content y `y` sits at the top of the viewport (clamped). Animated glides like a wheel
    /// notch; otherwise jumps at once.
    void scrollTo(double y, bool animated = false);
    /// Glides by `dy` from wherever the glide is heading (wheel, keys).
    void scrollBy(double dy);
    /// PageUp, PageDown, Home, End (and Up/Down by a notch). True when the key was one of those.
    bool scrollKey(int key);

signals:
    /// The content moved; `offset` is the new offset().
    void scrolled(double offset);
    /// A finger started dragging the content (the listener took over from any automatic scrolling).
    void dragStarted();

protected:
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;
    bool childMouseEventFilter(QQuickItem* item, QEvent* event) override;
    void hoverEnterEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    /// Called after the offset, size or paddings changed. Subclasses re-lay their items here.
    virtual void viewChanged() {}

private:
    friend class ScrollBar;
    void setOffset(double offset);
    /// Shows the content at `position` (offset() plus overscroll()), which may lie past either end.
    void setVisual(double position);
    void place();
    bool canDrag(const QMouseEvent* event) const;
    /// A press: stops any coast. True when it caught a fast fling (that tap only stops the content).
    bool catchPress(const QMouseEvent* event);
    void beginDrag(QMouseEvent* event);
    void dragMove(const QMouseEvent* event);
    void endDrag(double speed);
    /// Springs back from an overscroll left without a drag.
    void settle();

    QQuickItem* content_;
    ScrollBar* bar_;
    Spring* glide_;
    Fling* fling_;
    VerticalDrag drag_;
    /// During a drag: where the finger would have put the content with no ends (offset px).
    double pull_ = 0;
    double contentHeight_ = 0;
    double paddingTop_ = 0;
    double paddingBottom_ = 0;
    double gutter_ = 0;
    double offset_ = 0;
    double overscroll_ = 0;
};

}  // namespace hermes::ui
