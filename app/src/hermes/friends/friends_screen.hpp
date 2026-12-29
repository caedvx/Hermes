// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include <QElapsedTimer>

#include <functional>
#include <map>
#include <optional>

namespace hermes {
class Account;
class Friends;
class GymStore;
enum class Measure;
struct Plan;
struct SharedSession;
}  // namespace hermes

namespace hermes::ui {
class Tween;
}

namespace hermes::friends {

class StackPage;
class TabPage;
enum class Tab;

/// The friends part: the feed, the last seven days and what is planned. One page at a time, like the gym.
class FriendsScreen : public QQuickItem {
    Q_OBJECT
public:
    FriendsScreen(Friends& friends, Account& account, GymStore& gym, QQuickItem* parent = nullptr);
    bool canGoBack() const { return depth_ > 0; }
    void goBack();
    /// The keyboard is up.
    void setTyping(bool typing);
    StackPage* page() const { return page_; }

    /// The start: the tab shown last, or whatever is still missing before there is one.
    void showStart();
    void showTab(Tab tab);
    void showPeople();
    void showSession(const QString& uid);
    void showNewChallenge();
    void showPlan(std::int64_t plan);
    void showNewPlan();

signals:
    /// The page to sign in on belongs to the settings.
    void openAccount();
    void openWorkout(qint64 workout);
    /// A message for the phone's own share sheet.
    void shareText(const QString& text);
    /// An alert an hour before session `number`; `atMs` 0 takes it back. The same one may come again after a start.
    void remind(int number, qint64 atMs, const QString& title, const QString& text);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    /// What must happen before there is a feed.
    enum class Gate { SignIn, Wait, Name, First, Open };
    Gate gate() const;
    void changed();
    void update();
    /// Shows `page`; `update` gives it what is new.
    void show(StackPage* page, int depth, std::function<void()> update);
    void showWaiting();
    /// A page over the start: back leads there.
    void over(StackPage* page, std::function<void()> update);
    void connectTabs(TabPage* page);
    void refreshIfOld();
    void loadMore();
    void remindOfPlans();
    void copyWorkout(const QString& name, const std::vector<std::pair<QString, int>>& exercises);
    /// Closes a form once what it made is there, and leaves it open when that failed.
    std::function<void()> untilMade(std::function<void(bool busy)> setBusy);

    Friends& friends_;
    GymStore& gym_;
    StackPage* page_ = nullptr;
    std::function<void()> update_;
    int depth_ = 0;
    Gate gate_;
    Tab tab_;
    Measure measure_;
    std::map<Tab, double> offsets_;
    bool typing_ = false;
    bool making_ = false;
    /// The server was asked who this is.
    bool asked_ = false;
    std::map<std::int64_t, std::pair<std::int64_t, QString>> reminded_;
    QElapsedTimer sinceRefresh_;
    QElapsedTimer sinceMore_;
    std::size_t moreAt_ = 0;
    ui::Tween* enter_;
    double from_ = 0;
};

}  // namespace hermes::friends
