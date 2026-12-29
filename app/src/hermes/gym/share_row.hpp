// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include <functional>

namespace hermes {
class Friends;
}

namespace hermes::gym {

/// The line at the foot of a finished session that shares it with friends or takes it back, and says which it is.
/// Without an account or friends it leads to where those are made.
class ShareRow : public QQuickItem {
    Q_OBJECT
public:
    /// `share` asks `friends` to share this session.
    ShareRow(Friends& friends, const QString& uid, std::function<void()> share, QQuickItem* parent);
    static constexpr double HIGH = 64;

signals:
    void openFriends();

private:
    Friends& friends_;
};

}  // namespace hermes::gym
