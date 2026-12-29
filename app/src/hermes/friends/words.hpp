// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/friends.hpp"

#include <QFont>

namespace hermes::friends {

/// "27:41", or "1:02:05" from an hour on.
QString timeText(std::int64_t ms);
/// "9.4 km", without a decimal from 100 km on.
QString kmText(double meters);
/// "5:10 per km", or "25.3 km/h" on a bike; empty when too short to say.
QString speedText(Sport sport, double meters, std::int64_t ms);
/// "Just now", "40 min ago", "2 h ago", "Yesterday", "Thu 24 Dec".
QString whenText(std::int64_t atMs, std::int64_t nowMs);
/// "Today 18:00", "Thursday 18:00" within the week, else "Thu 14 Jan 18:00".
QString planText(std::int64_t atMs, std::int64_t nowMs);
/// "Starts Monday", "5 days left", "Ends today", "Ended".
QString leftText(const Challenge& challenge, std::int64_t nowMs);

/// "Run"
QString nameText(Sport sport);
/// "Time"
QString nameText(Measure measure);
/// "5 h 22 min", "23.4 km", "8,200 kg", "3 sessions", "112%"
QString valueText(Measure measure, double value);

/// "You" for the user.
QString nameText(const Friend& who);
/// "ran 10.0 km", "did Pull"
QString deedText(const SharedSession& session);
/// "51:40, 5:10 per km", "19 sets in 70 min, 8,200 kg"
QString factsText(const SharedSession& session);
/// "You and Jonas are going"
QString goingText(const std::vector<Friend>& going, bool imGoing);

/// "Elin ran 10.0 km" in this width. A long name is cut before what was done is.
QString headline(const QString& name, const QString& deed, const QFont& font, double width);
/// The same text with places to break in words no line could hold.
QString breakable(const QString& text);
/// "K7QM 2XRT"
QString codeText(const QString& code);
/// The code within what was typed or pasted, also a whole message that holds one; empty when there is none.
QString codeIn(const QString& text);

/// How many sets "80 kg × 8, 8 · 75 kg × 7" stands for.
int setCount(const QString& sets);

}  // namespace hermes::friends
