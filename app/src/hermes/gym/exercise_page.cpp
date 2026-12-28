// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/exercise_page.hpp"

#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/rest_timer.hpp"
#include "hermes/ui/anim/tween.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QDateTime>

#include <algorithm>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr Qt::InputMethodHints PLAIN = Qt::ImhNoTextHandles | Qt::ImhNoEditMenu;
constexpr double LINE = 42;
constexpr double PANEL = 138;
constexpr double NUMBER = 54;
constexpr double LAST_X = 36;
constexpr double TODAY_X = 146;
constexpr int MOST_SETS = 20;
constexpr std::int64_t MOST_GRAMS = 9'999'000;
/// Where reps start when an exercise was never done.
constexpr int FIRST_REPS = 8;

double volume(const GymSet& set) {
    return static_cast<double>(set.grams.value_or(0)) / 1000 * set.reps.value_or(0);
}
}  // namespace

ExercisePage::ExercisePage(GymStore& store, RestTimer& rest, const QString& day, const GymWorkout& workout,
                           std::int64_t exercise, QQuickItem* parent)
    : Page(parent), store_(store), rest_(rest), day_(day), workout_(workout), all_(store.exercises(workout.id)) {
    setBack(workout.name);
    exercise_ = *std::ranges::find(all_, exercise, &GymExercise::id);
    now_ = store_.sets(day_, exercise);
    before_ = store_.lastBefore(day_, exercise);

    QQuickItem* in = column();
    title_ = new Text(exercise_.name, type::text(27, QFont::Bold), colors::Ink, in);
    place_ = new Text(QString(), type::text(15), colors::Ink3, in);
    left_ = new Key(Sign::Left, false, in);
    right_ = new Key(Sign::Right, false, in);
    weight_ = makeEntry(QStringLiteral("kg"));
    reps_ = makeEntry(QStringLiteral("reps"));
    weight_.field->setInputHints(Qt::ImhFormattedNumbersOnly | PLAIN);
    reps_.field->setInputHints(Qt::ImhDigitsOnly | PLAIN);
    platesLabel_ = new Text(QStringLiteral("Plates each side"), type::text(15), colors::Ink3, in);
    plates_ = new Text(QString(), type::text(15, QFont::DemiBold), colors::Ink, in);
    finish_ = new Button(QString(), Button::Kind::Primary, in);
    for (const char* head : {"Set", "Last time", "Today"})
        heads_.push_back(new Text(QLatin1StringView(head), type::text(14), colors::Ink3, in));
    highlight_ = new RoundedRect(in);
    highlight_->setRadius(10);
    highlight_->setColor(colors::white(0.07));
    slide_ = new Tween(0, [this](double y) { highlight_->setY(y); }, this);
    aheadLabel_ = new Text(QString(), type::text(16), colors::Ink2, in);
    ahead_ = new Text(QString(), type::text(20, QFont::Bold), colors::Ink, in);
    less_ = new Button(QStringLiteral("Remove set"), Button::Kind::Plain, in);
    more_ = new Button(QStringLiteral("Add set"), Button::Kind::Plain, in);

    const auto at = std::ranges::find(all_, exercise, &GymExercise::id) - all_.begin();
    const auto turn = [&](Key* key, std::ptrdiff_t index) {
        key->setBare();
        if (index < 0 || index >= std::ssize(all_)) return key->setDead();
        connect(key, &Key::struck, this, [this, id = all_[static_cast<std::size_t>(index)].id] { emit openExercise(id); });
    };
    turn(left_, at - 1);
    turn(right_, at + 1);
    const auto neighbour = [&](std::ptrdiff_t index, const QString& label) -> Row* {
        if (index < 0 || index >= std::ssize(all_)) return nullptr;
        const GymExercise& other = all_[static_cast<std::size_t>(index)];
        auto* row = new Row(other.name, label, QString(), in);
        row->setChevron();
        row->setHairline(false);
        connect(row, &Pressable::clicked, this, [this, id = other.id] { emit openExercise(id); });
        return row;
    };
    next_ = neighbour(at + 1, QStringLiteral("Next"));

    const std::int64_t step = weightStep(findExercise(exercise_.name.toStdString()));
    connect(weight_.less, &Key::struck, this, [this, step] { change(entry_.grams.value_or(0) - step, *entry_.reps); });
    connect(weight_.more, &Key::struck, this, [this, step] { change(entry_.grams.value_or(0) + step, *entry_.reps); });
    connect(reps_.less, &Key::struck, this, [this] { change(*entry_.grams, *entry_.reps - 1); });
    connect(reps_.more, &Key::struck, this, [this] { change(*entry_.grams, *entry_.reps + 1); });
    for (TextField* field : {weight_.field, reps_.field}) {
        connect(field, &TextField::submitted, field, &TextField::leave);
        connect(field, &TextField::edited, this, [this] {
            readFields();
            relay();
        });
        connect(field, &TextField::focusChanged, this, [this](bool focused) {
            if (!focused) showEntry();
        });
    }
    connect(finish_, &Pressable::clicked, this, [this] { current_ == 0 ? advance() : finishSet(); });
    connect(more_, &Pressable::clicked, this, &ExercisePage::addSet);
    connect(less_, &Pressable::clicked, this, [this] { now_.contains(current_) ? clearSet() : removeSet(); });

    rebuildLines();
    const auto open = [this] {
        for (int number = 1; number <= count_; ++number)
            if (!now_.contains(number)) return number;
        return 0;
    };
    select(open());
}

