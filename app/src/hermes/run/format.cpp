// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/run/format.hpp"

#include <cmath>

namespace hermes::run {

QString timeText(std::int64_t ms) {
    const auto seconds = ms / 1000;
    const auto two = [](std::int64_t n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); };
    if (seconds < 3600) return QStringLiteral("%1:%2").arg(seconds / 60).arg(two(seconds % 60));
    return QStringLiteral("%1:%2:%3").arg(seconds / 3600).arg(two(seconds / 60 % 60), two(seconds % 60));
}

QString kmText(double meters) { return QString::number(std::floor(meters / 10) / 100, 'f', 2); }

QString paceText(double meters, std::int64_t ms) {
    if (meters < 50) return QStringLiteral("–");
    const std::int64_t each = std::llround(static_cast<double>(ms) / meters * 1000);
    return each < 3'600'000 ? timeText(each) : QStringLiteral("–");
}

QString progressText(const TrackReport& report) {
    return QStringLiteral("%1, %2 km").arg(timeText(report.movingMs), kmText(report.meters));
}

}  // namespace hermes::run
