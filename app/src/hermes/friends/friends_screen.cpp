// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends/friends_screen.hpp"

#include "hermes/account.hpp"
#include "hermes/friends.hpp"
#include "hermes/friends/board_page.hpp"
#include "hermes/friends/feed_page.hpp"
#include "hermes/friends/people_pages.hpp"
#include "hermes/friends/plan_pages.hpp"
#include "hermes/friends/session_page.hpp"
#include "hermes/friends/words.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/gym_store.hpp"
#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QClipboard>
#include <QGuiApplication>
#include <QPointer>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace hermes::friends {

using namespace ui;

namespace {

constexpr double SLIDE = 26;
constexpr qint64 OLD_MS = 60'000;
constexpr qint64 MORE_MS = 10'000;
constexpr std::int64_t AHEAD_MS = 3'600'000;

std::int64_t now() { return QDateTime::currentMSecsSinceEpoch(); }

}  // namespace

FriendsScreen::FriendsScreen(Friends& friends, Account& account, GymStore& gym, QQuickItem* parent)
    : QQuickItem(parent),
      friends_(friends),
      gym_(gym),
      gate_(Gate::SignIn),
      tab_(Tab::Feed),
      measure_(Measure::Time),
      enter_(new Tween(1, [this](double at) {
          if (!page_) return;
          page_->setOpacity(at);
          page_->setX(from_ * (1 - at));
      }, this)) {
    connect(&friends_, &Friends::changed, this, &FriendsScreen::changed);
    connect(&account, &Account::changed, this, &FriendsScreen::changed);
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive && isVisible()) refreshIfOld();
    });
    // "40 min ago" goes on while it is looked at.
    auto* minute = new QTimer(this);
    connect(minute, &QTimer::timeout, this, [this] {
        if (isVisible()) update();
    });
    minute->start(60'000);
    showStart();
    // Whoever listens is connected by then.
    QMetaObject::invokeMethod(this, &FriendsScreen::remindOfPlans, Qt::QueuedConnection);
}

FriendsScreen::Gate FriendsScreen::gate() const {
    if (!friends_.signedIn()) return Gate::SignIn;
    // The first answer comes in parts, which wait for each other.
    if (gate_ == Gate::Wait && friends_.busy()) return Gate::Wait;
    if (friends_.name().isEmpty()) {
        // No name can mean that there is none, or that the server has not said.
        if (gate_ == Gate::Name) return Gate::Name;
        return !asked_ || friends_.busy() || !friends_.problem().isEmpty() ? Gate::Wait : Gate::Name;
    }
    return friends_.friends().empty() ? Gate::First : Gate::Open;
}

void FriendsScreen::changed() {
    if (friends_.busy()) asked_ = true;
    if (!friends_.signedIn()) asked_ = false;
    remindOfPlans();
    if (gate() != gate_) return showStart();
    update();
    if (page_ && !making_) page_->setProblem(friends_.problem());
}

void FriendsScreen::update() {
    // It may open another page, and with that replace itself.
    if (const auto running = update_) running();
}

void FriendsScreen::show(StackPage* page, int depth, std::function<void()> update) {
    if (page_) {
        if (const auto* tab = qobject_cast<TabPage*>(page_)) offsets_[tab_] = tab->offset();
        page_->disconnect(this);
        page_->setFocus(false);
        page_->setVisible(false);
        page_->deleteLater();
    }
    page_ = page;
    making_ = false;
    update_ = std::move(update);
    from_ = depth > depth_ ? SLIDE : depth < depth_ ? -SLIDE : 0;
    const bool slides = depth != depth_;
    depth_ = depth;
    page_->setSize(size());
    if (typing_) page_->setTyping(true);
    page_->setProblem(friends_.problem());
    if (slides) enter_->jump(0);
    enter_->to(1, motion::QUICK + 60);
}

