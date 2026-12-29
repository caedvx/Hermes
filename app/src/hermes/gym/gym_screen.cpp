// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/gym_screen.hpp"

#include "hermes/coach.hpp"
#include "hermes/gym/coach_page.hpp"
#include "hermes/gym/exercise_page.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/home_page.hpp"
#include "hermes/gym/list_pages.hpp"
#include "hermes/gym/settings_page.hpp"
#include "hermes/gym/share_row.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/gym/summary_page.hpp"
#include "hermes/gym/units.hpp"
#include "hermes/gym/workout_page.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/rest_timer.hpp"
#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QCryptographicHash>
#include <QFontMetricsF>
#include <QtEndian>

#include <algorithm>
#include <cstdlib>
#include <limits>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr double BAR = 80;
constexpr double KEY = 66;
constexpr double SLIDE = 26;
constexpr char ENDED[] = "ended_session";

/// The same number for the same sets; 0 without any.
std::int64_t fingerprint(const GymStore& store, const QString& day) {
    for (const GymDay& each : store.history(7)) {
        if (each.day != day) continue;
        QCryptographicHash hash(QCryptographicHash::Sha256);
        const auto add = [&](const QString& text) { hash.addData(text.toUtf8() + '\n'); };
        add(day);
        for (const GymDay::Entry& entry : each.entries) {
            add(entry.name);
            for (const GymSet& set : entry.sets)
                add(QStringLiteral("%1 %2 %3 %4").arg(set.grams.value_or(-1)).arg(set.reps.value_or(-1)).arg(set.seconds.value_or(-1)).arg(static_cast<int>(set.kind)));
        }
        return qFromBigEndian<qint64>(hash.result().constData());
    }
    return 0;
}
}  // namespace

class RestBar : public QQuickItem {
public:
    RestBar(RestTimer& rest, QQuickItem* parent)
        : QQuickItem(parent),
          rest_(rest),
          ground_(new RoundedRect(this)),
          label_(new Text(QStringLiteral("Rest"), type::text(14), colors::Ink3, this)),
          left_(new Text(QString(), type::text(30, QFont::Bold), colors::Ink, this)),
          less_(new Button(QStringLiteral("−15"), Button::Kind::Plain, this)),
          more_(new Button(QStringLiteral("+15"), Button::Kind::Plain, this)),
          skip_(new Button(QStringLiteral("Skip"), Button::Kind::Neutral, this)) {
        ground_->setColor(levelFoot());
        ground_->setRadius(16);
        ground_->setBorder(colors::Edge, 1);
        speakTogether({label_, left_}, QStringLiteral(", "));
        speakAs(less_, QStringLiteral("15 seconds less"));
        speakAs(more_, QStringLiteral("15 seconds more"));
        speakAbout(skip_, QStringLiteral("rest"));
        connect(less_, &Pressable::clicked, this, [this] { rest_.adjust(-RestTimer::STEP); });
        connect(more_, &Pressable::clicked, this, [this] { rest_.adjust(RestTimer::STEP); });
        connect(skip_, &Pressable::clicked, this, [this] { rest_.stop(); });
        connect(&rest_, &RestTimer::changed, this, &RestBar::refresh);
        refresh();
    }
    bool wanted() const { return rest_.running() || rest_.over(); }
    double tall() const { return type::scale() <= 1 ? BAR : std::max(BAR, 16 + label_->implicitHeight() + left_->implicitHeight()); }

private:
    void refresh() {
        label_->setText(rest_.over() ? QStringLiteral("Rest is over") : QStringLiteral("Rest"));
        left_->setText(rest_.over() ? QStringLiteral("Go") : clock(rest_.seconds()));
        less_->setVisible(rest_.running());
        more_->setVisible(rest_.running());
        skip_->setLabel(rest_.over() ? QStringLiteral("Hide") : QStringLiteral("Skip"));
    }
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        QQuickItem::geometryChange(next, previous);
        ground_->setSize(next.size());
        label_->setPosition(QPointF(18, 13));
        left_->setPosition(QPointF(18, type::scale() <= 1 ? 30 : 12 + label_->implicitHeight()));
        double x = next.width() - 12;
        // Narrower where the time asks for the room.
        const double wide = std::min(KEY, (next.width() - 48 - QFontMetricsF(type::text(30, QFont::Bold)).horizontalAdvance(QStringLiteral("0:00"))) / 3);
        for (Button* button : {skip_, more_, less_}) {
            x -= wide;
            button->setPosition(QPointF(x, (next.height() - touch::TARGET) / 2));
            button->setSize(QSizeF(wide, touch::TARGET));
            x -= 6;
        }
    }

    RestTimer& rest_;
    RoundedRect* ground_;
    Text* label_;
    Text* left_;
    Button* less_;
    Button* more_;
    Button* skip_;
};

