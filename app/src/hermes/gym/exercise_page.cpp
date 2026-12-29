// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/exercise_page.hpp"

#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/ruler.hpp"
#include "hermes/rest_timer.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QDateTime>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr Qt::InputMethodHints PLAIN = Qt::ImhNoTextHandles | Qt::ImhNoEditMenu;
constexpr double PIPS = 46;
constexpr double PLUS = 34;
constexpr double RULER = 84;
constexpr double FINISH = 68;
constexpr double NEXT = 60;
constexpr double WEIGHT = 138;
constexpr double REPS = 112;
constexpr double TIME = 164;
/// More pips than this leave no room for a weight under each.
constexpr int ROOMY = 5;
constexpr int MOST_SETS = 12;
constexpr std::int64_t MOST_GRAMS = 9'999'000;
constexpr int MOST_REPS = 999;
constexpr double RULER_GRAMS = 500'000;
/// Where reps start when an exercise was never done.
constexpr int FIRST_REPS = 8;
/// Short enough for the level to sink a pixel at a time.
constexpr int SINK_MS = 50;

std::optional<GymSet> find(const GymSets& sets, int number) {
    const auto it = sets.find(number);
    return it == sets.end() ? std::nullopt : std::optional(it->second);
}

Ruler::Scale weightScale(std::int64_t step) {
    const bool fifths = step == 1000 || step == 2000;
    return {0, RULER_GRAMS, static_cast<double>(step), 22, fifths ? 5 : 4, 1000};
}
}  // namespace

/// One set of the row at the top: a bar that fills, and its numbers.
class Pip : public Pressable {
public:
    enum class State { Open, Current, Done };
    explicit Pip(QQuickItem* parent)
        : Pressable(parent), bar_(new RoundedRect(this)), label_(new Text(QString(), type::text(13, QFont::DemiBold), colors::Ink3, this)) {
        bar_->setRadius(2.5);
    }
    void show(const QString& label, State state) {
        label_->setText(label);
        label_->setColor(state == State::Current ? colors::Ink : state == State::Done ? colors::Ink2 : colors::Ink3);
        bar_->setColor(state == State::Current ? colors::white(0.5) : state == State::Done ? colors::Ink : colors::white(0.11));
        place();
    }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        Pressable::geometryChange(next, previous);
        place();
    }

private:
    void place() {
        bar_->setPosition(QPointF(0, 10));
        bar_->setSize(QSizeF(width(), 5));
        label_->setPosition(QPointF(0, 21));
        label_->setWidth(std::max(1.0, width() + 4));
    }
    RoundedRect* bar_;
    Text* label_;
};

