// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/track.hpp"

#include <string>
#include <string_view>

namespace hermes {

/// The shortest time this many metres took anywhere within the course; nothing when it is shorter than that.
std::optional<std::int64_t> bestOver(const Course& course, double meters);

struct Sample {
    double meters = 0;
    double value = 0;
};
/// Milliseconds per kilometre along the way, smoothed over about 100 m, at most `most` samples.
std::vector<Sample> paceSamples(const Course& course, std::size_t most);
/// Metres above the sea along the way; empty when too few points have an altitude.
std::vector<Sample> altitudeSamples(const Course& course, std::size_t most);

using Lines = std::vector<std::vector<Fix>>;
/// Without everything within `meters` of the first and of the last point, anywhere on the route, so neither end nor a
/// later pass by the same door shows. May leave nothing.
Lines withoutEnds(const Lines& lines, double meters);
/// The same shape in at most `most` points.
Lines simplified(const Lines& lines, std::size_t most);
/// Encoded polylines at 5 decimals, one per line, joined by spaces. Only latitude and longitude survive.
std::string encodeLines(const Lines& lines);
Lines decodeLines(std::string_view text);

/// Epley's estimate of the most that could be lifted once; nothing beyond 12 reps or without a weight.
std::optional<std::int64_t> oneRepMax(std::int64_t grams, int reps);

}  // namespace hermes
