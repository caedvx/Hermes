// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/share_row.hpp"

#include "hermes/friends.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QFontMetricsF>

#include <algorithm>
#include <utility>

namespace hermes::gym {

using namespace ui;

ShareRow::ShareRow(Friends& friends, const QString& uid, std::function<void()> share, QQuickItem* parent)
    : QQuickItem(parent),
      friends_(friends),
      uid_(uid),
      share_(std::move(share)),
      line_(new RoundedRect(this)),
      text_(new Text(QString(), type::text(16), colors::Ink2, this)) {
    line_->setColor(colors::Line);
    connect(&friends_, &Friends::changed, this, &ShareRow::refresh);
    refresh();
    setImplicitHeight(high());
}

double ShareRow::high() { return type::high(64); }

ShareRow::State ShareRow::state() const {
    if (!friends_.signedIn()) return State::Alone;
    switch (friends_.state(uid_)) {
        case ShareState::Waiting: return State::Waiting;
        case ShareState::Shared: return State::Shared;
        case ShareState::Unknown: return State::Unknown;
        case ShareState::Private: break;
    }
    return friends_.name().isEmpty() || friends_.friends().empty() ? State::Alone : State::Private;
}

void ShareRow::refresh() {
    const State now = state();
    if (key_ && now == shown_) return;
    shown_ = now;
    if (key_) {
        key_->disconnect(this);
        key_->setVisible(false);
        std::exchange(key_, nullptr)->deleteLater();
    }
    const auto show = [&](const char* text, const char* label, Button::Kind kind) {
        text_->setText(QLatin1StringView(text));
        key_ = new Button(QLatin1StringView(label), kind, this);
    };
    switch (now) {
        case State::Alone: show("Friends could see this", "Add friends", Button::Kind::Plain); break;
        case State::Private: show("Only you see this", "Share", Button::Kind::Neutral); break;
        case State::Waiting: show("Waiting for a connection", "Stop sharing", Button::Kind::Plain); break;
        case State::Unknown: show("Looking up who sees this", "Stop sharing", Button::Kind::Plain); break;
        case State::Shared: show("Friends see this", "Stop sharing", Button::Kind::Plain); break;
    }
    connect(key_, &Pressable::clicked, this, &ShareRow::act);
    place();
}

void ShareRow::act() {
    switch (shown_) {
        case State::Alone: emit openFriends(); break;
        case State::Private:
            if (share_) share_();
            break;
        case State::Waiting:
        case State::Unknown:
        case State::Shared: friends_.unshare(uid_); break;
    }
}

void ShareRow::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    place();
}

void ShareRow::place() {
    line_->setSize(QSizeF(width(), 1));
    const bool plain = key_->kind() == Button::Kind::Plain;
    key_->setSize(QSizeF(key_->implicitWidth(), touch::TARGET));
    // The words of a plain key end with the row, not its ground.
    key_->setPosition(QPointF(width() - key_->width() + (plain ? 12 : 0), (height() - touch::TARGET) / 2));
    const double room = std::max(1.0, key_->x() - 6);
    double size = 16;
    while (type::scale() <= 1 && size > 13 && QFontMetricsF(type::text(size)).horizontalAdvance(text_->text()) > room) --size;
    text_->setFont(type::text(size));
    text_->setPosition(QPointF(0, (height() - text_->fit(room, 2)) / 2));
}

}  // namespace hermes::gym
