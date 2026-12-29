// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include <functional>

namespace hermes {
class Friends;
}

namespace hermes::ui {
class Button;
class RoundedRect;
class Text;
}  // namespace hermes::ui

namespace hermes::gym {

/// The line at the foot of a finished session that shares it with friends or takes it back, and says which it is.
/// Without an account or friends it leads to where those are made.
class ShareRow : public QQuickItem {
    Q_OBJECT
public:
    /// `share` asks `friends` to share this session.
    ShareRow(Friends& friends, const QString& uid, std::function<void()> share, QQuickItem* parent);
    /// The height it asks for.
    static double high();

signals:
    void openFriends();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    enum class State { Alone, Private, Waiting, Shared, Unknown };
    State state() const;
    void refresh();
    void place();
    void act();

    Friends& friends_;
    QString uid_;
    std::function<void()> share_;
    ui::RoundedRect* line_;
    ui::Text* text_;
    ui::Button* key_ = nullptr;
    State shown_ = State::Alone;
};

}  // namespace hermes::gym
