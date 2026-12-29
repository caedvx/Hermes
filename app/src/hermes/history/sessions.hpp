// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QDate>
#include <QString>

#include <array>
#include <cstdint>
#include <span>

namespace hermes {
struct GymDay;
}

namespace hermes::gym {

enum class HistoryFilter { All, Gym, Cardio };

/// One line of the history, as numbers.
struct HistorySession {
    QString day;
    bool cardio = false;
    /// 0 when unknown.
    std::int64_t activeMs = 0;
    int sets = 0;
    std::int64_t grams = 0;
    double meters = 0;
    /// Where it came from, in the caller's own list.
    std::size_t source = 0;
};

/// Sets and weight of a gym day, warm-ups left out.
HistorySession sessionOf(const GymDay& day);

bool shows(HistoryFilter filter, const HistorySession& session);

inline constexpr int HISTORY_WEEKS = 8;
/// Weeks start on Monday.
QDate mondayOf(const QDate& day);

struct HistoryTotal {
    /// Milliseconds for All, sets for Gym, metres for Cardio.
    double value = 0;
    int sessions = 0;
};
/// Both days count.
HistoryTotal totalOf(std::span<const HistorySession> sessions, HistoryFilter filter, const QDate& from, const QDate& to);
/// The last eight weeks, this one last.
std::array<HistoryTotal, HISTORY_WEEKS> weekTotals(std::span<const HistorySession> sessions, HistoryFilter filter, const QDate& today);

/// "4 h 19 min", "68 sets", "12.4 km", or "Nothing".
QString totalText(HistoryFilter filter, const HistoryTotal& total);
/// The same over a bar, without a unit: "4:19", "68", "12.4"; empty for nothing.
QString barText(HistoryFilter filter, const HistoryTotal& total);
/// "14 to 20 Dec", "30 Nov to 6 Dec", or "this week".
QString weekText(const QDate& monday, const QDate& today);
/// "December", or "December 2025" when that is not this year.
QString monthText(const QDate& day, const QDate& today);

}  // namespace hermes::gym
