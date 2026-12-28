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

/// A longer silence than this splits the track; nothing is measured or drawn across it.
inline constexpr std::int64_t GAP_MS = 10'000;

struct TrackReport {
    double meters = 0;
    std::int64_t durationMs = 0;
    std::int64_t longestGapMs = 0;
    int gapsOver10s = 0;
    std::size_t fixes = 0;
};

double metersBetween(const Fix& a, const Fix& b);

/// Fixes that are not newer than the one before them are left out.
TrackReport report(std::span<const Fix> fixes);

/// A made-up closed loop in open sea, about 3 m per step.
std::vector<Fix> syntheticTrack(std::size_t count, std::int64_t stepMs);

}  // namespace hermes
