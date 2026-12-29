// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>
#include <functional>
#include <vector>

/// What is wrong with how the words under `root` stand: cut, over the edge, or on top of each other.
inline QStringList clashes(const QQuickItem* root) {
    struct Word {
        QString text;
        QRectF at;
    };
    std::vector<Word> words;
    QStringList wrong;
    const std::function<void(const QQuickItem*, const QRectF&)> walk = [&](const QQuickItem* item, const QRectF& seen) {
        for (const QQuickItem* child : item->childItems()) {
            // What slides sideways may well be cut at its ends.
            if (!child->isVisible() || child->opacity() < 0.05 || (child->clip() && !qobject_cast<const hermes::ui::ScrollView*>(child))) continue;
            if (const auto* text = qobject_cast<const hermes::ui::Text*>(child); text && !text->text().trimmed().isEmpty()) {
                const double wide = text->width() > 0 ? std::min(text->width(), text->implicitWidth()) : text->implicitWidth();
                const double air = text->implicitHeight() * (text->implicitHeight() > 60 ? 0.25 : 0.18);
                const QRectF whole = text->mapRectToItem(root, QRectF(0, 0, wide, text->implicitHeight())).adjusted(1, air, -1, -air);
                const QRectF at = whole.intersected(seen);
                if (text->cut()) wrong << QStringLiteral("cut: ") + text->text();
                if (whole.left() < -2 || whole.right() > root->width() + 2) wrong << QStringLiteral("over the edge: ") + text->text();
                for (const Word& other : words)
                    if (other.at.intersects(at)) wrong << QStringLiteral("%1 on %2").arg(text->text(), other.text);
                words.push_back({text->text(), at});
            }
            walk(child, child->clip() ? seen.intersected(child->mapRectToItem(root, QRectF(QPointF(), child->size()))) : seen);
        }
    };
    walk(root, QRectF(-1e4, -1e4, 2e4, 2e4));
    return wrong;
}

/// Calls `look` for every size of text on the screens that must bear it, with the scale and the screen.
inline void atEveryScale(const std::function<void(double scale, const QSizeF& screen)>& look) {
    for (const auto& [scale, screen] : {std::pair(1.0, QSizeF(390, 760)), std::pair(1.3, QSizeF(390, 760)), std::pair(1.6, QSizeF(390, 760)), std::pair(1.3, QSizeF(320, 560))}) {
        hermes::ui::type::setScale(scale);
        look(scale, screen);
    }
    hermes::ui::type::setScale(1);
}