ExercisePage::Entry ExercisePage::makeEntry(const QString& unit) {
    Entry entry{};
    entry.panel = new RoundedRect(column());
    entry.panel->setColor(colors::Panel);
    entry.panel->setRadius(18);
    entry.panel->setBorder(colors::Line, 1);
    entry.field = new TextField(entry.panel);
    entry.field->setBig(NUMBER);
    entry.unit = new Text(unit, type::text(18, QFont::DemiBold), colors::Ink3, entry.panel);
    entry.across = new RoundedRect(entry.panel);
    entry.between = new RoundedRect(entry.panel);
    entry.across->setColor(colors::Line);
    entry.between->setColor(colors::Line);
    entry.less = new Key(Sign::Minus, true, entry.panel);
    entry.more = new Key(Sign::Plus, true, entry.panel);
    entry.less->setBare();
    entry.more->setBare();
    return entry;
}

void ExercisePage::placeEntry(const Entry& entry, double x, double y, double width) {
    entry.panel->setPosition(QPointF(x, y));
    entry.panel->setSize(QSizeF(width, PANEL));
    // Number and unit are centred together; the field reaches out so a tap anywhere near the number finds it.
    const double unit = entry.unit->implicitWidth() + 5;
    entry.field->setPosition(QPointF(8, 10));
    entry.field->setSize(QSizeF(width - 16 - unit, 60));
    const double number = std::min(entry.field->textWidth(), entry.field->width());
    entry.unit->setPosition(QPointF(8 + (entry.field->width() + number) / 2 + 5, 10 + 60 - entry.unit->implicitHeight() - 7));
    constexpr double KEYS = 56;
    const double half = width / 2;
    entry.across->setPosition(QPointF(0, PANEL - KEYS));
    entry.across->setSize(QSizeF(width, 1));
    entry.between->setPosition(QPointF(half, PANEL - KEYS));
    entry.between->setSize(QSizeF(1, KEYS));
    for (Key* key : {entry.less, entry.more}) {
        key->setPosition(QPointF((key == entry.less ? 0 : half) + 4, PANEL - KEYS + 4));
        key->setSize(QSizeF(half - 8, KEYS - 8));
    }
}

void ExercisePage::rebuildLines() {
    for (const Line& line : lines_) {
        line.tap->disconnect(this);
        line.tap->setVisible(false);
        line.tap->deleteLater();
    }
    lines_.clear();
    count_ = std::max(exercise_.sets, now_.empty() ? 0 : now_.rbegin()->first);
    for (int number = 1; number <= count_; ++number) {
        auto* tap = new Pressable(column());
        const auto text = [&](QFont::Weight weight, const QColor& color) {
            return new Text(QString(), type::text(17, weight), color, tap);
        };
        lines_.push_back({tap, text(QFont::Medium, colors::Ink3), text(QFont::Medium, colors::Ink2),
                          text(QFont::Bold, colors::Ink), text(QFont::Medium, colors::Ink3)});
        connect(tap, &Pressable::clicked, this, [this, number] { select(number); });
    }
}