ExercisePage::ExercisePage(GymStore& store, RestTimer& rest, const QString& day, const GymWorkout& workout,
                           std::int64_t exercise, QQuickItem* parent)
    : Page(parent), store_(store), rest_(rest), day_(day), workout_(workout), all_(store.exercises(workout.id)) {
    exercise_ = *std::ranges::find(all_, exercise, &GymExercise::id);
    now_ = store_.sets(day_, exercise);
    before_ = store_.lastBefore(day_, exercise);
    const LibraryExercise* known = findExercise(exercise_.name.toStdString());
    bodyweight_ = known && known->equipment == Equipment::Bodyweight;
    setBack(exercise_.name);

    level_ = new RoundedRect(this);
    level_->setZ(-1);
    level_->setGradient(QColor(0x30, 0x36, 0x3A), QColor(0x1A, 0x1D, 0x1F));
    level_->setBorder(QColor(Qt::transparent), 0);
    sink_ = new QTimer(this);
    sink_->setInterval(SINK_MS);
    connect(sink_, &QTimer::timeout, this, &ExercisePage::refreshRest);
    connect(qApp, &QGuiApplication::applicationStateChanged, this, &ExercisePage::sinkWhileSeen);

    QQuickItem* in = column();
    add_ = new Pressable(in);
    plus_ = new Glyph(Sign::Plus, 16, colors::Ink3, add_);
    plates_ = new Text(QString(), type::text(15), colors::Ink3, in);
    weight_ = makeEntry(bodyweight_ ? QStringLiteral("kg added") : QStringLiteral("kg"), new Ruler(weightScale(weightStep(known)), in));
    reps_ = makeEntry(QStringLiteral("reps"), new Ruler({1, 60, 1, 52, 1}, in));
    weight_.field->setInputHints(Qt::ImhFormattedNumbersOnly | PLAIN);
    reps_.field->setInputHints(Qt::ImhDigitsOnly | PLAIN);
    finish_ = new Button(QString(), Button::Kind::Primary, in);
    clear_ = new Button(QString(), Button::Kind::Plain, in);
    left_ = new Text(QString(), type::text(TIME, QFont::Bold), colors::Ink, in);
    then_ = new Text(QString(), type::text(24, QFont::DemiBold), colors::Ink, in);
    last_ = new Text(QString(), type::text(17), colors::Ink2, in);
    less_ = new Button(QStringLiteral("15 s less"), Button::Kind::Neutral, in);
    more_ = new Button(QStringLiteral("15 s more"), Button::Kind::Neutral, in);
    skip_ = new Button(QStringLiteral("Skip rest"), Button::Kind::Primary, in);

    if (const std::int64_t id = nextExercise(); id != exercise_.id && id != 0) {
        next_ = new Row(nameOf(id), QStringLiteral("Next"), QString(), in);
        next_->setChevron();
        next_->setHairline(false);
        connect(next_, &Pressable::clicked, this, [this, id] { emit openExercise(id); });
    }
    connect(weight_.ruler, &Ruler::moved, this, [this](double grams) {
        entry_.grams = std::llround(grams);
        weight_.field->setText(kilos(*entry_.grams));
        relay();
    });
    connect(reps_.ruler, &Ruler::moved, this, [this](double reps) {
        entry_.reps = static_cast<int>(reps);
        reps_.field->setText(QString::number(*entry_.reps));
        relay();
    });
    for (TextField* field : {weight_.field, reps_.field}) {
        connect(field, &TextField::submitted, field, &TextField::leave);
        connect(field, &TextField::edited, this, [this] {
            readFields();
            relay();
        });
        connect(field, &TextField::focusChanged, this, [this](bool focused) {
            if (!focused) showEntry(false);
            relay();
        });
    }
    connect(add_, &Pressable::clicked, this, &ExercisePage::addSet);
    connect(finish_, &Pressable::clicked, this, &ExercisePage::finishSet);
    connect(clear_, &Pressable::clicked, this, &ExercisePage::clearSet);
    connect(less_, &Pressable::clicked, this, [this] { rest_.adjust(-RestTimer::STEP); });
    connect(more_, &Pressable::clicked, this, [this] { rest_.adjust(RestTimer::STEP); });
    connect(skip_, &Pressable::clicked, this, [this] { rest_.stop(); });
    connect(&rest_, &RestTimer::changed, this, [this, was = rest_.running()]() mutable {
        if (std::exchange(was, rest_.running()) == rest_.running()) return refreshRest();
        if (!rest_.running()) peeking_ = false;
        refresh();
    });

    rebuildPips();
    const int first = open();
    load(first ? first : count_);
}

ExercisePage::Entry ExercisePage::makeEntry(const QString& unit, Ruler* ruler) {
    Entry entry{new TextField(column()), new Text(unit, type::text(26, QFont::DemiBold), colors::Ink3, column()), ruler};
    entry.field->setHero(WEIGHT);
    ruler->setZ(1);
    return entry;
}

bool ExercisePage::resting() const { return rest_.running() && !peeking_; }

bool ExercisePage::typing() const { return weight_.field->focused() || reps_.field->focused(); }

int ExercisePage::open() const {
    for (int number = 1; number <= count_; ++number)
        if (!now_.contains(number)) return number;
    return 0;
}

