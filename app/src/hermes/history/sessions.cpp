// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/history/sessions.hpp"

#include "hermes/gym_store.hpp"

#include <QLocale>

#include <cmath>

namespace hermes::gym {

namespace {

QString english(const QDate& day, const char* format) {
    return QLocale(QLocale::English).toString(day, QLatin1StringView(format));
}

std::int64_t minutes(const HistoryTotal& total) { return std::llround(total.value / 60'000); }

/// One decimal, which only helps below a hundred.
QString kilometres(double meters) {
    const double km = meters / 1000;
    return QString::number(km, 'f', km < 99.95 ? 1 : 0);
}

}  // namespace

HistorySession sessionOf(const GymDay& day) {
    HistorySession session{.day = day.day};
    for (const GymDay::Entry& entry : day.entries)
        for (const GymSet& set : entry.sets) {
            if (set.kind == SetKind::WarmUp) continue;
            ++session.sets;
            session.grams += set.grams.value_or(0) * set.reps.value_or(0);
        }
    return session;
}

bool shows(HistoryFilter filter, const HistorySession& session) {
    return filter == HistoryFilter::All || (filter == HistoryFilter::Cardio) == session.cardio;
}

QDate mondayOf(const QDate& day) { return day.addDays(1 - day.dayOfWeek()); }

HistoryTotal totalOf(std::span<const HistorySession> sessions, HistoryFilter filter, const QDate& from, const QDate& to) {
    const QString first = from.toString(Qt::ISODate);
    const QString last = to.toString(Qt::ISODate);
    HistoryTotal total;
    for (const HistorySession& each : sessions) {
        if (!shows(filter, each) || each.day < first || each.day > last) continue;
        ++total.sessions;
        total.value += filter == HistoryFilter::All   ? static_cast<double>(each.activeMs)
                       : filter == HistoryFilter::Gym ? each.sets
                                                      : each.meters;
    }
    return total;
}

std::array<HistoryTotal, HISTORY_WEEKS> weekTotals(std::span<const HistorySession> sessions, HistoryFilter filter, const QDate& today) {
    std::array<HistoryTotal, HISTORY_WEEKS> weeks;
    QDate monday = mondayOf(today).addDays(-7 * (HISTORY_WEEKS - 1));
    for (HistoryTotal& week : weeks) {
        week = totalOf(sessions, filter, monday, monday.addDays(6));
        monday = monday.addDays(7);
    }
    return weeks;
}

QString totalText(HistoryFilter filter, const HistoryTotal& total) {
    if (total.sessions == 0) return QStringLiteral("Nothing");
    if (filter == HistoryFilter::Gym) {
        const auto sets = std::llround(total.value);
        return sets == 1 ? QStringLiteral("1 set") : QStringLiteral("%1 sets").arg(sets);
    }
    if (filter == HistoryFilter::Cardio) return QStringLiteral("%1 km").arg(kilometres(total.value));
    const std::int64_t all = minutes(total);
    // Old sets were stored without a time.
    if (all == 0) return total.sessions == 1 ? QStringLiteral("1 session") : QStringLiteral("%1 sessions").arg(total.sessions);
    if (all < 60) return QStringLiteral("%1 min").arg(all);
    return all % 60 ? QStringLiteral("%1 h %2 min").arg(all / 60).arg(all % 60) : QStringLiteral("%1 h").arg(all / 60);
}

QString barText(HistoryFilter filter, const HistoryTotal& total) {
    if (filter == HistoryFilter::Gym) return total.value > 0 ? QString::number(std::llround(total.value)) : QString();
    if (filter == HistoryFilter::Cardio) return total.value >= 50 ? kilometres(total.value) : QString();
    const std::int64_t all = minutes(total);
    return all ? QStringLiteral("%1:%2").arg(all / 60).arg(all % 60, 2, 10, QLatin1Char('0')) : QString();
}

QString weekText(const QDate& monday, const QDate& today) {
    if (monday == mondayOf(today)) return QStringLiteral("this week");
    const QDate sunday = monday.addDays(6);
    return QStringLiteral("%1 to %2").arg(english(monday, monday.month() == sunday.month() ? "d" : "d MMM"), english(sunday, "d MMM"));
}

QString monthText(const QDate& day, const QDate& today) { return english(day, day.year() == today.year() ? "MMMM" : "MMMM yyyy"); }

}  // namespace hermes::gym
