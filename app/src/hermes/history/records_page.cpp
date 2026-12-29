// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/history/records_page.hpp"

#include "hermes/effort.hpp"
#include "hermes/gym/format.hpp"
#include "hermes/gym/parts.hpp"
#include "hermes/gym/units.hpp"
#include "hermes/history/line_chart.hpp"
#include "hermes/ui/scene/spoken.hpp"
#include "hermes/ui/theme/theme.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>

namespace hermes::gym {

using namespace ui;

namespace {

constexpr double ROW = 64;
/// Fewer than this need no body parts between them.
constexpr std::size_t MANY = 8;
constexpr std::size_t LAST = 10;
constexpr double CHART = 150;

QString sportText(Sport sport) {
    switch (sport) {
        case Sport::Run: return QStringLiteral("Running");
        case Sport::Ride: return QStringLiteral("Cycling");
        case Sport::Walk: return QStringLiteral("Walking");
        case Sport::Hike: return QStringLiteral("Hiking");
    }
    return {};
}

QString repsText(int reps) { return reps == 1 ? QStringLiteral("1 rep") : QStringLiteral("%1 reps").arg(reps); }

/// "100 kg × 5", or "20 kg, 0:45" for something held.
QString loadText(const GymSet& set) {
    const QString weight = weightText(set.grams.value_or(0));
    if (set.reps) return QStringLiteral("%1 × %2").arg(weight).arg(*set.reps);
    return set.seconds ? QStringLiteral("%1, %2").arg(weight, clock(*set.seconds)) : weight;
}

/// An estimate is no better than the nearest half kilo.
QString estimateText(std::int64_t grams) {
    return weightText(unit() == Unit::Kilograms ? std::llround(static_cast<double>(grams) / 500) * 500 : grams);
}

}  // namespace

RecordsPage::RecordsPage(const GymStore& store, const CardioRecords& cardio, const QString& today, QQuickItem* parent) : Page(parent) {
    setBack(QStringLiteral("History"));
    QQuickItem* in = column();
    auto* title = new Text(QStringLiteral("Records"), type::text(29, QFont::Bold), colors::Ink, in);
    speakAsHeading(title);
    blocks_.push_back({title, 0, title->implicitHeight()});

    const auto row = [&](const QString& name, const QString& detail, const QString& right) {
        auto* made = new Row(name, detail, right, in);
        made->setRightStrong();
        blocks_.push_back({made, 0, ROW});
        return made;
    };
    const auto endGroup = [&] {
        if (auto* last = qobject_cast<Row*>(blocks_.back().item)) last->setHairline(false);
    };
    for (const Sport sport : {Sport::Run, Sport::Ride, Sport::Walk, Sport::Hike}) {
        bool named = false;
        for (const CardioRecord& each : cardio.list) {
            if (each.sport != sport) continue;
            if (!std::exchange(named, true)) heading(sportText(sport));
            Row* made = row(each.label, dayText(each.day, today), each.value);
            if (!each.open) {
                made->setEnabled(false);
                continue;
            }
            made->setChevron();
            connect(made, &Pressable::clicked, this, [this, each] { emit openRecord(each); });
        }
        endGroup();
    }
    if (!cardio.complete) quiet(QStringLiteral("Older sessions are still being read."));

    struct Trained {
        GymExercise exercise;
        GymBest best;
    };
    std::vector<Trained> trained;
    for (const GymExercise& each : store.trained())
        if (const GymBest best = store.best(each.id); best != GymBest{}) trained.push_back({each, best});
    if (!trained.empty()) heading(QStringLiteral("Gym"));
    // The user's own exercises come last.
    constexpr int OWN = static_cast<int>(BodyPart::Core) + 1;
    std::map<int, std::vector<const Trained*>> parts;
    for (const Trained& each : trained) {
        const LibraryExercise* known = findExercise(each.exercise.name.toStdString());
        parts[trained.size() < MANY ? 0 : known ? static_cast<int>(known->part) : OWN].push_back(&each);
    }
    for (const auto& [part, exercises] : parts) {
        if (trained.size() >= MANY) {
            const std::string_view name = part == OWN ? "Your own" : nameOf(static_cast<BodyPart>(part));
            quiet(QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size())));
        }
        for (const Trained* each : exercises) {
            const GymBest& best = each->best;
            const ExerciseKind kind = store.kind(each->exercise.id);
            QString right;
            QString day;
            if (kind == ExerciseKind::Timed && best.longest) {
                right = clock(best.longest->set.seconds.value_or(0));
                day = best.longest->day;
            } else if ((kind == ExerciseKind::Bodyweight || !best.heaviest) && best.mostReps) {
                right = repsText(best.mostReps->set.reps.value_or(0));
                day = best.mostReps->day;
            } else if (best.heaviest) {
                right = loadText(best.heaviest->set);
                day = best.heaviest->day;
            } else if (best.longest) {
                right = clock(best.longest->set.seconds.value_or(0));
                day = best.longest->day;
            }
            Row* made = row(each->exercise.name, dayText(day, today), right);
            made->setRightLow();
            made->setChevron();
            connect(made, &Pressable::clicked, this, [this, id = each->exercise.id] { emit openExercise(id); });
        }
        endGroup();
    }
    if (blocks_.size() == 1) quiet(QStringLiteral("Your best runs and lifts show up here."));
}