std::int64_t ExercisePage::nextExercise() const {
    const auto at = std::ranges::find(all_, exercise_.id, &GymExercise::id) - all_.begin();
    for (std::ptrdiff_t i = 1; i <= std::ssize(all_); ++i) {
        const GymExercise& each = all_[static_cast<std::size_t>((at + i) % std::ssize(all_))];
        const GymSets done = store_.sets(day_, each.id);
        for (int number = 1; number <= each.sets; ++number)
            if (!done.contains(number)) return each.id;
    }
    return 0;
}

QString ExercisePage::nameOf(std::int64_t exercise) const {
    const auto found = std::ranges::find(all_, exercise, &GymExercise::id);
    return found == all_.end() ? QString() : found->name;
}

void ExercisePage::rebuildPips() {
    for (Pip* pip : pips_) {
        pip->disconnect(this);
        pip->setVisible(false);
        pip->deleteLater();
    }
    pips_.clear();
    count_ = std::max(exercise_.sets, now_.empty() ? 0 : now_.rbegin()->first);
    for (int number = 1; number <= count_; ++number) {
        auto* pip = new Pip(column());
        connect(pip, &Pressable::clicked, this, [this, number] { select(number); });
        pips_.push_back(pip);
    }
}

void ExercisePage::select(int number) {
    peeking_ = rest_.running();
    load(number);
}

void ExercisePage::load(int number) {
    for (TextField* field : {weight_.field, reps_.field})
        if (field->focused()) field->leave();
    current_ = number;
    // The set itself, else the same one last time, else the one before it.
    std::optional<GymSet> from = find(now_, number);
    if (!from) from = find(before_, number);
    if (!from && !now_.empty()) from = now_.rbegin()->second;
    if (!from && !before_.empty()) from = before_.rbegin()->second;
    entry_ = from.value_or(GymSet{});
    // A weight changed today goes for the sets after it too.
    if (const auto now = find(now_, number - 1), last = find(before_, number - 1);
        now && last && !now_.contains(number) && now->grams != last->grams)
        entry_.grams = now->grams;
    if (!entry_.grams) entry_.grams = 0;
    if (!entry_.reps) entry_.reps = FIRST_REPS;
    const std::optional<GymSet> last = find(before_, number);
    weight_.ruler->setMark(last && last->grams ? std::optional(static_cast<double>(*last->grams)) : std::nullopt);
    reps_.ruler->setMark(last && last->reps ? std::optional(static_cast<double>(*last->reps)) : std::nullopt);
    showEntry(true);
    refresh();
}

void ExercisePage::change(std::int64_t grams, int reps) {
    entry_ = {std::clamp<std::int64_t>(grams, 0, MOST_GRAMS), std::clamp(reps, 1, MOST_REPS)};
    showEntry(true);
    relay();
}

void ExercisePage::readFields() {
    if (const auto typed = parseGrams(weight_.field->text())) entry_.grams = *typed;
    bool ok = false;
    if (const int typed = reps_.field->text().trimmed().toInt(&ok); ok && typed >= 1 && typed <= MOST_REPS) entry_.reps = typed;
}

void ExercisePage::showEntry(bool animated) {
    weight_.field->setText(kilos(*entry_.grams));
    reps_.field->setText(QString::number(*entry_.reps));
    weight_.ruler->setValue(static_cast<double>(*entry_.grams), animated && isVisible());
    reps_.ruler->setValue(*entry_.reps, animated && isVisible());
}

void ExercisePage::finishSet() {
    readFields();
    const bool correcting = now_.contains(current_);
    store_.save(day_, exercise_.id, current_, entry_, QDateTime::currentMSecsSinceEpoch());
    now_[current_] = entry_;
    peeking_ = false;
    const int next = open();
    if (correcting) return load(next ? next : current_);
    if (next) {
        load(next);
        return rest_.start();
    }
    const std::int64_t other = nextExercise();
    if (other == 0) return emit workoutDone();
    rest_.start();
    emit openExercise(other);
}

