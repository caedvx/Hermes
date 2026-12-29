// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/friends/tab_page.hpp"
#include "hermes/friends.hpp"
#include "hermes/gym/figure.hpp"
#include "hermes/ui/scene/pressable.hpp"

namespace hermes::friends {

class ClapKey;
class Thumb;

/// One shared session in the feed.
class FeedRow : public ui::Pressable {
    Q_OBJECT
public:
    FeedRow(gym::FigureLook look, QQuickItem* parent);
    void show(const SharedSession& session, bool waiting, std::int64_t nowMs);
    const QString& uid() const { return session_.uid; }
    /// The height it asks for at this width.
    double tall(double width);

signals:
    void clapped(bool on);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void place();
    double write(double width);
    gym::FigureLook look_;
    SharedSession session_;
    bool drawn_ = false;
    ui::RoundedRect* ground_;
    ui::RoundedRect* line_;
    Thumb* thumb_;
    ui::Text* head_;
    ui::Text* facts_;
    ui::Text* when_;
    ClapKey* clap_;
};

class FeedPage : public TabPage {
    Q_OBJECT
public:
    struct Entry {
        SharedSession session;
        /// Shared, and still on this phone.
        bool waiting = false;
    };
    FeedPage(const std::vector<Entry>& feed, gym::FigureLook look, std::int64_t nowMs, QQuickItem* parent);
    void show(const std::vector<Entry>& feed, std::int64_t nowMs);

signals:
    void open(const QString& uid);
    void clapped(const QString& uid, bool on);

private:
    gym::FigureLook look_;
    std::vector<FeedRow*> rows_;
};

}  // namespace hermes::friends