void ExercisePage::select(int number) {
    if (weight_.field->focused()) weight_.field->leave();
    if (reps_.field->focused()) reps_.field->leave();
    current_ = number;
    const auto find = [](const GymSets& sets, int wanted) -> std::optional<GymSet> {
        const auto it = sets.find(wanted);
        return it == sets.end() ? std::nullopt : std::optional(it->second);
    };
    // The set itself, else the same one last time, else the one before it.
    std::optional<GymSet> from = find(now_, number);
    if (!from) from = find(before_, number);
    if (!from && !now_.empty()) from = now_.rbegin()->second;
    if (!from && !before_.empty()) from = before_.rbegin()->second;
    entry_ = from.value_or(GymSet{});
    if (!entry_.grams) entry_.grams = 0;
    if (!entry_.reps) entry_.reps = FIRST_REPS;
    showEntry();
    refresh();
}

void ExercisePage::change(std::int64_t grams, int reps) {
    if (weight_.field->focused()) weight_.field->leave();
    if (reps_.field->focused()) reps_.field->leave();
    entry_ = {std::clamp<std::int64_t>(grams, 0, MOST_GRAMS), std::clamp(reps, 1, 999)};
    showEntry();
    relay();
}

void ExercisePage::readFields() {
    if (const auto typed = parseGrams(weight_.field->text())) entry_.grams = *typed;
    bool ok = false;
    if (const int typed = reps_.field->text().trimmed().toInt(&ok); ok && typed >= 1 && typed <= 999) entry_.reps = typed;
}

void ExercisePage::showEntry() {
    weight_.field->setText(kilos(*entry_.grams));
    reps_.field->setText(QString::number(*entry_.reps));
}

void ExercisePage::finishSet() {
    if (current_ == 0) return;
    readFields();
    const bool correcting = now_.contains(current_);
    store_.save(day_, exercise_.id, current_, entry_, QDateTime::currentMSecsSinceEpoch());
    now_[current_] = entry_;
    if (!correcting) rest_.start();
    int next = 0;
    for (int number = count_; number >= 1; --number)
        if (!now_.contains(number)) next = number;
    select(next);
}

void ExercisePage::addSet() {
    if (count_ >= MOST_SETS) return;
    exercise_.sets = count_ + 1;
    store_.setSets(workout_.id, exercise_.id, exercise_.sets);
    rebuildLines();
    select(current_ == 0 ? count_ : current_);
}

void ExercisePage::removeSet() {
    if (count_ <= 1 || now_.contains(count_)) return;
    exercise_.sets = count_ - 1;
    store_.setSets(workout_.id, exercise_.id, exercise_.sets);
    rebuildLines();
    select(current_ > count_ ? 0 : current_);
}

void ExercisePage::clearSet() {
    store_.save(day_, exercise_.id, current_, {});
    now_.erase(current_);
    select(current_);
}

void ExercisePage::advance() {
    if (next_) return emit next_->clicked();
    emit workoutDone();
}

void ExercisePage::refresh() {
    for (int number = 1; number <= count_; ++number) {
        const Line& line = lines_[static_cast<std::size_t>(number - 1)];
        const auto now = now_.find(number);
        const auto before = before_.find(number);
        line.number->setText(QString::number(number));
        line.last->setText(before == before_.end() ? QStringLiteral("–") : setText(before->second));
        line.today->setText(now != now_.end() ? setText(now->second) : number == current_ ? QStringLiteral("Now") : QString());
        line.today->setColor(now != now_.end() ? colors::Ink : colors::Ink3);
        line.change->setText(now != now_.end() && before != before_.end() ? against(now->second, before->second) : QString());
    }
    const bool correcting = now_.contains(current_);
    if (current_ == 0) {
        finish_->setLabel(next_ ? QStringLiteral("Next exercise") : QStringLiteral("Finish workout"));
    } else {
        finish_->setLabel((correcting ? QStringLiteral("Save set %1") : QStringLiteral("Finish set %1")).arg(current_));
    }
    for (const Entry& entry : {weight_, reps_}) {
        entry.panel->setOpacity(current_ == 0 ? 0.4 : 1);
        entry.panel->setEnabled(current_ != 0);
    }
    less_->setLabel(correcting ? QStringLiteral("Clear set %1").arg(current_) : QStringLiteral("Remove set"));
    less_->setVisible(correcting || (count_ > 1 && !now_.contains(count_)));

    double lifted = 0;
    double matched = 0;
    for (const auto& [number, set] : now_)
        if (const auto before = before_.find(number); before != before_.end()) {
            lifted += volume(set);
            matched += volume(before->second);
        }
    const double difference = lifted - matched;
    const bool compare = matched > 0 && lifted > 0;
    aheadLabel_->setVisible(compare);
    ahead_->setVisible(compare);
    if (compare) {
        aheadLabel_->setText(difference < 0 ? QStringLiteral("Lifted, against last time") : QStringLiteral("Ahead of last time"));
        ahead_->setText((difference < 0 ? QStringLiteral("−%1 kg") : QStringLiteral("%1 kg"))
                            .arg(QString::number(std::abs(difference), 'f', 0)));
    }
    const std::int64_t started = store_.startedMs(day_);
    const std::int64_t minutes = started ? (QDateTime::currentMSecsSinceEpoch() - started) / 60'000 : 0;
    const auto at = std::ranges::find(all_, exercise_.id, &GymExercise::id) - all_.begin() + 1;
    place_->setText(QStringLiteral("%1 of %2").arg(at).arg(all_.size()) +
                    (started && minutes > 0 && minutes < 360 ? QStringLiteral(", %1 min in").arg(minutes) : QString()));
    relay();
}

