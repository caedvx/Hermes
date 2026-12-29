// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/share_row.hpp"

namespace hermes::gym {

ShareRow::ShareRow(Friends& friends, const QString&, std::function<void()>, QQuickItem* parent) : QQuickItem(parent), friends_(friends) {}

}  // namespace hermes::gym