void ExercisePage::addSet() {
    if (count_ >= MOST_SETS) return;
    exercise_.sets = count_ + 1;
    store_.setSets(workout_.id, exercise_.id, exercise_.sets);
    rebuildPips();
    now_.contains(current_) ? select(count_) : refresh();
}

void ExercisePage::clearSet() {
    store_.save(day_, exercise_.id, current_, {});
    now_.erase(current_);
    load(current_);
}

void ExercisePage::refresh() {
    const bool rest = resting();
    for (int number = 1; number <= count_; ++number) {
        Pip* pip = pips_[static_cast<std::size_t>(number - 1)];
        const std::optional<GymSet> done = find(now_, number);
        const QString plain = count_ > ROOMY ? QString::number(number) : QStringLiteral("Set %1").arg(number);
        pip->show(done                 ? count_ > ROOMY ? QStringLiteral("× %1").arg(done->reps.value_or(0)) : setText(*done)
                  : number == current_ ? (rest ? QStringLiteral("Next") : QStringLiteral("Now"))
                                       : plain,
                  number == current_ ? Pip::State::Current : done ? Pip::State::Done : Pip::State::Open);
    }
    const bool correcting = now_.contains(current_);
    finish_->setLabel((correcting ? QStringLiteral("Save set %1") : QStringLiteral("Finish set %1")).arg(current_));
    clear_->setLabel(QStringLiteral("Clear set %1").arg(current_));

    const QString numbers = *entry_.grams > 0 ? QStringLiteral("%1 kg × %2").arg(kilos(*entry_.grams)).arg(*entry_.reps) : setText(entry_);
    const std::optional<GymSet> last = find(before_, current_);
    then_->setText(QStringLiteral("Then %1").arg(now_.empty() ? exercise_.name : numbers));
    last_->setText(now_.empty() ? numbers : last ? QStringLiteral("Last time %1").arg(setText(*last)) : QStringLiteral("Set %1 of %2").arg(current_).arg(count_));
    level_->setVisible(rest);
    sinkWhileSeen();
    refreshRest();
    relay();
}

void ExercisePage::sinkWhileSeen() {
    const bool seen = resting() && QGuiApplication::applicationState() == Qt::ApplicationActive;
    seen ? sink_->start() : sink_->stop();
}

void ExercisePage::refreshRest() {
    const QString left = clock(rest_.seconds());
    setNote(rest_.running() && !resting() ? QStringLiteral("Rest %1").arg(left)
                                          : sessionText(store_.startedMs(day_), QDateTime::currentMSecsSinceEpoch()));
    if (!resting()) return;
    left_->setText(left);
    const QMarginsF safe = window() ? window()->safeAreaMargins() : QMarginsF();
    const double whole = height() + safe.top() + safe.bottom();
    const double tall = whole * rest_.part();
    level_->setPosition(QPointF(-safe.left(), height() + safe.bottom() - tall));
    level_->setSize(QSizeF(width() + safe.left() + safe.right(), tall));
}

double ExercisePage::placeEntry(const Entry& entry, double y, double size, double width) {
    const double unit = entry.unit->implicitWidth() + 10;
    const double px = fitted(entry.field->text(), width - unit, size, 40);
    entry.field->setHero(px);
    // The digits fill `size`; their line is taller and reaches out above and below.
    entry.field->setPosition(QPointF(-px * 0.04, y - size * 0.18));
    entry.field->setSize(QSizeF(width + px * 0.04, size * 1.36));
    entry.unit->setPosition(QPointF(std::min(entry.field->textWidth(), width - unit) + 10,
                                    y + size / 2 + px * 0.36 - entry.unit->implicitHeight() * 0.79));
    return y + size;
}