GymScreen::GymScreen(GymStore& store, RestTimer& rest, Account& account, Coach& coach, const QString& day, QQuickItem* parent)
    : QQuickItem(parent),
      store_(store),
      rest_(rest),
      account_(account),
      coach_(coach),
      day_(day),
      enter_(new Tween(1, [this](double at) {
          if (!page_) return;
          page_->setOpacity(at);
          page_->setX(from_ * (1 - at));
      }, this)),
      bar_(new RestBar(rest, this)) {
    bar_->setZ(1);
    connect(&rest_, &RestTimer::changed, this, &GymScreen::place);
    connect(&account_, &Account::changed, this, [this, had = account_.premium()]() mutable {
        const bool has = account_.premium();
        if (std::exchange(had, has) == has) return;
        // Premium opens help for whoever was signing in for it, and closes it when it ends.
        if (has ? qobject_cast<AccountPage*>(page_) != nullptr : qobject_cast<CoachPage*>(page_) != nullptr) showHelp(helpFrom_);
    });
    readUnit(store_);
    showHome();
}

std::optional<GymWorkout> GymScreen::find(std::int64_t workout) const {
    const auto all = store_.workouts();
    const auto found = std::ranges::find(all, workout, &GymWorkout::id);
    return found == all.end() ? std::nullopt : std::optional(*found);
}

void GymScreen::show(Page* page, int depth) {
    if (const auto* help = qobject_cast<CoachPage*>(page_)) left_ = {coach_.turns().size(), help->place(), help->field()->text()};
    if (fromHelp_) ++depth;
    if (page_) {
        page_->disconnect(this);
        // Numbers still being typed are stored as the field loses focus.
        page_->setFocus(false);
        page_->setVisible(false);
        page_->deleteLater();
    }
    page_ = page;
    from_ = depth > depth_ ? SLIDE : depth < depth_ ? -SLIDE : 0;
    depth_ = depth;
    place();
    enter_->jump(0.0);
    enter_->to(1, motion::QUICK + 60);
}

void GymScreen::showHome() {
    fromHelp_ = false;
    auto* page = new HomePage(store_, day_, chosen_, this);
    connect(page, &HomePage::chose, this, [this](qint64 id) { chosen_ = id; });
    connect(page, &HomePage::openWorkout, this, [this](qint64 id) { showWorkout(id); });
    connect(page, &HomePage::openExercise, this, [this](qint64 id, qint64 exercise) { showExercise(id, exercise); });
    connect(page, &HomePage::openSummary, this, [this](qint64 id) { showSummary(id); });
    connect(page, &HomePage::addExercises, this, [this](qint64 id) { showLibrary(id, false); });
    connect(page, &HomePage::openSettings, this, [this] { showSettings(); });
    connect(page, &HomePage::ask, this, [this] { showHelp(); });
    connect(page, &HomePage::newWorkout, this, [this] {
        showEdit(store_.addWorkout(QStringLiteral("New workout")));
        if (auto* edit = qobject_cast<EditPage*>(page_)) edit->nameField()->focusField();
    });
    show(page, 0);
}

