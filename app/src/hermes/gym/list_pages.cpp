// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/list_pages.hpp"

#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>

namespace hermes::gym {

using namespace ui;

namespace {

constexpr Qt::InputMethodHints WORDS = Qt::ImhNoPredictiveText | Qt::ImhNoTextHandles | Qt::ImhNoEditMenu;
constexpr double TIGHT = 40;
constexpr int MOST_SETS = 12;

QString text(std::string_view view) { return QString::fromUtf8(view.data(), static_cast<qsizetype>(view.size())); }

}  // namespace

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
    setsLabel_ = new Text(QStringLiteral("Sets"), type::text(14), colors::Ink3, in);
    hush(setsLabel_);
    for (const GymExercise& each : store_.exercises(workout_.id)) {
        const bool own = !findExercise(each.name.toStdString());
        // Below the name, so a tap on it is the row's.
        Row* under = own ? new Row(QString(), QString(), QString(), in) : nullptr;
        Line line{new Paragraph(each.name, type::text(17, QFont::DemiBold), colors::Ink, in), nullptr, {}, under};
        if (own) {
            under->setHairline(false);
            under->setChevron();
            speakAs(under, QStringLiteral("Change %1").arg(each.name));
            connect(under, &Pressable::clicked, this, [this, id = each.id] { emit openOwn(id); });
        }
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
        Key* fewer = key(Sign::Minus, [this, each] { store_.setSets(workout_.id, each.id, each.sets - 1); });
        Key* more = key(Sign::Plus, [this, each] { store_.setSets(workout_.id, each.id, each.sets + 1); });
        if (each.sets <= 1) fewer->setDead();
        if (each.sets >= MOST_SETS) more->setDead();
        line.sets = new Text(QString::number(each.sets), type::text(17, QFont::Bold), colors::Ink, in);
        speakAs(line.sets, each.sets == 1 ? QStringLiteral("1 set") : QStringLiteral("%1 sets").arg(each.sets));
        speakAs(fewer, QStringLiteral("One set less, %1").arg(each.name));
        speakAs(more, QStringLiteral("One set more, %1").arg(each.name));
        speakAbout(key(Sign::Cross, [this, id = each.id] { store_.remove(workout_.id, id); }), each.name);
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
    const double count = 22 * type::sized(17) / 17;
    name_->setSize(QSizeF(width, 52));
    double y = 52 + 16;
    setsLabel_->setVisible(!lines_.empty());
    if (!lines_.empty()) {
        setsLabel_->setPosition(QPointF(width + 12 - 2 * TIGHT - 8 - count / 2 - setsLabel_->implicitWidth() / 2, y));
        y += setsLabel_->implicitHeight();
    }
    for (const Line& line : lines_) {
        double x = width + 12 - 3 * TIGHT - count - 8;
        const double tall = std::max(56.0, line.name->wrap(x - 8 - (line.own ? 26 : 0)) + 12);
        line.name->setPosition(QPointF(0, y + (tall - line.name->height()) / 2 + 1));
        if (line.own) {
            line.own->setPosition(QPointF(0, y));
            line.own->setSize(QSizeF(x - 10, tall));
        }
        for (QQuickItem* key : line.keys) {
            key->setPosition(QPointF(x, y + (tall - 48) / 2));
            key->setSize(QSizeF(TIGHT, 48));
            x += TIGHT + (key == line.keys[0] ? count : key == line.keys[1] ? 8 : 0);
        }
        line.sets->setPosition(QPointF(line.keys[1]->x() - (count + line.sets->implicitWidth()) / 2, y + (tall - line.sets->implicitHeight()) / 2));
        y += tall;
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
        items_.push_back({new Text(label, type::text(20, QFont::Bold), colors::Ink, column()), type::high(44)});
        speakAsHeading(items_.back().item);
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
    double chips = 42;
    if (type::scale() > 1 && spare < 14 * static_cast<double>(parts_.size())) {
        for (Chip* chip : parts_) chip->setSize(QSizeF(chip->textWidth() + 24, 44));
        chips = flow(parts_, 112, wide);
        for (Chip* chip : parts_) chip->setX(chip->x() + touch::GUTTER);
        spare = -1;
    }
    double x = touch::GUTTER;
    for (Chip* chip : parts_) {
        if (spare < 0) break;
        chip->setPosition(QPointF(x, 112));
        chip->setSize(QSizeF(chip->textWidth() + spare / static_cast<double>(parts_.size()), 42));
        x += chip->width() + GAP;
    }
    setPinned(chips + 70);
    Page::geometryChange(next, previous);
}

double PickPage::lay(double width) {
    double y = 0;
    for (const Item& each : items_) {
        const bool heading = qobject_cast<Text*>(each.item);
        if (heading && y > 0) y += 12;
        each.item->setPosition(QPointF(0, heading ? y + 8 : y));
        auto* row = qobject_cast<Row*>(each.item);
        const double high = row ? row->tall(width, each.height) : each.height;
        if (!heading) each.item->setSize(QSizeF(width, high));
        y += high;
    }
    return y;
}

// ---------------------------------------------------------------- an exercise of one's own

OwnPage::OwnPage(GymStore& store, const GymWorkout& workout, const QString& name, QQuickItem* parent)
    : Page(parent), store_(store) {
    setBack(QStringLiteral("Exercises"));
    build(name, ExerciseKind::Weighted, {}, QStringLiteral("Add to %1").arg(workout.name));
    connect(add_, &Pressable::clicked, this, [this, id = workout.id, name] { this->store(store_.addExercise(id, name)); });
}

OwnPage::OwnPage(GymStore& store, const QString& from, std::int64_t exercise, QQuickItem* parent) : Page(parent), store_(store) {
    setBack(from);
    build(store.name(exercise), store.kind(exercise), store.muscles(exercise), QStringLiteral("Save"));
    connect(add_, &Pressable::clicked, this, [this, exercise] { this->store(exercise); });
}

void OwnPage::build(const QString& name, ExerciseKind kind, const std::vector<Muscle>& main, const QString& button) {
    QQuickItem* in = column();
    title_ = new Paragraph(name, type::text(27, QFont::Bold), colors::Ink, in);
    speakAsHeading(title_);
    counts_ = new Text(QStringLiteral("What do you count?"), type::text(16), colors::Ink2, in);
    kind_ = new Segments({QStringLiteral("Weight and reps"), QStringLiteral("Reps"), QStringLiteral("Time")}, in);
    kind_->select(static_cast<int>(kind));
    hint_ = new Text(QStringLiteral("Which muscles does it train most?"), type::text(16), colors::Ink2, in);
    for (int muscle = 0; muscle < MUSCLES; ++muscle) {
        auto* chip = new Chip(text(nameOf(static_cast<Muscle>(muscle))), in);
        chip->setOn(std::ranges::contains(main, static_cast<Muscle>(muscle)));
        connect(chip, &Pressable::clicked, chip, [chip] { chip->setOn(!chip->on()); });
        muscles_.push_back(chip);
    }
    add_ = new Button(button, Button::Kind::Primary, in);
}

void OwnPage::store(std::int64_t exercise) {
    std::vector<Muscle> main;
    for (std::size_t i = 0; i < muscles_.size(); ++i)
        if (muscles_[i]->on()) main.push_back(static_cast<Muscle>(i));
    store_.setMuscles(exercise, main);
    store_.setKind(exercise, static_cast<ExerciseKind>(kind_->selected()));
    emit added();
}

double OwnPage::lay(double width) {
    double y = title_->wrap(width) + 8;
    counts_->setPosition(QPointF(0, y));
    y += counts_->fit(width) + 8;
    kind_->setPosition(QPointF(0, y));
    kind_->setSize(QSizeF(width, 50));
    y += 50 + 22;
    hint_->setPosition(QPointF(0, y));
    y += hint_->fit(width) + 12;
    y += flow(muscles_, y, width) + 20;
    add_->setPosition(QPointF(0, y));
    add_->setSize(QSizeF(width, 58));
    return y + 58;
}

}  // namespace hermes::gym
