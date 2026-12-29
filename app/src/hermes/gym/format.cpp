// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/gym/format.hpp"

#include <QLocale>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace hermes::gym {

namespace {
QString signedText(double value) {
    return (value < 0 ? QStringLiteral("−") : QStringLiteral("+")) + QString::number(std::abs(value), 'g', 7);
}
}  // namespace

QString kilos(std::int64_t grams) { return QString::number(static_cast<double>(grams) / 1000, 'g', 7); }

std::optional<std::int64_t> parseGrams(const QString& text) {
    static const QRegularExpression weight(QStringLiteral(R"(\A[0-9]{1,4}([.,][0-9]{0,3})?\z)"));
    QString trimmed = text.trimmed();
    if (!weight.match(trimmed).hasMatch()) return std::nullopt;
    return std::llround(trimmed.replace(QLatin1Char(','), QLatin1Char('.')).toDouble() * 1000);
}

QString setText(const GymSet& set) {
    const bool weighted = set.grams.value_or(0) > 0;
    if (weighted && set.reps) return QStringLiteral("%1 × %2").arg(kilos(*set.grams)).arg(*set.reps);
    if (weighted) return QStringLiteral("%1 kg").arg(kilos(*set.grams));
    if (set.reps) return *set.reps == 1 ? QStringLiteral("1 rep") : QStringLiteral("%1 reps").arg(*set.reps);
    return QStringLiteral("–");
}

QString against(const GymSet& now, const GymSet& before) {
    if (const std::int64_t grams = now.grams.value_or(0) - before.grams.value_or(0); grams != 0)
        return signedText(static_cast<double>(grams) / 1000) + QStringLiteral(" kg");
    const int reps = now.reps.value_or(0) - before.reps.value_or(0);
    if (reps == 0) return QStringLiteral("Same");
    return signedText(reps) + (std::abs(reps) == 1 ? QStringLiteral(" rep") : QStringLiteral(" reps"));
}

QString dayText(const QString& day, const QString& today) {
    const QDate date = QDate::fromString(day, Qt::ISODate);
    const QDate now = QDate::fromString(today, Qt::ISODate);
    if (date == now) return QStringLiteral("Today");
    if (date.daysTo(now) == 1) return QStringLiteral("Yesterday");
    return QLocale(QLocale::English).toString(date, date.year() == now.year() ? QStringLiteral("ddd d MMM")
                                                                             : QStringLiteral("d MMM yyyy"));
}

QString setsText(const GymSets& sets) {
    if (sets.empty()) return {};
    const std::int64_t grams = sets.begin()->second.grams.value_or(0);
    const bool steady = std::ranges::all_of(sets, [&](const auto& each) { return each.second.reps && each.second.grams.value_or(0) == grams; });
    QStringList each;
    for (const auto& [number, set] : sets) each << (steady ? QString::number(*set.reps) : setText(set));
    const QString all = each.join(QStringLiteral(", "));
    if (!steady) return all;
    return grams > 0 ? QStringLiteral("%1 kg × %2").arg(kilos(grams), all) : QStringLiteral("%1 reps").arg(all);
}

QString gainText(const GymSets& now, const GymSets& before) {
    if (now.empty() || before.empty()) return {};
    const auto heaviest = [](const GymSets& sets) {
        std::int64_t most = 0;
        for (const auto& [number, set] : sets) most = std::max(most, set.grams.value_or(0));
        return most;
    };
    const std::int64_t up = heaviest(now) - heaviest(before);
    if (up > 0) return QStringLiteral("%1 kg more").arg(kilos(up));
    if (up < 0) return {};
    // Only sets done both times count, so one more set is no more reps.
    int reps = 0;
    for (const auto& [number, set] : now)
        if (const auto last = before.find(number); last != before.end()) reps += set.reps.value_or(0) - last->second.reps.value_or(0);
    if (reps <= 0) return {};
    return reps == 1 ? QStringLiteral("1 rep more") : QStringLiteral("%1 reps more").arg(reps);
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