void GymScreen::showSettings() {
    auto* page = new SettingsPage(store_, rest_, account_.premium() ? QStringLiteral("Active") : QStringLiteral("Off"), this);
    connect(page, &Page::back, this, [this] { showHome(); });
    page->setNotice(notice_);
    connect(page, &SettingsPage::backUp, this, &GymScreen::backUp);
    connect(page, &SettingsPage::restore, this, &GymScreen::restore);
    connect(page, &SettingsPage::importRuns, this, &GymScreen::importRuns);
    connect(page, &SettingsPage::exportAll, this, &GymScreen::exportAll);
    if (sharing_.shareAll) page->setSharing(sharing_);
    connect(page, &SettingsPage::openAccount, this, [this] {
        helpFrom_ = 0;
        showAccount();
    });
    connect(page, &SettingsPage::openWorkout, this, [this](qint64 id) { showWorkout(id); });
    show(page, 1);
}

void GymScreen::setNotice(const QString& text) {
    notice_ = text;
    if (auto* page = qobject_cast<SettingsPage*>(page_)) page->setNotice(text);
}

void GymScreen::showSummary(std::int64_t id) { showSummary(id, {}); }

void GymScreen::showSummary(std::int64_t id, const std::pair<std::int64_t, QString>& best) {
    const auto workout = find(id);
    if (!workout) return showHome();
    auto* page = new SummaryPage(store_, day_, QStringLiteral("%1 done").arg(workout->name), store_.exercises(id), QString(), this, best);
    if (shareRow_ && fingerprint(store_, day_)) page->setShareRow(shareRow_(day_, page), ShareRow::high());
    connect(page, &Page::back, this, [this, day = day_] {
        showHome();
        endSession(day);
    });
    show(page, 3);
}

void GymScreen::endSession(const QString& day) {
    const std::int64_t now = fingerprint(store_, day);
    if (now == 0 || now == store_.setting(ENDED, 0)) return;
    store_.set(ENDED, now);
    emit sessionEnded(day);
}

void GymScreen::showCoach() {
    fromHelp_ = false;
    auto* page = new CoachPage(coach_, store_, day_, this);
    connect(page, &Page::back, this, &GymScreen::leaveHelp);
    connect(page, &Page::action, this, [this] { showAccount(); });
    connect(page, &CoachPage::openWorkout, this, [this](qint64 id) {
        chosen_ = id;
        fromHelp_ = true;
        showWorkout(id);
    });
    page->field()->setText(left_.typed);
    show(page, 1);
    // An answer that came meanwhile is what they want to see.
    page->setPlace(left_.turns == coach_.turns().size() ? left_.place : std::numeric_limits<double>::max());
}

void GymScreen::showHelp(std::int64_t from) {
    helpFrom_ = from;
    account_.premium() ? showCoach() : showAccount();
}

void GymScreen::leaveHelp() {
    const std::int64_t from = std::exchange(helpFrom_, 0);
    from ? showWorkout(from) : showHome();
}

void GymScreen::showAccount() {
    fromHelp_ = false;
    account_.refresh();
    auto* page = new AccountPage(account_, this);
    connect(page, &Page::back, this, &GymScreen::leaveHelp);
    show(page, 1);
}

void GymScreen::showWorkout(std::int64_t id) {
    const auto workout = find(id);
    if (!workout) return showHome();
    // Another workout than the one help opened: whoever shows it starts afresh.
    if (chosen_ != id) fromHelp_ = false;
    chosen_ = id;
    auto* page = new WorkoutPage(store_, day_, *workout, account_.premium(), this);
    if (fromHelp_) page->setFrom(QStringLiteral("AI help"));
    connect(page, &Page::back, this, [this] { fromHelp_ ? showCoach() : showHome(); });
    connect(page, &Page::action, this, [this, id] { showEdit(id); });
    connect(page, &WorkoutPage::ask, this, [this, id] { showHelp(id); });
    connect(page, &WorkoutPage::finished, this, [this, id] {
        rest_.stop();
        showSummary(id);
    });
    connect(page, &WorkoutPage::addExercises, this, [this, id] { showLibrary(id, false); });
    connect(page, &WorkoutPage::openExercise, this, [this, id](qint64 exercise) { showExercise(id, exercise); });
    show(page, 1);
}

