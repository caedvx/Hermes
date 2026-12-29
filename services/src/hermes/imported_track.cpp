// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/imported_track.hpp"

#include <QDateTime>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace hermes {

namespace {
constexpr std::int64_t SHORT_BREAK_MS = 3000;
constexpr std::int64_t FIRST_FIX_WITHIN_MS = 10 * 60'000;
constexpr std::int64_t DAY_MS = 24 * 3'600'000;
constexpr std::int64_t FILLED_STEP_MS = 5000;
/// Eleven days, a point a second.
constexpr std::size_t MOST_FIXES = 1'000'000;

/// Metres per second, as course() has it.
double fastest(Sport sport) {
    switch (sport) {
        case Sport::Run: return 12;
        case Sport::Ride: return 30;
        case Sport::Walk:
        case Sport::Hike: return 4;
    }
    return 12;
}

double speedBetween(const Fix& a, const Fix& b) { return metersBetween(a, b) * 1000 / static_cast<double>(b.timeMs - a.timeMs); }
}  // namespace

bool ImportedTrack::add(const Fix& fix, bool afterBreak) {
    // Written so that a NaN fails too.
    if (!(std::abs(fix.lat) <= 90) || !(std::abs(fix.lon) <= 180)) return false;
    if (fix.timeMs < 0 || fix.timeMs > QDateTime::currentMSecsSinceEpoch() + DAY_MS) return false;
    if (!fixes.empty()) {
        const std::int64_t last = fixes.back().timeMs;
        if (fix.timeMs <= last) return false;
        if (afterBreak && fix.timeMs - last > SHORT_BREAK_MS) pauses.push_back({.startMs = last, .endMs = fix.timeMs});
    }
    Fix& kept = fixes.emplace_back(fix);
    if (kept.altitude && !(std::abs(*kept.altitude) < 20'000)) kept.altitude.reset();
    if (kept.speed && !(*kept.speed >= 0 && *kept.speed < 200)) kept.speed.reset();
    if (!(kept.accuracy >= 0 && kept.accuracy < 1e6)) kept.accuracy = 0;
    return true;
}

void ImportedTrack::startAt(std::int64_t claimedMs) {
    if (fixes.empty()) return;
    const std::int64_t first = fixes.front().timeMs;
    startMs = claimedMs >= 0 && claimedMs <= first && first - claimedMs <= FIRST_FIX_WITHIN_MS ? claimedMs : first;
}

void ImportedTrack::fill(Sport as) {
    std::vector<std::size_t> silences;
    std::vector<std::int64_t> steps;
    double denseMeters = 0;
    std::int64_t denseMs = 0;
    auto pause = pauses.begin();
    for (std::size_t i = 1; i < fixes.size(); ++i) {
        const Fix& from = fixes[i - 1];
        const std::int64_t step = fixes[i].timeMs - from.timeMs;
        while (pause != pauses.end() && pause->endMs && *pause->endMs <= from.timeMs) ++pause;
        if (pause != pauses.end() && pause->startMs < fixes[i].timeMs) continue;
        steps.push_back(step);
        if (step <= GAP_MS) {
            denseMeters += metersBetween(from, fixes[i]);
            denseMs += step;
        } else if (step <= MOST_FILLED_MS) {
            silences.push_back(i);
        }
    }
    if (silences.empty()) return;
    const auto middle = steps.begin() + static_cast<std::ptrdiff_t>(steps.size() / 2);
    std::ranges::nth_element(steps, middle);
    const double least = *middle > GAP_MS || denseMs == 0 ? 0 : denseMeters * 1000 / static_cast<double>(denseMs) / 2;

    std::vector<Fix> all;
    all.reserve(fixes.size());
    auto silence = silences.begin();
    for (std::size_t i = 0; i < fixes.size(); ++i) {
        const Fix& to = fixes[i];
        if (silence != silences.end() && *silence == i) {
            ++silence;
            const Fix& from = fixes[i - 1];
            const double speed = speedBetween(from, to);
            const std::int64_t step = to.timeMs - from.timeMs;
            const std::int64_t parts = speed >= least && speed <= fastest(as) ? (step + FILLED_STEP_MS - 1) / FILLED_STEP_MS : 1;
            // The short way round where the longitude jumps from 180 to -180.
            const double east = std::remainder(to.lon - from.lon, 360);
            for (std::int64_t k = 1; k < parts; ++k) {
                const double part = static_cast<double>(k) / static_cast<double>(parts);
                Fix between{.timeMs = from.timeMs + step * k / parts,
                            .lat = std::lerp(from.lat, to.lat, part),
                            .lon = std::remainder(from.lon + east * part, 360),
                            .accuracy = std::max(from.accuracy, to.accuracy)};
                if (from.altitude && to.altitude) between.altitude = std::lerp(*from.altitude, *to.altitude, part);
                all.push_back(between);
            }
            if (all.size() > MOST_FIXES) throw std::runtime_error("It is too long to be one recording.");
        }
        all.push_back(to);
    }
    fixes = std::move(all);
}

}  // namespace hermes
