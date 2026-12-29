// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/friends/words.hpp"

#include "hermes/gym/format.hpp"

#include <QDateTime>
#include <QFontMetricsF>
#include <QLocale>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace hermes::friends {

namespace {

constexpr std::int64_t MINUTE = 60'000;

const QLocale& english() {
    static const QLocale locale(QLocale::English);
    return locale;
}

QString counted(std::int64_t n, const char* one, const char* many) {
    return QStringLiteral("%1 %2").arg(english().toString(static_cast<qlonglong>(n)), QLatin1StringView(n == 1 ? one : many));
}

QString lifted(std::int64_t grams) {
    return QStringLiteral("%1 kg").arg(english().toString(static_cast<qlonglong>(std::llround(static_cast<double>(grams) / 1000))));
}

QDate dateOf(std::int64_t ms) { return QDateTime::fromMSecsSinceEpoch(ms).date(); }

/// "Today", "Tomorrow", "Monday", "Thu 14 Jan"
QString comingDay(std::int64_t atMs, std::int64_t nowMs) {
    const QDate day = dateOf(atMs);
    const qint64 ahead = dateOf(nowMs).daysTo(day);
    if (ahead == 0) return QStringLiteral("Today");
    if (ahead == 1) return QStringLiteral("Tomorrow");
    if (ahead == -1) return QStringLiteral("Yesterday");
    return english().toString(day, ahead > 1 && ahead < 7 ? QStringLiteral("dddd") : QStringLiteral("ddd d MMM"));
}

}  // namespace

QString timeText(std::int64_t ms) {
    const auto seconds = std::max<std::int64_t>(0, ms / 1000);
    const auto two = [](std::int64_t n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); };
    if (seconds < 3600) return QStringLiteral("%1:%2").arg(seconds / 60).arg(two(seconds % 60));
    return QStringLiteral("%1:%2:%3").arg(seconds / 3600).arg(two(seconds / 60 % 60), two(seconds % 60));
}

QString kmText(double meters) {
    // Never more than was covered.
    const double tenths = std::floor(meters / 100 + 1e-6) / 10;
    return QStringLiteral("%1 km").arg(english().toString(tenths, 'f', tenths < 100 ? 1 : 0));
}

QString speedText(Sport sport, double meters, std::int64_t ms) {
    if (meters < 50 || ms <= 0) return {};
    if (sport == Sport::Ride) return QStringLiteral("%1 km/h").arg(meters / static_cast<double>(ms) * 3600, 0, 'f', 1);
    const std::int64_t each = std::llround(static_cast<double>(ms) / meters * 1000);
    return each < 60 * MINUTE ? QStringLiteral("%1 per km").arg(timeText(each)) : QString();
}

QString whenText(std::int64_t atMs, std::int64_t nowMs) {
    const std::int64_t minutes = (nowMs - atMs) / MINUTE;
    if (minutes < 1) return QStringLiteral("Just now");
    if (minutes < 60) return QStringLiteral("%1 min ago").arg(minutes);
    if (dateOf(atMs) == dateOf(nowMs)) return QStringLiteral("%1 h ago").arg(minutes / 60);
    return gym::dayText(dateOf(atMs).toString(Qt::ISODate), dateOf(nowMs).toString(Qt::ISODate));
}

QString planText(std::int64_t atMs, std::int64_t nowMs) {
    return QStringLiteral("%1 %2").arg(comingDay(atMs, nowMs), QDateTime::fromMSecsSinceEpoch(atMs).toString(QStringLiteral("HH:mm")));
}

QString leftText(const Challenge& challenge, std::int64_t nowMs) {
    if (nowMs >= challenge.endMs) return QStringLiteral("Ended");
    if (nowMs < challenge.startMs) {
        const QString day = comingDay(challenge.startMs, nowMs);
        return QStringLiteral("Starts %1").arg(day == QLatin1StringView("Today") || day == QLatin1StringView("Tomorrow") ? day.toLower() : day);
    }
    // The end is the first moment that no longer counts.
    const qint64 days = dateOf(nowMs).daysTo(dateOf(challenge.endMs - 1));
    return days == 0 ? QStringLiteral("Ends today") : days == 1 ? QStringLiteral("Ends tomorrow") : QStringLiteral("%1 days left").arg(days);
}

QString nameText(Sport sport) {
    switch (sport) {
        case Sport::Ride: return QStringLiteral("Ride");
        case Sport::Walk: return QStringLiteral("Walk");
        case Sport::Hike: return QStringLiteral("Hike");
        case Sport::Run: break;
    }
    return QStringLiteral("Run");
}

QString nameText(Measure measure) {
    switch (measure) {
        case Measure::Distance: return QStringLiteral("Distance");
        case Measure::Lifted: return QStringLiteral("Lifted");
        case Measure::Sessions: return QStringLiteral("Sessions");
        case Measure::Self: return QStringLiteral("Against yourself");
        case Measure::Time: break;
    }
    return QStringLiteral("Time");
}