void GymScreen::showExercise(std::int64_t id, std::int64_t exercise) {
    const auto workout = find(id);
    if (!workout) return showHome();
    if (rest_.over()) rest_.stop();
    chosen_ = id;
    const auto* before = qobject_cast<ExercisePage*>(page_);
    const QString news = before && rest_.running() ? before->news() : QString();
    auto* page = new ExercisePage(store_, rest_, day_, *workout, exercise, this);
    page->setNews(news);
    connect(page, &Page::back, this, [this, id] { showWorkout(id); });
    connect(page, &ExercisePage::openExercise, this, [this, id](qint64 other) { showExercise(id, other); });
    connect(page, &ExercisePage::workoutDone, this, [this, id, exercise, page] {
        const QString best = page->news();
        rest_.stop();
        showSummary(id, {exercise, best});
    });
    show(page, 2);
}

void GymScreen::showEdit(std::int64_t id) {
    const auto workout = find(id);
    if (!workout) return showHome();
    auto* page = new EditPage(store_, *workout, this);
    connect(page, &Page::back, this, [this, id] { showWorkout(id); });
    connect(page, &EditPage::openOwn, this, [this, id](qint64 exercise) { showOwn(id, exercise); });
    connect(page, &EditPage::removed, this, [this] { showHome(); });
    connect(page, &EditPage::addExercises, this, [this, id] { showLibrary(id, true); });
    show(page, 2);
}

void GymScreen::showOwn(std::int64_t id, std::int64_t exercise) {
    const auto workout = find(id);
    if (!workout) return showHome();
    auto* page = new OwnPage(store_, workout->name, exercise, this);
    connect(page, &Page::back, this, [this, id] { showEdit(id); });
    connect(page, &OwnPage::added, this, [this, id] { showEdit(id); });
    show(page, 3);
}

void GymScreen::showLibrary(std::int64_t id, bool fromEdit) {
    const auto workout = find(id);
    if (!workout) return showHome();
    auto* page = new PickPage(store_, *workout, this);
    connect(page, &Page::back, this, [this, id, fromEdit] { fromEdit ? showEdit(id) : showWorkout(id); });
    connect(page, &PickPage::makeOwn, this, [this, id, fromEdit, workout](const QString& name) {
        auto* own = new OwnPage(store_, *workout, name, this);
        connect(own, &Page::back, this, [this, id, fromEdit] { showLibrary(id, fromEdit); });
        connect(own, &OwnPage::added, this, [this, id, fromEdit] { showLibrary(id, fromEdit); });
        show(own, 4);
    });
    show(page, 3);
}

void GymScreen::goBack() {
    if (canGoBack()) emit page_->back();
}

void GymScreen::setDay(const QString& day) {
    if (day_ == day) return;
    day_ = day;
    chosen_ = 0;
    showHome();
}

void GymScreen::setTyping(bool typing) {
    if (typing_ == typing) return;
    typing_ = typing;
    place();
}

void GymScreen::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    place();
}

void GymScreen::itemChange(ItemChange change, const ItemChangeData& data) {
    QQuickItem::itemChange(change, data);
    if (change != ItemVisibleHasChanged || !page_) return;
    if (!data.boolValue) seen_ = store_.changes();
    // The history may have corrected today's sets meanwhile.
    else if (seen_ != 0 && std::exchange(seen_, 0) != store_.changes()) {
        if (const auto* exercise = qobject_cast<ExercisePage*>(page_)) showExercise(chosen_, exercise->exercise());
        else if (qobject_cast<WorkoutPage*>(page_)) showWorkout(chosen_);
        else if (qobject_cast<HomePage*>(page_)) showHome();
    }
}

void GymScreen::place() {
    const bool training = qobject_cast<ExercisePage*>(page_) || qobject_cast<SummaryPage*>(page_);
    if (std::exchange(immersed_, training) != training) emit immersed(training);
    // The exercise shows its rest itself.
    const bool shown = bar_->wanted() && !typing_ && !training;
    bar_->setVisible(shown);
    bar_->setPosition(QPointF(touch::GUTTER, height() - bar_->tall() - 10));
    bar_->setSize(QSizeF(std::max(0.0, width() - 2 * touch::GUTTER), bar_->tall()));
    if (!page_) return;
    page_->setSize(size());
    page_->setCovered(shown ? bar_->tall() + 18 : 0);
}

}  // namespace hermes::gym
