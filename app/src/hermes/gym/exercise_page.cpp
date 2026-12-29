// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/exercise_page.hpp"

#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/ruler.hpp"
#include "hermes/gym/set_kind.hpp"
#include "hermes/gym/stage.hpp"
#include "hermes/gym/units.hpp"
#include "hermes/rest_timer.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QDateTime>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <ranges>
#include <utility>

namespace hermes::gym {

using namespace ui;

namespace {
constexpr Qt::InputMethodHints PLAIN = Qt::ImhNoTextHandles | Qt::ImhNoEditMenu;
constexpr double PIPS = 46;
constexpr double PLUS = 34;
constexpr double FINISH = 68;
constexpr double NEXT = 60;
constexpr double WEIGHT = 138;
constexpr double REPS = 112;
constexpr double TIME = 164;
constexpr int MOST_SETS = 12;
constexpr std::int64_t MOST_GRAMS = 9'999'000;
constexpr int MOST_REPS = 999;
constexpr double RULER_GRAMS = 500'000;
/// Where reps start when an exercise was never done.
constexpr int FIRST_REPS = 8;
/// Short enough for the level to sink a pixel at a time.
constexpr int SINK_MS = 50;
constexpr int WATCH_MS = 200;
constexpr int MOST_SECONDS = 3 * 3600;
constexpr double KINDS = 46;

std::optional<GymSet> find(const GymSets& sets, int number) {
    const auto it = sets.find(number);
    return it == sets.end() ? std::nullopt : std::optional(it->second);
}

Ruler::Scale weightScale(const LibraryExercise* known) {
    const double step = weightStepGrams(known);
    const bool fifths = step == 1000 || step == 2000;
    return {0, RULER_GRAMS, step, 22, fifths ? 5 : 4, unitGrams()};
}

constexpr Ruler::Scale REPS_SCALE{1, 60, 1, 52, 1};
constexpr Ruler::Scale TIME_SCALE{0, 1800, 1, 10, 15, 1, true};
}  // namespace

/// One set of the row at the top: a bar that fills, and its numbers.
class Pip : public Pressable {
public:
    enum class State { Open, Current, Done, Warm };
    explicit Pip(QQuickItem* parent)
        : Pressable(parent), bar_(new RoundedRect(this)), label_(new Text(QString(), type::text(13, QFont::DemiBold), colors::Ink3, this)) {
        bar_->setRadius(2.5);
    }
    /// `small` where the label has no room.
    void show(const QString& label, const QString& small, State state, const QString& spoken) {
        speakAs(this, spoken);
        full_ = label;
        small_ = small;
        label_->setColor(state == State::Current ? colors::Ink : state == State::Open ? colors::Ink3 : colors::Ink2);
        bar_->setColor(state == State::Current ? colors::white(0.5)
                       : state == State::Done  ? colors::Ink
                       : state == State::Warm  ? colors::white(0.28)
                                               : colors::white(0.11));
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
        const bool fits = QFontMetricsF(type::text(13, QFont::DemiBold)).horizontalAdvance(full_) <= width();
        label_->setText(fits ? full_ : small_);
        label_->setPosition(QPointF(0, 21));
        label_->setWidth(std::max(1.0, width() + 4));
    }
    RoundedRect* bar_;
    Text* label_;
    QString full_;
    QString small_;
};

ExercisePage::ExercisePage(GymStore& store, RestTimer& rest, const QString& day, const GymWorkout& workout,
                           std::int64_t exercise, QQuickItem* parent)
    : Page(parent), store_(store), rest_(rest), day_(day), workout_(workout), all_(store.exercises(workout.id)) {
    exercise_ = *std::ranges::find(all_, exercise, &GymExercise::id);
    now_ = store_.sets(day_, exercise);
    before_ = store_.lastBefore(day_, exercise);
    kind_ = store_.kind(exercise);
    const LibraryExercise* known = findExercise(exercise_.name.toStdString());
    setBack(exercise_.name);

    level_ = new RoundedRect(this);
    level_->setZ(-1);
    level_->setGradient(levelTop(), levelFoot());
    level_->setBorder(QColor(Qt::transparent), 0);
    sink_ = new QTimer(this);
    sink_->setInterval(SINK_MS);
    connect(sink_, &QTimer::timeout, this, &ExercisePage::refreshRest);
    connect(qApp, &QGuiApplication::applicationStateChanged, this, &ExercisePage::sinkWhileSeen);
    watch_ = new QTimer(this);
    watch_->setInterval(WATCH_MS);
    connect(watch_, &QTimer::timeout, this, &ExercisePage::showHold);

    QQuickItem* in = column();
    add_ = new Pressable(in);
    speakAs(add_, QStringLiteral("Add a set"));
    plus_ = new Glyph(Sign::Plus, 16, colors::Ink3, add_);
    plates_ = new Text(QString(), type::text(15), colors::Ink3, in);
    weight_ = makeEntry(kind_ == ExerciseKind::Bodyweight ? QStringLiteral("%1 added").arg(unitName()) : unitName(), new Ruler(weightScale(known), in));
    reps_ = kind_ == ExerciseKind::Timed ? makeEntry(QString(), new Ruler(TIME_SCALE, in)) : makeEntry(QStringLiteral("reps"), new Ruler(REPS_SCALE, in));
    weight_.field->setInputHints(Qt::ImhFormattedNumbersOnly | PLAIN);
    reps_.field->setInputHints((kind_ == ExerciseKind::Timed ? Qt::ImhPreferNumbers : Qt::ImhDigitsOnly) | PLAIN);
    finish_ = new Button(QString(), Button::Kind::Primary, in);
    clear_ = new Button(QString(), Button::Kind::Plain, in);
    load_ = new Button(QStringLiteral("Add weight"), Button::Kind::Plain, in);
    name_ = new KindName(in);
    name_->setZ(2);
    best_ = new Text(QString(), type::text(17, QFont::DemiBold), colors::Ink, in);
    left_ = new Text(QString(), type::text(TIME, QFont::Bold), colors::Ink, in);
    then_ = new Text(QString(), type::text(24, QFont::DemiBold), colors::Ink, in);
    last_ = new Text(QString(), type::text(17), colors::Ink2, in);
    less_ = new Button(QStringLiteral("15 s less"), Button::Kind::Neutral, in);
    more_ = new Button(QStringLiteral("15 s more"), Button::Kind::Neutral, in);
    skip_ = new Button(QStringLiteral("Skip rest"), Button::Kind::Primary, in);
    speakAs(less_, QStringLiteral("15 seconds less"));
    speakAs(more_, QStringLiteral("15 seconds more"));
    speakAs(skip_, QStringLiteral("Skip rest"));
    speak(left_, [this] { return Speech{.name = QStringLiteral("Rest, %1 left").arg(left_->text())}; });
    const QString weight = kind_ == ExerciseKind::Bodyweight ? QStringLiteral("Added weight") : QStringLiteral("Weight");
    const QString count = kind_ == ExerciseKind::Timed ? QStringLiteral("Time") : QStringLiteral("Reps");
    speakAs(weight_.field, QStringLiteral("%1 in %2").arg(weight, unitName()));
    speakAs(weight_.ruler, weight);
    speakAs(reps_.field, QStringLiteral("Type the %1").arg(count.toLower()));
    speakAs(reps_.ruler, count);
    for (const Entry& each : {weight_, reps_}) hush(each.unit);

    if (const std::int64_t id = nextExercise(); id != exercise_.id && id != 0) {
        next_ = new Row(nameOf(id), QStringLiteral("Next"), QString(), in);
        next_->setChevron();
        next_->setHairline(false);
        connect(next_, &Pressable::clicked, this, [this, id] {
            news_.clear();
            emit openExercise(id);
        });
    }
    connect(weight_.ruler, &Ruler::moved, this, [this](double grams) {
        entry_.grams = std::llround(grams);
        weight_.field->setText(weightNumber(*entry_.grams));
        news_.clear();
        relay();
    });
    connect(reps_.ruler, &Ruler::moved, this, [this](double reps) {
        const int count = static_cast<int>(reps);
        (kind_ == ExerciseKind::Timed ? entry_.seconds : entry_.reps) = count;
        reps_.field->setText(kind_ == ExerciseKind::Timed ? clock(count) : QString::number(count));
        news_.clear();
        // The main button tells a hold to start from one to store.
        refresh();
    });
    for (TextField* field : {weight_.field, reps_.field}) {
        connect(field, &TextField::submitted, field, &TextField::leave);
        connect(field, &TextField::edited, this, [this] {
            readFields();
            news_.clear();
            refresh();
        });
        connect(field, &TextField::focusChanged, this, [this](bool focused) {
            if (!focused) showEntry(false);
            relay();
        });
    }
    connect(add_, &Pressable::clicked, this, &ExercisePage::addSet);
    connect(finish_, &Pressable::clicked, this, &ExercisePage::act);
    connect(clear_, &Pressable::clicked, this, [this] { holding() ? stopHold(false) : clearSet(); });
    connect(load_, &Pressable::clicked, this, [this] {
        weighted_ = true;
        relay();
    });
    connect(name_, &Pressable::clicked, this, [this] { showKinds(true); });
    connect(less_, &Pressable::clicked, this, [this] { rest_.adjust(-RestTimer::STEP); });
    connect(more_, &Pressable::clicked, this, [this] { rest_.adjust(RestTimer::STEP); });
    connect(skip_, &Pressable::clicked, this, [this] { rest_.stop(); });
    connect(&rest_, &RestTimer::changed, this, [this, was = rest_.running()]() mutable {
        if (std::exchange(was, rest_.running()) == rest_.running()) return refreshRest();
        if (!rest_.running()) {
            peeking_ = false;
            news_.clear();
        }
        refresh();
    });

    kinds_ = kinds();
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

std::vector<const ExercisePage::Entry*> ExercisePage::entries() const {
    if (kind_ == ExerciseKind::Timed) return {&reps_};
    if (kind_ == ExerciseKind::Weighted) return {&weight_, &reps_};
    return weighted_ ? std::vector{&reps_, &weight_} : std::vector{&reps_};
}

int ExercisePage::open() const {
    if (setsLeft(exercise_, now_) == 0) return 0;
    const bool begun = !working(now_).empty();
    for (int row = 1; row <= std::ssize(kinds_); ++row)
        // Once the sets have begun, a warm-up left out stays out.
        if (!now_.contains(row) && !(begun && kinds_[static_cast<std::size_t>(row - 1)] == SetKind::WarmUp)) return row;
    return 0;
}

std::vector<SetKind> ExercisePage::kinds() const {
    const GymSets counted = working(before_);
    int warm = 0;
    for (const auto& [number, set] : before_) {
        if (set.kind != SetKind::WarmUp) break;
        ++warm;
    }
    std::vector<SetKind> all;
    int sets = 0;
    const int last = std::max(current_, now_.empty() ? 0 : now_.rbegin()->first);
    while (sets < exercise_.sets || std::ssize(all) < last) {
        const int row = static_cast<int>(all.size()) + 1;
        SetKind kind = SetKind::Normal;
        if (const auto done = find(now_, row)) kind = done->kind;
        if (row == current_) kind = entry_.kind;
        else if (!now_.contains(row) && sets == 0 && row <= warm) kind = SetKind::WarmUp;
        else if (const auto same = find(counted, sets + 1); !now_.contains(row) && same) kind = same->kind;
        all.push_back(kind);
        if (kind != SetKind::WarmUp) ++sets;
    }
    return all;
}

int ExercisePage::numberOf(int row) const {
    const bool warm = kinds_[static_cast<std::size_t>(row - 1)] == SetKind::WarmUp;
    return static_cast<int>(std::count_if(kinds_.begin(), kinds_.begin() + row, [&](SetKind each) { return (each == SetKind::WarmUp) == warm; }));
}

std::optional<GymSet> ExercisePage::like(int row) const {
    const bool warm = kinds_[static_cast<std::size_t>(row - 1)] == SetKind::WarmUp;
    int left = numberOf(row);
    for (const auto& [number, set] : before_)
        if ((set.kind == SetKind::WarmUp) == warm && --left == 0) return set;
    return std::nullopt;
}

std::int64_t ExercisePage::nextExercise() const {
    const auto at = std::ranges::find(all_, exercise_.id, &GymExercise::id) - all_.begin();
    for (std::ptrdiff_t i = 1; i <= std::ssize(all_); ++i) {
        const GymExercise& each = all_[static_cast<std::size_t>((at + i) % std::ssize(all_))];
        if (setsLeft(each, store_.sets(day_, each.id)) > 0) return each.id;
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
    count_ = static_cast<int>(kinds_.size());
    for (int number = 1; number <= count_; ++number) {
        auto* pip = new Pip(column());
        connect(pip, &Pressable::clicked, this, [this, number] { select(number); });
        pips_.push_back(pip);
    }
}

void ExercisePage::select(int number) {
    if (holding()) return;
    peeking_ = rest_.running();
    load(number);
}

void ExercisePage::load(int number) {
    for (TextField* field : {weight_.field, reps_.field})
        if (field->focused()) field->leave();
    news_.clear();
    showKinds(false);
    current_ = 0;
    kinds_ = kinds();
    const std::optional<GymSet> done = find(now_, number);
    const SetKind kind = done                            ? done->kind
                         : number <= std::ssize(kinds_) ? kinds_[static_cast<std::size_t>(number - 1)]
                                                        : SetKind::Normal;
    current_ = number;
    entry_.kind = kind;
    kinds_ = kinds();
    const std::optional<GymSet> last = like(number);
    // The set itself, else the same one last time, else the one before it.
    std::optional<GymSet> from = done ? done : last;
    for (const SetKind wanted : {SetKind::Normal, SetKind::Drop, SetKind::WarmUp})
        for (const GymSets* sets : {&now_, &before_})
            for (const auto& [row, set] : *sets | std::views::reverse)
                if (!from && set.kind == wanted) from = set;
    entry_ = from.value_or(GymSet{});
    entry_.kind = kind;
    // A weight changed today goes for the sets after it too.
    if (!done && kind == SetKind::Normal) {
        int earlier = number - 1;
        while (earlier > 0 && kinds_[static_cast<std::size_t>(earlier - 1)] != SetKind::Normal) --earlier;
        if (const auto now = find(now_, earlier); now)
            if (const auto then = like(earlier); then && now->grams != then->grams) entry_.grams = now->grams;
    }
    if (kind_ == ExerciseKind::Timed) {
        // Holds from before there was a stopwatch were counted as reps.
        entry_.seconds = done ? done->seconds ? done->seconds : done->reps : 0;
        if (!entry_.seconds) entry_.seconds = 0;
        entry_.reps.reset();
        if (entry_.grams == 0) entry_.grams.reset();
    } else {
        entry_.seconds.reset();
        if (!entry_.grams) entry_.grams = 0;
        if (!entry_.reps) entry_.reps = FIRST_REPS;
    }
    weighted_ = kind_ != ExerciseKind::Bodyweight || entry_.grams.value_or(0) > 0;
    const auto mark = [](Ruler* ruler, const auto& value) {
        ruler->setMark(value ? std::optional(static_cast<double>(*value)) : std::nullopt);
    };
    mark(weight_.ruler, last ? last->grams : std::nullopt);
    mark(reps_.ruler, !last ? std::nullopt : kind_ == ExerciseKind::Timed ? last->seconds : last->reps);
    showEntry(true);
    refresh();
}

void ExercisePage::change(std::int64_t grams, int reps) {
    entry_.grams = std::clamp<std::int64_t>(grams, 0, MOST_GRAMS);
    entry_.reps = std::clamp(reps, 1, MOST_REPS);
    showEntry(true);
    relay();
}

void ExercisePage::setKind(SetKind kind) {
    entry_.kind = kind;
    showKinds(false);
    refresh();
}

void ExercisePage::showKinds(bool shown) {
    if (choice_) {
        choice_->disconnect(this);
        choice_->setVisible(false);
        choice_->deleteLater();
        choice_ = nullptr;
    }
    if (shown) {
        choice_ = kindChoice(entry_.kind, column());
        choice_->setZ(3);
        connect(choice_, &Segments::chosen, this, [this](int kind) { setKind(static_cast<SetKind>(kind)); });
    }
    relay();
}

void ExercisePage::setNews(const QString& news) {
    news_ = news;
    refresh();
    if (!news.isEmpty()) announce(window(), news);
}

void ExercisePage::readFields() {
    if (kind_ == ExerciseKind::Timed) {
        if (const auto typed = parseSeconds(reps_.field->text())) entry_.seconds = std::min(*typed, MOST_SECONDS);
        return;
    }
    // What is shown is rounded; only what was typed replaces the weight.
    if (const auto typed = parseWeight(weight_.field->text()); typed && weight_.field->text() != weightNumber(*entry_.grams))
        entry_.grams = std::min(*typed, MOST_GRAMS);
    bool ok = false;
    if (const int typed = reps_.field->text().trimmed().toInt(&ok); ok && typed >= 1 && typed <= MOST_REPS) entry_.reps = typed;
}

void ExercisePage::showEntry(bool animated) {
    const int count = (kind_ == ExerciseKind::Timed ? entry_.seconds : entry_.reps).value_or(0);
    weight_.field->setText(weightNumber(entry_.grams.value_or(0)));
    reps_.field->setText(kind_ == ExerciseKind::Timed ? clock(count) : QString::number(count));
    weight_.ruler->setValue(static_cast<double>(entry_.grams.value_or(0)), animated && isVisible());
    reps_.ruler->setValue(count, animated && isVisible());
}

void ExercisePage::act() {
    if (kind_ != ExerciseKind::Timed) return finishSet();
    if (holding()) {
        showHold();
        stopHold(true);
        return finishSet();
    }
    readFields();
    if (entry_.seconds.value_or(0) > 0) return finishSet();
    if (now_.contains(current_)) return;
    if (reps_.field->focused()) reps_.field->leave();
    rest_.stop();
    showKinds(false);
    sinceMs_ = QDateTime::currentMSecsSinceEpoch();
    watch_->start();
    reps_.field->setEnabled(false);
    refresh();
}

void ExercisePage::showHold() {
    if (!holding()) return;
    const std::int64_t held = (QDateTime::currentMSecsSinceEpoch() - sinceMs_) / 1000;
    const int seconds = static_cast<int>(std::clamp<std::int64_t>(held, 0, MOST_SECONDS));
    if (entry_.seconds == seconds) return;
    entry_.seconds = seconds;
    reps_.field->setText(clock(seconds));
    relay();
}

void ExercisePage::stopHold(bool keep) {
    sinceMs_ = 0;
    watch_->stop();
    reps_.field->setEnabled(true);
    entry_.seconds = keep ? std::max(1, entry_.seconds.value_or(0)) : 0;
    showEntry(false);
    refresh();
}

void ExercisePage::finishSet() {
    readFields();
    const bool correcting = now_.contains(current_);
    const bool drop = entry_.kind == SetKind::Drop;
    const QString news = before_.empty() ? QString() : bestText(kind_, entry_, store_.best(exercise_.id));
    store_.save(day_, exercise_.id, current_, entry_, QDateTime::currentMSecsSinceEpoch());
    now_[current_] = entry_;
    peeking_ = false;
    const int next = open();
    if (correcting || next) {
        load(next ? next : current_);
        if (!correcting && !drop) rest_.start();
        return setNews(news);
    }
    const std::int64_t other = nextExercise();
    news_ = news;
    if (other == 0) return emit workoutDone();
    if (drop) {
        news_.clear();
    } else {
        rest_.start();
    }
    emit openExercise(other);
}

void ExercisePage::addSet() {
    if (count_ >= MOST_SETS || holding()) return;
    ++exercise_.sets;
    store_.setSets(workout_.id, exercise_.id, exercise_.sets);
    refresh();
    if (now_.contains(current_)) select(count_);
}

void ExercisePage::clearSet() {
    store_.save(day_, exercise_.id, current_, {});
    now_.erase(current_);
    load(current_);
}

void ExercisePage::refresh() {
    const bool rest = resting();
    kinds_ = kinds();
    if (std::ssize(kinds_) != count_) rebuildPips();
    for (int row = 1; row <= count_; ++row) {
        Pip* pip = pips_[static_cast<std::size_t>(row - 1)];
        const std::optional<GymSet> done = find(now_, row);
        const SetKind kind = kinds_[static_cast<std::size_t>(row - 1)];
        const bool warm = kind == SetKind::WarmUp;
        const QString number = warm ? QStringLiteral("W") : QString::number(numberOf(row));
        QString full = warm ? QStringLiteral("Warm") : kind == SetKind::Drop ? QStringLiteral("Drop") : QStringLiteral("Set %1").arg(number);
        QString small = number;
        if (row == current_ && !done) {
            full = small = rest ? QStringLiteral("Next") : QStringLiteral("Now");
        } else if (done && !warm) {
            full = done->seconds ? clock(*done->seconds) : setText(*done);
            small = done->seconds ? full : QStringLiteral("× %1").arg(done->reps.value_or(0));
        }
        const QString spoken = QStringLiteral("%1, %2").arg(kindText(kind, numberOf(row)), done            ? done->seconds ? clock(*done->seconds) : setText(*done)
                                                                                             : row == current_ ? QStringLiteral("now")
                                                                                                               : QStringLiteral("to do"));
        pip->show(full, small,
                  row == current_ ? Pip::State::Current
                  : !done         ? Pip::State::Open
                  : warm          ? Pip::State::Warm
                                            : Pip::State::Done,
                  spoken);
    }
    const bool timed = kind_ == ExerciseKind::Timed;
    const bool correcting = now_.contains(current_);
    const QString name = kindText(entry_.kind, numberOf(current_));
    const QString small = name.at(0).toLower() + name.mid(1);
    name_->setName(name);
    finish_->setLabel(holding() ? QStringLiteral("Stop and save")
                                : (correcting                                     ? QStringLiteral("Save %1")
                                   : timed && entry_.seconds.value_or(0) == 0 ? QStringLiteral("Start %1")
                                                                                  : QStringLiteral("Finish %1")).arg(small));
    clear_->setLabel(holding() ? QStringLiteral("Start over") : QStringLiteral("Clear %1").arg(small));

    const std::optional<GymSet> last = like(current_);
    const QString lastText = last ? QStringLiteral("Last time %1").arg(setText(*last)) : QString();
    const QString place = entry_.kind == SetKind::WarmUp ? name : QStringLiteral("Set %1 of %2").arg(numberOf(current_)).arg(exercise_.sets);
    const QString numbers = timed                             ? place
                            : entry_.grams.value_or(0) > 0 ? QStringLiteral("%1 × %2").arg(weightText(*entry_.grams)).arg(*entry_.reps)
                                                              : setText(entry_);
    then_->setText(QStringLiteral("Then %1").arg(now_.empty()                         ? exercise_.name
                                                 : timed                              ? small
                                                 : entry_.kind == SetKind::Normal ? numbers
                                                                                      : QStringLiteral("%1, %2").arg(small, numbers)));
    last_->setText(now_.empty() && !timed ? numbers : last ? lastText : place);
    best_->setText(news_);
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
    const double px = std::min(size, fitted(entry.field->text(), width - unit, size, 40));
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
    const double height = std::max(viewHeight(), typed ? 220.0 : rest ? 420.0 : 520.0);
    const bool timed = kind_ == ExerciseKind::Timed;
    const double pips = type::high(PIPS);
    const double scales = Ruler::high();
    const double next = next_ ? next_->tall(width, NEXT) : NEXT;

    const double each = (width - PLUS) / count_;
    for (std::size_t i = 0; i < pips_.size(); ++i) {
        pips_[i]->setPosition(QPointF(static_cast<double>(i) * each, 0));
        pips_[i]->setSize(QSizeF(each - 6, pips));
    }
    add_->setPosition(QPointF(width - PLUS, 0));
    add_->setSize(QSizeF(PLUS + 10, pips));
    plus_->setPosition(QPointF(PLUS - 16, 5));

    for (QQuickItem* item : std::initializer_list<QQuickItem*>{left_, then_, last_, best_, less_, more_, skip_}) item->setVisible(rest);
    for (const Entry& entry : {weight_, reps_}) {
        const bool shown = !rest && std::ranges::any_of(entries(), [&](const Entry* each) { return each->field == entry.field; });
        entry.field->setVisible(shown);
        entry.unit->setVisible(shown);
        entry.ruler->setVisible(shown && !typed && !holding());
    }
    name_->setVisible(!rest && !typed && !holding() && !choice_);
    if (choice_) choice_->setVisible(!rest && !typed);
    plates_->setVisible(!rest && !choice_);
    finish_->setVisible(!rest);
    const bool correcting = now_.contains(current_);
    clear_->setVisible(!rest && !typed && (correcting || holding()));
    if (next_) next_->setVisible(!rest && !typed && !correcting && !holding());
    load_->setVisible(!rest && !typed && !weighted_);

    if (rest) {
        const double size = fitted(left_->text(), width + 8, TIME, 80);
        left_->setFont(type::exact(size, QFont::Bold));
        left_->setPosition(QPointF(-size * 0.05, height * 0.40 - size * 0.62));
        best_->setPosition(QPointF(0, left_->y() + size * 0.16 - best_->implicitHeight()));
        best_->setWidth(width);
        const double y = height * 0.40 + size * 0.46 + 10;
        then_->setFont(type::exact(fitted(then_->text(), width, 24, 17), QFont::DemiBold));
        then_->setPosition(QPointF(0, y));
        then_->setWidth(width);
        last_->fit(width);
        last_->setPosition(QPointF(0, y + then_->implicitHeight() + 3));
        const double wide = (width - 20) / 3;
        less_->setLabel(wide < 100 ? QStringLiteral("−15 s") : QStringLiteral("15 s less"));
        more_->setLabel(wide < 100 ? QStringLiteral("+15 s") : QStringLiteral("15 s more"));
        skip_->setLabel(wide < 100 && type::scale() > 1 ? QStringLiteral("Skip") : QStringLiteral("Skip rest"));
        double x = 0;
        for (Button* button : {less_, more_, skip_}) {
            button->setPosition(QPointF(x, height - FINISH));
            button->setSize(QSizeF(wide, FINISH));
            x += wide + 10;
        }
        return height;
    }

    const double foot = typed ? 0 : next + 6;
    finish_->setPosition(QPointF(0, height - foot - FINISH));
    finish_->setSize(QSizeF(width, FINISH));
    if (next_) {
        next_->setPosition(QPointF(0, height - next));
        next_->setSize(QSizeF(width, next));
    }
    clear_->setSize(QSizeF(clear_->implicitWidth(), touch::TARGET));
    clear_->setPosition(QPointF((width - clear_->width()) / 2, height - next + 6));

    const LibraryExercise* known = findExercise(exercise_.name.toStdString());
    const QString side = known && known->equipment == Equipment::Barbell && !timed ? platesText(entry_.grams.value_or(0)) : QString();
    const std::optional<GymSet> last = like(current_);
    plates_->setText(!news_.isEmpty()   ? news_
                     : timed && last    ? QStringLiteral("Last time %1").arg(setText(*last))
                     : !side.isEmpty() ? QStringLiteral("Each side %1").arg(side)
                                        : QString());

    // The numbers share what the rest leaves them.
    const std::vector<const Entry*> shown = entries();
    const bool alone = shown.size() == 1;
    const double sizes = alone ? WEIGHT : WEIGHT + REPS;
    const double rulers = typed ? 0 : (alone ? 1 : 2) * scales;
    const double room = finish_->y() - pips - rulers;
    const double scale = std::clamp((room - 50) / sizes, 0.4, 1.15);
    const double gap = std::max(0.0, room - scale * sizes) / 4;
    double y = pips + gap * (alone ? 1.8 : 1.2);
    const double line = y - 12 + plates_->implicitHeight() / 2;
    name_->setSize(QSizeF(name_->wide(), touch::TARGET));
    name_->setPosition(QPointF(width - name_->wide(), line - touch::TARGET / 2));
    plates_->setPosition(QPointF(0, y - 12));
    plates_->setWidth(std::max(1.0, name_->isVisible() ? name_->x() - 12 : width));
    if (choice_) {
        choice_->setPosition(QPointF(0, line - KINDS / 2));
        choice_->setSize(QSizeF(width, KINDS));
    }
    const double inset = -touch::GUTTER;
    for (std::size_t i = 0; i < shown.size(); ++i) {
        if (i > 0) y += gap * 1.2;
        y = placeEntry(*shown[i], y, (i == 0 ? WEIGHT : REPS) * scale, width);
        if (typed) continue;
        shown[i]->ruler->setPosition(QPointF(inset, y));
        shown[i]->ruler->setSize(QSizeF(width - 2 * inset, scales));
        y += scales;
    }
    load_->setSize(QSizeF(load_->implicitWidth(), touch::TARGET));
    load_->setPosition(QPointF((width - load_->width()) / 2, y + gap * 0.6));
    return height;
}

}  // namespace hermes::gym
