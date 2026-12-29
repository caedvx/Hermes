// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/set_kind.hpp"

#include "hermes/gym/parts.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>

namespace hermes::gym {

using namespace ui;

KindName::KindName(QQuickItem* parent)
    : Pressable(parent),
      name_(new Text(QString(), type::text(15, QFont::DemiBold), colors::Ink2, this)),
      sign_(new Glyph(Sign::Down, 12, colors::Ink3, this)) {
    speakAbout(this, QStringLiteral("change what it is"));
}

void KindName::setName(const QString& name) {
    name_->setText(name);
    place();
}

double KindName::wide() const { return name_->implicitWidth() + 6 + sign_->width(); }

void KindName::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    place();
}

void KindName::place() {
    if (type::scale() > 1) name_->setWidth(std::min(name_->implicitWidth(), std::max(1.0, width() - 6 - sign_->width())));
    name_->setPosition(QPointF(0, (height() - name_->implicitHeight()) / 2));
    sign_->setPosition(QPointF((name_->width() > 0 ? name_->width() : name_->implicitWidth()) + 6, (height() - sign_->height()) / 2 + 1));
}

Segments* kindChoice(SetKind now, QQuickItem* parent) {
    auto* choice = new Segments({QStringLiteral("Set"), QStringLiteral("Warm-up"), QStringLiteral("Drop set")}, parent);
    choice->select(static_cast<int>(now));
    return choice;
}

}  // namespace hermes::gym
