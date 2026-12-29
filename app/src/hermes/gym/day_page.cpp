// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/day_page.hpp"

#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/set_kind.hpp"
#include "hermes/gym/share_row.hpp"
#include "hermes/gym/summary_page.hpp"
#include "hermes/gym/undo_bar.hpp"
#include "hermes/gym/units.hpp"
#include "hermes/ui/controls/button.hpp"
#include "hermes/ui/controls/text_area.hpp"
#include "hermes/ui/controls/text_field.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <QPointer>
#include <QTimer>

#include <algorithm>

namespace hermes::gym {

using namespace ui;

namespace {

constexpr Qt::InputMethodHints PLAIN = Qt::ImhNoTextHandles | Qt::ImhNoEditMenu;
constexpr int PAUSE_MS = 1000;
constexpr int DAYS = 100'000;
constexpr int MOST_SETS = 30;
constexpr int MOST_REPS = 999;
constexpr int LONGEST_TITLE = 60;
constexpr int LONGEST_NOTE = 1000;
constexpr int FIRST_REPS = 8;
constexpr int FIRST_SECONDS = 30;
constexpr double SET = 54;
constexpr double GAP = 8;

ShareRowFactory& shareRow() {
    static ShareRowFactory make;
    return make;
}

/// Every set of an exercise, the warm-ups on a line of their own.
QString allSets(const GymSets& sets) {
    GymSets warm;
    for (const auto& [number, set] : sets)
        if (set.kind == SetKind::WarmUp) warm.emplace(number, set);
    if (warm.empty()) return setsText(sets);
    const QString first = QStringLiteral("Warm-up %1").arg(setsText(warm));
    return warm.size() == sets.size() ? first : first + QLatin1Char('\n') + setsText(sets);
}

/// Where the two numbers of a set stand.
struct Columns {
    explicit Columns(double width) : right(width + 12 - touch::TARGET), wide((right - kind - 2 * GAP) / 2) {}
    double kind = type::high(96);
    double right;
    double wide;
    double weight() const { return kind; }
    double count() const { return kind + wide + GAP; }
};

}  // namespace

void DayPage::setShareRow(ShareRowFactory make) { shareRow() = std::move(make); }

DayPage::DayPage(GymStore& store, const QString& day, const QString& from, QQuickItem* parent)
    : Page(parent), store_(store), day_(day), title_(store.title(day)), note_(store.note(day)), pause_(new QTimer(this)) {
    pause_->setSingleShot(true);
    pause_->setInterval(PAUSE_MS);
    connect(pause_, &QTimer::timeout, this, &DayPage::changed);
    setBack(from);
    setAction(QStringLiteral("Edit"));
    // Before anyone else hears of it and drops this page.
    connect(this, &Page::back, this, &DayPage::flush);
    connect(this, &Page::action, this, [this] {
        flush();
        if (editing_ && empty()) return emit back();
        editing_ = !editing_;
        choosing_ = {};
        rebuild();
        scrollToTop();
    });
    const std::vector<GymDay> all = store.history(DAYS);
    if (const auto found = std::ranges::find(all, day, &GymDay::day); found != all.end())
        for (const GymDay::Entry& entry : found->entries)
            if (const std::int64_t id = store.exercise(entry.name)) exercises_.push_back({id, entry.name, store.kind(id)});
    rebuild();
}

void DayPage::tell(bool typing) {
    if (typing) return pause_->start();
    pause_->stop();
    emit changed();
}

void DayPage::flush() {
    if (pause_->isActive()) tell(false);
}

bool DayPage::empty() const {
    return std::ranges::all_of(exercises_, [this](const Done& each) { return store_.sets(day_, each.id).empty(); });
}

void DayPage::rebuild() {
    clear();
    places_.clear();
    setAction(editing_ ? QStringLiteral("Done") : QStringLiteral("Edit"));
    editing_ ? edit() : view();
    // The header makes room for its new word.
    const QRectF whole(position(), size());
    geometryChange(whole, whole);
}

double DayPage::lay(double width) {
    double y = 0;
    for (const Place& place : places_) y = place(y, width);
    return y;
}

void DayPage::view() {
    QQuickItem* in = column();
    const QString date = dayText(day_, gymDay(QDateTime::currentDateTime()));
    std::vector<GymExercise> exercises;
    for (const Done& each : exercises_) exercises.push_back({each.id, each.name});
    auto* head = new SessionHead(store_, day_, title_.isEmpty() ? date : title_, title_.isEmpty() ? QString() : date, exercises, in);
    places_.push_back([head](double y, double width) { return y + head->lay(width) + 6; });
    if (!note_.isEmpty()) {
        auto* note = new Paragraph(note_, type::text(16), colors::Ink2, in);
        places_.push_back([note](double y, double width) {
            note->setY(y);
            return y + note->wrap(width) + 14;
        });
    }
    for (const Done& each : exercises_) {
        const GymSets sets = store_.sets(day_, each.id);
        if (sets.empty()) continue;
        auto* line = new RoundedRect(in);
        line->setColor(colors::Line);
        auto* name = new Paragraph(each.name, type::text(17, QFont::DemiBold), colors::Ink, in);
        speakAsHeading(name);
        auto* done = new Paragraph(allSets(sets), type::text(15), colors::Ink2, in);
        auto* gain = new Text(gainText(sets, store_.lastBefore(day_, each.id)), type::text(15, QFont::DemiBold), colors::Ink, in);
        places_.push_back([=](double y, double width) {
            line->setPosition(QPointF(0, y));
            line->setSize(QSizeF(width, 1));
            y += 12;
            name->setY(y);
            y += name->wrap(width) + 1;
            done->setY(y);
            const double beside = gain->text().isEmpty() ? 0 : gain->implicitWidth() + 14;
            if (type::scale() > 1 && beside > width * 0.45) {
                y += done->wrap(width) + 1;
                gain->setPosition(QPointF(0, y));
                return y + gain->fit(width) + 11;
            }
            gain->setPosition(QPointF(width - gain->implicitWidth(), y));
            return y + done->wrap(width - beside) + 11;
        });
    }
    QQuickItem* share = shareRow() ? shareRow()(day_, in) : nullptr;
    if (!share) return;
    share->setParentItem(in);
    places_.push_back([share](double y, double width) {
        share->setPosition(QPointF(0, y));
        share->setSize(QSizeF(width, ShareRow::high()));
        return y + ShareRow::high();
    });
}

void DayPage::edit() {
    QQuickItem* in = column();
    auto* title = new TextField(in);
    title->setSearch(QStringLiteral("Title"));
    title->setInputHints(PLAIN);
    title->setText(title_);
    connect(title, &TextField::submitted, title, &TextField::leave);
    connect(title, &TextField::edited, this, [this](const QString& typed) {
        title_ = typed.trimmed().left(LONGEST_TITLE);
        store_.setDetails(day_, title_, note_);
        tell(true);
    });
    connect(title, &TextField::focusChanged, this, [this, title](bool focused) {
        if (focused) return;
        title->setText(title_);
        flush();
    });
    auto* note = new TextArea(QStringLiteral("Note"), LONGEST_NOTE, in);
    note->setText(note_);
    connect(note, &TextArea::edited, this, [this](const QString& typed) {
        if (typed.trimmed() == note_) return;
        note_ = typed.trimmed();
        store_.setDetails(day_, title_, note_);
        tell(true);
    });
    connect(note, &TextArea::focusChanged, this, [this](bool focused) { if (!focused) flush(); });
    connect(note, &TextArea::grown, this, &DayPage::relay);
    places_.push_back([title, note](double y, double width) {
        title->setPosition(QPointF(0, y));
        title->setSize(QSizeF(width, 52));
        y += 52 + 10;
        note->setPosition(QPointF(0, y));
        note->setSize(QSizeF(width, note->wrap(width)));
        return y + note->height() + 22;
    });
    for (const Done& each : exercises_) editExercise(each);
    auto* remove = new Button(QStringLiteral("Delete session"), Button::Kind::Plain, in);
    connect(remove, &Pressable::clicked, this, &DayPage::removeAll);
    places_.push_back([remove](double y, double width) {
        remove->setSize(QSizeF(remove->implicitWidth(), touch::TARGET));
        remove->setPosition(QPointF((width - remove->width()) / 2, y));
        return y + touch::TARGET;
    });
}

void DayPage::editExercise(const Done& exercise) {
    QQuickItem* in = column();
    const GymSets sets = store_.sets(day_, exercise.id);
    auto* name = new Paragraph(exercise.name, type::text(17, QFont::DemiBold), colors::Ink, in);
    auto* weight = new Text(exercise.kind == ExerciseKind::Timed || sets.empty() ? QString() : unitName(), type::text(14), colors::Ink3, in);
    auto* count = new Text(sets.empty()                                  ? QString()
                           : exercise.kind == ExerciseKind::Timed ? QStringLiteral("time")
                                                                         : QStringLiteral("reps"),
                           type::text(14), colors::Ink3, in);
    speakAsHeading(name);
    hush(weight);
    hush(count);
    places_.push_back([=](double y, double width) {
        name->setY(y);
        y += name->wrap(width) + 2;
        if (count->text().isEmpty()) return y;
        const Columns at(width);
        const auto over = [&](Text* label, double x) { label->setPosition(QPointF(x + (at.wide - label->implicitWidth()) / 2, y)); };
        over(weight, at.weight());
        over(count, at.count());
        return y + count->implicitHeight() + 3;
    });
    int counted = 0;
    int warm = 0;
    for (const auto& [number, set] : sets) {
        const int which = set.kind == SetKind::WarmUp ? ++warm : ++counted;
        editSet(exercise, number, set, kindText(set.kind, which));
    }
    auto* add = new Row(QStringLiteral("Add set"), QString(), QString(), in);
    add->setSign(Sign::Plus);
    speakAbout(add, exercise.name);
    if (std::ssize(sets) >= MOST_SETS) add->setVisible(false);
    connect(add, &Pressable::clicked, this, [this, exercise] { addSet(exercise); });
    places_.push_back([add](double y, double width) {
        add->setPosition(QPointF(0, y));
        add->setSize(QSizeF(width, add->tall(width, touch::TARGET)));
        return y + add->height() + 22;
    });
}

void DayPage::editSet(const Done& exercise, int number, const GymSet& set, const QString& name) {
    QQuickItem* in = column();
    const auto change = [this, id = exercise.id, number](bool typing, auto act) {
        const GymSets now = store_.sets(day_, id);
        const auto found = now.find(number);
        if (found == now.end()) return;
        GymSet next = found->second;
        act(next);
        if (next == found->second) return;
        store_.save(day_, id, number, next);
        tell(typing);
    };
    if (choosing_ == std::pair(exercise.id, number)) {
        Segments* choice = kindChoice(set.kind, in);
        connect(choice, &Segments::chosen, this, [this, change](int kind) {
            change(false, [kind](GymSet& each) { each.kind = static_cast<SetKind>(kind); });
            choosing_ = {};
            rebuild();
        });
        places_.push_back([choice](double y, double width) {
            choice->setPosition(QPointF(0, y + 3));
            choice->setSize(QSizeF(width, touch::TARGET));
            return y + SET;
        });
        return;
    }
    auto* kind = new KindName(in);
    kind->setName(name);
    connect(kind, &Pressable::clicked, this, [this, chosen = std::pair(exercise.id, number)] {
        choosing_ = chosen;
        rebuild();
    });
    const auto field = [&](Qt::InputMethodHints hints, auto shown, auto read) {
        auto* made = new TextField(in);
        made->setInputHints(hints | PLAIN);
        made->setText(shown(set));
        connect(made, &TextField::submitted, made, &TextField::leave);
        connect(made, &TextField::edited, this, [change, read](const QString& typed) {
            change(true, [&](GymSet& each) { read(each, typed); });
        });
        connect(made, &TextField::focusChanged, this, [this, made, shown, id = exercise.id, number](bool focused) {
            if (focused) return;
            const GymSets now = store_.sets(day_, id);
            if (const auto found = now.find(number); found != now.end()) made->setText(shown(found->second));
            flush();
        });
        return made;
    };
    TextField* weight = nullptr;
    TextField* count = nullptr;
    if (exercise.kind == ExerciseKind::Timed) {
        // Holds from before there was a stopwatch were counted as reps.
        count = field(Qt::ImhPreferNumbers, [](const GymSet& each) { return clock(each.seconds.value_or(each.reps.value_or(0))); },
                      [](GymSet& each, const QString& typed) {
            const auto seconds = parseSeconds(typed);
            if (!seconds || *seconds == 0) return;
            each.seconds = seconds;
            each.reps.reset();
        });
    } else {
        weight = field(Qt::ImhFormattedNumbersOnly, [](const GymSet& each) { return weightNumber(each.grams.value_or(0)); },
                       [](GymSet& each, const QString& typed) {
            if (const auto grams = parseWeight(typed); grams && typed != weightNumber(each.grams.value_or(0))) each.grams = grams;
        });
        count = field(Qt::ImhDigitsOnly, [](const GymSet& each) { return QString::number(each.reps.value_or(0)); },
                      [](GymSet& each, const QString& typed) {
            bool ok = false;
            if (const int reps = typed.trimmed().toInt(&ok); ok && reps >= 1 && reps <= MOST_REPS) each.reps = reps;
        });
    }
    auto* remove = new Key(Sign::Cross, false, in);
    remove->setBare();
    speakAbout(remove, name);
    if (weight) speakAs(weight, QStringLiteral("%1, weight in %2").arg(name, unitName()));
    speakAs(count, QStringLiteral("%1, %2").arg(name, exercise.kind == ExerciseKind::Timed ? QStringLiteral("time") : QStringLiteral("reps")));
    connect(remove, &Key::struck, this, [this, exercise, number] { removeSet(exercise, number); });
    places_.push_back([=](double y, double width) {
        const Columns at(width);
        kind->setPosition(QPointF(0, y));
        kind->setSize(QSizeF(at.kind - 6, touch::TARGET));
        for (const auto& [item, x] : {std::pair(weight, at.weight()), std::pair(count, at.count())}) {
            if (!item) continue;
            item->setPosition(QPointF(x, y));
            item->setSize(QSizeF(at.wide, touch::TARGET));
        }
        remove->setPosition(QPointF(at.right, y));
        remove->setSize(QSizeF(touch::TARGET, touch::TARGET));
        return y + SET;
    });
}

void DayPage::addSet(const Done& exercise) {
    const GymSets sets = store_.sets(day_, exercise.id);
    GymSet next = sets.empty() ? GymSet{0, FIRST_REPS} : sets.rbegin()->second;
    next.kind = SetKind::Normal;
    if (exercise.kind == ExerciseKind::Timed && !next.seconds) next = {{}, {}, FIRST_SECONDS};
    store_.save(day_, exercise.id, sets.empty() ? 1 : sets.rbegin()->first + 1, next);
    tell(false);
    rebuild();
}

void DayPage::removeSet(const Done& exercise, int number) {
    const GymSets sets = store_.sets(day_, exercise.id);
    const auto found = sets.find(number);
    if (found == sets.end()) return;
    const std::int64_t started = store_.startedMs(day_);
    const std::int64_t ended = store_.endedMs(day_);
    store_.save(day_, exercise.id, number, {});
    choosing_ = {};
    tell(false);
    rebuild();
    // The day keeps its length when its first or last set comes back.
    const std::int64_t time = store_.endedMs(day_) != ended ? ended : store_.startedMs(day_) != started ? started : 0;
    offerUndo(this, QStringLiteral("Set removed"),
              [&store = store_, day = day_, id = exercise.id, number, set = found->second, time, page = QPointer(this), then = restored_] {
        store.save(day, id, number, set, time);
        if (!page) return then ? then() : void();
        emit page->changed();
        page->rebuild();
    });
}

void DayPage::removeAll() {
    pause_->stop();
    store_.removeDay(day_);
    emit changed();
    offerUndo(this, QStringLiteral("Session deleted"), [&store = store_, day = day_, then = restored_] {
        store.restoreDay(day);
        if (then) then();
    });
    emit back();
}

}  // namespace hermes::gym
