// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/format.hpp"

#include "hermes/effort.hpp"
#include "hermes/gym/units.hpp"

#include <QLocale>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace hermes::gym {

namespace {
constexpr int LONGEST = 3 * 3600;
QString sign(double value) { return value < 0 ? QStringLiteral("−") : QStringLiteral("+"); }
QString repsText(int reps) { return reps == 1 ? QStringLiteral("1 rep") : QStringLiteral("%1 reps").arg(reps); }
/// Two weights nobody can tell apart on screen are the same.
bool heavier(std::int64_t grams, std::int64_t than) { return grams > than && weightNumber(grams) != weightNumber(than); }
}  // namespace

QString kilos(std::int64_t grams) { return QString::number(static_cast<double>(grams) / 1000, 'g', 7); }

std::optional<std::int64_t> parseGrams(const QString& text) {
    static const QRegularExpression weight(QStringLiteral(R"(\A[0-9]{1,4}([.,][0-9]{0,3})?\z)"));
    QString trimmed = text.trimmed();
    if (!weight.match(trimmed).hasMatch()) return std::nullopt;
    return std::llround(trimmed.replace(QLatin1Char(','), QLatin1Char('.')).toDouble() * 1000);
}

std::optional<int> parseSeconds(const QString& text) {
    static const QRegularExpression time(QStringLiteral(R"(\A(?:([0-9]{1,3}):)?([0-9]{1,5})\z)"));
    const auto match = time.match(text.trimmed());
    if (!match.hasMatch()) return std::nullopt;
    const int seconds = match.captured(1).toInt() * 60 + match.captured(2).toInt();
    if (seconds > LONGEST || (match.hasCaptured(1) && match.captured(2).toInt() > 59)) return std::nullopt;
    return seconds;
}

GymSets working(const GymSets& sets) {
    GymSets counted;
    for (const auto& [number, set] : sets)
        if (set.kind != SetKind::WarmUp) counted.emplace(static_cast<int>(counted.size()) + 1, set);
    return counted;
}

int setsLeft(const GymExercise& exercise, const GymSets& done) {
    return std::max(0, exercise.sets - static_cast<int>(working(done).size()));
}

QString kindText(SetKind kind, int number) {
    switch (kind) {
        case SetKind::WarmUp: return QStringLiteral("Warm-up");
        case SetKind::Drop: return QStringLiteral("Drop set");
        default: return QStringLiteral("Set %1").arg(number);
    }
}

QString bestText(ExerciseKind kind, const GymSet& set, const GymBest& best) {
    if (set.kind == SetKind::WarmUp) return {};
    if (kind == ExerciseKind::Timed)
        return best.longest && set.seconds > best.longest->set.seconds ? QStringLiteral("Longest yet") : QString();
    const std::int64_t grams = set.grams.value_or(0);
    if (best.heaviest && set.reps && heavier(grams, best.heaviest->set.grams.value_or(0))) return QStringLiteral("Heaviest yet");
    if (const auto most = oneRepMax(grams, set.reps.value_or(0)); most && best.strongest && heavier(*most, best.oneRepMax))
        return QStringLiteral("Best estimated max, %1 %2").arg(wholeWeight(static_cast<double>(*most)), unitName());
    if (kind == ExerciseKind::Bodyweight && best.mostReps && set.reps > best.mostReps->set.reps) return QStringLiteral("Most reps yet");
    return {};
}

QString setText(const GymSet& set) {
    const bool weighted = set.grams.value_or(0) > 0;
    if (set.seconds) return weighted ? QStringLiteral("%1, %2").arg(clock(*set.seconds), weightText(*set.grams)) : clock(*set.seconds);
    if (weighted && set.reps) return QStringLiteral("%1 × %2").arg(weightNumber(*set.grams)).arg(*set.reps);
    if (weighted) return weightText(*set.grams);
    if (set.reps) return repsText(*set.reps);
    return QStringLiteral("–");
}

