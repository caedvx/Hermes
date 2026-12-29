// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/effort.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <queue>
#include <utility>

namespace hermes {

namespace {

constexpr double SMOOTH_M = 100;
constexpr double METERS_PER_DEGREE = 6'371'008.8 * std::numbers::pi / 180;

double milliseconds(const Mark& a, const Mark& b, double meters) {
    const double part = (meters - a.meters) / (b.meters - a.meters);
    return static_cast<double>(a.movingMs) + part * static_cast<double>(b.movingMs - a.movingMs);
}

/// `count` places spread evenly over the course, both ends among them; about one every ten metres at most.
std::vector<double> places(double meters, std::size_t most) {
    if (most == 0 || !(meters > 0)) return {};
    if (most == 1) return {meters / 2};
    const auto wanted = static_cast<std::size_t>(std::min(meters / 10, 1e9)) + 2;
    const std::size_t count = std::min(wanted, most);
    std::vector<double> all(count);
    for (std::size_t i = 0; i < count; ++i) all[i] = meters * static_cast<double>(i) / static_cast<double>(count - 1);
    return all;
}

struct Flat {
    double east = 0, north = 0;
};

Flat flat(const Fix& fix, const Fix& from) {
    return {std::remainder(fix.lon - from.lon, 360) * METERS_PER_DEGREE * std::cos(from.lat * std::numbers::pi / 180),
            (fix.lat - from.lat) * METERS_PER_DEGREE};
}

/// How near the straight line from a to b comes to this place.
double nearest(const Fix& place, const Fix& a, const Fix& b) {
    const Flat from = flat(a, place), to = flat(b, place);
    const double east = to.east - from.east, north = to.north - from.north;
    const double length = east * east + north * north;
    const double part = length > 0 ? std::clamp(-(from.east * east + from.north * north) / length, 0.0, 1.0) : 0;
    return std::hypot(from.east + part * east, from.north + part * north);
}

double triangle(const Fix& a, const Fix& b, const Fix& c) {
    const Flat p = flat(a, b), q = flat(c, b);
    return std::abs(p.east * q.north - p.north * q.east) / 2;
}

double length(const std::vector<Fix>& line) {
    double meters = 0;
    for (std::size_t i = 1; i < line.size(); ++i) meters += metersBetween(line[i - 1], line[i]);
    return meters;
}

void encode(std::string& text, std::int64_t value) {
    auto rest = static_cast<std::uint64_t>(value < 0 ? ~(value * 2) : value * 2);
    for (; rest >= 32; rest >>= 5) text += static_cast<char>((32 | (rest & 31)) + 63);
    text += static_cast<char>(rest + 63);
}

std::optional<std::int64_t> decode(std::string_view& text) {
    std::uint64_t value = 0;
    for (int shift = 0; shift <= 30 && !text.empty(); shift += 5) {
        const int each = static_cast<unsigned char>(text.front()) - 63;
        if (each < 0 || each > 63) return std::nullopt;
        text.remove_prefix(1);
        value |= static_cast<std::uint64_t>(each & 31) << shift;
        if (each < 32) {
            const auto half = static_cast<std::int64_t>(value >> 1);
            return value & 1 ? ~half : half;
        }
    }
    return std::nullopt;
}

}  // namespace

std::optional<std::int64_t> bestOver(const Course& course, double meters) {
    const std::vector<Mark>& marks = course.marks;
    if (!(meters > 0) || marks.empty() || marks.back().meters - marks.front().meters < meters) return std::nullopt;
    // The shortest stretch begins or ends at a mark.
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t from = 0, to = 0; from < marks.size(); ++from) {
        const double goal = marks[from].meters + meters;
        while (to < marks.size() && marks[to].meters < goal) ++to;
        if (to == marks.size()) break;
        best = std::min(best, milliseconds(marks[to - 1], marks[to], goal) - static_cast<double>(marks[from].movingMs));
    }
    for (std::size_t from = 0, to = 0; to < marks.size(); ++to) {
        const double goal = marks[to].meters - meters;
        if (goal < marks.front().meters) continue;
        while (marks[from + 1].meters <= goal) ++from;
        best = std::min(best, static_cast<double>(marks[to].movingMs) - milliseconds(marks[from], marks[from + 1], goal));
    }
    if (!std::isfinite(best)) return std::nullopt;
    return std::llround(best);
}

