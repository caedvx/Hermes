// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/ui/scene/pressable.hpp"

#include <QVariantAnimation>

namespace hermes::ui {
class RoundedRect;
class Text;
}  // namespace hermes::ui

namespace hermes::run {

/// Acts only once a finger rested on it for a while, filling up meanwhile, so a brush of the hand does nothing.
class HoldButton : public ui::Pressable {
    Q_OBJECT
public:
    HoldButton(const QString& label, QQuickItem* parent);
    /// Its label alone, for what is seldom needed.
    void setPlain();

signals:
    void done();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void fill(double part);

    ui::RoundedRect* ground_;
    ui::RoundedRect* filled_;
    ui::Text* label_;
    QVariantAnimation run_;
    double part_ = 0;
};

}  // namespace hermes::run
