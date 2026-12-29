// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace hermes {

/// One position from the phone. Metres, metres per second, degrees, milliseconds since 1970.
struct Fix {
    std::int64_t timeMs = 0;
    double lat = 0;
    double lon = 0;
    double accuracy = 0;
    std::optional<double> altitude;
    std::optional<double> speed;

    bool operator==(const Fix&) const = default;
};

enum class Sport { Run, Ride, Walk, Hike };

/// A longer silence than this splits the track; nothing is measured or drawn across it.
inline constexpr std::int64_t GAP_MS = 10'000;

struct TrackReport {
    double meters = 0;
    std::int64_t durationMs = 0;
    /// Without pauses and gaps.
    std::int64_t movingMs = 0;
    /// Climbs of more than 3 m, on smoothed altitude.
    double climbMeters = 0;
    std::int64_t longestGapMs = 0;
    int gapsOver10s = 0;
    std::size_t fixes = 0;
};

double metersBetween(const Fix& a, const Fix& b);

/// A stop the runner asked for; still going on without an end.
struct Pause {
    std::int64_t startMs = 0;
    std::optional<std::int64_t> endMs = {};
    bool operator==(const Pause&) const = default;
};

/// How far a run had come after how much running time.
struct Mark {
    double meters = 0;
    std::int64_t movingMs = 0;
    /// Smoothed; nothing where the phone gave none.
    std::optional<double> altitude = {};
};

/// A run worked out from its fixes. The line breaks at pauses and gaps.
struct Course {
    TrackReport total;
    std::vector<std::vector<Fix>> lines;
    std::vector<Mark> marks;
    /// Where the runner stood still, when asked for; not measured, like the pauses by hand.
    std::vector<Pause> standing;
};

/// Grows whenever course() measures differently than before, so that kept totals are worked out again.
inline constexpr int COURSE_VERSION = 1;

/// Fixes that are not newer than the one before them are left out; vague ones and ones nobody could have run to are
/// counted but not measured.
Course course(std::span<const Fix> fixes, std::span<const Pause> pauses = {}, Sport sport = Sport::Run, bool autoPause = false);
TrackReport report(std::span<const Fix> fixes, std::span<const Pause> pauses = {});

/// The running time when the run had come this far; nothing if it never did.
std::optional<std::int64_t> timeAt(const Course& course, double meters);
/// The time each full kilometre took.
std::vector<std::int64_t> splits(const Course& course);
/// Milliseconds per kilometre over the last half minute; nothing while hardly moving.
std::optional<std::int64_t> paceNow(const Course& course);

/// A made-up closed loop in open sea, about 3 m per step.
std::vector<Fix> syntheticTrack(std::size_t count, std::int64_t stepMs);

}  // namespace hermes