void FriendsScreen::showStart() {
    const Gate before = std::exchange(gate_, gate());
    if (gate_ != before) offsets_.clear();
    switch (gate_) {
        case Gate::SignIn: {
            auto* page = new SignInPage(this);
            connect(page, &SignInPage::openAccount, this, &FriendsScreen::openAccount);
            return show(page, 0, {});
        }
        case Gate::Wait: return showWaiting();
        case Gate::Name: {
            auto* page = new NamePage(this);
            connect(page, &NamePage::chose, this, [this](const QString& name) { friends_.setName(name); });
            return show(page, 0, {});
        }
        case Gate::First: return showPeople();
        case Gate::Open: return showTab(tab_);
    }
}

void FriendsScreen::showWaiting() {
    auto* page = new WaitPage(this);
    connect(page, &WaitPage::again, this, [this] { friends_.refresh(); });
    show(page, 0, [this, page] { page->setBusy(friends_.busy() || !asked_); });
    update();
}

void FriendsScreen::connectTabs(TabPage* page) {
    connect(page, &TabPage::chose, this, &FriendsScreen::showTab);
    connect(page, &TabPage::openPeople, this, &FriendsScreen::showPeople);
    connect(page, &TabPage::pulled, this, [this] {
        sinceRefresh_.start();
        friends_.refresh();
    });
}

void FriendsScreen::showTab(Tab tab) {
    const auto place = [this, tab](TabPage* page, std::function<void()> update) {
        connectTabs(page);
        show(page, 0, std::move(update));
        tab_ = tab;
        page->setBusy(friends_.busy());
        page->scrollBack(offsets_[tab]);
    };
    if (tab == Tab::Feed) {
        const auto feed = [this] {
            std::vector<FeedPage::Entry> all;
            for (SharedSession& each : friends_.feed()) {
                const bool waiting = each.who.me && friends_.state(each.uid) == ShareState::Waiting;
                all.push_back({std::move(each), waiting});
            }
            return all;
        };
        auto* page = new FeedPage(feed(), gym::figureLook(gym_), now(), this);
        connect(page, &FeedPage::open, this, &FriendsScreen::showSession);
        connect(page, &FeedPage::clapped, this, [this](const QString& uid, bool on) { friends_.clap(uid, on); });
        connect(page, &TabPage::nearEnd, this, &FriendsScreen::loadMore);
        return place(page, [this, page, feed] {
            page->show(feed(), now());
            page->setBusy(friends_.busy());
        });
    }
    if (tab == Tab::Board) {
        const auto board = [this] {
            return BoardPage::Board{measure_, friends_.board(measure_), friends_.friends(), friends_.challenges()};
        };
        auto* page = new BoardPage(board(), now(), this);
        connect(page, &BoardPage::measured, this, [this, page, board](Measure measure) {
            measure_ = measure;
            page->show(board(), now());
        });
        connect(page, &BoardPage::newChallenge, this, &FriendsScreen::showNewChallenge);
        connect(page, &BoardPage::joined, this, [this](qint64 id, bool on) { friends_.joinChallenge(id, on); });
        connect(page, &BoardPage::removed, this, [this](qint64 id) { friends_.removeChallenge(id); });
        return place(page, [this, page, board] {
            page->show(board(), now());
            page->setBusy(friends_.busy());
        });
    }
    auto* page = new PlansPage(friends_.plans(), gym::figureLook(gym_), now(), this);
    connect(page, &PlansPage::newPlan, this, &FriendsScreen::showNewPlan);
    connect(page, &PlansPage::open, this, &FriendsScreen::showPlan);
    connect(page, &PlansPage::joined, this, [this](qint64 id, bool on) { friends_.joinPlan(id, on); });
    place(page, [this, page] {
        page->show(friends_.plans(), now());
        page->setBusy(friends_.busy());
    });
}

void FriendsScreen::over(StackPage* page, std::function<void()> update) {
    connect(page, &gym::Page::back, this, &FriendsScreen::showStart);
    show(page, 1, std::move(update));
}