QString against(const GymSet& now, const GymSet& before) {
    const std::int64_t grams = now.grams.value_or(0) - before.grams.value_or(0);
    if (const QString by = weightText(std::abs(grams)); by != weightText(0)) return sign(static_cast<double>(grams)) + by;
    if (const int seconds = now.seconds.value_or(0) - before.seconds.value_or(0))
        return sign(seconds) + QStringLiteral("%1 s").arg(std::abs(seconds));
    const int reps = now.reps.value_or(0) - before.reps.value_or(0);
    return reps == 0 ? QStringLiteral("Same") : sign(reps) + repsText(std::abs(reps));
}

QString dayText(const QString& day, const QString& today) {
    const QDate date = QDate::fromString(day, Qt::ISODate);
    const QDate now = QDate::fromString(today, Qt::ISODate);
    if (date == now) return QStringLiteral("Today");
    if (date.daysTo(now) == 1) return QStringLiteral("Yesterday");
    return QLocale(QLocale::English).toString(date, date.year() == now.year() ? QStringLiteral("ddd d MMM")
                                                                             : QStringLiteral("d MMM yyyy"));
}

QString setsText(const GymSets& all) {
    const GymSets counted = working(all);
    const GymSets& sets = counted.empty() ? all : counted;
    if (sets.empty()) return {};
    const std::int64_t grams = sets.begin()->second.grams.value_or(0);
    const bool steady = std::ranges::all_of(sets, [&](const auto& each) {
        return each.second.reps && !each.second.seconds && each.second.grams.value_or(0) == grams;
    });
    QStringList each;
    for (const auto& [number, set] : sets) each << (steady ? QString::number(*set.reps) : setText(set));
    const QString joined = each.join(QStringLiteral(", "));
    if (!steady) return joined;
    if (grams > 0) return QStringLiteral("%1 × %2").arg(weightText(grams), joined);
    return joined == QLatin1StringView("1") ? repsText(1) : QStringLiteral("%1 reps").arg(joined);
}

QString gainText(const GymSets& allNow, const GymSets& allBefore) {
    const GymSets now = working(allNow);
    const GymSets before = working(allBefore);
    if (now.empty() || before.empty()) return {};
    std::int64_t up = 0;
    int longer = 0;
    for (const auto& [sets, sign] : {std::pair(&now, 1), std::pair(&before, -1)}) {
        std::int64_t grams = 0;
        int seconds = 0;
        for (const auto& [number, set] : *sets) {
            grams = std::max(grams, set.grams.value_or(0));
            seconds = std::max(seconds, set.seconds.value_or(0));
        }
        up += sign * grams;
        longer += sign * seconds;
    }
    if (weightText(std::abs(up)) != weightText(0)) return up > 0 ? QStringLiteral("%1 more").arg(weightText(up)) : QString();
    if (std::ranges::any_of(now, [](const auto& each) { return each.second.seconds.has_value(); }))
        return longer > 0 && before.begin()->second.seconds ? QStringLiteral("%1 s longer").arg(longer) : QString();
    // Only sets done both times count, so one more set is no more reps.
    int reps = 0;
    for (const auto& [number, set] : now)
        if (const auto last = before.find(number); last != before.end()) reps += set.reps.value_or(0) - last->second.reps.value_or(0);
    return reps > 0 ? QStringLiteral("%1 more").arg(repsText(reps)) : QString();
}

QString sessionText(std::int64_t startedMs, std::int64_t nowMs) {
    const std::int64_t minutes = (nowMs - startedMs) / 60'000;
    if (startedMs <= 0 || minutes < 0 || minutes >= 360) return {};
    return minutes == 0 ? QStringLiteral("Just started") : QStringLiteral("%1 min in").arg(minutes);
}

QString inSentence(const QString& day) { return day.contains(QLatin1Char(' ')) ? day : day.toLower(); }

QString nameText(Muscle muscle) {
    const std::string_view name = nameOf(muscle);
    return QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size()));
}

bool seenFromBehind(Muscle muscle) {
    switch (muscle) {
        case Muscle::RearDelts: case Muscle::Lats: case Muscle::UpperBack: case Muscle::Traps: case Muscle::LowerBack:
        case Muscle::Triceps: case Muscle::Glutes: case Muscle::Hamstrings: return true;
        default: return false;
    }
}

QString clock(int seconds) {
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

}  // namespace hermes::gym
