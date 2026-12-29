// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/coach_page.hpp"

#include "hermes/gym/parts.hpp"
#include "hermes/gym/site.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QFontMetricsF>

#include <algorithm>
#include <utility>

namespace hermes::gym {

using namespace ui;

namespace {

constexpr Qt::InputMethodHints PLAIN = Qt::ImhNoTextHandles | Qt::ImhNoEditMenu;
constexpr double FOOT = 70;

/// What the user said, in a box as wide as it needs.
class Bubble : public QQuickItem {
public:
    Bubble(const QString& text, QQuickItem* parent)
        : QQuickItem(parent), ground_(new RoundedRect(this)), text_(new Paragraph(text, type::text(16), colors::Ink, this)) {
        ground_->setColor(colors::Raised);
        ground_->setRadius(16);
        text_->setPosition(QPointF(14, 10));
        speakAs(text_, QStringLiteral("You: %1").arg(text));
    }
    double wrap(double width) {
        const double natural = QFontMetricsF(type::text(16)).horizontalAdvance(text_->text()) + 2;
        const double wide = std::min(width - 28, natural);
        setSize(QSizeF(wide + 28, text_->wrap(wide) + 18));
        ground_->setSize(size());
        return height();
    }

private:
    RoundedRect* ground_;
    Paragraph* text_;
};

/// A suggested workout: what it would be, what falls out, and the button that makes it so. Once done, a way back and
/// a way there.
class PlanCard : public QQuickItem {
public:
    PlanCard(const Coach& coach, std::size_t turn, std::size_t number, const GymStore& store, QQuickItem* parent)
        : QQuickItem(parent), ground_(new RoundedRect(this)) {
        const WorkoutPlan& plan = coach.turns()[turn].plans[number];
        const auto done = coach.accepted(turn, number);
        const auto all = store.workouts();
        const auto at = std::ranges::find(all, done ? done->workout : plan.workout, &GymWorkout::id);
        name_ = new Text(plan.name, type::text(18, QFont::Bold), colors::Ink, this);
        speakAsHeading(name_);
        ground_->setColor(colors::Panel);
        ground_->setRadius(18);
        ground_->setBorder(colors::Line, 1);
        const bool change = done ? !done->added : at != all.end();
        std::vector<GymExercise> before;
        if (change) before = done ? done->before : store.exercises(plan.workout);
        const auto same = [](const QString& a) { return [a](const auto& b) { return a.compare(b.name, Qt::CaseInsensitive) == 0; }; };
        for (const PlannedExercise& each : plan.exercises) {
            const bool added = change && std::ranges::none_of(before, same(each.name));
            const QString sets = each.sets == 1 ? QStringLiteral("1 set") : QStringLiteral("%1 sets").arg(each.sets);
            lines_.push_back({new Text(each.name, type::text(16), added ? colors::Ink : colors::Ink2, this),
                              new Text(added ? QStringLiteral("New, %1").arg(sets) : sets, type::text(15), colors::Ink3, this)});
        }
        for (const GymExercise& each : before)
            if (std::ranges::none_of(plan.exercises, same(each.name)))
                lines_.push_back({new Text(each.name, type::text(16), colors::Ink3, this),
                                  new Text(QStringLiteral("Taken out"), type::text(15), colors::Ink3, this)});
        for (const auto& [left, right] : lines_) speakTogether({left, right}, QStringLiteral(", "));
        if (!done) {
            accept = new Button(change ? QStringLiteral("Change %1").arg(at->name) : QStringLiteral("Add workout"),
                                Button::Kind::Primary, this);
            return;
        }
        check_ = new Glyph(Sign::Check, 18, colors::Ink, this);
        done_ = new Text(done->added ? QStringLiteral("Added %1").arg(plan.name) : QStringLiteral("Changed %1").arg(done->name),
                         type::text(16, QFont::DemiBold), colors::Ink, this);
        if (coach.canUndo(turn, number)) undo = new Button(QStringLiteral("Undo"), Button::Kind::Plain, this);
        if (at != all.end()) open = new Button(QStringLiteral("Open"), Button::Kind::Plain, this);
    }
    double wrap(double width) {
        name_->setPosition(QPointF(16, 14));
        double y = 14 + name_->fit(width - 32) + 8;
        for (const auto& [left, right] : lines_) {
            right->setPosition(QPointF(width - 16 - right->implicitWidth(), y));
            left->setPosition(QPointF(16, y));
            y += left->fit(width - 32 - right->implicitWidth() - 12) + 8;
        }
        if (accept) {
            accept->setPosition(QPointF(12, y + 6));
            accept->setSize(QSizeF(width - 24, FOOT_ROW));
        } else {
            double right = width - 4;
            for (Button* button : {open, undo}) {
                if (!button) continue;
                button->setSize(QSizeF(button->implicitWidth(), touch::TARGET));
                right -= button->width();
                button->setPosition(QPointF(right, y + 6 + (FOOT_ROW - touch::TARGET) / 2));
            }
            check_->setPosition(QPointF(16, y + 6 + (FOOT_ROW - check_->height()) / 2));
            done_->setPosition(QPointF(42, y + 6 + (FOOT_ROW - done_->implicitHeight()) / 2));
            done_->setWidth(std::max(1.0, right - 42 - 4));
        }
        setSize(QSizeF(width, y + 6 + FOOT_ROW + 12));
        ground_->setSize(size());
        return height();
    }

private:
    RoundedRect* ground_;
    Text* name_;
    std::vector<std::pair<Text*, Text*>> lines_;
    Glyph* check_ = nullptr;
    Text* done_ = nullptr;
    /// The button's row, as high once it is done, so nothing below moves.
    static constexpr double FOOT_ROW = 50;

public:
    /// Null where there is none to press.
    Button* accept = nullptr;
    Button* undo = nullptr;
    Button* open = nullptr;
};

}  // namespace

AccountPage::AccountPage(Account& account, QQuickItem* parent) : Page(parent), account_(account) {
    setBack(QStringLiteral("Back"));
    connect(&account_, &Account::changed, this, [this] {
        rebuild();
        scrollToTop();
        announce(window(), account_.problem());
    });
    rebuild();
}

AccountPage::State AccountPage::state() const {
    if (account_.signedIn()) return account_.premium() ? State::Premium : State::Free;
    return account_.codeSentTo().isEmpty() ? State::Address : State::Code;
}

void AccountPage::rebuild() {
    const State now = state();
    const QString typed = field_ && now == shown_ ? field_->text() : QString();
    if (field_ && field_->focused()) field_->leave();
    shown_ = now;
    field_ = nullptr;
    clear();
    items_.clear();
    QQuickItem* in = column();
    const auto title = [&](const QString& text) {
        items_.push_back({new Text(text, type::text(27, QFont::Bold), colors::Ink, in), 0});
        speakAsHeading(items_.back().first);
    };
    const auto say = [&](const QString& text, const QColor& color = colors::Ink2) {
        items_.push_back({new Paragraph(text, type::text(16), color, in), 12});
    };
    const auto button = [&](const QString& label, Button::Kind kind, double before, auto act) {
        auto* made = new Button(label, kind, in);
        connect(made, &Pressable::clicked, this, act);
        made->setEnabled(!account_.busy());
        made->setOpacity(account_.busy() ? 0.5 : 1);
        items_.push_back({made, before});
    };
    const auto entry = [&](const QString& hint, Qt::InputMethodHints hints) {
        field_ = new TextField(in);
        field_->setSearch(hint);
        field_->setInputHints(hints | PLAIN);
        field_->setText(typed);
        connect(field_, &TextField::submitted, this, &AccountPage::send);
        items_.push_back({field_, 20});
    };
    if (now == State::Address) {
        title(QStringLiteral("Help with training"));
        say(QStringLiteral("Ask an AI about training, or have a workout planned, changed or reordered. Nothing changes until "
                           "you accept it."));
        say(QStringLiteral("Help is part of premium and needs an account. Everything else works without one."));
        entry(QStringLiteral("Mail address"), Qt::ImhEmailCharactersOnly | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
        button(account_.busy() ? QStringLiteral("Sending") : QStringLiteral("Mail me a code"), Button::Kind::Primary, 12,
               [this] { send(); });
        say(QStringLiteral("Accounts are for people aged 16 and over. Signing in means you accept the terms."), colors::Ink3);
        button(QStringLiteral("Terms"), Button::Kind::Plain, 2, [] { openSite(QLatin1StringView("terms")); });
        button(QStringLiteral("Privacy policy"), Button::Kind::Plain, 0, [] { openSite(QLatin1StringView("privacy")); });
    } else if (now == State::Code) {
        title(QStringLiteral("Check your mail"));
        say(QStringLiteral("A code is on its way to %1. It works for 10 minutes.").arg(account_.codeSentTo()));
        entry(QStringLiteral("Six digits"), Qt::ImhDigitsOnly);
        button(account_.busy() ? QStringLiteral("Signing in") : QStringLiteral("Sign in"), Button::Kind::Primary, 12,
               [this] { send(); });
        button(QStringLiteral("Use another address"), Button::Kind::Plain, 6, [this] { account_.startOver(); });
    } else {
        title(now == State::Premium ? QStringLiteral("Premium") : QStringLiteral("Free account"));
        say(QStringLiteral("Signed in as %1.").arg(account_.email()));
        if (now == State::Free) say(QStringLiteral("Help with training is part of premium, which is not on sale yet."));
        say(QStringLiteral("A question sends your workouts and latest gym sessions through the Hermes server to OpenAI. The "
                           "server does not keep them; OpenAI may for up to 30 days, to look for abuse. Your runs and location are never sent."));
        if (sure_) say(QStringLiteral("This removes the account from the server and ends premium. Your training stays on this phone."), colors::Ink);
        button(QStringLiteral("Sign out"), Button::Kind::Neutral, 20, [this] { account_.signOut(); });
        button(sure_ ? QStringLiteral("Delete it for good") : QStringLiteral("Delete account"), Button::Kind::Plain, 6, [this] {
            if (std::exchange(sure_, true)) return account_.removeAccount();
            rebuild();
        });
    }
    if (!account_.problem().isEmpty()) say(account_.problem(), colors::Ink);
    relay();
}

void AccountPage::send() {
    if (!field_ || field_->text().trimmed().isEmpty() || account_.busy()) return;
    const QString typed = field_->text();
    shown_ == State::Address ? account_.sendCode(typed) : account_.signIn(typed);
}

double AccountPage::lay(double width) {
    double y = 0;
    for (const auto& [item, before] : items_) {
        y += before;
        double x = 0;
        if (auto* text = dynamic_cast<Paragraph*>(item)) {
            text->wrap(width);
        } else if (auto* button = dynamic_cast<Button*>(item)) {
            const bool plain = button->kind() == Button::Kind::Plain;
            button->setSize(plain ? QSizeF(button->implicitWidth(), touch::TARGET) : QSizeF(width, 58));
            if (plain) x = (width - button->width()) / 2;
        } else if (item == field_) {
            item->setSize(QSizeF(width, 52));
        } else {
            item->setSize(QSizeF(width, qobject_cast<Text*>(item)->fit(width)));
        }
        item->setPosition(QPointF(x, y));
        y += item->height();
    }
    return y;
}

CoachPage::CoachPage(Coach& coach, const GymStore& store, const QString& day, QQuickItem* parent)
    : Page(parent), coach_(coach), store_(store), day_(day), ground_(new RoundedRect(this)), field_(new TextField(this)),
      send_(new Button(QStringLiteral("Ask"), Button::Kind::Primary, this)) {
    setBack(QStringLiteral("Back"));
    setAction(QStringLiteral("Account"));
    ground_->setColor(colors::Ground);
    field_->setSearch(type::scale() <= 1 ? QStringLiteral("Ask anything about training") : QStringLiteral("Ask anything"));
    field_->setInputHints(PLAIN);
    connect(field_, &TextField::submitted, this, &CoachPage::send);
    connect(send_, &Pressable::clicked, this, &CoachPage::send);
    connect(&coach_, &Coach::changed, this, [this] {
        rebuild();
        scrollToEnd();
        if (!coach_.waiting()) announce(window(), coach_.problem().isEmpty() ? QStringLiteral("The answer is here") : coach_.problem());
    });
    setFoot(FOOT);
    rebuild();
}

void CoachPage::send() {
    const QString question = field_->text();
    if (question.trimmed().isEmpty() || coach_.waiting()) return;
    field_->leave();
    field_->setText(QString());
    ask(question);
}

double CoachPage::place() const { return static_cast<const ScrollView*>(column()->parentItem())->offset(); }
void CoachPage::setPlace(double place) { static_cast<ScrollView*>(column()->parentItem())->scrollTo(place); }

void CoachPage::ask(const QString& question) { coach_.ask(question, day_); }

void CoachPage::rebuild() {
    clear();
    items_.clear();
    QQuickItem* in = column();
    const auto say = [&](const QString& text, const QColor& color, double before) {
        items_.push_back({new Paragraph(text, type::text(16), color, in), before, false});
    };
    const bool allowed = coach_.allowed();
    for (QQuickItem* each : {static_cast<QQuickItem*>(ground_), static_cast<QQuickItem*>(field_), static_cast<QQuickItem*>(send_)})
        each->setVisible(allowed);
    if (!allowed) {
        items_.push_back({new Paragraph(QStringLiteral("Let an AI read your gym log?"), type::text(27, QFont::Bold), colors::Ink, in), 0, false});
        speakAsHeading(items_.back().item);
        say(QStringLiteral("Answers are written by an AI from OpenAI. It can be wrong, and it is no doctor."), colors::Ink2, 12);
        say(QStringLiteral("Each question sends OpenAI your workouts, your latest gym sessions and this talk, through the Hermes server. "
                           "OpenAI may keep them for up to 30 days, to look for abuse. Your name, mail address, runs and location are "
                           "never sent."), colors::Ink2, 12);
        say(QStringLiteral("You can take this back in the settings."), colors::Ink2, 12);
        auto* allow = new Button(QStringLiteral("Allow"), Button::Kind::Primary, in);
        connect(allow, &Pressable::clicked, this, [this] { coach_.setAllowed(true); });
        items_.push_back({allow, 20, false});
        auto* policy = new Button(QStringLiteral("Privacy policy"), Button::Kind::Neutral, in);
        connect(policy, &Pressable::clicked, this, [] { openSite(QLatin1StringView("privacy")); });
        items_.push_back({policy, 10, false});
        return relay();
    }
    if (coach_.turns().empty() && !coach_.waiting() && coach_.problem().isEmpty()) {
        items_.push_back({new Text(QStringLiteral("What do you need?"), type::text(27, QFont::Bold), colors::Ink, in), 0, false});
        speakAsHeading(items_.back().item);
        for (const char* idea : {"What should I train today?", "Plan a new leg day", "Which muscles am I missing?"}) {
            const QString question = QLatin1StringView(idea);
            auto* row = new Row(question, QString(), QString(), in);
            row->setChevron();
            connect(row, &Pressable::clicked, this, [this, question] { ask(question); });
            items_.push_back({row, items_.size() == 1 ? 10.0 : 0.0, false});
        }
    }
    for (std::size_t at = 0; at < coach_.turns().size(); ++at) {
        const CoachTurn& turn = coach_.turns()[at];
        if (turn.mine) {
            items_.push_back({new Bubble(turn.text, in), 20, true});
            continue;
        }
        if (!turn.text.isEmpty()) say(turn.text, colors::Ink, 14);
        for (std::size_t number = 0; number < turn.plans.size(); ++number) {
            auto* card = new PlanCard(coach_, at, number, store_, in);
            const auto on = [&](Button* button, auto act) {
                if (button) connect(button, &Pressable::clicked, this, act);
            };
            on(card->accept, [this, at, number] {
                coach_.accept(at, number);
                rebuild();
            });
            on(card->undo, [this, at, number] {
                coach_.undo(at, number);
                rebuild();
            });
            on(card->open, [this, at, number] {
                if (const auto done = coach_.accepted(at, number)) emit openWorkout(done->workout);
            });
            items_.push_back({card, 14, false});
        }
        if (at + 1 < coach_.turns().size()) continue;
        items_.push_back({new Paragraph(QStringLiteral("Written by an AI, which can be wrong."), type::text(14), colors::Ink3, in), 14, false});
        auto* report = new Button(coach_.reported(at) ? QStringLiteral("Reported") : QStringLiteral("Report answer"), Button::Kind::Neutral, in);
        report->setEnabled(!coach_.reported(at));
        connect(report, &Pressable::clicked, this, [this, at] { coach_.report(at); });
        items_.push_back({report, 8, false});
    }
    if (coach_.waiting()) say(QStringLiteral("Thinking"), colors::Ink3, 14);
    if (!coach_.problem().isEmpty()) {
        say(coach_.problem(), colors::Ink, 20);
        auto* again = new Button(QStringLiteral("Ask again"), Button::Kind::Neutral, in);
        connect(again, &Pressable::clicked, this, [this, question = coach_.unanswered()] { ask(question); });
        items_.push_back({again, 12, false});
    }
    send_->setOpacity(coach_.waiting() ? 0.4 : 1);
    send_->setEnabled(!coach_.waiting());
    relay();
}

double CoachPage::lay(double width) {
    double y = 0;
    for (const Item& each : items_) {
        y += y > 0 ? each.before : 0;
        if (auto* text = dynamic_cast<Paragraph*>(each.item)) {
            text->wrap(width);
        } else if (auto* bubble = dynamic_cast<Bubble*>(each.item)) {
            bubble->wrap(width - 40);
        } else if (auto* card = dynamic_cast<PlanCard*>(each.item)) {
            card->wrap(width);
        } else if (auto* row = dynamic_cast<Row*>(each.item)) {
            row->setSize(QSizeF(width, row->tall(width, 56)));
        } else if (dynamic_cast<Button*>(each.item)) {
            each.item->setSize(QSizeF(std::min(width, std::max(140.0, each.item->implicitWidth())), touch::TARGET));
        } else {
            each.item->setSize(QSizeF(width, qobject_cast<Text*>(each.item)->fit(width)));
        }
        each.item->setPosition(QPointF(each.mine ? width - each.item->width() : 0, y));
        y += each.item->height();
    }
    return y;
}

void CoachPage::placeFoot() {
    const double wide = columnWidth();
    ground_->setPosition(QPointF(0, footTop()));
    ground_->setSize(QSizeF(width(), FOOT));
    field_->setPosition(QPointF(touch::GUTTER, footTop() + 8));
    field_->setSize(QSizeF(std::max(0.0, wide - 78), 52));
    send_->setPosition(QPointF(touch::GUTTER + wide - 70, footTop() + 8));
    send_->setSize(QSizeF(70, 52));
}

}  // namespace hermes::gym
