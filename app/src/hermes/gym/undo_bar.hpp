// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include <functional>

namespace hermes::gym {

inline constexpr int UNDO_MS = 6000;

/// Says what was just removed, over the foot of the window `from` is in, with a way to take it back. Goes by itself;
/// a newer one replaces it.
void offerUndo(const QQuickItem* from, const QString& what, std::function<void()> undo);
/// Takes the open offer as if tapped, for tests. False when there is none.
bool takeUndo();

}  // namespace hermes::gym
