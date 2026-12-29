// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/ruler.hpp"

#include "hermes/gym/format.hpp"
#include "hermes/gym/units.hpp"
#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <utility>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double SLOP = 5;
constexpr double NEEDLE = 40;
/// In steps: a weight in whole grams lies this near its step in pounds.
constexpr double NEAR = 1e-3;
constexpr double WORDS = 40;
/// The height of a line of its small text.
double line(double px) { return 22 * type::sized(px) / px; }
}  // namespace

Ruler::Ruler(const Scale& scale, QQuickItem* parent)
    : QQuickPaintedItem(parent),
      scale_(scale),
      needle_(new RoundedRect(this)),
      slide_(new Tween(0, [this](double at) {
          shown_ = at;
          update();
      }, this)) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setAntialiasing(true);
    needle_->setColor(colors::Ink);
    needle_->setRadius(2);
    needle_->setSize(QSizeF(4, NEEDLE));
    speak(this, [this] {
        return Speech{.role = QAccessible::Slider, .value = words(), .step = [this](int by) { stepBy(by); }};
    });
}

QString Ruler::words() const {
    if (scale_.time) return clock(static_cast<int>(value_));
    return scale_.unit > 1 ? weightText(std::llround(value_)) : QString::number(value_);
}

double Ruler::high() { return WORDS + line(15) + line(13); }

void Ruler::setMark(std::optional<double> mark) {
    mark_ = mark;
    update();
}

void Ruler::setValue(double value, bool animated) {
    value_ = value;
    if (!animated || !window()) return slide_->jump(value);
    slide_->jump(shown_);
    slide_->to(value, motion::MOVE);
}

double Ruler::snapped(double value) const {
    const double step = std::round(value / scale_.step) * scale_.step;
    const bool mark = mark_ && std::abs(value - *mark_) < std::abs(value - step);
    return std::clamp(mark ? *mark_ : step, scale_.least, scale_.most);
}

void Ruler::choose(double value) {
    if (value == value_) return;
    value_ = value;
    emit moved(value);
}

void Ruler::slideBy(double pixels) {
    slide_->jump(std::clamp(shown_ - pixels / scale_.gap * scale_.step, scale_.least, scale_.most));
    choose(snapped(shown_));
}

void Ruler::tapAt(double x) {
    const double off = x - width() / 2;
    if (std::abs(off) < 12) return;
    stepBy(off > 0 ? 1 : -1);
}

void Ruler::stepBy(int way) {
    // From between two steps to the next one that way.
    const double steps = value_ / scale_.step;
    const double next = way > 0 ? std::floor(steps + NEAR) + 1 : std::ceil(steps - NEAR) - 1;
    choose(std::clamp(next * scale_.step, scale_.least, scale_.most));
    letGo();
}

void Ruler::letGo() { setValue(value_, true); }

void Ruler::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickPaintedItem::geometryChange(next, previous);
    needle_->setPosition(QPointF(next.width() / 2 - 2, 0));
}

void Ruler::mousePressEvent(QMouseEvent* event) {
    held_ = true;
    // Caught while it still glides: the number it was going to is the one that counts.
    slide_->jump(value_);
    dragging_ = false;
    lastX_ = event->position().x();
    event->accept();
}

void Ruler::mouseMoveEvent(QMouseEvent* event) {
    if (!held_) return;
    const double by = event->position().x() - lastX_;
    if (!dragging_ && std::abs(by) < SLOP) return;
    if (!std::exchange(dragging_, true)) setKeepMouseGrab(true);
    lastX_ += by;
    slideBy(by);
}

void Ruler::mouseReleaseEvent(QMouseEvent* event) {
    if (!std::exchange(held_, false)) return;
    setKeepMouseGrab(false);
    dragging_ ? letGo() : tapAt(event->position().x());
}

void Ruler::mouseUngrabEvent() {
    if (!std::exchange(held_, false)) return;
    setKeepMouseGrab(false);
    letGo();
}

void Ruler::paint(QPainter* painter) {
    const double middle = width() / 2;
    const auto x = [&](double value) { return middle + (value - shown_) / scale_.step * scale_.gap; };
    const double reach = (middle / scale_.gap + 2) * scale_.step;
    const auto first = static_cast<long>(std::ceil(std::max(scale_.least, shown_ - reach) / scale_.step));
    const auto last = static_cast<long>(std::floor(std::min(scale_.most, shown_ + reach) / scale_.step));
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setFont(type::text(15, QFont::DemiBold));
    for (long step = first; step <= last; ++step) {
        const double value = static_cast<double>(step) * scale_.step;
        const bool written = step % scale_.written == 0;
        painter->setPen(Qt::NoPen);
        painter->setBrush(colors::white(written ? 0.56 : 0.25));
        painter->drawRoundedRect(QRectF(x(value) - 1, 2, 2, written ? 31 : 19), 1, 1);
        if (!written) continue;
        painter->setPen(colors::Ink3);
        painter->drawText(QRectF(x(value) - 60, WORDS, 120, line(15)), Qt::AlignHCenter | Qt::AlignTop, scale_.time ? clock(static_cast<int>(value)) : QString::number(value / scale_.unit));
    }
    if (mark_) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(colors::AccentMark);
        painter->drawRoundedRect(QRectF(x(*mark_) - 1.5, 2, 3, 38), 1.5, 1.5);
        painter->setPen(colors::Ink2);
        painter->setFont(type::text(13, QFont::DemiBold));
        painter->drawText(QRectF(x(*mark_) - 100, WORDS + line(15), 200, line(13)), Qt::AlignHCenter | Qt::AlignTop, QStringLiteral("Last time"));
    }
    QLinearGradient fade(0, 0, width(), 0);
    fade.setColorAt(0, Qt::transparent);
    fade.setColorAt(0.22, Qt::black);
    fade.setColorAt(0.78, Qt::black);
    fade.setColorAt(1, Qt::transparent);
    painter->setCompositionMode(QPainter::CompositionMode_DestinationIn);
    painter->fillRect(QRectF(0, 0, width(), height()), fade);
}

}  // namespace hermes::gym
