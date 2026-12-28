// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/ui/controls/button.hpp"

#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

namespace hermes::ui {

Button::Button(const QString& label, Kind kind, QQuickItem* parent)
    : Pressable(parent),
      kind_(kind),
      ground_(new RoundedRect(this)),
      label_(new Text(label, type::text(16, QFont::DemiBold), kind == Kind::Primary ? colors::Ground : colors::Ink, this)) {
    ground_->setRadius(14);
    if (kind == Kind::Neutral) ground_->setBorder(colors::Edge, 1);
    connect(this, &Pressable::pressedChanged, this, &Button::restyle);
    restyle();
    setImplicitSize(label_->implicitWidth() + 36, 52);
}

void Button::setLabel(const QString& label) {
    label_->setText(label);
    place();
}

void Button::restyle() {
    const QColor rest = kind_ == Kind::Primary ? colors::Ink : colors::Raised;
    ground_->setColor(pressed() ? (kind_ == Kind::Primary ? rest.darker(118) : rest.lighter(130)) : rest);
}

void Button::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    place();
}

void Button::place() {
    ground_->setSize(size());
    label_->setPosition(QPointF((width() - label_->implicitWidth()) / 2, (height() - label_->implicitHeight()) / 2));
}

}  // namespace hermes::ui
