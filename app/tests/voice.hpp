// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/ui/scene/pressable.hpp"
#include "hermes/ui/scene/spoken.hpp"

#include <QQuickWindow>

#include <algorithm>
#include <functional>
#include <vector>

/// The window as a screen reader finds it.
class Reader {
public:
    explicit Reader(QQuickWindow& window) : window_(window) { hermes::ui::makeReadable(&window); }

    /// Everything it reads, in order.
    std::vector<QAccessibleInterface*> all() const {
        std::vector<QAccessibleInterface*> found;
        const std::function<void(QAccessibleInterface*)> walk = [&](QAccessibleInterface* at) {
            for (int i = 0; i < at->childCount(); ++i) {
                QAccessibleInterface* child = at->child(i);
                if (child->role() != QAccessible::Pane) found.push_back(child);
                walk(child);
            }
        };
        walk(QAccessible::queryAccessibleInterface(&window_));
        return found;
    }
    QStringList names() const {
        QStringList names;
        for (const QAccessibleInterface* each : all()) names << each->text(QAccessible::Name);
        return names;
    }
    QAccessibleInterface* find(const QString& name) const {
        const auto items = all();
        const auto at = std::ranges::find_if(items, [&](const QAccessibleInterface* each) { return each->text(QAccessible::Name) == name; });
        return at == items.end() ? nullptr : *at;
    }
    /// Does it as the reader would; false when there is no such thing to do.
    bool act(const QString& name, const QString& action = QAccessibleActionInterface::pressAction()) const {
        QAccessibleInterface* at = find(name);
        if (!at || !at->actionInterface() || !at->actionInterface()->actionNames().contains(action)) return false;
        at->actionInterface()->doAction(action);
        return true;
    }
    /// Controls without a name, names said twice in a row, and what can be tapped but not heard.
    QStringList wrong() const {
        QStringList wrong;
        std::vector<const QObject*> heard;
        QString before;
        QAccessible::Role role = QAccessible::NoRole;
        for (QAccessibleInterface* each : all()) {
            const QString name = each->text(QAccessible::Name);
            heard.push_back(each->object());
            if (name.trimmed().isEmpty()) wrong << QStringLiteral("no name: %1").arg(QLatin1StringView(each->object()->metaObject()->className()));
            // A heading may be named like the field below it.
            if (name == before && each->role() == role) wrong << QStringLiteral("twice: ") + name;
            before = name;
            role = each->role();
            if (!each->parent() || each->parent()->indexOfChild(each) < 0) wrong << QStringLiteral("lost: ") + name;
        }
        const std::function<void(const QQuickItem*)> walk = [&](const QQuickItem* item) {
            for (const QQuickItem* child : item->childItems()) {
                if (!child->isVisible() || child->opacity() < 0.05) continue;
                const auto* key = qobject_cast<const hermes::ui::Pressable*>(child);
                if (key && key->isEnabled() && key->acceptedMouseButtons() && std::ranges::find(heard, key) == heard.end())
                    wrong << QStringLiteral("silent: %1 %2").arg(QLatin1StringView(key->metaObject()->className()), hermes::ui::wordsOn(key));
                walk(child);
            }
        };
        walk(window_.contentItem());
        if (heard.empty()) wrong << QStringLiteral("nothing to read");
        return wrong;
    }

private:
    QQuickWindow& window_;
};
