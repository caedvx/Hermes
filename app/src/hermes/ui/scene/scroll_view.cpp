// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/scene/scroll_view.hpp"

#include <QMouseEvent>
#include <QTimer>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "hermes/ui/anim/spring.hpp"
#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/scene/fling.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

namespace hermes::ui {

namespace {
// A critically damped spring, so retargeting mid-glide keeps its velocity.
constexpr SpringSpec GLIDE{1.0, 260};
// Scrollbar style.
constexpr double BAR_THICKNESS = 6;
constexpr double BAR_MARGIN = 3;
constexpr double BAR_INSET_Y = 6;
constexpr double BAR_MIN_HEIGHT = 40;
constexpr double BAR_REST_ALPHA = 0.14;
constexpr double BAR_HOVER_ALPHA = 0.4;
// On a phone the bar is a thin indicator that only shows while the content moves.
constexpr double PHONE_BAR_THICKNESS = 3;
constexpr double PHONE_BAR_MARGIN = 2;
constexpr double PHONE_BAR_ALPHA = 0.32;
/// A press on content coasting faster than this (px/s) only stops it.
constexpr double CATCH_SPEED = 120;
/// Lifting a finger slower than this (px/s) doesn't fling.
constexpr double MIN_FLING_SPEED = 60;
/// How long the bar stays after the last scroll.
constexpr int BAR_LINGER_MS = 900;
}  // namespace

/// The overlay scrollbar: a 6 px pill at the right edge that shows while scrolling or hovered, brightens under the
/// pointer and can be dragged. Its item is a slightly wider strip so it is easy to hit.
class ScrollBar : public QQuickItem {
public:
    explicit ScrollBar(ScrollView* view) : QQuickItem(view), view_(view) {
        phone_ = isPhone();
        thickness_ = phone_ ? PHONE_BAR_THICKNESS : BAR_THICKNESS;
        margin_ = phone_ ? PHONE_BAR_MARGIN : BAR_MARGIN;
        restAlpha_ = phone_ ? PHONE_BAR_ALPHA : BAR_REST_ALPHA;
        // The phone's indicator can't be grabbed or hovered; it only shows where the content is.
        setAcceptHoverEvents(!phone_);
        setAcceptedMouseButtons(phone_ ? Qt::NoButton : Qt::LeftButton);
        setZ(10);
        thumb_ = new RoundedRect(this);
        thumb_->setRadius(thickness_ / 2);
        shown_ = new Tween(0, [this](double v) { setOpacity(v); }, this);
        setOpacity(0);
        brightness_ = new Tween(restAlpha_, [this](double a) { thumb_->setColor(colors::white(a)); }, this);
        thumb_->setColor(colors::white(restAlpha_));
        linger_.setSingleShot(true);
        connect(&linger_, &QTimer::timeout, this, [this] {
            if (!hovered_ && !dragging_ && !viewHovered_) shown_->to(0, motion::MOVE);
        });
    }

    /// Shows the bar for a moment (scrolling) or for as long as the pointer is over the view.
    void reveal() {
        if (view_->maxOffset() <= 0) return;
        shown_->to(1, motion::QUICK);
        linger_.start(BAR_LINGER_MS);
    }
    void setViewHovered(bool hovered) {
        if (phone_) return;
        viewHovered_ = hovered;
        if (hovered) reveal();
        else linger_.start(BAR_LINGER_MS);
    }

