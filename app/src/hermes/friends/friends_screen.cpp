// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends/friends_screen.hpp"

namespace hermes::friends {

FriendsScreen::FriendsScreen(Friends& friends, Account&, GymStore&, QQuickItem* parent) : QQuickItem(parent), friends_(friends) {}

}  // namespace hermes::friends