std::vector<Sample> paceSamples(const Course& course, std::size_t most) {
    const std::vector<Mark>& marks = course.marks;
    const double all = marks.empty() ? 0 : marks.back().meters;
    std::vector<Sample> samples;
    const std::vector<double> at = places(all, most);
    const double around = std::max(SMOOTH_M, all / static_cast<double>(std::max<std::size_t>(at.size(), 1))) / 2;
    std::size_t from = 0, to = 0;
    const auto timeOf = [&marks](std::size_t& i, double meters) {
        while (i + 1 < marks.size() && marks[i].meters < meters) ++i;
        return i == 0 ? static_cast<double>(marks[0].movingMs) : milliseconds(marks[i - 1], marks[i], meters);
    };
    for (const double meters : at) {
        const double begin = std::max(0.0, meters - around), end = std::min(all, meters + around);
        samples.push_back({meters, (timeOf(to, end) - timeOf(from, begin)) / (end - begin) * 1000});
    }
    return samples;
}

std::vector<Sample> altitudeSamples(const Course& course, std::size_t most) {
    std::vector<Sample> known;
    for (const Mark& mark : course.marks)
        if (mark.altitude) known.push_back({mark.meters, *mark.altitude});
    if (known.size() < 2 || known.size() * 2 < course.marks.size()) return {};
    std::vector<Sample> samples;
    std::size_t i = 0;
    for (const double meters : places(course.marks.back().meters, most)) {
        while (i < known.size() && known[i].meters < meters) ++i;
        if (i == 0 || i == known.size()) {
            samples.push_back({meters, i == 0 ? known.front().value : known.back().value});
            continue;
        }
        const Sample &a = known[i - 1], &b = known[i];
        samples.push_back({meters, a.value + (b.value - a.value) * (meters - a.meters) / (b.meters - a.meters)});
    }
    return samples;
}

Lines withoutEnds(const Lines& lines, double meters) {
    if (!(meters > 0)) return lines;
    const auto filled = [](const std::vector<Fix>& line) { return !line.empty(); };
    const auto first = std::ranges::find_if(lines, filled);
    if (first == lines.end()) return {};
    const Fix start = first->front();
    const Fix finish = std::ranges::find_if(lines.rbegin(), lines.rend(), filled)->back();
    const auto hidden = [&](const Fix& fix) { return metersBetween(fix, start) <= meters || metersBetween(fix, finish) <= meters; };
    const auto passes = [&](const Fix& a, const Fix& b) { return nearest(start, a, b) <= meters || nearest(finish, a, b) <= meters; };
    Lines kept;
    for (const std::vector<Fix>& line : lines) {
        std::vector<Fix> piece;
        const auto close = [&] {
            if (piece.size() > 1) kept.push_back(std::move(piece));
            piece.clear();
        };
        for (const Fix& fix : line) {
            if (hidden(fix)) {
                close();
                continue;
            }
            if (!piece.empty() && passes(piece.back(), fix)) close();
            piece.push_back(fix);
        }
        close();
    }
    return kept;
}

