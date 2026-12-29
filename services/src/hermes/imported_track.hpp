// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/track.hpp"

#include <QByteArray>
#include <QString>

#include <vector>

namespace hermes {

/// A longer silence stays a break.
inline constexpr std::int64_t MOST_FILLED_MS = 3 * 60'000;

/// A recording as another tracker wrote it down, with only usable fixes.
struct ImportedTrack {
    std::int64_t startMs = 0;
    /// Nothing where the file does not say, or names one Hermes does not have.
    std::optional<Sport> sport = {};
    QString title = {};
    QString note = {};
    std::vector<Fix> fixes = {};
    std::vector<Pause> pauses = {};

    /// Leaves out a fix that is out of range or not newer than the last, and says so with false. A break of more than a
    /// few seconds before it becomes a pause.
    bool add(const Fix& fix, bool afterBreak);
    /// The time the file gives for the start when the first fix came soon after it, else the first fix.
    void startAt(std::int64_t claimedMs);
    /// Many devices store a point only where something changes, further apart than GAP_MS. Puts points on the straight
    /// line across such silences of up to MOST_FILLED_MS, so that they count. Where the track is otherwise dense, a
    /// silence is only filled when it was crossed at half the usual speed or more; else it was a stop.
    void fill(Sport as);
};

}  // namespace hermes
