// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/friends.hpp"
#include "hermes/friends/stack_page.hpp"
#include "hermes/gym/figure.hpp"

#include <set>

namespace hermes::map {
class MapItem;
}

namespace hermes::ui {
class RoundedRect;
class TextArea;
}  // namespace hermes::ui

namespace hermes::friends {

class ClapKey;
class TwiceButton;

/// One shared session: where or what it was, how much, and what friends said.
class SessionPage : public StackPage {
    Q_OBJECT
public:
    SessionPage(const SharedSession& session, gym::FigureLook look, std::int64_t nowMs, QQuickItem* parent);
    /// `waiting` while it is still on this phone.
    void show(const SharedSession& session, const std::vector<Comment>& comments, bool waiting, std::int64_t nowMs);
    void setTyping(bool typing) override;
    void setReported(std::int64_t comment);
    ui::TextArea* field() const { return field_; }

signals:
    void clapped(bool on);
    void commented(const QString& text);
    void commentRemoved(qint64 id);
    void unshared();
    /// The session, or a comment when `comment` is not 0.
    void reported(qint64 comment);
    void copied();

protected:
    void placeFoot() override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void send();
    void fitFoot(double width);
    TwiceButton* reportButton(std::int64_t comment, const QString& label, QQuickItem* parent);
    void addFacts();
    void addSplits();
    void addComments(const std::vector<Comment>& comments);

    SharedSession session_;
    gym::FigureLook look_;
    bool typing_ = false;
    std::vector<Comment> comments_;
    /// Comments that were reported, and 0 for the session.
    std::set<std::int64_t> reported_;
    std::int64_t nowMs_ = 0;
    bool waiting_ = false;
    bool laid_ = false;
    bool sent_ = false;
    map::MapItem* map_ = nullptr;
    ui::RoundedRect* shade_ = nullptr;
    ui::Text* credit_ = nullptr;
    /// The figure and the numbers beside it, painted once.
    QQuickItem* stage_ = nullptr;
    ui::RoundedRect* ground_;
    ui::RoundedRect* edge_;
    ui::TextArea* field_;
    ui::Button* send_;
};

}  // namespace hermes::friends
