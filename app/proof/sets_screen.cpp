// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sets_screen.hpp"

#include "hermes/rest_timer.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/rounded_rect.hpp"
#include "hermes/ui/scene/scroll_view.hpp"
#include "hermes/ui/scene/text.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <utility>

namespace hermes::proof {

using namespace hermes::ui;

namespace {

/// No selection handles and no Cut and Copy menu over the numbers.
constexpr Qt::InputMethodHints PLAIN = Qt::ImhNoTextHandles | Qt::ImhNoEditMenu;
constexpr double CLEAR = 12;
constexpr double ROW = 56;
constexpr double HEAD = 72;
constexpr double GAP = 20;
constexpr double BAR = 60;
constexpr double TOP = 64;
constexpr double LEFT = 78;
constexpr char WORKOUT[] = "workout";
constexpr double LAST_X = 32;
constexpr double WEIGHT_X = 150;
constexpr double FIELD_GAP = 12;

}  // namespace

static QString kilos(std::int64_t grams) { return QString::number(static_cast<double>(grams) / 1000, 'g', 7); }

QString setText(const GymSet& set) {
    if (set.grams && set.reps) return QStringLiteral("%1 \u00d7 %2").arg(kilos(*set.grams)).arg(*set.reps);
    if (set.grams) return QStringLiteral("%1 kg").arg(kilos(*set.grams));
    if (set.reps) return QStringLiteral("%1 reps").arg(*set.reps);
    return QStringLiteral("\u2013");
}

double offsetToClear(double offset, double fieldTop, double fieldBottom, std::optional<double> keyboardTop) {
    if (!keyboardTop) return offset;
    if (fieldBottom > *keyboardTop - CLEAR) return offset + fieldBottom - (*keyboardTop - CLEAR);
    if (fieldTop < CLEAR) return offset + fieldTop - CLEAR;
    return offset;
}

std::optional<std::int64_t> parseGrams(const QString& text) {
    static const QRegularExpression weight(QStringLiteral(R"(\A[0-9]{1,4}([.,][0-9]{0,3})?\z)"));
    QString trimmed = text.trimmed();
    if (!weight.match(trimmed).hasMatch()) return std::nullopt;
    return std::llround(trimmed.replace(QLatin1Char(','), QLatin1Char('.')).toDouble() * 1000);
}

SetsScreen::SetsScreen(GymStore& store, RestTimer& rest, const QString& day, QQuickItem* parent)
    : QQuickItem(parent),
      store_(store),
      rest_(rest),
      day_(day),
      top_(new QQuickItem(this)),
      left_(new Text(QString(), type::text(24, QFont::Bold), colors::Ink, top_)),
      less_(new Button(QStringLiteral("\u221215"), Button::Kind::Neutral, top_)),
      more_(new Button(QStringLiteral("+15"), Button::Kind::Neutral, top_)),
      go_(new Button(QStringLiteral("Start"), Button::Kind::Neutral, top_)),
      edit_(new Button(QStringLiteral("Edit"), Button::Kind::Neutral, top_)),
      view_(new ScrollView(this)),
      bar_(new QQuickItem(this)),
      barGround_(new RoundedRect(bar_)),
      previous_(new Button(QStringLiteral("Previous"), Button::Kind::Neutral, bar_)),
      next_(new Button(QStringLiteral("Next"), Button::Kind::Neutral, bar_)),
      done_(new Button(QStringLiteral("Done"), Button::Kind::Primary, bar_)) {
    view_->setGutter(touch::GUTTER);
    barGround_->setColor(colors::Panel);
    bar_->setVisible(false);
    rebuild();
    showRest();

    connect(&rest_, &RestTimer::changed, this, &SetsScreen::showRest);
    connect(less_, &Pressable::clicked, this, [this] { rest_.adjust(-RestTimer::STEP); });
    connect(more_, &Pressable::clicked, this, [this] { rest_.adjust(RestTimer::STEP); });
    connect(go_, &Pressable::clicked, this, [this] { rest_.running() ? rest_.stop() : rest_.start(); });
    connect(edit_, &Pressable::clicked, this, [this] { setView(shown_ == View::Edit ? View::Sets : View::Edit); });
    connect(previous_, &Pressable::clicked, this, [this] { step(-1); });
    connect(next_, &Pressable::clicked, this, [this] { step(1); });
    connect(done_, &Pressable::clicked, this, [this] {
        if (current_) current_->leave();
    });
}

void SetsScreen::showRest() {
    const int seconds = rest_.seconds();
    left_->setText(rest_.over() ? QStringLiteral("Go")
                                : QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')));
    left_->setColor(rest_.running() || rest_.over() ? colors::Ink : colors::Ink3);
    go_->setLabel(rest_.running() ? QStringLiteral("Stop") : QStringLiteral("Start"));
}

void SetsScreen::setView(View view) {
    if (shown_ == view) return;
    shown_ = view;
    edit_->setLabel(view == View::Edit ? QStringLiteral("Done") : QStringLiteral("Edit"));
    rebuild();
    view_->scrollTo(0);
}

void SetsScreen::choose(std::int64_t workout) {
    store_.set(WORKOUT, workout);
    if (shown_ == View::Sets) return rebuild();
    setView(View::Sets);
}

void SetsScreen::addWorkout() {
    store_.set(WORKOUT, store_.addWorkout(QStringLiteral("New workout")));
    setView(View::Edit);
    workoutName_->focusField();
}

void SetsScreen::rebuild() {
    if (current_) current_->leave();
    current_ = nullptr;
    // One of these may be the button whose click led here.
    for (QQuickItem* child : view_->content()->childItems()) {
        disconnect(child, nullptr, this, nullptr);
        child->setParentItem(nullptr);
        child->deleteLater();
    }
    names_.clear();
    sets_.clear();
    order_.clear();
    rows_.clear();
    end_ = 0;

    workoutName_ = nullptr;
    const std::vector<GymWorkout> workouts = store_.workouts();
    workout_ = store_.setting(WORKOUT, 0);
    if (!workouts.empty() && std::ranges::find(workouts, workout_, &GymWorkout::id) == workouts.end())
        workout_ = workouts.front().id;
    if (shown_ == View::Pick || workouts.empty()) {
        appendChoices();
    } else {
        appendWorkout();
    }
    load();
    view_->setContentHeight(end_);
    place();
}

void SetsScreen::appendChoices() {
    const auto row = [this](const QString& name, const QString& label, auto act) {
        connect(addButton(name, label, end_), &Pressable::clicked, this, act);
        end_ += touch::TARGET + FIELD_GAP;
    };
    for (const GymWorkout& each : store_.workouts())
        row(QStringLiteral("workout%1").arg(each.id), each.name, [this, id = each.id] { choose(id); });
    row(QStringLiteral("new"), QStringLiteral("New workout"), [this] { addWorkout(); });
    for (const GymWorkout& gone : store_.removedWorkouts())
        row(QStringLiteral("return%1").arg(gone.id), QStringLiteral("Bring back %1").arg(gone.name), [this, id = gone.id] {
            store_.restoreWorkout(id);
            choose(id);
        });
}

void SetsScreen::appendWorkout() {
    const std::vector<GymWorkout> workouts = store_.workouts();
    const QString name = std::ranges::find(workouts, workout_, &GymWorkout::id)->name;
    const bool editing = shown_ == View::Edit;
    if (editing) {
        workoutName_ = addName(name, [this](const QString& typed) { store_.renameWorkout(workout_, typed); });
        end_ += touch::TARGET + GAP;
    } else {
        connect(addButton(QStringLiteral("choose"), QStringLiteral("Workout: %1").arg(name), end_), &Pressable::clicked,
                this, [this] { setView(View::Pick); });
        end_ += touch::TARGET + FIELD_GAP;
    }
    for (const GymExercise& exercise : store_.exercises(workout_)) editing ? appendEditing(exercise) : append(exercise);
    connect(addButton(QStringLiteral("add"), QStringLiteral("Add exercise"), end_), &Pressable::clicked, this,
            &SetsScreen::addExercise);
    end_ += touch::TARGET + GAP;
    if (!editing) return;
    for (const GymExercise& gone : store_.removed(workout_)) {
        connect(addButton(QStringLiteral("restore%1").arg(gone.id), QStringLiteral("Bring back %1").arg(gone.name), end_),
                &Pressable::clicked, this, [this, id = gone.id] {
                    store_.restore(id);
                    rebuild();
                });
        end_ += touch::TARGET + FIELD_GAP;
    }
    connect(addButton(QStringLiteral("drop"), QStringLiteral("Remove this workout"), end_), &Pressable::clicked, this, [this] {
        store_.removeWorkout(workout_);
        setView(View::Pick);
    });
    end_ += touch::TARGET + GAP;
}

TextField* SetsScreen::addName(const QString& text, std::function<void(const QString&)> keep) {
    auto* name = new TextField(view_->content());
    name->setObjectName(QStringLiteral("name"));
    name->setHeading();
    name->setInputHints(Qt::ImhNoPredictiveText | PLAIN);
    name->setText(text);
    name->setPosition(QPointF(0, end_));
    connect(name, &TextField::submitted, name, &TextField::leave);
    // Left empty, it goes back to the last name it had.
    const auto kept = std::make_shared<QString>(text);
    const auto store = [name, kept, keep = std::move(keep)] {
        const QString typed = name->text().trimmed();
        if (typed.isEmpty() || typed == *kept) return;
        *kept = typed;
        keep(typed);
    };
    connect(name, &TextField::edited, this, store);
    connect(name, &TextField::focusChanged, this, [name, kept, store](bool focused) {
        if (focused) return;
        store();
        name->setText(*kept);
    });
    track(name);
    return name;
}

Button* SetsScreen::addButton(const QString& name, const QString& label, double y) {
    auto* button = new Button(label, Button::Kind::Neutral, view_->content());
    button->setObjectName(name);
    if (rows_.empty() || rows_.back().front()->y() != y) rows_.emplace_back();
    rows_.back().push_back(button);
    button->setY(y);
    return button;
}

Button* SetsScreen::button(const QString& name) const {
    for (const auto& row : rows_)
        for (Button* each : row)
            if (each->objectName() == name) return each;
    return nullptr;
}

void SetsScreen::appendEditing(const GymExercise& exercise) {
    names_.push_back(addName(exercise.name, [this, id = exercise.id](const QString& typed) { store_.rename(id, typed); }));
    end_ += touch::TARGET;
    const auto act = [&](const QString& what, const QString& label, auto change) {
        connect(addButton(what + QString::number(exercise.id), label, end_), &Pressable::clicked, this, [this, change] {
            change();
            rebuild();
        });
    };
    act(QStringLiteral("up"), QStringLiteral("Up"), [this, id = exercise.id] { store_.move(id, -1); });
    act(QStringLiteral("down"), QStringLiteral("Down"), [this, id = exercise.id] { store_.move(id, 1); });
    act(QStringLiteral("remove"), QStringLiteral("Remove"), [this, id = exercise.id] { store_.remove(id); });
    end_ += touch::TARGET + GAP;
}

void SetsScreen::append(const GymExercise& exercise) {
    names_.push_back(addName(exercise.name, [this, id = exercise.id](const QString& typed) { store_.rename(id, typed); }));
    for (const auto& [label, x] : {std::pair{"Last", LAST_X}, std::pair{"kg", WEIGHT_X}, std::pair{"Reps", -1.0}}) {
        auto* head = new Text(QLatin1StringView(label), type::text(14), colors::Ink3, view_->content());
        head->setObjectName(QLatin1StringView(label));
        head->setPosition(QPointF(x, end_ + 50));
    }
    end_ += HEAD;
    const GymSets today = store_.sets(day_, exercise.id);
    const int filled = today.empty() ? 0 : today.rbegin()->first;
    const int count = std::max(exercise.sets, filled);
    for (int number = 1; number <= count; ++number) addSet(exercise.id, number);
    end_ += 4;
    const auto resize = [this, id = exercise.id](int to) {
        store_.setSets(id, to);
        rebuild();
    };
    connect(addButton(QStringLiteral("less%1").arg(exercise.id), QStringLiteral("Remove set"), end_), &Pressable::clicked,
            this, [this, resize, count, id = exercise.id] {
                // A set with numbers in it is cleared by hand first.
                if (count > 1 && !store_.sets(day_, id).contains(count)) resize(count - 1);
            });
    connect(addButton(QStringLiteral("more%1").arg(exercise.id), QStringLiteral("Add set"), end_), &Pressable::clicked, this,
            [resize, count] {
                if (count < 20) resize(count + 1);
            });
    end_ += touch::TARGET + 2 * GAP;
}

void SetsScreen::addSet(std::int64_t exercise, int number) {
    QQuickItem* content = view_->content();
    auto* index = new Text(QString::number(number), type::text(16), colors::Ink3, content);
    index->setPosition(QPointF(0, end_ + (ROW - index->height()) / 2));
    auto* last = new Text(QStringLiteral("0"), type::text(16), colors::Ink2, content);
    last->setPosition(QPointF(LAST_X, end_ + (ROW - last->height()) / 2));

    auto* weight = new TextField(content);
    auto* reps = new TextField(content);
    weight->setInputHints(Qt::ImhFormattedNumbersOnly | PLAIN);
    reps->setInputHints(Qt::ImhDigitsOnly | PLAIN);
    weight->setPosition(QPointF(WEIGHT_X, end_ + (ROW - touch::TARGET) / 2));
    reps->setY(weight->y());
    end_ += ROW;

    const std::size_t at = sets_.size();
    sets_.push_back({exercise, number, last, weight, reps, {}});
    const auto keep = [this, at] {
        const Set& set = sets_[at];
        store_.save(day_, set.exercise, set.number, set.done);
    };
    connect(weight, &TextField::edited, this, [this, at, keep](const QString& text) {
        const auto typed = parseGrams(text);
        if (!typed && !text.trimmed().isEmpty()) return;
        sets_[at].done.grams = typed;
        keep();
    });
    connect(reps, &TextField::edited, this, [this, at, keep](const QString& text) {
        bool ok = false;
        const int typed = text.trimmed().toInt(&ok);
        ok = ok && typed >= 0 && typed <= 999;
        if (!ok && !text.trimmed().isEmpty()) return;
        sets_[at].done.reps = ok ? std::optional(typed) : std::nullopt;
        repsTyped_ = ok;
        keep();
    });
    connect(reps, &TextField::focusChanged, this, [this](bool focused) {
        if (!focused && std::exchange(repsTyped_, false)) rest_.start();
    });
    for (TextField* field : {weight, reps}) {
        connect(field, &TextField::focusChanged, this, [this, at](bool focused) {
            if (!focused) show(sets_[at]);
        });
        wire(field);
    }
}

void SetsScreen::show(const Set& set) {
    set.weight->setText(set.done.grams ? kilos(*set.done.grams) : QString());
    set.reps->setText(set.done.reps ? QString::number(*set.done.reps) : QString());
}

void SetsScreen::load() {
    std::map<std::int64_t, std::pair<GymSets, GymSets>> stored;
    for (Set& set : sets_) {
        auto found = stored.find(set.exercise);
        if (found == stored.end())
            found = stored.emplace(set.exercise, std::pair{store_.sets(day_, set.exercise),
                                                           store_.lastBefore(day_, set.exercise)}).first;
        const auto& [now, before] = found->second;
        const auto of = [&](const GymSets& sets) {
            const auto it = sets.find(set.number);
            return it == sets.end() ? GymSet{} : it->second;
        };
        set.done = of(now);
        set.last->setText(setText(of(before)));
        show(set);
    }
}

void SetsScreen::setDay(const QString& day) {
    if (day_ == day) return;
    day_ = day;
    rebuild();
}

QString SetsScreen::lastText(int set) const { return sets_[static_cast<std::size_t>(set)].last->text(); }

void SetsScreen::addExercise() {
    store_.addExercise(workout_, QStringLiteral("New exercise"));
    rebuild();
    names_.back()->focusField();
}

void SetsScreen::wire(TextField* field) {
    order_.push_back(field);
    connect(field, &TextField::submitted, this, [this] { step(1); });
    track(field);
}

void SetsScreen::track(TextField* field) {
    connect(field, &TextField::focusChanged, this, [this, field](bool focused) {
        if (focused) {
            current_ = field;
            reveal(field);
        } else if (current_ == field) {
            current_ = nullptr;
        }
    });
}

void SetsScreen::step(int by) {
    if (!current_) return;
    auto at = std::ranges::find(order_, current_);
    // From a name, on to the numbers under it or back to the ones above.
    if (at == order_.end()) {
        at = std::ranges::find_if(order_, [this](const TextField* field) { return field->y() > current_->y(); });
        if (by > 0) --by;
    }
    const auto next = at - order_.begin() + by;
    if (next < 0) return;
    if (next >= std::ssize(order_)) return current_->leave();
    order_[static_cast<std::size_t>(next)]->focusField();
}

void SetsScreen::reveal(TextField* field) {
    if (!keyboardTop_) return;
    // Measured from where the content rests, so a glide still under way does not add up.
    const double top = field->y() - view_->offset();
    view_->scrollTo(offsetToClear(view_->offset(), top, top + field->height(), *keyboardTop_ - BAR - TOP), true);
}

void SetsScreen::setKeyboardTop(std::optional<double> top) {
    if (keyboardTop_ == top) return;
    keyboardTop_ = top;
    place();
    if (current_) reveal(current_);
}

void SetsScreen::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    place();
}

void SetsScreen::place() {
    top_->setPosition(QPointF(touch::GUTTER, 0));
    view_->setPosition(QPointF(0, TOP));
    view_->setSize(QSizeF(width(), std::max(0.0, height() - TOP)));
    view_->setPadding(0, keyboardTop_ ? std::max(0.0, height() - *keyboardTop_ + BAR + CLEAR) : CLEAR);
    const double wide = width() - 2 * touch::GUTTER;
    const double field = (wide - WEIGHT_X - FIELD_GAP) / 2;
    left_->setY((TOP - left_->implicitHeight()) / 2);
    const double small = (wide - LEFT - 3 * 8) / 4;
    double at = LEFT;
    for (Button* button : {less_, more_, go_, edit_}) {
        button->setSize(QSizeF(small, touch::TARGET));
        button->setPosition(QPointF(at, (TOP - touch::TARGET) / 2));
        at += small + 8;
    }
    for (const auto& row : rows_) {
        const double each = (wide - 8 * static_cast<double>(row.size() - 1)) / static_cast<double>(row.size());
        for (std::size_t i = 0; i < row.size(); ++i) {
            row[i]->setX((each + 8) * static_cast<double>(i));
            row[i]->setSize(QSizeF(each, touch::TARGET));
        }
    }
    for (const Set& set : sets_) {
        set.weight->setWidth(field);
        set.reps->setWidth(field);
        set.reps->setX(WEIGHT_X + field + FIELD_GAP);
    }
    for (QQuickItem* child : view_->content()->childItems()) {
        if (child->objectName() == QLatin1StringView("name")) child->setWidth(wide);
        if (child->objectName() == QLatin1StringView("Reps")) child->setX(WEIGHT_X + field + FIELD_GAP);
    }

    bar_->setVisible(keyboardTop_.has_value());
    if (!keyboardTop_) return;
    bar_->setPosition(QPointF(0, *keyboardTop_ - BAR));
    bar_->setSize(QSizeF(width(), BAR));
    barGround_->setSize(bar_->size());
    double x = touch::GUTTER;
    for (Button* button : {previous_, next_, done_}) {
        button->setSize(QSizeF((wide - 16) / 3, touch::TARGET));
        button->setPosition(QPointF(x, (BAR - touch::TARGET) / 2));
        x += button->width() + 8;
    }
}

}  // namespace hermes::proof
