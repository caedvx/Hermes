// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/fix_store.hpp"

#include <QStringList>

namespace hermes::run {

/// "27:41", or "1:02:05" from an hour on.
QString timeText(std::int64_t ms);
/// "5.08"
QString kmText(double meters);
/// Time per kilometre as "5:27"; a dash for a run too short to say.
QString paceText(double meters, std::int64_t ms);
/// "Run", and "run" inside a sentence.
QString sportName(Sport sport);
QString sportWord(Sport sport);
/// In the order of Sport.
QStringList sportNames();
/// Places to break a word longer than `most`, which no line would hold.
QString breakable(const QString& text, int most);
/// Kilometres an hour as "24.3"; a dash for a ride too short to say.
QString speedText(double meters, std::int64_t ms);
/// How fast, the way people of this sport say it, and what that number is called: "Per km" or "Km/h".
QString rateText(Sport sport, double meters, std::int64_t ms);
QString rateName(Sport sport);
/// "1,240 m"
QString heightText(double meters);
/// "Wednesday ride"
QString plainTitle(Sport sport, std::int64_t startMs);
/// The user's own title, or the plain one.
QString titleOf(const Recording& run);
/// "12:34, 2.41 km", for the notification while recording.
QString progressText(const TrackReport& report);

}  // namespace hermes::run