void FriendsScreen::showPeople() {
    const auto people = [this] { return PeoplePage::People{friends_.code(), friends_.name(), friends_.friends()}; };
    const bool start = gate_ == Gate::First;
    auto* page = new PeoplePage(people(), start, this);
    connect(page, &PeoplePage::copied, this, [](const QString& code) { QGuiApplication::clipboard()->setText(code); });
    connect(page, &PeoplePage::shareText, this, &FriendsScreen::shareText);
    connect(page, &PeoplePage::added, this, [this](const QString& code) { friends_.add(code); });
    connect(page, &PeoplePage::renewed, this, [this] { friends_.renewCode(); });
    connect(page, &PeoplePage::named, this, [this](const QString& name) { friends_.setName(name); });
    connect(page, &PeoplePage::removed, this, [this](qint64 id) { friends_.remove(id); });
    const auto update = [page, people] { page->show(people()); };
    start ? show(page, 0, update) : over(page, update);
}

void FriendsScreen::showSession(const QString& uid) {
    const auto find = [this, uid]() -> std::optional<SharedSession> {
        const auto feed = friends_.feed();
        const auto found = std::ranges::find(feed, uid, &SharedSession::uid);
        return found == feed.end() ? std::nullopt : std::optional(*found);
    };
    const auto session = find();
    if (!session) return;
    auto* page = new SessionPage(*session, gym::figureLook(gym_), now(), this);
    const auto latest = [this, page, find, uid] {
        // Taken back meanwhile: what is on screen may still be read.
        if (const auto seen = find())
            page->show(*seen, friends_.comments(uid), seen->who.me && friends_.state(uid) == ShareState::Waiting, now());
    };
    connect(page, &SessionPage::clapped, this, [this, uid](bool on) { friends_.clap(uid, on); });
    connect(page, &SessionPage::commented, this, [this, uid](const QString& text) { friends_.comment(uid, text); });
    connect(page, &SessionPage::commentRemoved, this, [this, uid](qint64 id) { friends_.removeComment(uid, id); });
    connect(page, &SessionPage::unshared, this, [this, uid] {
        friends_.unshare(uid);
        showStart();
    });
    connect(page, &SessionPage::reported, this, [this, page, uid](qint64 comment) {
        friends_.report(uid, comment, [page = QPointer(page), comment] {
            if (page) page->setReported(comment);
        });
    });
    connect(page, &SessionPage::copied, this, [this, session = *session] {
        std::vector<std::pair<QString, int>> exercises;
        for (const SharedSession::Line& line : session.lines) exercises.emplace_back(line.exercise, setCount(line.sets));
        copyWorkout(session.title.isEmpty() ? QStringLiteral("From %1").arg(session.who.name) : session.title, exercises);
    });
    over(page, latest);
    update();
    friends_.loadComments(uid);
}

std::function<void()> FriendsScreen::untilMade(std::function<void(bool)> setBusy) {
    return [this, setBusy = std::move(setBusy)] {
        setBusy(making_ && friends_.busy());
        if (!making_ || friends_.busy()) return;
        making_ = false;
        if (friends_.problem().isEmpty()) return showStart();
        page_->setProblem(friends_.problem());
        page_->showProblem();
    };
}

void FriendsScreen::showNewChallenge() {
    auto* page = new ChallengeForm(QDate::currentDate(), this);
    over(page, untilMade([page](bool busy) { page->setBusy(busy); }));
    connect(page, &ChallengeForm::made, this, [this](const QString& title, Measure measure, qint64 startMs, qint64 endMs) {
        making_ = true;
        friends_.createChallenge(title, measure, startMs, endMs);
    });
}

void FriendsScreen::showPlan(std::int64_t id) {
    const auto find = [this, id]() -> std::optional<Plan> {
        const auto plans = friends_.plans();
        const auto found = std::ranges::find(plans, id, &Plan::id);
        return found == plans.end() ? std::nullopt : std::optional(*found);
    };
    const auto plan = find();
    if (!plan) return;
    auto* page = new PlanPage(*plan, now(), this);
    connect(page, &PlanPage::joined, this, [this, id](bool on) { friends_.joinPlan(id, on); });
    connect(page, &PlanPage::copied, this, [this, plan = *plan] {
        std::vector<std::pair<QString, int>> exercises;
        for (const PlannedExercise& each : plan.exercises) exercises.emplace_back(each.name, each.sets);
        copyWorkout(plan.title, exercises);
    });
    connect(page, &PlanPage::removed, this, [this, id] {
        friends_.removePlan(id);
        showStart();
    });
    over(page, [this, page, find] {
        if (const auto latest = find()) return page->show(*latest, now());
        showStart();
    });
}

