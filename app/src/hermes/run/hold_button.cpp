// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/run/hold_button.hpp"

#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>

namespace hermes::run {

using namespace ui;

namespace {
constexpr int HOLD_MS = 800;
constexpr double RADIUS = 16;
}  // namespace

HoldButton::HoldButton(const QString& label, QQuickItem* parent)
    : Pressable(parent),
      ground_(new RoundedRect(this)),
      filled_(new RoundedRect(this)),
      label_(new Text(label, type::text(17, QFont::DemiBold), colors::Ink, this)) {
    ground_->setRadius(RADIUS);
    ground_->setColor(colors::Raised);
    ground_->setBorder(colors::Edge, 1);
    filled_->setRadius(RADIUS);
    filled_->setColor(colors::Accent);
    run_.setEndValue(1.0);
    connect(&run_, &QVariantAnimation::valueChanged, this, [this](const QVariant& at) { fill(at.toDouble()); });
    connect(&run_, &QVariantAnimation::finished, this, [this] {
        if (part_ < 1) return;
        fill(0);
        emit done();
    });
    connect(this, &Pressable::pressedChanged, this, [this](bool pressed) {
        run_.stop();
        if (!pressed && part_ <= 0) return;
        run_.setStartValue(part_);
        run_.setEndValue(pressed ? 1.0 : 0.0);
        run_.setDuration(std::max(1, static_cast<int>(pressed ? HOLD_MS * (1 - part_) : motion::MOVE * part_)));
        run_.start();
    });
    fill(0);
    // A reader's own double tap is no brush of the hand.
    speak(this, [this] {
        return Speech{.name = QStringLiteral("Finish"), .role = QAccessible::Button, .press = [this] { emit done(); }};
    });
}

void HoldButton::setPlain() {
    ground_->setColor(QColor(Qt::transparent));
    ground_->setBorder(QColor(Qt::transparent), 0);
    label_->setFont(type::text(15, QFont::DemiBold));
    label_->setColor(colors::Ink2);
}

void HoldButton::fill(double part) {
    part_ = part;
    filled_->setVisible(part > 0);
    // Grows from its own round corners on; narrower than them it would bulge out of the button's.
    filled_->setSize(QSizeF(2 * RADIUS + (width() - 2 * RADIUS) * part, height()));
}

void HoldButton::geometryChange(const QRectF& next, const QRectF& previous) {
    Pressable::geometryChange(next, previous);
    ground_->setSize(next.size());
    fill(part_);
    label_->setWidth(std::min(label_->implicitWidth() + 1, std::max(1.0, next.width() - (type::scale() <= 1 ? 16 : 10))));
    label_->setPosition(QPointF((next.width() - label_->width()) / 2, (next.height() - label_->implicitHeight()) / 2));
}

}  // namespace hermes::run