    void place() {
        const double top = view_->paddingTop() + BAR_INSET_Y;
        const double track = std::max(0.0, view_->height() - view_->paddingBottom() - BAR_INSET_Y - top);
        setPosition(QPointF(view_->width() - thickness_ - margin_ * 2, top));
        setSize(QSizeF(thickness_ + margin_ * 2, track));
        const double max = view_->maxOffset();
        setVisible(max > 0);
        if (max <= 0) return;
        const double viewport = view_->viewportHeight();
        thumbHeight_ = std::min(track, std::max(BAR_MIN_HEIGHT, track * viewport / (viewport + max)));
        const double y = (track - thumbHeight_) * view_->offset() / max;
        thumb_->setPosition(QPointF(margin_, y));
        thumb_->setSize(QSizeF(thickness_, thumbHeight_));
    }

protected:
    void hoverEnterEvent(QHoverEvent*) override {
        hovered_ = true;
        brightness_->to(BAR_HOVER_ALPHA, motion::QUICK);
        reveal();
    }
    void hoverLeaveEvent(QHoverEvent*) override {
        hovered_ = false;
        if (!dragging_) brightness_->to(restAlpha_, motion::QUICK);
        linger_.start(BAR_LINGER_MS);
    }
    void mousePressEvent(QMouseEvent* event) override {
        const double y = event->position().y();
        const double thumbY = thumb_->y();
        // Grabbing the thumb keeps the point under the pointer; a press on the track centres the thumb there first.
        grab_ = (y >= thumbY && y <= thumbY + thumbHeight_) ? y - thumbY : thumbHeight_ / 2;
        dragging_ = true;
        dragTo(y);
        event->accept();
    }
    void mouseMoveEvent(QMouseEvent* event) override { dragTo(event->position().y()); }
    void mouseReleaseEvent(QMouseEvent*) override { endDrag(); }
    void mouseUngrabEvent() override { endDrag(); }

private:
    void dragTo(double y) {
        const double room = height() - thumbHeight_;
        if (room <= 0) return;
        const double fraction = std::clamp((y - grab_) / room, 0.0, 1.0);
        view_->scrollTo(fraction * view_->maxOffset());
    }
    void endDrag() {
        dragging_ = false;
        if (!hovered_) brightness_->to(restAlpha_, motion::QUICK);
        linger_.start(BAR_LINGER_MS);
    }