double ExercisePage::lay(double width) {
    const bool rest = resting();
    const bool typed = typing();
    const double height = std::max(viewHeight(), typed ? 220.0 : 520.0);

    const double each = (width - PLUS) / count_;
    for (std::size_t i = 0; i < pips_.size(); ++i) {
        pips_[i]->setPosition(QPointF(static_cast<double>(i) * each, 0));
        pips_[i]->setSize(QSizeF(each - 6, PIPS));
    }
    add_->setPosition(QPointF(width - PLUS, 0));
    add_->setSize(QSizeF(PLUS + 10, PIPS));
    plus_->setPosition(QPointF(PLUS - 16, 5));

    for (QQuickItem* item : std::initializer_list<QQuickItem*>{left_, then_, last_, less_, more_, skip_}) item->setVisible(rest);
    for (const Entry& entry : {weight_, reps_}) {
        entry.field->setVisible(!rest);
        entry.unit->setVisible(!rest);
        entry.ruler->setVisible(!rest && !typed);
    }
    finish_->setVisible(!rest);
    const bool correcting = now_.contains(current_);
    clear_->setVisible(!rest && !typed && correcting);
    if (next_) next_->setVisible(!rest && !typed && !correcting);

    if (rest) {
        const double size = fitted(left_->text(), width + 8, TIME, 80);
        left_->setFont(type::text(size, QFont::Bold));
        left_->setPosition(QPointF(-size * 0.05, height * 0.40 - size * 0.62));
        const double y = height * 0.40 + size * 0.46 + 10;
        then_->setFont(type::text(fitted(then_->text(), width, 24, 17), QFont::DemiBold));
        then_->setPosition(QPointF(0, y));
        then_->setWidth(width);
        last_->setPosition(QPointF(0, y + then_->implicitHeight() + 3));
        const double wide = (width - 20) / 3;
        double x = 0;
        for (Button* button : {less_, more_, skip_}) {
            button->setPosition(QPointF(x, height - FINISH));
            button->setSize(QSizeF(wide, FINISH));
            x += wide + 10;
        }
        return height;
    }

    const double foot = typed ? 0 : NEXT + 6;
    finish_->setPosition(QPointF(0, height - foot - FINISH));
    finish_->setSize(QSizeF(width, FINISH));
    if (next_) {
        next_->setPosition(QPointF(0, height - NEXT));
        next_->setSize(QSizeF(width, NEXT));
    }
    clear_->setSize(QSizeF(clear_->implicitWidth(), touch::TARGET));
    clear_->setPosition(QPointF((width - clear_->width()) / 2, height - NEXT + 6));

    QStringList plates;
    const LibraryExercise* known = findExercise(exercise_.name.toStdString());
    if (known && known->equipment == Equipment::Barbell)
        for (const std::int64_t plate : platesPerSide(*entry_.grams)) plates << kilos(plate);
    plates_->setText(plates.empty() ? QString() : QStringLiteral("Each side %1").arg(plates.join(QStringLiteral(" + "))));

    // The two numbers share what the rest leaves them.
    const double rulers = typed ? 0 : 2 * RULER;
    const double room = finish_->y() - PIPS - rulers;
    const double scale = std::clamp((room - 50) / (WEIGHT + REPS), 0.4, 1.15);
    const double gap = std::max(0.0, room - scale * (WEIGHT + REPS)) / 4;
    double y = PIPS + gap * 1.2;
    plates_->setPosition(QPointF(0, y - 12));
    y = placeEntry(weight_, y, WEIGHT * scale, width);
    const double inset = -touch::GUTTER;
    const auto slide = [&](Ruler* ruler) {
        if (typed) return;
        ruler->setPosition(QPointF(inset, y));
        ruler->setSize(QSizeF(width - 2 * inset, RULER));
        y += RULER;
    };
    slide(weight_.ruler);
    y += gap * 1.2;
    y = placeEntry(reps_, y, REPS * scale, width);
    slide(reps_.ruler);
    return height;
}

}  // namespace hermes::gym