Lines simplified(const Lines& lines, std::size_t most) {
    std::size_t points = 0, least = 0;
    for (const std::vector<Fix>& line : lines) points += line.size(), least += std::min<std::size_t>(line.size(), 2);
    if (points <= most) return lines;

    std::vector<bool> keep(lines.size(), true);
    if (least > most) {
        std::vector<std::pair<double, std::size_t>> longest;
        for (std::size_t i = 0; i < lines.size(); ++i) longest.emplace_back(-length(lines[i]), i);
        std::ranges::sort(longest);
        std::size_t room = most;
        for (const auto& [meters, i] : longest) {
            const std::size_t ends = std::min<std::size_t>(lines[i].size(), 2);
            keep[i] = ends <= room;
            if (keep[i]) room -= ends;
        }
    }

    // Again and again the point that changes the shape least goes, which is the one with the smallest triangle.
    struct Point {
        const Fix* fix;
        std::size_t before, after;
        double area;
        bool end;
        bool gone = false;
    };
    std::vector<Point> all;
    all.reserve(points);
    for (std::size_t i = 0; i < lines.size(); ++i)
        for (std::size_t k = 0; keep[i] && k < lines[i].size(); ++k)
            all.push_back({&lines[i][k], all.size() - 1, all.size() + 1, 0, k == 0 || k + 1 == lines[i].size()});
    using Next = std::pair<double, std::size_t>;
    std::priority_queue<Next, std::vector<Next>, std::greater<>> smallest;
    const auto weigh = [&](std::size_t i, double atLeast) {
        Point& p = all[i];
        if (p.end) return;
        p.area = std::max(atLeast, triangle(*all[p.before].fix, *p.fix, *all[p.after].fix));
        smallest.emplace(p.area, i);
    };
    for (std::size_t i = 0; i < all.size(); ++i) weigh(i, 0);
    for (std::size_t left = all.size(); left > most && !smallest.empty();) {
        const auto [area, i] = smallest.top();
        smallest.pop();
        Point& p = all[i];
        if (p.gone || p.area != area) continue;
        p.gone = true;
        --left;
        all[p.before].after = p.after;
        all[p.after].before = p.before;
        weigh(p.before, area);
        weigh(p.after, area);
    }

    Lines less;
    std::size_t at = 0;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (!keep[i] || lines[i].empty()) continue;
        std::vector<Fix>& line = less.emplace_back();
        for (std::size_t k = 0; k < lines[i].size(); ++k, ++at)
            if (!all[at].gone) line.push_back(*all[at].fix);
    }
    return less;
}

std::string encodeLines(const Lines& lines) {
    std::string text;
    for (const std::vector<Fix>& line : lines) {
        std::int64_t lat = 0, lon = 0;
        std::string one;
        for (const Fix& fix : line) {
            if (!(std::abs(fix.lat) <= 90) || !(std::abs(fix.lon) <= 180)) continue;
            const std::int64_t north = std::llround(fix.lat * 1e5), east = std::llround(fix.lon * 1e5);
            encode(one, north - lat);
            encode(one, east - lon);
            lat = north, lon = east;
        }
        if (one.empty()) continue;
        if (!text.empty()) text += ' ';
        text += one;
    }
    return text;
}

Lines decodeLines(std::string_view text) {
    Lines lines;
    while (!text.empty()) {
        const std::size_t end = std::min(text.find(' '), text.size());
        std::string_view one = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        std::int64_t lat = 0, lon = 0;
        std::vector<Fix> line;
        while (!one.empty()) {
            const auto north = decode(one);
            const auto east = north ? decode(one) : std::nullopt;
            if (!east) break;
            lat += *north, lon += *east;
            if (std::abs(lat) > 9'000'000 || std::abs(lon) > 18'000'000) break;
            line.push_back({.lat = static_cast<double>(lat) / 1e5, .lon = static_cast<double>(lon) / 1e5});
        }
        if (!line.empty()) lines.push_back(std::move(line));
    }
    return lines;
}

std::optional<std::int64_t> oneRepMax(std::int64_t grams, int reps) {
    if (grams <= 0 || reps < 1 || reps > 12) return std::nullopt;
    return reps == 1 ? grams : grams + std::llround(static_cast<double>(grams) * reps / 30);
}

}  // namespace hermes
