// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym_store.hpp"
#include "hermes/ui/scene/pressable.hpp"

namespace hermes::ui {
class Text;
}

namespace hermes::gym {

class Glyph;
class Segments;

/// What a set is, as words that open the choice.
class KindName : public ui::Pressable {
    Q_OBJECT
public:
    explicit KindName(QQuickItem* parent);
    void setName(const QString& name);
    /// The words' own width with the sign after them.
    double wide() const;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void place();
    ui::Text* name_;
    Glyph* sign_;
};

/// The three kinds side by side, in the order of SetKind.
Segments* kindChoice(SetKind now, QQuickItem* parent);

}  // namespace hermes::gym