double ExercisePage::lay(double width) {
    title_->setFont(type::text(fitted(exercise_.name, width, 27, 20), QFont::Bold));
    title_->setWidth(width);
    double y = title_->implicitHeight();
    place_->setPosition(QPointF(0, y + (touch::TARGET - place_->implicitHeight()) / 2));
    left_->setSize(QSizeF(touch::TARGET, touch::TARGET));
    right_->setSize(QSizeF(touch::TARGET, touch::TARGET));
    right_->setPosition(QPointF(width + 12 - touch::TARGET, y));
    left_->setPosition(QPointF(right_->x() - touch::TARGET, y));
    y += touch::TARGET + 6;

    const double half = (width - 10) / 2;
    placeEntry(weight_, 0, y, half);
    placeEntry(reps_, half + 10, y, half);
    y += PANEL + 12;

    const LibraryExercise* known = findExercise(exercise_.name.toStdString());
    QStringList plates;
    if (known && known->equipment == Equipment::Barbell)
        for (const std::int64_t plate : platesPerSide(*entry_.grams)) plates << kilos(plate);
    platesLabel_->setVisible(!plates.empty());
    plates_->setVisible(!plates.empty());
    if (!plates.empty()) {
        plates_->setText(plates.join(QStringLiteral(" + ")));
        platesLabel_->setPosition(QPointF(2, y));
        plates_->setPosition(QPointF(width - 2 - plates_->implicitWidth(), y));
        y += plates_->implicitHeight() + 12;
    }

    finish_->setPosition(QPointF(0, y));
    finish_->setSize(QSizeF(width, 58));
    y += 58 + 20;

    const double columns[] = {0, LAST_X, TODAY_X};
    for (std::size_t i = 0; i < heads_.size(); ++i) heads_[i]->setPosition(QPointF(columns[i], y));
    y += heads_.front()->implicitHeight() + 6;
    linesTop_ = y;
    for (std::size_t i = 0; i < lines_.size(); ++i, y += LINE) {
        const Line& line = lines_[i];
        line.tap->setPosition(QPointF(0, y));
        line.tap->setSize(QSizeF(width, LINE));
        const double middle = (LINE - line.last->implicitHeight()) / 2;
        line.number->setPosition(QPointF(8, middle));
        line.last->setPosition(QPointF(LAST_X, middle));
        line.today->setPosition(QPointF(TODAY_X, middle));
        line.change->setPosition(QPointF(width - 8 - line.change->implicitWidth(), middle));
    }
    highlight_->setSize(QSizeF(width, LINE));
    const double target = linesTop_ + LINE * (current_ - 1);
    if (current_ == 0) {
        highlight_->setVisible(false);
    } else if (!highlight_->isVisible() || slide_->target() == 0) {
        highlight_->setVisible(true);
        slide_->jump(target);
    } else if (slide_->target() != target) {
        slide_->to(target, motion::MOVE);
    }

    if (aheadLabel_->isVisible()) {
        y += 14;
        aheadLabel_->setPosition(QPointF(0, y + 2));
        ahead_->setPosition(QPointF(width - ahead_->implicitWidth(), y));
        y += ahead_->implicitHeight();
    }
    y += 6;
    more_->setSize(QSizeF(more_->implicitWidth(), touch::TARGET));
    more_->setPosition(QPointF(-12, y));
    less_->setSize(QSizeF(less_->implicitWidth(), touch::TARGET));
    less_->setPosition(QPointF(width - less_->width() + 12, y));
    y += touch::TARGET + 10;
    if (next_) {
        next_->setPosition(QPointF(0, y));
        next_->setSize(QSizeF(width, 60));
        y += 60;
    }
    return y;
}

}  // namespace hermes::gym