void RecordsPage::heading(const QString& text) {
    auto* made = new Text(text, type::text(20, QFont::Bold), colors::Ink, column());
    speakAsHeading(made);
    blocks_.push_back({made, 22, made->implicitHeight() + 4});
}

void RecordsPage::quiet(const QString& text) {
    auto* made = new Text(text, type::text(14, QFont::DemiBold), colors::Ink3, column());
    blocks_.push_back({made, 12, made->implicitHeight() + 2});
}

double RecordsPage::lay(double width) {
    double y = 0;
    for (const Block& block : blocks_) {
        y += block.above;
        block.item->setPosition(QPointF(0, y));
        double high = block.height;
        if (auto* row = qobject_cast<Row*>(block.item)) high = row->tall(width, high);
        else if (auto* text = qobject_cast<Text*>(block.item); text && type::scale() > 1) high = text->fit(width) + 4;
        block.item->setSize(QSizeF(width, high));
        y += high;
    }
    return y;
}

/// A day with all its sets, over as many lines as they need.
class ExerciseHistoryPage::Session : public Pressable {
public:
    Session(const QString& day, const QString& sets, QQuickItem* parent)
        : Pressable(parent),
          ground_(new RoundedRect(this)),
          day_(new Text(day, type::text(17, QFont::DemiBold), colors::Ink, this)),
          sets_(new Paragraph(sets, type::text(15), colors::Ink2, this)),
          sign_(new Glyph(Sign::Right, 14, colors::Ink3, this)),
          line_(new RoundedRect(this)) {
        ground_->setRadius(10);
        line_->setColor(colors::Line);
        connect(this, &Pressable::pressedChanged, this,
                [this](bool pressed) { ground_->setColor(pressed ? colors::white(0.06) : QColor(Qt::transparent)); });
    }
    void setLast() { line_->setVisible(false); }
    double wrap(double width) {
        constexpr double PAD = 11;
        day_->setPosition(QPointF(0, PAD));
        sets_->setPosition(QPointF(0, PAD + day_->implicitHeight() + 2));
        const double high = sets_->y() + sets_->wrap(std::max(1.0, width - 28)) + PAD - 3;
        setSize(QSizeF(width, high));
        ground_->setPosition(QPointF(-10, 2));
        ground_->setSize(QSizeF(width + 20, high - 4));
        sign_->setPosition(QPointF(width - sign_->width(), (high - sign_->height()) / 2));
        line_->setPosition(QPointF(0, high - 1));
        line_->setSize(QSizeF(width, 1));
        return high;
    }

private:
    RoundedRect* ground_;
    Text* day_;
    Paragraph* sets_;
    Glyph* sign_;
    RoundedRect* line_;
};

