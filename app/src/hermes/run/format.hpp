// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/track.hpp"

#include <QString>

namespace hermes::run {

/// "27:41", or "1:02:05" from an hour on.
QString timeText(std::int64_t ms);
/// "5.08"
QString kmText(double meters);
/// Time per kilometre as "5:27"; a dash for a run too short to say.
QString paceText(double meters, std::int64_t ms);
/// "12:34, 2.41 km", for the notification while recording.
QString progressText(const TrackReport& report);

}  // namespace hermes::run
