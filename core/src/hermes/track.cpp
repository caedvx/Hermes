// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/track.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace hermes {

namespace {
constexpr double EARTH_RADIUS_M = 6'371'008.8;
constexpr double RAD = std::numbers::pi / 180;
constexpr double VAGUE_M = 30;
/// Metres per second; faster than anyone runs.
constexpr double FASTEST = 12;
}  // namespace

double metersBetween(const Fix& a, const Fix& b) {
    const double sinLat = std::sin((b.lat - a.lat) * RAD / 2);
    const double sinLon = std::sin((b.lon - a.lon) * RAD / 2);
    const double h = sinLat * sinLat + std::cos(a.lat * RAD) * std::cos(b.lat * RAD) * sinLon * sinLon;
    return 2 * EARTH_RADIUS_M * std::asin(std::min(1.0, std::sqrt(h)));
}

Course course(std::span<const Fix> fixes, std::span<const Pause> pauses, Sport, bool) {
    Course c;
    TrackReport& r = c.total;
    const auto paused = [&](const Fix& from, const Fix& to) {
        return std::ranges::any_of(pauses, [&](const Pause& p) {
            return p.startMs <= from.timeMs && (!p.endMs || to.timeMs <= *p.endMs);
        });
    };
    const Fix* last = nullptr;
    const Fix* good = nullptr;
    for (const Fix& fix : fixes) {
        if (last) {
            const std::int64_t step = fix.timeMs - last->timeMs;
            if (step <= 0) continue;
            r.durationMs += step;
            r.longestGapMs = std::max(r.longestGapMs, step);
            if (step > GAP_MS) ++r.gapsOver10s;
        }
        last = &fix;
        ++r.fixes;
        if (fix.accuracy > VAGUE_M) continue;
        const std::int64_t step = good ? fix.timeMs - good->timeMs : 0;
        if (!good || step > GAP_MS || paused(*good, fix)) {
            if (!c.lines.empty() && c.lines.back().size() == 1) c.lines.pop_back();
            c.lines.push_back({fix});
            if (c.marks.empty()) c.marks.push_back({});
        } else {
            const double meters = metersBetween(*good, fix);
            if (meters > FASTEST * static_cast<double>(step) / 1000) continue;
            r.meters += meters;
            r.movingMs += step;
            c.lines.back().push_back(fix);
            c.marks.push_back({r.meters, r.movingMs});
        }
        good = &fix;
    }
    return c;
}

TrackReport report(std::span<const Fix> fixes, std::span<const Pause> pauses) { return course(fixes, pauses).total; }

std::optional<std::int64_t> timeAt(const Course& course, double meters) {
    const auto after = std::ranges::lower_bound(course.marks, meters, {}, &Mark::meters);
    if (after == course.marks.end()) return std::nullopt;
    if (after == course.marks.begin()) return after->movingMs;
    const Mark& before = *(after - 1);
    const double part = (meters - before.meters) / (after->meters - before.meters);
    return before.movingMs + std::llround(part * static_cast<double>(after->movingMs - before.movingMs));
}

std::vector<std::int64_t> splits(const Course& course) {
    std::vector<std::int64_t> all;
    std::int64_t before = 0;
    for (double km = 1000; const auto time = timeAt(course, km); km += 1000) {
        all.push_back(*time - before);
        before = *time;
    }
    return all;
}

std::optional<std::int64_t> paceNow(const Course& course) {
    if (course.marks.empty()) return std::nullopt;
    const Mark& now = course.marks.back();
    const auto from = std::ranges::lower_bound(course.marks, now.movingMs - 30'000, {}, &Mark::movingMs);
    const double meters = now.meters - from->meters;
    if (meters < 10) return std::nullopt;
    return std::llround(static_cast<double>(now.movingMs - from->movingMs) / meters * 1000);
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