void FriendsScreen::showNewPlan() {
    std::vector<PlanForm::Workout> workouts;
    for (const GymWorkout& each : gym_.workouts()) {
        PlanForm::Workout workout{each.name, {}};
        for (const GymExercise& exercise : gym_.exercises(each.id)) workout.exercises.push_back({exercise.name, exercise.sets});
        if (!workout.exercises.empty()) workouts.push_back(std::move(workout));
    }
    auto* page = new PlanForm(workouts, QDateTime::currentDateTime(), this);
    over(page, untilMade([page](bool busy) { page->setBusy(busy); }));
    connect(page, &PlanForm::made, this, [this](const Plan& plan) {
        making_ = true;
        friends_.createPlan(plan);
    });
}

void FriendsScreen::copyWorkout(const QString& name, const std::vector<std::pair<QString, int>>& exercises) {
    std::vector<PlannedExercise> planned;
    for (const auto& [exercise, sets] : exercises)
        // The same exercise twice in a session is one in a workout.
        if (std::ranges::none_of(planned, [&](const PlannedExercise& each) { return each.name.compare(exercise, Qt::CaseInsensitive) == 0; }))
            planned.push_back({exercise, sets});
    if (const std::int64_t made = gym_.setWorkout(0, name, planned)) emit openWorkout(made);
}

void FriendsScreen::loadMore() {
    const std::size_t have = friends_.feed().size();
    if (!friends_.hasMore() || friends_.busy()) return;
    // A page that did not come is not asked for at once again.
    if (have == moreAt_ && sinceMore_.isValid() && sinceMore_.elapsed() < MORE_MS) return;
    moreAt_ = have;
    sinceMore_.start();
    friends_.loadMore();
}

void FriendsScreen::refreshIfOld() {
    if (!friends_.signedIn() || (sinceRefresh_.isValid() && sinceRefresh_.elapsed() < OLD_MS)) return;
    sinceRefresh_.start();
    friends_.refresh();
}

void FriendsScreen::remindOfPlans() {
    std::map<std::int64_t, std::pair<std::int64_t, QString>> wanted;
    for (const Plan& plan : friends_.plans())
        if (plan.imGoing && plan.atMs && *plan.atMs - AHEAD_MS > now()) wanted[plan.id] = {*plan.atMs, plan.title};
    const auto before = std::exchange(reminded_, wanted);
    for (const auto& [id, plan] : before)
        if (!wanted.contains(id) && plan.first - AHEAD_MS > now()) emit remind(static_cast<int>(id), 0, {}, {});
    for (const auto& [id, plan] : wanted) {
        if (const auto old = before.find(id); old != before.end() && old->second == plan) continue;
        emit remind(static_cast<int>(id), plan.first - AHEAD_MS, plan.second,
                    QStringLiteral("Starts at %1").arg(QDateTime::fromMSecsSinceEpoch(plan.first).toString(QStringLiteral("HH:mm"))));
    }
}

void FriendsScreen::goBack() {
    if (canGoBack()) emit page_->back();
}

void FriendsScreen::setTyping(bool typing) {
    if (std::exchange(typing_, typing) != typing && page_) page_->setTyping(typing);
}

void FriendsScreen::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (page_) page_->setSize(next.size());
}

void FriendsScreen::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    // Put into a window already showing, it is asked again once its place there is settled.
    if (change == ItemSceneChange && data.window)
        QMetaObject::invokeMethod(this, [this] {
            if (isVisible()) refreshIfOld();
        }, Qt::QueuedConnection);
    if (change != ItemVisibleHasChanged || !data.boolValue) return;
    update();
    refreshIfOld();
}

}  // namespace hermes::friends
