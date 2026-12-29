// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/run/format.hpp"

#include <QDateTime>
#include <QLocale>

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

QString sportName(Sport sport) {
    switch (sport) {
        case Sport::Ride: return QStringLiteral("Ride");
        case Sport::Walk: return QStringLiteral("Walk");
        case Sport::Hike: return QStringLiteral("Hike");
        case Sport::Run: break;
    }
    return QStringLiteral("Run");
}

QString sportWord(Sport sport) { return sportName(sport).toLower(); }

QStringList sportNames() { return {sportName(Sport::Run), sportName(Sport::Ride), sportName(Sport::Walk), sportName(Sport::Hike)}; }

QString breakable(const QString& text, int most) {
    QString out;
    int run = 0;
    for (const QChar each : text) {
        run = each.isSpace() ? 0 : run + 1;
        if (run > most && !each.isLowSurrogate() && !each.isMark()) out += QChar(0x200B);
        out += each;
    }
    return out;
}

QString speedText(double meters, std::int64_t ms) {
    if (meters < 50 || ms <= 0) return QStringLiteral("–");
    return QString::number(meters * 3600 / static_cast<double>(ms), 'f', 1);
}

QString rateText(Sport sport, double meters, std::int64_t ms) {
    return sport == Sport::Ride ? speedText(meters, ms) : paceText(meters, ms);
}

QString rateName(Sport sport) { return sport == Sport::Ride ? QStringLiteral("Km/h") : QStringLiteral("Per km"); }

QString heightText(double meters) {
    return QStringLiteral("%1 m").arg(QLocale(QLocale::English).toString(std::llround(meters)));
}

QString plainTitle(Sport sport, std::int64_t startMs) {
    const QString day = QLocale(QLocale::English).toString(QDateTime::fromMSecsSinceEpoch(startMs).date(), QStringLiteral("dddd"));
    return QStringLiteral("%1 %2").arg(day, sportWord(sport));
}

QString titleOf(const Recording& run) {
    const QString own = run.title.simplified();
    return own.isEmpty() ? plainTitle(run.sport, run.startMs) : own;
}

QString progressText(const TrackReport& report) {
    return QStringLiteral("%1, %2 km").arg(timeText(report.movingMs), kmText(report.meters));
}

}  // namespace hermes::run
