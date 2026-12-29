// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/controls/button.hpp"

#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>

namespace hermes::ui {

Button::Button(const QString& label, Kind kind, QQuickItem* parent)
    : Pressable(parent),
      kind_(kind),
      ground_(new RoundedRect(this)),
      label_(new Text(label, type::text(kind == Kind::Plain ? 15 : 17, QFont::DemiBold),
                      kind == Kind::Primary ? colors::Ground : kind == Kind::Plain ? colors::Ink2 : colors::Ink, this)) {
    ground_->setRadius(16);
    if (kind == Kind::Neutral) ground_->setBorder(colors::Edge, 1);
    connect(this, &Pressable::pressedChanged, this, &Button::restyle);
    restyle();
    setLabel(label);
}

void Button::setLabel(const QString& label) {
    label_->setText(label);
    setImplicitSize(label_->implicitWidth() + (kind_ == Kind::Plain ? 24 : 36), kind_ == Kind::Plain ? touch::TARGET : 54);
    place();
}

QString Button::label() const { return label_->text(); }

void Button::restyle() {
    if (kind_ == Kind::Plain) return ground_->setColor(pressed() ? colors::white(0.08) : QColor(Qt::transparent));
    if (kind_ == Kind::Neutral) return ground_->setColor(pressed() ? colors::Raised.lighter(130) : colors::Raised);
    if (colors::light()) return ground_->setGradient(pressed() ? colors::Ink2 : colors::Ink.lighter(150), colors::Ink);
    const int dim = pressed() ? 118 : 100;
    ground_->setGradient(QColor(0xFB, 0xFB, 0xFB).darker(dim), QColor(0xE4, 0xE6, 0xE6).darker(dim));
}

void Button::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    place();
}

void Button::place() {
    ground_->setSize(size());
    label_->setWidth(std::min(label_->implicitWidth() + 1, std::max(1.0, width() - 16)));
    label_->setPosition(QPointF((width() - label_->width()) / 2, (height() - label_->implicitHeight()) / 2));
}

}  // namespace hermes::ui
