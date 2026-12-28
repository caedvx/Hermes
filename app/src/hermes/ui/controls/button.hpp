// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/ui/scene/pressable.hpp"

namespace hermes::ui {

class RoundedRect;
class Text;

class Button : public Pressable {
    Q_OBJECT
public:
    enum class Kind { Primary, Neutral };
    Button(const QString& label, Kind kind, QQuickItem* parent = nullptr);
    void setLabel(const QString& label);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void restyle();
    void place();

    Kind kind_;
    RoundedRect* ground_;
    Text* label_;
};

}  // namespace hermes::ui
