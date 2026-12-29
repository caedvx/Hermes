// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/ui/scene/pressable.hpp"

namespace hermes::ui {
class RoundedRect;
class Text;
class Tween;
}  // namespace hermes::ui

namespace hermes::gym {

/// A line with a switch at its right end; the whole line is the target.
class Toggle : public ui::Pressable {
    Q_OBJECT
public:
    Toggle(const QString& label, bool on, QQuickItem* parent);
    bool on() const { return on_; }
    /// Without a signal.
    void setOn(bool on);
    static constexpr double HIGH = 56;
    /// HIGH, or more where larger text needs it.
    double tall(double width);

signals:
    void switched(bool on);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void place();

    ui::Text* label_;
    ui::RoundedRect* track_;
    ui::RoundedRect* thumb_;
    ui::Tween* slide_;
    bool on_;
};

}  // namespace hermes::gym