QString valueText(Measure measure, double value) {
    switch (measure) {
        case Measure::Distance: return kmText(value);
        case Measure::Lifted: return lifted(std::llround(value));
        case Measure::Sessions: return counted(std::llround(value), "session", "sessions");
        case Measure::Self: return QStringLiteral("%1%").arg(std::llround(value));
        case Measure::Time: break;
    }
    const std::int64_t minutes = static_cast<std::int64_t>(value) / MINUTE;
    if (minutes < 60) return QStringLiteral("%1 min").arg(minutes);
    if (minutes % 60 == 0) return QStringLiteral("%1 h").arg(minutes / 60);
    return QStringLiteral("%1 h %2 min").arg(minutes / 60).arg(minutes % 60);
}

QString nameText(const Friend& who) { return who.me ? QStringLiteral("You") : who.name; }

QString deedText(const SharedSession& session) {
    if (!session.cardio)
        return session.title.isEmpty() ? QStringLiteral("did a workout") : QStringLiteral("did %1").arg(session.title);
    const char* verb = "ran";
    if (session.sport == Sport::Ride) verb = "rode";
    if (session.sport == Sport::Walk) verb = "walked";
    if (session.sport == Sport::Hike) verb = "hiked";
    if (session.meters < 50) return session.sport == Sport::Ride ? QStringLiteral("rode a bike") : QString::fromLatin1(verb);
    return QStringLiteral("%1 %2").arg(QLatin1StringView(verb), kmText(session.meters));
}

QString factsText(const SharedSession& session) {
    QStringList facts;
    if (session.cardio) {
        facts << timeText(session.activeMs) << speedText(session.sport, session.meters, session.activeMs);
        facts.removeAll(QString());
        return facts.join(QStringLiteral(", "));
    }
    const QString sets = counted(session.sets, "set", "sets");
    const std::int64_t minutes = session.activeMs / MINUTE;
    facts << (minutes > 0 ? QStringLiteral("%1 in %2 min").arg(sets).arg(minutes) : sets);
    if (session.grams >= 1000) facts << lifted(session.grams);
    return facts.join(QStringLiteral(", "));
}

QString goingText(const std::vector<Friend>& going, bool imGoing) {
    QStringList names;
    if (imGoing) names << QStringLiteral("You");
    for (const Friend& each : going)
        if (!each.me) names << each.name;
    if (names.empty()) return QStringLiteral("Nobody is going yet");
    if (names.size() == 1) return imGoing ? QStringLiteral("You are going") : QStringLiteral("%1 is going").arg(names[0]);
    if (names.size() == 2) return QStringLiteral("%1 and %2 are going").arg(names[0], names[1]);
    return QStringLiteral("%1 are going").arg(names.size());
}

QString headline(const QString& name, const QString& deed, const QFont& font, double width) {
    const QFontMetricsF metrics(font);
    const double room = std::max(width - metrics.horizontalAdvance(QLatin1Char(' ') + deed) - 1, width * 0.45);
    return QStringLiteral("%1 %2").arg(metrics.elidedText(name, Qt::ElideRight, room), deed);
}

QString breakable(const QString& text) {
    constexpr int LONGEST = 20;
    QString out;
    int run = 0;
    for (qsizetype i = 0; i < text.size(); ++i) {
        run = text[i].isSpace() ? 0 : run + 1;
        // Not between the two halves of one character.
        if (run > LONGEST && !text[i].isLowSurrogate() && !text[i].isMark()) out += QChar(0x200B);
        out += text[i];
    }
    return out;
}

QString codeText(const QString& code) {
    return code.size() == 8 ? QStringLiteral("%1 %2").arg(code.left(4), code.mid(4)) : code;
}

QString codeIn(const QString& text) {
    const QString upper = text.toUpper();
    const QString typed = QString(upper).remove(QRegularExpression(QStringLiteral("[\\s-]")));
    static const QRegularExpression whole(QStringLiteral("\\A[A-Z0-9]{8}\\z"));
    if (whole.match(typed).hasMatch()) return typed;
    // The message sent with a code ends in it, in capitals.
    static const QRegularExpression inside(QStringLiteral("\\b([A-Z0-9]{4}) ?([A-Z0-9]{4})\\b"));
    QString found;
    for (auto all = inside.globalMatch(text); all.hasNext();) {
        const auto match = all.next();
        found = match.captured(1) + match.captured(2);
    }
    return found;
}

int setCount(const QString& sets) {
    if (sets.trimmed().isEmpty()) return 1;
    return static_cast<int>(std::clamp<qsizetype>(sets.count(QStringLiteral(", ")) + sets.count(QStringLiteral(" · ")) + 1, 1, 12));
}

}  // namespace hermes::friends
