// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends/plan_pages.hpp"

#include "hermes/friends/pieces.hpp"
#include "hermes/friends/same.hpp"
#include "hermes/friends/words.hpp"
#include "hermes/gym/toggle.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QLocale>

#include <algorithm>
#include <array>
#include <utility>

namespace hermes::friends {

using namespace ui;

namespace {

constexpr std::array SPORTS{Sport::Run, Sport::Ride, Sport::Walk, Sport::Hike};
constexpr int DAYS = 14;
constexpr int QUARTERS = 96;
constexpr int FARTHEST = 300;
constexpr double ROW = 92;

QString contents(const Plan& plan) {
    if (plan.cardio) return plan.meters >= 50 ? QStringLiteral("%1, %2").arg(nameText(plan.sport), kmText(plan.meters)) : nameText(plan.sport);
    return plan.exercises.size() == 1 ? QStringLiteral("1 exercise") : QStringLiteral("%1 exercises").arg(plan.exercises.size());
}

void showThumb(Thumb* thumb, const Plan& plan, gym::FigureLook look) {
    if (!plan.cardio) return thumb->showMuscles(musclesOf(plan.exercises), look);
    if (plan.meters < 50) return thumb->showSign(gym::Sign::Route);
    QString km = kmText(plan.meters).chopped(3);
    if (km.endsWith(QStringLiteral(".0"))) km.chop(2);
    thumb->showWords(km, QStringLiteral("km"));
}

Button* joinButton(const Plan& plan, QQuickItem* parent) {
    auto* made = new Button(plan.imGoing ? QStringLiteral("Going") : QStringLiteral("Join"),
                            plan.imGoing ? Button::Kind::Plain : Button::Kind::Neutral, parent);
    return made;
}

class PlanRow : public Pressable {
public:
    PlanRow(const Plan& plan, gym::FigureLook look, std::int64_t nowMs, QQuickItem* parent)
        : Pressable(parent),
          ground_(new RoundedRect(this)),
          line_(new RoundedRect(this)),
          thumb_(new Thumb(this)),
          lines_{new Text(plan.title, type::text(17, QFont::DemiBold), colors::Ink, this),
                 new Text(plan.atMs ? planText(*plan.atMs, nowMs) : contents(plan), type::text(15), colors::Ink2, this),
                 new Text(plan.atMs ? goingText(plan.going, plan.imGoing) : QStringLiteral("From %1").arg(plan.who.me ? QStringLiteral("you") : plan.who.name),
                          type::text(14), colors::Ink3, this)} {
        ground_->setRadius(10);
        line_->setColor(colors::Line);
        showThumb(thumb_, plan, look);
        connect(this, &Pressable::pressedChanged, this,
                [this](bool pressed) { ground_->setColor(pressed ? colors::white(0.06) : QColor(Qt::transparent)); });
        if (plan.atMs) join = joinButton(plan, this);
        if (join) speakAbout(join, plan.title);
    }
    Button* join = nullptr;
    double place(double width) {
        constexpr double JOIN = 76;
        // On a narrow screen the day and the hour need the room.
        thumb_->setVisible(width >= 300 * std::max(1.0, type::scale()));
        const double left = thumb_->isVisible() ? THUMB + 14 : 0;
        const double wide = width - left - (join ? JOIN + 10 : 0);
        double words = 0;
        for (Text* each : lines_) words += each->fit(wide, 2);
        const double row = type::scale() <= 1 ? ROW : std::max(ROW, words + 22);
        setSize(QSizeF(width, row));
        ground_->setPosition(QPointF(-10, 2));
        ground_->setSize(QSizeF(width + 20, row - 4));
        line_->setPosition(QPointF(0, row - 1));
        line_->setSize(QSizeF(width, 1));
        thumb_->setPosition(QPointF(0, (row - THUMB) / 2));
        if (join) {
            join->setSize(QSizeF(JOIN, touch::TARGET));
            join->setPosition(QPointF(width - JOIN, (row - touch::TARGET) / 2));
        }
        double y = (row - 2) / 2;
        for (const Text* each : lines_) y -= each->implicitHeight() / 2;
        for (Text* each : lines_) {
            each->setPosition(QPointF(left, y));
            y += each->implicitHeight() + 1;
        }
        return row;
    }

private:
    RoundedRect* ground_;
    RoundedRect* line_;
    Thumb* thumb_;
    std::array<Text*, 3> lines_;
};

/// Minus, a large number, plus.
class Stepper : public QQuickItem {
public:
    Stepper(Text* value, QQuickItem* parent)
        : QQuickItem(parent), less(new gym::Key(gym::Sign::Minus, true, this)), more(new gym::Key(gym::Sign::Plus, true, this)), value_(value) {
        value->setParentItem(this);
    }
    double place(double width) {
        constexpr double HIGH = 60;
        constexpr double KEY = 72;
        less->setSize(QSizeF(KEY, HIGH));
        more->setSize(QSizeF(KEY, HIGH));
        more->setPosition(QPointF(width - KEY, 0));
        value_->setWidth(0);
        value_->setPosition(QPointF((width - value_->implicitWidth()) / 2, (HIGH - value_->implicitHeight()) / 2));
        setSize(QSizeF(width, HIGH));
        return HIGH;
    }
    gym::Key* less;
    gym::Key* more;

private:
    Text* value_;
};

}  // namespace

PlansPage::PlansPage(const std::vector<Plan>& plans, gym::FigureLook look, std::int64_t nowMs, QQuickItem* parent)
    : TabPage(Tab::Plans, parent), look_(look) {
    show(plans, nowMs);
}

void PlansPage::show(const std::vector<Plan>& plans, std::int64_t nowMs) {
    if (std::exchange(laid_, true) && same(plans, plans_) && sameMinute(nowMs, nowMs_)) return;
    plans_ = plans;
    nowMs_ = nowMs;
    restart();
    connect(headingWith(QStringLiteral("Together"), QStringLiteral("New"), 0), &Pressable::clicked, this, &PlansPage::newPlan);
    const auto list = [&](bool timed) {
        bool any = false;
        for (const Plan& plan : plans) {
            if (plan.atMs.has_value() != timed) continue;
            any = true;
            auto* row = new PlanRow(plan, look_, nowMs, column());
            connect(row, &Pressable::clicked, this, [this, id = plan.id] { emit open(id); });
            if (row->join) connect(row->join, &Pressable::clicked, this, [this, id = plan.id, on = !plan.imGoing] { emit joined(id, on); });
            add(row, 0, [row](double width) { return row->place(width); });
        }
        return any;
    };
    if (!list(true))
        say(QStringLiteral("Nothing planned. Pick a workout or a distance, a day and a time, and see who joins."), type::text(15), colors::Ink3, 2);
    if (std::ranges::any_of(plans, [](const Plan& plan) { return !plan.atMs; })) {
        heading(QStringLiteral("Workouts to copy"), 28);
        list(false);
    }
    relay();
}

PlanPage::PlanPage(const Plan& plan, std::int64_t nowMs, QQuickItem* parent) : StackPage(parent) {
    setBack(QStringLiteral("Friends"));
    show(plan, nowMs);
}

void PlanPage::show(const Plan& plan, std::int64_t nowMs) {
    if (std::exchange(laid_, true) && same(plan, plan_) && sameMinute(nowMs, nowMs_)) return;
    plan_ = plan;
    nowMs_ = nowMs;
    restart();
    QQuickItem* in = column();
    title(plan.title);
    const QString from = plan.who.me ? QStringLiteral("you") : plan.who.name;
    if (plan.atMs) say(planText(*plan.atMs, nowMs), type::text(17, QFont::DemiBold), colors::Ink, 4);
    say(QStringLiteral("%1, from %2").arg(contents(plan), from), type::text(15), colors::Ink2, 4);
    if (plan.atMs) {
        auto* join = new Button(plan.imGoing ? QStringLiteral("I can't make it") : QStringLiteral("Join"),
                                plan.imGoing ? Button::Kind::Neutral : Button::Kind::Primary, in);
        connect(button(join, 20), &Pressable::clicked, this, [this, on = !plan.imGoing] { emit joined(on); });
        heading(QStringLiteral("Going"), 26);
        QStringList names;
        if (plan.imGoing) names << QStringLiteral("You");
        for (const Friend& each : plan.going)
            if (!each.me) names << each.name;
        say(names.empty() ? QStringLiteral("Nobody yet") : names.join(QStringLiteral(", ")), 6);
    }
    if (!plan.cardio && !plan.exercises.empty()) {
        heading(QStringLiteral("Exercises"), 26);
        double before = 4;
        for (const PlannedExercise& each : plan.exercises) {
            auto* row = new gym::Row(each.name, QString(), each.sets == 1 ? QStringLiteral("1 set") : QStringLiteral("%1 sets").arg(each.sets), in);
            row->setAcceptedMouseButtons(Qt::NoButton);
            row->setHairline(&each != &plan.exercises.back());
            add(row, std::exchange(before, 0), [row](double width) {
                row->setSize(QSizeF(width, row->tall(width, 50)));
                return row->height();
            });
        }
        if (!plan.who.me)
            connect(button(new Button(QStringLiteral("Copy this workout"), Button::Kind::Neutral, in), 16), &Pressable::clicked, this, &PlanPage::copied);
    }
    if (plan.who.me)
        connect(button(new TwiceButton(QStringLiteral("Delete"), QStringLiteral("Tap again to delete it for everyone"), in), 16),
                &TwiceButton::confirmed, this, &PlanPage::removed);
    relay();
}

PlanForm::PlanForm(const std::vector<Workout>& workouts, const QDateTime& now, QQuickItem* parent)
    : StackPage(parent),
      workouts_(workouts),
      now_(now),
      cardio_(workouts.empty()),
      title_(new TextField(column())),
      kind_(new gym::Segments({QStringLiteral("Workout"), QStringLiteral("Cardio")}, column())),
      sport_(new gym::Segments({nameText(Sport::Run), nameText(Sport::Ride), nameText(Sport::Walk), nameText(Sport::Hike)}, column())),
      dateSwitch_(new gym::Toggle(QStringLiteral("Do it together"), true, column())),
      distanceText_(new Text(QString(), type::text(34, QFont::Bold), colors::Ink, column())),
      timeText_(new Text(QString(), type::text(34, QFont::Bold), colors::Ink, column())),
      hint_(new Text(QString(), type::text(15), colors::Ink3, column())),
      make_(new Button(QStringLiteral("Share plan"), Button::Kind::Primary, column())) {
    setBack(QStringLiteral("Friends"));
    QStringList days{QStringLiteral("Today"), QStringLiteral("Tomorrow")};
    for (int i = 2; i < DAYS; ++i) days << QLocale(QLocale::English).toString(now.date().addDays(i), QStringLiteral("ddd d"));
    day_ = new gym::Segments(days, column());
    // The usual hour, or the next day's when that is over.
    day_->select(now.time() < QTime(17, 30) ? 0 : 1);
    connect(day_, &gym::Segments::chosen, this, &PlanForm::changed);
    kind_->select(cardio_ ? 1 : 0);
    connect(kind_, &gym::Segments::chosen, this, [this](int index) {
        cardio_ = index == 1;
        rebuild();
    });
    sport_->select(0);
    connect(sport_, &gym::Segments::chosen, this, &PlanForm::changed);
    connect(dateSwitch_, &gym::Toggle::switched, this, [this](bool on) {
        dated_ = on;
        rebuild();
    });
    auto* distance = new Stepper(distanceText_, column());
    connect(distance->less, &gym::Key::struck, this, [this] { farther(-1); });
    connect(distance->more, &gym::Key::struck, this, [this] { farther(1); });
    speakAs(distance->less, QStringLiteral("Shorter"));
    speakAs(distance->more, QStringLiteral("Farther"));
    distance_ = distance;
    auto* time = new Stepper(timeText_, column());
    connect(time->less, &gym::Key::struck, this, [this] { step(-1); });
    connect(time->more, &gym::Key::struck, this, [this] { step(1); });
    speakAs(time->less, QStringLiteral("15 minutes earlier"));
    speakAs(time->more, QStringLiteral("15 minutes later"));
    time_ = time;
    title_->setSearch(QStringLiteral("Name, if you like"));
    title_->setInputHints(Qt::ImhNoTextHandles | Qt::ImhNoEditMenu);
    connect(title_, &TextField::submitted, title_, &TextField::leave);
    connect(make_, &Pressable::clicked, this, [this] {
        title_->leave();
        Plan plan;
        plan.title = name();
        plan.cardio = cardio_;
        if (timed()) plan.atMs = at().toMSecsSinceEpoch();
        if (cardio_) {
            plan.sport = SPORTS[static_cast<std::size_t>(sport_->selected())];
            plan.meters = kilometres_ * 1000;
        } else {
            plan.exercises = workouts_[workout_].exercises;
        }
        emit made(plan);
    });
    rebuild();
}

void PlanForm::rebuild() {
    const std::vector<QQuickItem*> all{title_, kind_, sport_, day_, dateSwitch_, distance_, time_, hint_, make_};
    restart(all);
    for (QQuickItem* each : all) each->setVisible(false);
    const auto put = [this](QQuickItem* item, double before, double high) {
        item->setVisible(true);
        add(item, before, [item, high](double width) {
            item->setSize(QSizeF(width, high));
            return high;
        });
    };
    title(QStringLiteral("New plan"));
    put(kind_, 16, 54);
    if (cardio_) {
        put(sport_, 10, 54);
        distance_->setVisible(true);
        add(distance_, 16, [this](double width) { return static_cast<Stepper*>(distance_)->place(width); });
    } else if (workouts_.empty()) {
        say(QStringLiteral("You have no workouts yet. Make one under Today first."), 14);
    } else {
        double before = 8;
        for (std::size_t i = 0; i < workouts_.size(); ++i) {
            const std::size_t count = workouts_[i].exercises.size();
            auto* row = new gym::Row(workouts_[i].name, QString(), count == 1 ? QStringLiteral("1 exercise") : QStringLiteral("%1 exercises").arg(count), column());
            row->setChecked(i == workout_);
            row->setHairline(i + 1 < workouts_.size());
            connect(row, &Pressable::clicked, this, [this, i] {
                workout_ = i;
                rebuild();
            });
            add(row, std::exchange(before, 0), [row](double width) {
                row->setSize(QSizeF(width, row->tall(width, 52)));
                return row->height();
            });
        }
        dateSwitch_->setVisible(true);
        add(dateSwitch_, 10, [this](double width) {
            dateSwitch_->setSize(QSizeF(width, dateSwitch_->tall(width)));
            return dateSwitch_->height();
        });
    }
    if (timed()) {
        put(day_, cardio_ ? 24 : 6, 54);
        time_->setVisible(true);
        add(time_, 12, [this](double width) { return static_cast<Stepper*>(time_)->place(width); });
    }
    title_->setVisible(true);
    addField(title_, 22);
    hint_->setVisible(true);
    add(hint_, 14, [this](double width) {
        return hint_->fit(width);
    });
    make_->setVisible(true);
    button(make_, 14);
    changed();
}

void PlanForm::farther(int by) {
    // One kilometre at a time is too slow for a bike ride.
    const int step = SPORTS[static_cast<std::size_t>(sport_->selected())] == Sport::Ride || kilometres_ + std::min(by, 0) >= 30 ? 5 : 1;
    kilometres_ = std::clamp(kilometres_ + by * step, 0, FARTHEST);
    changed();
}

void PlanForm::step(int quarters) {
    quarter_ = (quarter_ + quarters + QUARTERS) % QUARTERS;
    changed();
}

QDateTime PlanForm::at() const {
    return QDateTime(now_.date().addDays(day_->selected()), QTime(quarter_ / 4, quarter_ % 4 * 15));
}

QString PlanForm::name() const {
    const QString typed = title_->text().simplified().left(60);
    if (!typed.isEmpty()) return typed;
    if (!cardio_) return workouts_.empty() ? QString() : workouts_[workout_].name.left(60);
    const QString sport = nameText(SPORTS[static_cast<std::size_t>(sport_->selected())]);
    return kilometres_ ? QStringLiteral("%1, %2 km").arg(sport).arg(kilometres_) : sport;
}

void PlanForm::changed() {
    distanceText_->setText(kilometres_ ? QStringLiteral("%1 km").arg(kilometres_) : QStringLiteral("Any distance"));
    distanceText_->setFont(type::text(kilometres_ ? 34 : 20, QFont::Bold));
    timeText_->setText(at().toString(QStringLiteral("HH:mm")));
    const bool over = timed() && at() <= now_;
    const bool ready = !over && !busy_ && (cardio_ || !workouts_.empty());
    hint_->setText(over                ? QStringLiteral("That time has passed")
                   : timed()           ? QStringLiteral("Friends can join until it starts")
                   : workouts_.empty() ? QString()
                                       : QStringLiteral("Friends can copy it whenever they like"));
    make_->setEnabled(ready);
    make_->setOpacity(ready ? 1 : 0.4);
    relay();
}

void PlanForm::setBusy(bool busy) {
    if (std::exchange(busy_, busy) != busy) changed();
}

}  // namespace hermes::friends
