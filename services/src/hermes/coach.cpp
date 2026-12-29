// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/coach.hpp"

#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>
#include <set>

namespace hermes {

namespace {

constexpr int DAYS = 21;
constexpr std::size_t TURNS = 11;
constexpr int MOST_TEXT = 4000;
constexpr int MOST_LOG = 39'000;
constexpr std::size_t MOST_EXERCISES = 30;
constexpr int MOST_SETS = 20;
constexpr char ALLOWED[] = "ai_allowed";

QString text(std::string_view view) { return QString::fromUtf8(view.data(), static_cast<qsizetype>(view.size())); }

QString setLine(const GymSet& set) {
    const QString weight = set.grams ? QString::number(static_cast<double>(*set.grams) / 1000) : QString();
    QString line;
    if (set.seconds) {
        line = QStringLiteral("%1 s").arg(*set.seconds);
        if (set.grams) line += QStringLiteral(" with %1 kg").arg(weight);
    } else {
        const QString reps = set.reps ? QString::number(*set.reps) : QStringLiteral("?");
        line = set.grams ? weight + QLatin1Char('x') + reps : reps + QStringLiteral(" reps");
    }
    if (set.kind == SetKind::WarmUp) line += QStringLiteral(" warm-up");
    if (set.kind == SetKind::Drop) line += QStringLiteral(" drop");
    return line;
}

QString planned(const WorkoutPlan& plan) {
    QStringList all;
    for (const PlannedExercise& each : plan.exercises) all << QStringLiteral("%1 x%2").arg(each.name).arg(each.sets);
    return QStringLiteral("\n[Suggested %1: %2]").arg(plan.name, all.join(QStringLiteral(", ")));
}

QString problemFor(const Account::Answer& answer) {
    const QString error = answer.error();
    if (answer.status == 0) return QStringLiteral("No answer. Check the connection.");
    if (answer.status == 401) return QStringLiteral("You are signed out. Sign in again.");
    if (error == QLatin1StringView("premium")) return QStringLiteral("This account has no premium.");
    if (error == QLatin1StringView("month")) return QStringLiteral("You used up this month's questions. New ones come on the 1st.");
    if (error == QLatin1StringView("full")) return QStringLiteral("Help is used up for everyone this month.");
    if (error == QLatin1StringView("wait")) return QStringLiteral("Too many questions at once. Try again in a minute.");
    return QStringLiteral("Help is not working right now. Try again later.");
}

}  // namespace

Coach::Coach(GymStore& store, Account& account) : store_(store), account_(account), whose_(account.email()) {
    connect(&account_, &Account::changed, this, [this] {
        if (whose_ == account_.email()) return;
        whose_ = account_.email();
        turns_.clear();
        changes_.clear();
        reported_.clear();
        problem_.clear();
        unanswered_.clear();
        emit changed();
    });
}

QString Coach::context(const GymStore& store, const QString& day) {
    QStringList lines{QStringLiteral("Today is %1.").arg(day), QStringLiteral("Workouts (id, name, exercises x sets):")};
    for (const GymWorkout& workout : store.workouts()) {
        QStringList exercises;
        for (const GymExercise& each : store.exercises(workout.id))
            exercises << QStringLiteral("%1 x%2").arg(each.name).arg(each.sets);
        lines << QStringLiteral("%1, %2: %3").arg(workout.id).arg(workout.name, exercises.join(QStringLiteral(", ")));
    }
    lines << QStringLiteral("Latest sessions (kg x reps, or seconds held; warm-ups count for nothing):");
    const auto sessions = store.history(DAYS);
    for (const GymDay& session : sessions) {
        QStringList entries;
        for (const GymDay::Entry& entry : session.entries) {
            QStringList sets;
            for (const GymSet& set : entry.sets) sets << setLine(set);
            entries << entry.name + QLatin1Char(' ') + sets.join(QStringLiteral(", "));
        }
        lines << session.day + QStringLiteral(": ") + entries.join(QStringLiteral("; "));
    }
    QStringList muscles;
    const QString weekStart = QDate::fromString(day, Qt::ISODate).addDays(-6).toString(Qt::ISODate);
    for (const auto& [muscle, sets] : store.muscleSets(weekStart))
        muscles << QStringLiteral("%1 %2").arg(text(nameOf(muscle))).arg(sets);
    const QString known = sessions.empty() || sessions.back().day <= weekStart
        ? QStringLiteral("the whole week is logged")
        : QStringLiteral("logging began %1, the week is not whole yet").arg(sessions.back().day);
    lines << QStringLiteral("Sets per muscle in the last 7 days (%1): ").arg(known) +
                 (muscles.empty() ? QStringLiteral("none") : muscles.join(QStringLiteral(", ")));
    QStringList library;
    for (const LibraryExercise& each : exerciseLibrary()) library << text(each.name);
    lines << QStringLiteral("Library: ") + library.join(QStringLiteral(", "));
    return lines.join(QLatin1Char('\n')).left(MOST_LOG);
}

bool Coach::allowed() const { return store_.setting(ALLOWED, 0) != 0; }

void Coach::setAllowed(bool on) {
    store_.set(ALLOWED, on ? 1 : 0);
    emit changed();
}

void Coach::report(std::size_t turn) {
    if (turn >= turns_.size() || turns_[turn].mine || !reported_.insert(turn).second) return;
    problem_.clear();
    QString said = turns_[turn].text;
    for (const WorkoutPlan& plan : turns_[turn].plans) said += planned(plan);
    account_.request("POST", QStringLiteral("/v1/reports"), {{"kind", "answer"}, {"ref", ""}, {"text", said.left(MOST_TEXT)}}, this,
                     [this, turn, whose = whose_](const Account::Answer& answer) {
        if (whose != whose_ || answer.status == 204) return;
        reported_.erase(turn);
        emit changed();
    });
    emit changed();
}

void Coach::ask(const QString& question, const QString& day) {
    const QString asked = question.trimmed();
    if (waiting() || asked.isEmpty() || !allowed()) return;
    problem_.clear();
    unanswered_.clear();
    turns_.push_back({true, asked, {}});

    QJsonArray turns;
    for (std::size_t i = turns_.size() > TURNS ? turns_.size() - TURNS : 0; i < turns_.size(); ++i) {
        const CoachTurn& turn = turns_[i];
        QString said = turn.text;
        for (const WorkoutPlan& plan : turn.plans) said += planned(plan);
        turns.append(QJsonObject{{"mine", turn.mine}, {"text", said.left(MOST_TEXT)}});
    }
    waiting_ = true;
    account_.request("POST", QStringLiteral("/v1/coach"), {{"log", context(store_, day)}, {"turns", turns}}, this,
                     [this, asked, whose = whose_](const Account::Answer& answer) {
        waiting_ = false;
        // The account changed meanwhile, which emptied the talk.
        if (whose == whose_) {
            if (answer.status == 200) {
                read(answer.body);
            } else {
                problem_ = problemFor(answer);
                if (answer.status == 403) account_.refresh();
            }
            if (!problem_.isEmpty()) {
                unanswered_ = asked;
                turns_.pop_back();
            }
        }
        emit changed();
    });
    emit changed();
}

void Coach::read(const QJsonObject& parsed) {
    CoachTurn turn{false, parsed["reply"].toString().trimmed(), {}};
    const auto known = store_.workouts();
    for (const QJsonValue& each : parsed["workouts"].toArray()) {
        WorkoutPlan plan{each["id"].toInteger(0), each["name"].toString().simplified(), {}};
        if (plan.workout != 0 && std::ranges::find(known, plan.workout, &GymWorkout::id) == known.end()) plan.workout = 0;
        std::set<QString> seen;
        for (const QJsonValue& entry : each["exercises"].toArray()) {
            QString name = entry["name"].toString().simplified();
            if (const LibraryExercise* library = findExercise(name.toStdString())) name = text(library->name);
            if (name.isEmpty() || plan.exercises.size() >= MOST_EXERCISES || !seen.insert(name.toLower()).second) continue;
            plan.exercises.push_back({name, std::clamp(entry["sets"].toInt(4), 1, MOST_SETS)});
        }
        if (!plan.name.isEmpty() && !plan.exercises.empty()) turn.plans.push_back(std::move(plan));
    }
    if (turn.text.isEmpty() && turn.plans.empty()) {
        problem_ = QStringLiteral("The answer was cut off. Try again.");
        return;
    }
    turns_.push_back(std::move(turn));
}

std::int64_t Coach::apply(const WorkoutPlan& plan) { return store_.setWorkout(plan.workout, plan.name, plan.exercises); }

std::int64_t Coach::accept(std::size_t turn, std::size_t number) {
    if (turn >= turns_.size() || number >= turns_[turn].plans.size()) return 0;
    if (const auto done = accepted(turn, number)) return done->workout;
    WorkoutPlan plan = turns_[turn].plans[number];
    AcceptedPlan made;
    const auto all = store_.workouts();
    if (const auto old = std::ranges::find(all, plan.workout, &GymWorkout::id); old != all.end()) {
        made.name = old->name;
        made.before = store_.exercises(plan.workout);
    } else {
        plan.workout = 0;
        made.added = true;
    }
    made.workout = apply(plan);
    if (made.workout) changes_[{turn, number}] = {made, plan.name, store_.exercises(made.workout), ++order_};
    return made.workout;
}

std::optional<AcceptedPlan> Coach::accepted(std::size_t turn, std::size_t plan) const {
    const auto found = changes_.find({turn, plan});
    return found == changes_.end() ? std::nullopt : std::optional(found->second.plan);
}

bool Coach::canUndo(std::size_t turn, std::size_t plan) const {
    const auto found = changes_.find({turn, plan});
    if (found == changes_.end()) return false;
    const Change& change = found->second;
    const std::int64_t workout = change.plan.workout;
    const bool later = std::ranges::any_of(changes_, [&](const auto& each) {
        return each.second.plan.workout == workout && each.second.order > change.order;
    });
    return !later && std::ranges::contains(store_.workouts(), GymWorkout{workout, change.name}) &&
           store_.exercises(workout) == change.after;
}

void Coach::undo(std::size_t turn, std::size_t plan) {
    if (!canUndo(turn, plan)) return;
    const AcceptedPlan change = changes_.at({turn, plan}).plan;
    if (change.added) {
        store_.removeWorkout(change.workout);
    } else {
        std::vector<PlannedExercise> before;
        for (const GymExercise& each : change.before) before.push_back({store_.name(each.id), each.sets});
        store_.setWorkout(change.workout, change.name, before);
    }
    changes_.erase({turn, plan});
}

}  // namespace hermes
