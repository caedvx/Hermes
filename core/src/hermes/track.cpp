// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/track.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hermes {

namespace {
constexpr double EARTH_RADIUS_M = 6'371'008.8;
constexpr double RAD = std::numbers::pi / 180;
}  // namespace

double metersBetween(const Fix& a, const Fix& b) {
    const double sinLat = std::sin((b.lat - a.lat) * RAD / 2);
    const double sinLon = std::sin((b.lon - a.lon) * RAD / 2);
    const double h = sinLat * sinLat + std::cos(a.lat * RAD) * std::cos(b.lat * RAD) * sinLon * sinLon;
    return 2 * EARTH_RADIUS_M * std::asin(std::min(1.0, std::sqrt(h)));
}

TrackReport report(std::span<const Fix> fixes) {
    TrackReport r;
    const Fix* last = nullptr;
    for (const Fix& fix : fixes) {
        if (last) {
            const std::int64_t step = fix.timeMs - last->timeMs;
            if (step <= 0) continue;
            r.durationMs += step;
            r.longestGapMs = std::max(r.longestGapMs, step);
            if (step > GAP_MS) ++r.gapsOver10s;
            else r.meters += metersBetween(*last, fix);
        }
        last = &fix;
        ++r.fixes;
    }
    return r;
}

std::vector<Fix> syntheticTrack(std::size_t count, std::int64_t stepMs) {
    constexpr double centre = 0.05;
    const double radius = 3.0 * static_cast<double>(count) / (2 * std::numbers::pi) / EARTH_RADIUS_M / RAD;
    std::vector<Fix> track;
    track.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const double turn = 2 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(count);
        const double r = radius * (1 + 0.1 * std::sin(5 * turn));
        track.push_back(Fix{.timeMs = static_cast<std::int64_t>(i) * stepMs,
                            .lat = centre + r * std::sin(turn),
                            .lon = centre + r * std::cos(turn),
                            .accuracy = 5,
                            .altitude = 0,
                            .speed = 3000.0 / static_cast<double>(stepMs)});
    }
    return track;
}

}  // namespace hermes
