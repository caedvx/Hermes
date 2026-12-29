// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/fix_store.hpp"

#include <QImage>
#include <QObject>

#include <functional>
#include <optional>
#include <vector>

namespace hermes::run {

/// A distance worth a record of its own.
struct Effort {
    double meters;
    const char* name;
};
/// "1 km", "5 km", "10 km", "Half marathon", "Marathon"; shortest first.
const std::vector<Effort>& efforts();

/// The best there is of something, and the recording it comes from.
struct Record {
    /// Milliseconds for a time, metres for a distance or a climb.
    double value = 0;
    std::int64_t recording = 0;
    /// As gymDay() writes it.
    QString day;
    bool operator==(const Record&) const = default;
};

struct Records {
    /// One for each of efforts(), nothing where no recording was that long.
    std::vector<std::optional<Record>> fastest;
    std::optional<Record> farthest;
    /// Moving time.
    std::optional<Record> longest;
    std::optional<Record> mostClimb;
    /// False while older recordings are still to be read; `fastest` may improve then.
    bool complete = true;
};

/// The best of every finished recording of this sport. Never waits: what is not worked out yet is left out, and
/// whenKnown() tells when it is.
Records records(FixStore& store, Sport sport);

/// Reads the recordings nobody has looked at yet, a little at a time so that nothing stutters, then calls `done` once.
/// Calls it before returning when there is nothing to read. Dropped when `context` goes first.
void whenKnown(FixStore& store, QObject* context, std::function<void()> done);

/// Which of efforts() this recording holds, over at least one other that was as long; nothing for the rest or while
/// older recordings are still to be read.
std::vector<bool> held(FixStore& store, const Recording& run);

Course courseOf(FixStore& store, const Recording& run);

/// Its time over each of efforts(), nothing where it was shorter.
std::vector<std::optional<std::int64_t>> bestsOf(const Recording& run, const Course& course);

/// The recording's line on a small tile, for a list. Reads the recording only when `wait` is set or it was read before;
/// else nothing.
QImage thumbOf(FixStore& store, const Recording& run, bool wait);

/// A line alone on a square with cut corners; `side` pixels wide.
QImage routeThumb(const std::vector<std::vector<Fix>>& lines, int side);

}  // namespace hermes::run