    ScrollView* view_;
    RoundedRect* thumb_;
    Tween* shown_;
    Tween* brightness_;
    QTimer linger_;
    bool phone_ = false;
    double thickness_ = BAR_THICKNESS;
    double margin_ = BAR_MARGIN;
    double restAlpha_ = BAR_REST_ALPHA;
    double thumbHeight_ = 0;
    double grab_ = 0;
    bool hovered_ = false;
    bool viewHovered_ = false;
    bool dragging_ = false;
};

ScrollView::ScrollView(QQuickItem* parent) : QQuickItem(parent) {
    setClip(true);
    setAcceptHoverEvents(true);
    setFlag(ItemIsFocusScope);
    content_ = new QQuickItem(this);
    bar_ = new ScrollBar(this);
    glide_ = new Spring(0, GLIDE, [this](double y) { setOffset(y); }, this);
    fling_ = new Fling([this](double y) { setVisual(y); }, this);
    // Left presses are looked at only to drag with a finger (see canDrag); the desktop mouse passes straight through.
    setAcceptedMouseButtons(Qt::LeftButton);
    setFiltersChildMouseEvents(true);
    speak(this, [this] {
        return Speech{.role = QAccessible::Pane,
                      .step = [this](int by) { scrollTo(offset_ + by * viewportHeight() * 0.85); },
                      .reveal = [this](const QQuickItem* item) {
                          const QRectF at = item->mapRectToItem(content_, QRectF(QPointF(), item->size()));
                          if (at.bottom() > offset_ + viewportHeight()) scrollTo(at.bottom() - viewportHeight() + 16);
                          if (at.top() < offset_) scrollTo(at.top() - 16);
                      }};
    });
}

bool ScrollView::flinging() const { return fling_->state() == QAbstractAnimation::Running; }

void ScrollView::setContentHeight(double height) {
    if (height == contentHeight_) return;
    contentHeight_ = height;
    fling_->setBounds(0, maxOffset());
    if (offset_ > maxOffset()) glide_->jump(maxOffset());
    place();
}

void ScrollView::setPadding(double top, double bottom) {
    if (top == paddingTop_ && bottom == paddingBottom_) return;
    paddingTop_ = top;
    paddingBottom_ = bottom;
    if (offset_ > maxOffset()) glide_->jump(maxOffset());
    place();
}

void ScrollView::setGutter(double gutter) {
    if (gutter == gutter_) return;
    gutter_ = gutter;
    place();
}

double ScrollView::viewportHeight() const { return std::max(0.0, height() - paddingTop_ - paddingBottom_); }

double ScrollView::maxOffset() const { return std::max(0.0, contentHeight_ - viewportHeight()); }

void ScrollView::scrollTo(double y, bool animated) {
    fling_->stop();
    const double target = std::clamp(y, 0.0, maxOffset());
    if (animated) {
        if (glide_->state() != QAbstractAnimation::Running) glide_->jump(offset_);
        glide_->to(target);
    } else {
        glide_->jump(target);
    }
}

void ScrollView::scrollBy(double dy) {
    // A glide already under way continues from where it was heading, so fast notches add up.
    const double from = glide_->state() == QAbstractAnimation::Running ? glide_->target() : offset_;
    scrollTo(from + dy, true);
}

bool ScrollView::scrollKey(int key) {
    const double page = std::max(WHEEL_STEP, viewportHeight() * 0.9);
    switch (key) {
        case Qt::Key_PageDown: scrollBy(page); return true;
        case Qt::Key_PageUp: scrollBy(-page); return true;
        case Qt::Key_Down: scrollBy(WHEEL_STEP); return true;
        case Qt::Key_Up: scrollBy(-WHEEL_STEP); return true;
        case Qt::Key_Home: scrollTo(0, true); return true;
        case Qt::Key_End: scrollTo(maxOffset(), true); return true;
        default: return false;
    }
}

void ScrollView::wheelEvent(QWheelEvent* event) {
    const QPoint pixels = event->pixelDelta();
    if (!pixels.isNull() && event->phase() != Qt::NoScrollPhase) {
        // A touchpad reports how far the fingers moved: follow them directly.
        scrollTo(offset_ - pixels.y());
    } else {
        // Wheel notches come as whole steps (120 units); smaller fractions get half weight.
        const double notches = event->angleDelta().y() / 120.0;
        if (notches == 0) {
            event->ignore();
            return;
        }
        const double distance = std::abs(notches) >= 1 ? notches * WHEEL_STEP : notches * WHEEL_STEP * 0.5;
        scrollBy(-distance);
    }
    event->accept();
}

bool ScrollView::canDrag(const QMouseEvent* event) const {
    return event->button() == Qt::LeftButton && maxOffset() > 0 && VerticalDrag::eligible(event);
}

bool ScrollView::catchPress(const QMouseEvent* event) {
    const bool caught = flinging() && std::abs(fling_->velocity()) > CATCH_SPEED;
    fling_->stop();
    glide_->stop();
    drag_.press(event);
    return caught;
}

void ScrollView::beginDrag(QMouseEvent* event) {
    drag_.begin(event, this);
    // A stretched end caught mid-bounce keeps its stretch under the finger.
    const double edge = std::clamp(offset_ + overscroll_, 0.0, maxOffset());
    pull_ = edge + fling::pullFor(overscroll_, viewportHeight());
    emit dragStarted();
}

void ScrollView::dragMove(const QMouseEvent* event) {
    // The finger moving down pulls the content down, towards the top: the offset shrinks.
    pull_ -= drag_.moveBy(event);
    const double edge = std::clamp(pull_, 0.0, maxOffset());
    setVisual(edge + fling::rubberBand(pull_ - edge, viewportHeight()));
}

void ScrollView::endDrag(double speed) {
    drag_.reset();
    // Content moves up while the finger moves up, so the offset's speed is the finger's reversed.
    const double velocity = -speed;
    if (std::abs(velocity) < MIN_FLING_SPEED && overscroll_ == 0) return;
    fling_->start(offset_ + overscroll_, velocity, 0, maxOffset());
}

void ScrollView::settle() {
    if (overscroll_ != 0 && !flinging()) fling_->start(offset_ + overscroll_, 0, 0, maxOffset());
}

void ScrollView::mousePressEvent(QMouseEvent* event) {
    // Not a finger (or nothing to scroll): let the press go on to whatever is under the view, as before.
    if (!canDrag(event)) {
        event->ignore();
        return;
    }
    catchPress(event);
    event->accept();
}

void ScrollView::mouseMoveEvent(QMouseEvent* event) {
    if (!drag_.pressed()) return;
    if (!drag_.dragging()) {
        if (!drag_.passedSlop(event)) return;
        beginDrag(event);
    }
    dragMove(event);
}

void ScrollView::mouseReleaseEvent(QMouseEvent* event) {
    if (drag_.dragging()) {
        endDrag(drag_.releaseSpeed(event));
        return;
    }
    drag_.reset();
    settle();
}

void ScrollView::mouseUngrabEvent() {
    if (drag_.dragging()) endDrag(0);
    drag_.reset();
    settle();
}

// Sees the presses and moves meant for the children first: a press passes on (so rows still click), and once the
// finger has moved past the slop the view takes the pointer and scrolls.
bool ScrollView::childMouseEventFilter(QQuickItem* item, QEvent* event) {
    if (item == bar_ || !isVisible() || !isEnabled()) return false;
    switch (event->type()) {
        case QEvent::MouseButtonPress: {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (!canDrag(mouse)) return false;
            if (!catchPress(mouse)) return false;
            // A tap on fast-moving content stops it and does nothing else.
            mouse->setExclusiveGrabber(mouse->point(0), this);
            mouse->accept();
            return true;
        }
        case QEvent::MouseMove: {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (!drag_.pressed()) return false;
            if (!drag_.dragging()) {
                // A slider, a shelf or a held row that keeps the pointer is left alone.
                QObject* grabber = mouse->exclusiveGrabber(mouse->point(0));
                auto* grabbingItem = qobject_cast<QQuickItem*>(grabber);
                if (grabbingItem && grabbingItem != this && grabbingItem->keepMouseGrab()) {
                    drag_.reset();
                    return false;
                }
                if (!drag_.passedSlop(mouse)) return false;
                beginDrag(mouse);
            }
            dragMove(mouse);
            return true;
        }
        case QEvent::MouseButtonRelease: {
            if (!drag_.pressed()) return false;
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (drag_.dragging()) {
                endDrag(drag_.releaseSpeed(mouse));
                return true;
            }
            drag_.reset();
            settle();
            return false;
        }
        default: return false;
    }
}

void ScrollView::hoverEnterEvent(QHoverEvent*) { bar_->setViewHovered(true); }

void ScrollView::hoverLeaveEvent(QHoverEvent*) { bar_->setViewHovered(false); }

void ScrollView::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    fling_->setBounds(0, maxOffset());
    if (offset_ > maxOffset()) glide_->jump(maxOffset());
    place();
}

void ScrollView::setOffset(double offset) {
    offset = std::clamp(offset, 0.0, maxOffset());
    if (offset == offset_ && overscroll_ == 0) return;
    const bool moved = offset != offset_;
    offset_ = offset;
    overscroll_ = 0;
    place();
    bar_->reveal();
    if (moved) emit scrolled(offset_);
}

void ScrollView::setVisual(double position) {
    const double offset = std::clamp(position, 0.0, maxOffset());
    const double overscroll = position - offset;
    if (offset == offset_ && overscroll == overscroll_) return;
    const bool moved = offset != offset_;
    offset_ = offset;
    overscroll_ = overscroll;
    place();
    bar_->reveal();
    if (moved) emit scrolled(offset_);
}

void ScrollView::place() {
    // Whole pixels keep text and hairlines crisp while gliding.
    content_->setPosition(QPointF(gutter_, std::round(paddingTop_ - offset_ - overscroll_)));
    content_->setSize(QSizeF(std::max(0.0, width() - gutter_ * 2), contentHeight_));
    bar_->place();
    viewChanged();
}

}  // namespace hermes::ui