ExerciseHistoryPage::ExerciseHistoryPage(const GymStore& store, std::int64_t exercise, const QString& today, QQuickItem* parent)
    : Page(parent) {
    setBack(QStringLiteral("Records"));
    QQuickItem* in = column();
    const QString name = store.name(exercise);
    title_ = new Text(name, type::text(29, QFont::Bold), colors::Ink, in);
    speakAsHeading(title_);

    struct Done {
        QString day;
        const std::vector<GymSet>* sets;
    };
    const std::vector<GymDay> days = store.history(std::numeric_limits<int>::max());
    std::vector<Done> done;
    for (const GymDay& day : days)
        for (const GymDay::Entry& entry : day.entries)
            if (entry.name == name) done.push_back({day.day, &entry.sets});
    if (done.empty()) {
        empty_ = new Text(QStringLiteral("No sets of this exercise are left."), type::text(16), colors::Ink3, in);
        return;
    }

    const GymBest best = store.best(exercise);
    const ExerciseKind kind = store.kind(exercise);
    const auto row = [&](const QString& label, const QString& detail, const QString& right, const QString& day) {
        auto* made = new Row(label, detail, right, in);
        made->setRightStrong();
        made->setChevron();
        connect(made, &Pressable::clicked, this, [this, day] { emit openDay(day); });
        bests_.push_back(made);
    };
    if (best.longest) row(QStringLiteral("Longest hold"), dayText(best.longest->day, today), clock(best.longest->set.seconds.value_or(0)), best.longest->day);
    const auto heaviest = [&] {
        if (best.heaviest) row(QStringLiteral("Heaviest set"), dayText(best.heaviest->day, today), loadText(best.heaviest->set), best.heaviest->day);
    };
    if (kind != ExerciseKind::Bodyweight) heaviest();
    if (best.strongest && kind == ExerciseKind::Weighted)
        row(QStringLiteral("One rep, estimated"), QStringLiteral("From %1").arg(loadText(best.strongest->set)), estimateText(best.oneRepMax), best.strongest->day);
    if (best.mostReps) {
        const std::int64_t with = best.mostReps->set.grams.value_or(0);
        const QString day = dayText(best.mostReps->day, today);
        row(QStringLiteral("Most reps"), with > 0 ? QStringLiteral("%1, with %2").arg(day, weightText(with)) : day,
            repsText(best.mostReps->set.reps.value_or(0)), best.mostReps->day);
    }
    if (kind == ExerciseKind::Bodyweight) heaviest();
    if (!bests_.empty()) static_cast<Row*>(bests_.back())->setHairline(false);

    // The first of these that at least two sessions have, and most of them, tells how it went.
    struct Way {
        const char* name;
        std::function<double(const GymSet&)> of;
        std::function<QString(double)> text;
    };
    const Way estimate{"One rep, estimated", [](const GymSet& set) { return static_cast<double>(oneRepMax(set.grams.value_or(0), set.reps.value_or(0)).value_or(0)); },
                       [](double value) { return estimateText(std::llround(value)); }};
    const Way weight{"Heaviest weight", [](const GymSet& set) { return static_cast<double>(set.reps || set.seconds ? set.grams.value_or(0) : 0); },
                     [](double value) { return weightText(std::llround(value)); }};
    const Way reps{"Most reps", [](const GymSet& set) { return static_cast<double>(set.reps.value_or(0)); },
                   [](double value) { return repsText(static_cast<int>(value)); }};
    const Way hold{"Longest hold", [](const GymSet& set) { return static_cast<double>(set.seconds.value_or(0)); },
                   [](double value) { return clock(static_cast<int>(value)); }};
    const std::vector<Way> ways = kind == ExerciseKind::Timed        ? std::vector{hold, reps}
                                  : kind == ExerciseKind::Bodyweight ? std::vector{reps, hold}
                                                                     : std::vector{estimate, weight, reps, hold};
    for (const Way& way : ways) {
        std::vector<LineChart::Point> points;
        for (auto each = done.rbegin(); each != done.rend(); ++each) {
            double most = 0;
            for (const GymSet& set : *each->sets)
                if (set.kind != SetKind::WarmUp) most = std::max(most, way.of(set));
            if (most > 0) points.push_back({QDate::fromString(each->day, Qt::ISODate), most});
        }
        if (points.size() < 2 || points.size() * 2 < done.size()) continue;
        chartName_ = new Text(QLatin1StringView(way.name), type::text(20, QFont::Bold), colors::Ink, in);
        speakAsHeading(chartName_);
        chartHint_ = new Text(QStringLiteral("Best of each session"), type::text(14), colors::Ink3, in);
        chart_ = new LineChart(std::move(points), way.text, in);
        break;
    }

    lastName_ = new Text(done.size() > 1 ? QStringLiteral("Last sessions") : QStringLiteral("Last session"), type::text(20, QFont::Bold), colors::Ink, in);
    speakAsHeading(lastName_);
    for (const Done& each : done) {
        if (sessions_.size() == LAST) break;
        GymSets sets;
        for (const GymSet& set : *each.sets) sets[static_cast<int>(sets.size()) + 1] = set;
        auto* session = new Session(dayText(each.day, today), setsText(sets), in);
        connect(session, &Pressable::clicked, this, [this, day = each.day] { emit openDay(day); });
        sessions_.push_back(session);
    }
    sessions_.back()->setLast();
}

double ExerciseHistoryPage::lay(double width) {
    title_->setFont(type::exact(fitted(title_->text(), width, 29, 20), QFont::Bold));
    title_->setWidth(width);
    double y = title_->implicitHeight() + 10;
    if (empty_) {
        empty_->setPosition(QPointF(0, y));
        return y + empty_->fit(width);
    }
    for (QQuickItem* row : bests_) {
        row->setPosition(QPointF(0, y));
        row->setSize(QSizeF(width, static_cast<Row*>(row)->tall(width, ROW)));
        y += row->height();
    }
    if (chart_) {
        y += 20;
        chartName_->setPosition(QPointF(0, y));
        y += chartName_->fit(width);
        chartHint_->setPosition(QPointF(0, y));
        y += chartHint_->fit(width) + 12;
        chart_->setPosition(QPointF(0, y));
        chart_->setSize(QSizeF(width, type::high(CHART)));
        y += chart_->height();
    }
    y += 24;
    lastName_->setPosition(QPointF(0, y));
    y += lastName_->implicitHeight() + 2;
    for (Session* each : sessions_) {
        each->setPosition(QPointF(0, y));
        y += each->wrap(width);
    }
    return y;
}

}  // namespace hermes::gym
