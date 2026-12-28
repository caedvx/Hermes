// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/list_pages.hpp"

#include "hermes/gym/body_map.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QDate>

#include <algorithm>

namespace hermes::gym {

using namespace ui;

namespace {

constexpr Qt::InputMethodHints WORDS = Qt::ImhNoPredictiveText | Qt::ImhNoTextHandles | Qt::ImhNoEditMenu;
constexpr double ROW = 64;
constexpr double INSET = 16;
constexpr double TIGHT = 40;

RoundedRect* makePanel(QQuickItem* parent) {
    auto* panel = new RoundedRect(parent);
    panel->setColor(colors::Panel);
    panel->setRadius(18);
    panel->setBorder(colors::Line, 1);
    return panel;
}

QString text(std::string_view view) { return QString::fromUtf8(view.data(), static_cast<qsizetype>(view.size())); }

QString sizeText(std::size_t exercises, int sets) {
    if (exercises == 0) return QStringLiteral("No exercises yet");
    return (exercises == 1 ? QStringLiteral("1 exercise, %2 sets") : QStringLiteral("%1 exercises, %2 sets").arg(exercises)).replace(QStringLiteral("%2"), QString::number(sets));
}

double stack(const std::vector<Row*>& rows, RoundedRect* panel, double y, double width, double height) {
    panel->setVisible(!rows.empty());
    panel->setPosition(QPointF(0, y));
    panel->setSize(QSizeF(width, height * static_cast<double>(rows.size())));
    double at = 0;
    for (Row* row : rows) {
        row->setInset(INSET, 0);
        row->setPosition(QPointF(0, at));
        row->setSize(QSizeF(width, height));
        row->setHairline(row != rows.back());
        at += height;
    }
    return y + at;
}

}  // namespace

// ---------------------------------------------------------------- home

HomePage::HomePage(GymStore& store, const QString& day, bool premium, QQuickItem* parent)
    : Page(parent), store_(store), day_(day) {
    QQuickItem* in = column();
    title_ = new Text(QStringLiteral("Gym"), type::text(30, QFont::Bold), colors::Ink, in);
    card_ = makePanel(in);
    cardTitle_ = new Text(QStringLiteral("Trained"), type::text(17, QFont::DemiBold), colors::Ink, card_);
    today_ = new Chip(QStringLiteral("Today"), card_);
    week_ = new Chip(QStringLiteral("7 days"), card_);
    body_ = new BodyMap(card_);
    connect(today_, &Pressable::clicked, this, [this] { setWeek(false); });
    connect(week_, &Pressable::clicked, this, [this] { setWeek(true); });

    list_ = makePanel(in);
    for (const GymWorkout& each : store_.workouts()) {
        const std::vector<GymExercise> exercises = store_.exercises(each.id);
        int sets = 0;
        for (const GymExercise& exercise : exercises) sets += exercise.sets;
        const QString last = store_.lastDay(each.id);
        auto* row = new Row(each.name, sizeText(exercises.size(), sets),
                            last.isEmpty() ? QString() : dayText(last, day_), list_);
        row->setChevron();
        connect(row, &Pressable::clicked, this, [this, id = each.id] { emit openWorkout(id); });
        rows_.push_back(row);
    }
    new_ = new Button(QStringLiteral("New workout"), Button::Kind::Plain, in);
    connect(new_, &Pressable::clicked, this, &HomePage::newWorkout);
    helpPanel_ = makePanel(in);
    help_ = new Row(QStringLiteral("Ask for help"), QStringLiteral("Plan or change a workout"),
                    premium ? QString() : QStringLiteral("Premium"), helpPanel_);
    help_->setChevron();
    connect(help_, &Pressable::clicked, this, &HomePage::ask);
    for (const GymWorkout& gone : store_.removedWorkouts()) {
        auto* button = new Button(QStringLiteral("Bring back %1").arg(gone.name), Button::Kind::Plain, in);
        connect(button, &Pressable::clicked, this, [this, id = gone.id] {
            store_.restoreWorkout(id);
            emit openWorkout(id);
        });
        removed_.push_back(button);
    }
    setWeek(store_.muscleSets(day_).empty());
}

void HomePage::setWeek(bool week) {
    today_->setOn(!week);
    week_->setOn(week);
    const QString from = week ? QDate::fromString(day_, Qt::ISODate).addDays(-6).toString(Qt::ISODate) : day_;
    const std::map<Muscle, double> sets = store_.muscleSets(from);
    body_->setSets(sets);
    for (const std::vector<Text*>* column : {&muscles_, &counts_})
        for (Text* old : *column) old->deleteLater(), old->setVisible(false);
    muscles_.clear();
    counts_.clear();
    std::vector<std::pair<Muscle, double>> most(sets.begin(), sets.end());
    std::ranges::stable_sort(most, std::ranges::greater{}, &std::pair<Muscle, double>::second);
    if (most.size() > 6) most.resize(6);
    for (const auto& [muscle, count] : most) {
        muscles_.push_back(new Text(text(nameOf(muscle)), type::text(15), colors::Ink2, card_));
        counts_.push_back(new Text(count == 1 ? QStringLiteral("1 set") : QStringLiteral("%1 sets").arg(count), type::text(15, QFont::DemiBold), colors::Ink, card_));
    }
    if (most.empty())
        muscles_.push_back(new Text(week ? QStringLiteral("Nothing yet") : QStringLiteral("Nothing today"), type::text(15),
                                    colors::Ink3, card_));
    relay();
}

double HomePage::lay(double width) {
    double y = title_->implicitHeight() + 14;
    new_->setSize(QSizeF(new_->implicitWidth(), touch::TARGET));
    new_->setPosition(QPointF(width + 12 - new_->width(), (title_->implicitHeight() - touch::TARGET) / 2));
    constexpr double FIGURES = 178;
    card_->setPosition(QPointF(0, y));
    card_->setSize(QSizeF(width, 60 + FIGURES + INSET));
    week_->setPosition(QPointF(width - INSET - week_->width(), 10));
    today_->setPosition(QPointF(week_->x() - 6 - today_->width(), 10));
    cardTitle_->setPosition(QPointF(INSET, 10 + (40 - cardTitle_->implicitHeight()) / 2));
    const double figures = std::min(FIGURES * 174 / 212, width * 0.52);
    body_->setPosition(QPointF(INSET - 4, 60));
    body_->setSize(QSizeF(figures, FIGURES));
    const double left = body_->x() + figures + 20;
    double at = 60 + (FIGURES - 28 * static_cast<double>(muscles_.size())) / 2 + 3;
    for (std::size_t i = 0; i < muscles_.size(); ++i, at += 28) {
        muscles_[i]->setPosition(QPointF(left, at));
        muscles_[i]->setWidth(std::max(1.0, width - INSET - 54 - left));
        if (i < counts_.size()) counts_[i]->setPosition(QPointF(width - INSET - counts_[i]->implicitWidth(), at));
    }
    y += card_->height() + 14;
    y = stack(rows_, list_, y, width, 72) + (rows_.empty() ? 0 : 14);
    y = stack({help_}, helpPanel_, y, width, 72) + 8;
    for (Button* button : removed_) {
        button->setPosition(QPointF((width - button->implicitWidth()) / 2, y));
        button->setSize(QSizeF(button->implicitWidth(), touch::TARGET));
        y += touch::TARGET;
    }
    return y;
}

// ---------------------------------------------------------------- workout

WorkoutPage::WorkoutPage(GymStore& store, const QString& day, const GymWorkout& workout, QQuickItem* parent) : Page(parent) {
    setBack(QStringLiteral("Gym"));
    setAction(QStringLiteral("Edit"));
    QQuickItem* in = column();
    title_ = new Text(workout.name, type::text(30, QFont::Bold), colors::Ink, in);
    detail_ = new Text(QString(), type::text(15), colors::Ink3, in);
    list_ = makePanel(in);
    int done = 0;
    int planned = 0;
    std::int64_t open = 0;
    const std::vector<GymExercise> exercises = store.exercises(workout.id);
    for (const GymExercise& each : exercises) {
        const GymSets now = store.sets(day, each.id);
        const GymSets before = store.lastBefore(day, each.id);
        const int finished = static_cast<int>(now.size());
        const int count = std::max(each.sets, now.empty() ? 0 : now.rbegin()->first);
        done += finished;
        planned += count;
        if (!open && finished < count) open = each.id;
        const GymSets& shown = now.empty() ? before : now;
        const auto best = std::ranges::max_element(shown, {}, [](const auto& set) {
            return std::pair(set.second.grams.value_or(0), set.second.reps.value_or(0));
        });
        auto* row = new Row(each.name,
                            (finished     ? QStringLiteral("%1 of %2 sets").arg(finished).arg(count)
                             : count == 1 ? QStringLiteral("1 set")
                                          : QStringLiteral("%1 sets").arg(count)) +
                                (best == shown.end() ? QString()
                                                     : (finished ? QStringLiteral(", best ") : QStringLiteral(", last time ")) +
                                                           setText(best->second)),
                            QString(), list_);
        if (finished >= count) {
            row->setChecked(true);
        } else {
            row->setChevron();
        }
        connect(row, &Pressable::clicked, this, [this, id = each.id] { emit openExercise(id); });
        rows_.push_back(row);
    }
    detail_->setText(done ? QStringLiteral("%1 of %2 sets done today").arg(done).arg(planned)
                          : sizeText(exercises.size(), planned));
    start_ = new Button(exercises.empty() ? QStringLiteral("Add exercises")
                        : !open           ? QStringLiteral("Done for today")
                        : done            ? QStringLiteral("Continue")
                                          : QStringLiteral("Start workout"),
                        exercises.empty() || open ? Button::Kind::Primary : Button::Kind::Neutral, this);
    setFoot(74);
    connect(start_, &Pressable::clicked, this, [this, open, empty = exercises.empty()] {
        if (empty) return emit addExercises();
        if (open) return emit openExercise(open);
        emit back();
    });
}

double WorkoutPage::lay(double width) {
    title_->setWidth(width);
    double y = title_->implicitHeight() + 2;
    detail_->setPosition(QPointF(0, y));
    y += detail_->implicitHeight() + 16;
    return stack(rows_, list_, y, width, ROW);
}

void WorkoutPage::placeFoot() {
    start_->setPosition(QPointF(touch::GUTTER, footTop() + 4));
    start_->setSize(QSizeF(columnWidth(), 58));
}

// ---------------------------------------------------------------- edit

EditPage::EditPage(GymStore& store, const GymWorkout& workout, QQuickItem* parent)
    : Page(parent), store_(store), workout_(workout) {
    setBack(workout.name);
    rebuild();
}

void EditPage::rebuild() {
    clear();
    lines_.clear();
    QQuickItem* in = column();
    name_ = new TextField(in);
    name_->setSearch(QStringLiteral("Workout name"));
    name_->setInputHints(WORDS);
    name_->setText(workout_.name);
    connect(name_, &TextField::submitted, name_, &TextField::leave);
    connect(name_, &TextField::edited, this, [this](const QString& typed) {
        if (typed.trimmed().isEmpty()) return;
        workout_.name = typed.trimmed();
        store_.renameWorkout(workout_.id, workout_.name);
        setBack(workout_.name);
    });
    connect(name_, &TextField::focusChanged, this, [this](bool focused) {
        if (!focused) name_->setText(workout_.name);
    });
    const std::vector<GymExercise> all = store_.exercises(workout_.id);
    for (const GymExercise& each : all) {
        Line line{new Text(each.name, type::text(17, QFont::DemiBold), colors::Ink, in), {}};
        const auto key = [&](Sign sign, auto act) {
            auto* made = new Key(sign, false, in);
            made->setBare();
            connect(made, &Key::struck, this, [this, act] {
                act();
                rebuild();
                relay();
            });
            line.keys.push_back(made);
            return made;
        };
        Key* up = key(Sign::Up, [this, id = each.id] { store_.move(workout_.id, id, -1); });
        Key* down = key(Sign::Down, [this, id = each.id] { store_.move(workout_.id, id, 1); });
        if (each == all.front()) up->setDead();
        if (each == all.back()) down->setDead();
        key(Sign::Cross, [this, id = each.id] { store_.remove(workout_.id, id); });
        lines_.push_back(line);
    }
    add_ = new Button(QStringLiteral("Add exercises"), Button::Kind::Neutral, in);
    connect(add_, &Pressable::clicked, this, &EditPage::addExercises);
    remove_ = new Button(QStringLiteral("Remove workout"), Button::Kind::Plain, in);
    connect(remove_, &Pressable::clicked, this, [this] {
        store_.removeWorkout(workout_.id);
        emit removed();
    });
}

double EditPage::lay(double width) {
    name_->setSize(QSizeF(width, 52));
    double y = 52 + 12;
    for (const Line& line : lines_) {
        double x = width + 12 - 3 * TIGHT - 8;
        line.name->setFont(type::text(fitted(line.name->text(), x - 14, 17, 14), QFont::DemiBold));
        line.name->setPosition(QPointF(2, y + (56 - line.name->implicitHeight()) / 2));
        line.name->setWidth(x - 12);
        for (QQuickItem* key : line.keys) {
            key->setPosition(QPointF(x, y + 4));
            key->setSize(QSizeF(TIGHT, 48));
            x += TIGHT + (key == line.keys[1] ? 8 : 0);
        }
        y += 56;
    }
    y += 12;
    add_->setPosition(QPointF(0, y));
    add_->setSize(QSizeF(width, 54));
    y += 54 + 8;
    remove_->setSize(QSizeF(remove_->implicitWidth(), touch::TARGET));
    remove_->setPosition(QPointF((width - remove_->width()) / 2, y));
    return y + touch::TARGET;
}

// ---------------------------------------------------------------- library

PickPage::PickPage(GymStore& store, const GymWorkout& workout, QQuickItem* parent)
    : Page(parent), store_(store), workout_(workout), search_(new TextField(this)) {
    setBack(workout.name);
    search_->setSearch(QStringLiteral("Search exercises"));
    search_->setInputHints(WORDS);
    connect(search_, &TextField::submitted, search_, &TextField::leave);
    connect(search_, &TextField::edited, this, [this] {
        rebuild();
        scrollToTop();
    });
    for (int part = 0; part < 6; ++part) {
        auto* chip = new Chip(text(nameOf(static_cast<BodyPart>(part))), this);
        connect(chip, &Pressable::clicked, this, [this, part] {
            // A second tap takes the choice back.
            part_ = part_ == part ? -1 : part;
            for (std::size_t i = 0; i < parts_.size(); ++i) parts_[i]->setOn(static_cast<int>(i) == part_);
            rebuild();
            scrollToTop();
        });
        parts_.push_back(chip);
    }
    rebuild();
}

void PickPage::rebuild() {
    clear();
    items_.clear();
    const QStringList words = search_->text().simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    const auto wanted = [&](const QString& name) {
        return std::ranges::all_of(words, [&](const QString& word) { return name.contains(word, Qt::CaseInsensitive); });
    };
    QStringList chosen;
    for (const GymExercise& each : store_.exercises(workout_.id)) chosen << each.name.toLower();
    bool exact = false;
    const auto heading = [&](const QString& label) {
        items_.push_back({new Text(label, type::text(20, QFont::Bold), colors::Ink, column()), 44});
    };
    const auto row = [&](const QString& name) {
        auto* item = new Row(name, QString(), QString(), column());
        item->setChecked(chosen.contains(name.toLower()));
        connect(item, &Pressable::clicked, this, [this, item, name] {
            toggle(name);
            const auto now = store_.exercises(workout_.id);
            item->setChecked(std::ranges::any_of(now, [&](const GymExercise& each) {
                return each.name.compare(name, Qt::CaseInsensitive) == 0;
            }));
        });
        items_.push_back({item, 48});
        exact = exact || name.compare(search_->text().simplified(), Qt::CaseInsensitive) == 0;
    };
    if (part_ < 0) {
        bool first = true;
        for (const QString& own : store_.ownExercises()) {
            if (!wanted(own)) continue;
            if (std::exchange(first, false)) heading(QStringLiteral("Your own"));
            row(own);
        }
    }
    int part = -1;
    for (const LibraryExercise& each : exerciseLibrary()) {
        const int group = static_cast<int>(each.part);
        if ((part_ >= 0 && group != part_) || !wanted(text(each.name))) continue;
        if (std::exchange(part, group) != group && part_ < 0) heading(text(nameOf(each.part)));
        row(text(each.name));
    }
    if (!words.empty() && !exact) {
        const QString name = search_->text().simplified();
        auto* own = new Button(QStringLiteral("Add “%1” as your own").arg(name), Button::Kind::Neutral, column());
        connect(own, &Pressable::clicked, this, [this, name] { emit makeOwn(name); });
        items_.push_back({own, 54});
    }
    relay();
}

void PickPage::toggle(const QString& name) {
    for (const GymExercise& each : store_.exercises(workout_.id))
        if (each.name.compare(name, Qt::CaseInsensitive) == 0) return store_.remove(workout_.id, each.id);
    store_.addExercise(workout_.id, name);
}

void PickPage::geometryChange(const QRectF& next, const QRectF& previous) {
    const double wide = std::max(0.0, next.width() - 2 * touch::GUTTER);
    search_->setPosition(QPointF(touch::GUTTER, 54));
    search_->setSize(QSizeF(wide, 50));
    // All six in one line, whatever the phone's width.
    constexpr double GAP = 5;
    double spare = wide - GAP * static_cast<double>(parts_.size() - 1);
    for (const Chip* chip : parts_) spare -= chip->textWidth();
    double x = touch::GUTTER;
    for (Chip* chip : parts_) {
        chip->setPosition(QPointF(x, 112));
        chip->setSize(QSizeF(chip->textWidth() + spare / static_cast<double>(parts_.size()), 42));
        x += chip->width() + GAP;
    }
    setPinned(112);
    Page::geometryChange(next, previous);
}

double PickPage::lay(double width) {
    double y = 0;
    for (const Item& each : items_) {
        const bool heading = qobject_cast<Text*>(each.item);
        if (heading && y > 0) y += 12;
        each.item->setPosition(QPointF(0, heading ? y + 8 : y));
        if (!heading) each.item->setSize(QSizeF(width, each.height));
        y += each.height;
    }
    return y;
}

// ---------------------------------------------------------------- an exercise of one's own

OwnPage::OwnPage(GymStore& store, const GymWorkout& workout, const QString& name, QQuickItem* parent) : Page(parent) {
    setBack(QStringLiteral("Exercises"));
    QQuickItem* in = column();
    title_ = new Text(name, type::text(27, QFont::Bold), colors::Ink, in);
    hint_ = new Text(QStringLiteral("Which muscles does it train most?"), type::text(16), colors::Ink2, in);
    for (int muscle = 0; muscle < MUSCLES; ++muscle) {
        auto* chip = new Chip(text(nameOf(static_cast<Muscle>(muscle))), in);
        connect(chip, &Pressable::clicked, chip, [chip] { chip->setOn(!chip->on()); });
        muscles_.push_back(chip);
    }
    add_ = new Button(QStringLiteral("Add to %1").arg(workout.name), Button::Kind::Primary, in);
    connect(add_, &Pressable::clicked, this, [this, &store, workout, name] {
        std::vector<Muscle> main;
        for (std::size_t i = 0; i < muscles_.size(); ++i)
            if (muscles_[i]->on()) main.push_back(static_cast<Muscle>(i));
        store.setMuscles(store.addExercise(workout.id, name), main);
        emit added();
    });
}

double OwnPage::lay(double width) {
    title_->setWidth(width);
    double y = title_->implicitHeight() + 6;
    hint_->setPosition(QPointF(0, y));
    hint_->setWidth(width);
    y += hint_->implicitHeight() + 16;
    y += flow(muscles_, y, width) + 20;
    add_->setPosition(QPointF(0, y));
    add_->setSize(QSizeF(width, 58));
    return y + 58;
}

}  // namespace hermes::gym
