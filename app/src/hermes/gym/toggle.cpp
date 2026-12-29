// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/toggle.hpp"

#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double WIDE = 50;
constexpr double TALL = 30;
constexpr double THUMB = 24;
}  // namespace

Toggle::Toggle(const QString& label, bool on, QQuickItem* parent)
    : Pressable(parent),
      label_(new Text(label, type::text(17), colors::Ink, this)),
      track_(new RoundedRect(this)),
      thumb_(new RoundedRect(this)),
      slide_(new Tween(on ? 1 : 0, [this](double) { place(); }, this)),
      on_(on) {
    track_->setRadius(TALL / 2);
    thumb_->setRadius(THUMB / 2);
    setImplicitHeight(HIGH);
    connect(this, &Pressable::clicked, this, [this] {
        setOn(!on_);
        emit switched(on_);
    });
    speak(this, [this] {
        return Speech{.name = label_->text(), .role = QAccessible::Switch, .on = on_, .press = [this] { emit clicked(); }};
    });
}

void Toggle::setOn(bool on) {
    if (on == on_) return;
    on_ = on;
    slide_->to(on ? 1 : 0, motion::QUICK);
}

void Toggle::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    place();
}

double Toggle::tall(double width) { return std::max(HIGH, label_->fit(width - WIDE - 16) + 16); }

void Toggle::place() {
    const double y = (height() - TALL) / 2;
    label_->setPosition(QPointF(0, (height() - label_->fit(width() - WIDE - 16)) / 2));
    track_->setPosition(QPointF(width() - WIDE, y));
    track_->setSize(QSizeF(WIDE, TALL));
    track_->setColor(on_ ? colors::Ink : colors::Raised);
    track_->setBorder(on_ ? colors::Ink : colors::Edge, 1);
    const double inset = (TALL - THUMB) / 2;
    thumb_->setPosition(QPointF(track_->x() + inset + slide_->value() * (WIDE - THUMB - 2 * inset), y + inset));
    thumb_->setSize(QSizeF(THUMB, THUMB));
    thumb_->setColor(on_ ? colors::Ground : colors::Ink3);
}

}  // namespace hermes::gym
