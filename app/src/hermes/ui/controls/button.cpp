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
                      kind == Kind::Primary ? colors::OnAction : kind == Kind::Plain ? colors::Ink2 : colors::Ink, this)) {
    ground_->setRadius(16);
    if (kind == Kind::Neutral) ground_->setBorder(colors::Edge, 1);
    connect(this, &Pressable::pressedChanged, this, &Button::restyle);
    restyle();
    setLabel(label);
}

void Button::setLabel(const QString& label) {
    label_->setText(label);
    setImplicitSize(label_->implicitWidth() + (kind_ == Kind::Plain ? 24 : 36), kind_ == Kind::Plain ? touch::TARGET : type::high(54));
    place();
}

QString Button::label() const { return label_->text(); }

void Button::restyle() {
    if (kind_ == Kind::Plain) return ground_->setColor(pressed() ? colors::white(0.08) : QColor(Qt::transparent));
    if (kind_ == Kind::Neutral) return ground_->setColor(pressed() ? colors::pressed(colors::Raised) : colors::Raised);
    // The light scheme's is dark and gets lighter.
    const auto shown = [this](const QColor& color) {
        if (!pressed()) return color;
        return colors::light() ? color.lighter(150) : color.darker(118);
    };
    ground_->setGradient(shown(colors::Action), shown(colors::ActionFoot));
}

void Button::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    place();
}

void Button::place() {
    ground_->setSize(size());
    const double air = type::scale() <= 1 ? 16 : kind_ == Kind::Plain ? 22 : 10;
    label_->setWidth(std::min(label_->implicitWidth() + 1, std::max(1.0, width() - air)));
    label_->setPosition(QPointF((width() - label_->width()) / 2, (height() - label_->implicitHeight()) / 2));
}

}  // namespace hermes::ui
