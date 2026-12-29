// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QAccessible>
#include <QString>

#include <functional>
#include <optional>
#include <vector>

class QQuickItem;
class QQuickWindow;

namespace hermes::ui {

/// What a screen reader says about an item and what it can do with it.
struct Speech {
    QString name;
    QAccessible::Role role = QAccessible::StaticText;
    /// What a field or a scale holds.
    QString value;
    /// For something that is on or off, or one choice of several.
    std::optional<bool> on;
    std::function<void()> press;
    /// One step up or down; on a Pane one screen on or back.
    std::function<void(int)> step;
    /// Only for a Pane, which holds others and says nothing itself: brings one of them into view.
    std::function<void(const QQuickItem*)> reveal;
};

// A Text says its words and a Pressable everything written on it. Anything else is silent until told here, and what is
// inside a speaking item is only reached when it can be pressed.

void speak(QQuickItem* item, std::function<Speech()> how);
/// As before, under this name.
void speakAs(QQuickItem* item, const QString& name);
/// Adds what it is about, "Remove, Elin".
void speakAbout(QQuickItem* item, const QString& what);
/// One text for everything written on it.
void speakWhole(QQuickItem* item);
/// The first text says them all, "7.21 Kilometres".
void speakTogether(const std::vector<QQuickItem*>& items, const QString& between = QStringLiteral(" "));
void speakAsHeading(QQuickItem* item);
/// Nothing of it nor in it is said.
void hush(QQuickItem* item);
/// What lies under it in the same parent cannot be reached.
void coverOthers(QQuickItem* item);

/// Everything written on it, in the order it was made.
QString wordsOn(const QQuickItem* item);

/// Makes the window's items known to screen readers and tells them when others come up.
void makeReadable(QQuickWindow* window);
void announce(QQuickWindow* window, const QString& words);

}  // namespace hermes::ui
