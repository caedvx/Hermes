// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

namespace hermes {
class Account;
class Friends;
class GymStore;
}

namespace hermes::friends {

/// The friends part: the feed, the last seven days and what is planned. One page at a time, like the gym.
class FriendsScreen : public QQuickItem {
    Q_OBJECT
public:
    FriendsScreen(Friends& friends, Account& account, GymStore& gym, QQuickItem* parent = nullptr);
    bool canGoBack() const { return false; }
    void goBack() {}
    /// The keyboard is up.
    void setTyping(bool) {}

signals:
    /// The page to sign in on belongs to the settings.
    void openAccount();
    void openWorkout(qint64 workout);

private:
    Friends& friends_;
};

}  // namespace hermes::friends
