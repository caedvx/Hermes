// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/home_page.hpp"

#include "hermes/gym/figure.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/scene/picture.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QDate>
#include <QDateTime>
#include <QFontMetricsF>
#include <QLocale>

#include <algorithm>
#include <array>
#include <cmath>

namespace hermes::gym {

using namespace ui;

namespace {

constexpr double HEADER = 60;
constexpr double START = 58;
constexpr double INFO = 72;
constexpr double NAMES = 50;
constexpr double LEAST_STAGE = 200;
/// How far down the stage the three rows of numbers stand.
constexpr std::array ROWS{0.10, 0.27, 0.64};

struct Place {
    Muscle muscle;
    /// In the figure's own pixels.
    QPointF at;
    bool left;
    int row;
};
constexpr std::array FRONT{Place{Muscle::FrontDelts, {64, 160}, true, 0}, Place{Muscle::Chest, {120, 186}, true, 1},
                           Place{Muscle::Quads, {114, 495}, true, 2},     Place{Muscle::SideDelts, {283, 168}, false, 0},
                           Place{Muscle::Biceps, {270, 240}, false, 1},   Place{Muscle::Calves, {214, 684}, false, 2}};
constexpr std::array BACK{Place{Muscle::Traps, {132, 184}, true, 0},      Place{Muscle::Lats, {109, 268}, true, 1},
                          Place{Muscle::Hamstrings, {117, 512}, true, 2}, Place{Muscle::RearDelts, {260, 172}, false, 0},
                          Place{Muscle::Triceps, {278, 240}, false, 1},   Place{Muscle::Glutes, {200, 401}, false, 2}};

}  // namespace

std::int64_t nextWorkout(const GymStore& store, const QString& day) {
    std::int64_t best = 0;
    QString oldest;
    std::size_t most = 0;
    for (const GymWorkout& each : store.workouts()) {
        std::size_t done = 0;
        for (const GymExercise& exercise : store.exercises(each.id)) done += store.sets(day, exercise.id).size();
        if (done > most) {
            most = done;
            best = each.id;
        }
        const QString last = store.lastDay(each.id);
        if (most == 0 && !last.isEmpty() && (oldest.isEmpty() || last < oldest)) {
            oldest = last;
            best = each.id;
        }
        if (best == 0) best = each.id;
    }
    return best;
}

std::set<Muscle> targets(const GymStore& store, const QString& day, std::int64_t workout) {
    std::set<Muscle> all;
    for (const GymExercise& each : store.exercises(workout))
        if (setsLeft(each, store.sets(day, each.id)) > 0)
            for (const Muscle muscle : store.muscles(each.id)) all.insert(muscle);
    return all;
}

HomePage::HomePage(GymStore& store, const QString& day, std::int64_t chosen, QQuickItem* parent)
    : Page(parent), store_(store), day_(day), workouts_(store.workouts()) {
    QQuickItem* in = column();
    const QDate date = QDate::fromString(day_, Qt::ISODate);
    week_ = store_.muscleSets(date.addDays(-6).toString(Qt::ISODate));
    glow_ = new Picture(in);
    glow_->setImage(stageLight());
    title_ = new Text(QLocale::c().dayName(date.dayOfWeek()), type::text(29, QFont::Bold), colors::Ink, in);
    detail_ = new Text(QStringLiteral("Last 7 days"), type::text(15), colors::Ink2, in);
    for (const double sets : {0.0, 2.0, 6.0, 10.0}) {
        auto* step = new RoundedRect(in);
        step->setColor(muscleColour(sets));
        step->setRadius(2);
        scale_.push_back(step);
    }
    least_ = new Text(QStringLiteral("0"), type::text(13), colors::Ink3, in);
    most_ = new Text(QStringLiteral("10+ sets"), type::text(13), colors::Ink3, in);
    target_ = new RoundedRect(in);
    target_->setColor(colors::Target);
    target_->setRadius(2);
    targetName_ = new Text(QStringLiteral("Target"), type::text(13), colors::Ink3, in);
    settings_ = new Key(Sign::Sliders, false, in);
    settings_->setBare();
    connect(settings_, &Key::struck, this, &HomePage::openSettings);
    speakAsHeading(title_);
    for (Text* each : {detail_, least_, most_, targetName_}) hush(each);
    figure_ = new Figure(in);
    labels_ = new QQuickItem(in);
    fade_ = new Tween(1, [this](double opacity) { labels_->setOpacity(opacity); }, this);
    connect(figure_, &Figure::turning, this, [this] { fade_->to(0, motion::QUICK); });
    connect(figure_, &Figure::rested, this, [this] {
        rebuildCallouts();
        fade_->to(1, motion::MOVE);
    });

    QStringList names;
    for (const GymWorkout& each : workouts_) names << each.name;
    names_ = new Segments(names, in);
    names_->setVisible(!names.empty());
    connect(names_, &Segments::chosen, this, [this](int index) {
        choose(index);
        emit chose(workouts_[static_cast<std::size_t>(index)].id);
    });
    new_ = new Key(Sign::Plus, false, in);
    new_->setBare();
    speakAs(new_, QStringLiteral("New workout"));
    connect(new_, &Key::struck, this, &HomePage::newWorkout);
    // Enlarged, the page may scroll, but never its button.
    fixed_ = type::scale() > 1;
    if (fixed_) setFoot(type::high(START) + 14);
    QQuickItem* foot = fixed_ ? static_cast<QQuickItem*>(this) : in;
    start_ = new Button(QString(), Button::Kind::Primary, foot);
    connect(start_, &Pressable::clicked, this, &HomePage::start);
    ask_ = new Button(QStringLiteral("Ask"), Button::Kind::Neutral, foot);
    connect(ask_, &Pressable::clicked, this, &HomePage::ask);

    const auto at = std::ranges::find(workouts_, chosen ? chosen : nextWorkout(store_, day_), &GymWorkout::id);
    choose(at == workouts_.end() ? workouts_.empty() ? -1 : 0 : static_cast<int>(at - workouts_.begin()));
}

void HomePage::choose(int index) {
    const bool first = index_ < 0;
    index_ = index;
    names_->select(index);
    aimed_.clear();
    exercises_.clear();
    if (plan_) {
        plan_->disconnect(this);
        plan_->setVisible(false);
        plan_->deleteLater();
        plan_ = nullptr;
    }
    if (index < 0) {
        start_->setLabel(QStringLiteral("New workout"));
    } else {
        const GymWorkout& workout = workouts_[static_cast<std::size_t>(index)];
        exercises_ = store_.exercises(workout.id);
        double behind = 0;
        double before = 0;
        bool begun = false;
        under_.clear();
        QString set;
        bool left = false;
        for (const GymExercise& each : exercises_) {
            for (const Muscle muscle : store_.muscles(each.id)) {
                aimed_.insert(muscle);
                (seenFromBehind(muscle) ? behind : before) += each.sets;
            }
            begun = begun || !store_.sets(day_, each.id).empty();
            if (!left && setsLeft(each, store_.sets(day_, each.id)) > 0) {
                left = true;
                under_ = each.name;
                set = QStringLiteral("Set %1 of %2").arg(each.sets - setsLeft(each, store_.sets(day_, each.id)) + 1).arg(each.sets);
            }
        }
        const QString last = store_.lastDay(workout.id);
        if (!begun) under_.clear();
        const QString since = sessionText(store_.startedMs(day_), QDateTime::currentMSecsSinceEpoch());
        const QString when = begun && left    ? (since.isEmpty() ? set : QStringLiteral("%1, %2").arg(set, since.toLower()))
                             : begun         ? QStringLiteral("All sets done today")
                             : last.isEmpty() ? QStringLiteral("Not done yet")
                                              : QStringLiteral("Last time %1").arg(inSentence(dayText(last, day_)));
        plan_ = new Row(QString(), when, QString(), column());
        plan_->setChevron();
        plan_->setHairline(false);
        connect(plan_, &Pressable::clicked, this, [this, id = workout.id] { emit openWorkout(id); });
        const bool named = workout.name != QLatin1StringView("My workout") && workout.name != QLatin1StringView("New workout");
        start_->setLabel(exercises_.empty() ? QStringLiteral("Add exercises")
                         : !left      ? QStringLiteral("See how it went")
                                      : (begun ? QStringLiteral("Resume %1") : QStringLiteral("Start %1")).arg(named ? workout.name : QStringLiteral("workout")));
        figure_->showBack(behind > before, !first);
    }
    const auto aims = index < 0 ? std::set<Muscle>() : targets(store_, day_, workouts_[static_cast<std::size_t>(index)].id);
    target_->setVisible(!aims.empty());
    targetName_->setVisible(!aims.empty());
    figure_->setColours({week_, figureLook(store_), aims});
    rebuildCallouts();
    relay();
}

void HomePage::start() {
    if (index_ < 0) return emit newWorkout();
    const std::int64_t workout = workouts_[static_cast<std::size_t>(index_)].id;
    if (exercises_.empty()) return emit addExercises(workout);
    for (const GymExercise& each : exercises_)
        if (setsLeft(each, store_.sets(day_, each.id)) > 0) return emit openExercise(workout, each.id);
    emit openSummary(workout);
}

void HomePage::rebuildCallouts() {
    for (QQuickItem* old : labels_->childItems()) {
        old->setVisible(false);
        old->deleteLater();
    }
    callouts_.clear();
    for (const Place& each : figure_->back() ? BACK : FRONT) {
        const auto found = week_.find(each.muscle);
        const bool lit = aimed_.contains(each.muscle);
        Callout made{each.muscle, each.at, each.left, each.row, nullptr, nullptr, new RoundedRect(labels_), new RoundedRect(labels_)};
        made.line->setColor(colors::white(0.33));
        made.dot->setColor(colors::Ink);
        made.dot->setRadius(2.5);
        made.count = new Text(QString::number(found == week_.end() ? 0 : found->second), type::text(21, QFont::Bold),
                              lit ? colors::Ink : colors::Ink3, labels_);
        made.name = new Text(nameText(each.muscle), type::text(14), lit ? colors::Ink : colors::Ink3, labels_);
        speakAs(made.count, QStringLiteral("%1, %2 sets in 7 days").arg(made.name->text(), made.count->text()));
        hush(made.name);
        callouts_.push_back(made);
    }
    relay();
}

QString HomePage::planText(double width) const {
    if (exercises_.empty()) return QStringLiteral("No exercises yet");
    if (!under_.isEmpty()) return under_;
    const QFontMetricsF metrics(type::text(17, QFont::DemiBold));
    QString best = exercises_.front().name;
    QStringList names;
    for (const GymExercise& each : exercises_) {
        names << each.name;
        const auto more = std::ssize(exercises_) - names.size();
        const QString all = names.join(QStringLiteral(", "));
        const QString text = more > 0 ? QStringLiteral("%1 and %2 more").arg(all).arg(more) : all;
        if (names.size() > 1 && metrics.horizontalAdvance(text) > width) break;
        best = text;
    }
    return best;
}

double HomePage::planHeight(double width) {
    plan_->setTitle(planText(width - 26));
    return plan_->tall(width, INFO);
}

double HomePage::lay(double width) {
    title_->setPosition(QPointF(0, 0));
    detail_->setPosition(QPointF(0, title_->implicitHeight() - 2));
    double x = detail_->implicitWidth() + 14;
    double middle = detail_->y() + detail_->implicitHeight() / 2;
    double header = HEADER;
    if (type::scale() > 1) {
        const double legend = least_->implicitWidth() + most_->implicitWidth() + (target_->isVisible() ? targetName_->implicitWidth() + 35 : 0) + 78;
        // The scale takes a line of its own where the words beside it leave it no room.
        if (x + legend > width) x = 0, middle += (detail_->implicitHeight() + least_->implicitHeight()) / 2;
        header = std::max(header, middle + least_->implicitHeight() / 2 + 10);
    }
    const double names = type::high(NAMES);
    const double go = fixed_ ? 0 : type::high(START);
    const double info = plan_ ? planHeight(width) : INFO;
    // Two rows of numbers never touch.
    const double apart = std::max(58.0, type::sized(21) * 1.3 + type::sized(14) * 1.3 - 2);
    const double height = std::max(viewHeight(), header + std::max(LEAST_STAGE, 3 * apart) + names + info + go + 24);
    least_->setPosition(QPointF(x, middle - least_->implicitHeight() / 2));
    x += least_->implicitWidth() + 6;
    for (RoundedRect* step : scale_) {
        step->setPosition(QPointF(x, middle - 4));
        step->setSize(QSizeF(15, 8));
        x += 17;
    }
    most_->setPosition(QPointF(x + 4, middle - most_->implicitHeight() / 2));
    x += 4 + most_->implicitWidth() + 14;
    target_->setPosition(QPointF(x, middle - 4));
    target_->setSize(QSizeF(15, 8));
    targetName_->setPosition(QPointF(x + 21, middle - targetName_->implicitHeight() / 2));
    settings_->setSize(QSizeF(touch::TARGET, touch::TARGET));
    settings_->setPosition(QPointF(width + 14 - touch::TARGET, 0));

    double y = height - go;
    const QPointF at = fixed_ ? QPointF(touch::GUTTER, footTop()) : QPointF(0, y);
    constexpr double ASK = 84;
    start_->setPosition(at);
    start_->setSize(QSizeF(width - ASK - 10, type::high(START)));
    ask_->setPosition(at + QPointF(width - ASK, 0));
    ask_->setSize(QSizeF(ASK, type::high(START)));
    if (plan_) {
        y -= info + 4;
        plan_->setPosition(QPointF(0, y));
        plan_->setSize(QSizeF(width, info));
    }
    y -= names + (plan_ ? 2 : 14);
    names_->setPosition(QPointF(0, y));
    names_->setSize(QSizeF(width - 44, names));
    new_->setSize(QSizeF(touch::TARGET, touch::TARGET));
    new_->setPosition(QPointF(width + 14 - touch::TARGET, y + 1));

    const double top = header - 8;
    const double stage = y - 12 - top;
    glow_->setPosition(QPointF(-touch::GUTTER, -12));
    glow_->setSize(QSizeF(width + 2 * touch::GUTTER, y + 12));
    const double tall = std::min(stage - 8, (width - 150 * std::max(1.0, type::scale())) * FIGURE_HIGH / FIGURE_WIDE);
    const double scale = tall / FIGURE_HIGH;
    figure_->setSize(QSizeF(FIGURE_WIDE * scale, tall));
    figure_->setPosition(QPointF((width - figure_->width()) / 2, top + (stage - tall) / 2));
    labels_->setPosition(QPointF(0, top));
    labels_->setSize(QSizeF(width, stage));
    // On a low stage the rows still keep apart.
    const std::array rows{std::max(0.0, std::min(ROWS[0] * stage, ROWS[1] * stage - apart)), std::max(apart, ROWS[1] * stage), std::max(type::scale() > 1 ? 2 * apart : 0, ROWS[2] * stage)};
    for (const Callout& each : callouts_) {
        const double at = rows[static_cast<std::size_t>(each.row)];
        const double count = each.count->implicitWidth();
        each.count->setPosition(QPointF(each.left ? 0 : width - count, at - 1));
        each.name->setPosition(QPointF(each.left ? 0 : width - each.name->implicitWidth(), at + each.count->implicitHeight() - 5));
        const QPointF from(each.left ? count + 8 : width - count - 8, at + each.count->implicitHeight() / 2 - 1);
        const QPointF to(figure_->x() + each.at.x() * scale, figure_->y() - top + each.at.y() * scale);
        const QLineF line(from, to);
        each.line->setSize(QSizeF(line.length(), 1));
        each.line->setTransformOrigin(QQuickItem::Left);
        each.line->setPosition(from - QPointF(0, 0.5));
        each.line->setRotation(-line.angle());
        each.dot->setSize(QSizeF(5, 5));
        each.dot->setPosition(to - QPointF(2.5, 2.5));
    }
    return height;
}

}  // namespace hermes::gym
