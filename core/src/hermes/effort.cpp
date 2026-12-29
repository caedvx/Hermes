// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/effort.hpp"

namespace hermes {

std::optional<std::int64_t> bestOver(const Course&, double) { return {}; }
std::vector<Sample> paceSamples(const Course&, std::size_t) { return {}; }
std::vector<Sample> altitudeSamples(const Course&, std::size_t) { return {}; }
Lines withoutEnds(const Lines&, double) { return {}; }
Lines simplified(const Lines& lines, std::size_t) { return lines; }
std::string encodeLines(const Lines&) { return {}; }
Lines decodeLines(std::string_view) { return {}; }
std::optional<std::int64_t> oneRepMax(std::int64_t, int) { return {}; }

}  // namespace hermes
