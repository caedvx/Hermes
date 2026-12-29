// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/track.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace hermes {

namespace {
constexpr double EARTH_RADIUS_M = 6'371'008.8;
constexpr double RAD = std::numbers::pi / 180;
constexpr double VAGUE_M = 30;
constexpr std::int64_t STANDING_AFTER_MS = 10'000;
constexpr std::int64_t MOVING_AFTER_MS = 3'000;
/// Altitude is smoothed over this long to either side.
constexpr std::int64_t SMOOTH_MS = 10'000;
constexpr double CLIMB_M = 3;

/// Metres per second; faster than anyone gets.
double fastest(Sport sport) {
    switch (sport) {
        case Sport::Run: return 12;
        case Sport::Ride: return 30;
        case Sport::Walk:
        case Sport::Hike: return 4;
    }
    return 12;
}

std::optional<double> altitudeOf(const Fix& fix) {
    return fix.altitude && std::isfinite(*fix.altitude) ? fix.altitude : std::nullopt;
}

/// Sorted, and those that touch made one.
std::vector<Pause> joined(std::vector<Pause> pauses) {
    std::ranges::sort(pauses, {}, &Pause::startMs);
    std::vector<Pause> all;
    for (const Pause& pause : pauses) {
        if (all.empty() || (all.back().endMs && *all.back().endMs < pause.startMs)) all.push_back(pause);
        else if (all.back().endMs) all.back().endMs = pause.endMs ? std::optional(std::max(*all.back().endMs, *pause.endMs)) : std::nullopt;
    }
    return all;
}

/// Answers for stretches that come in order of time.
class Pauses {
public:
    explicit Pauses(std::vector<Pause> pauses) : all_(joined(std::move(pauses))) {}
    bool touch(std::int64_t fromMs, std::int64_t toMs) {
        while (at_ < all_.size() && all_[at_].endMs && *all_[at_].endMs <= fromMs) ++at_;
        return at_ < all_.size() && all_[at_].startMs < toMs;
    }

private:
    std::vector<Pause> all_;
    std::size_t at_ = 0;
};

struct Spot {
    double east = 0, north = 0, seconds = 0;
};

/// Finds where someone stood still. The phone's own speed decides where there is one; without it, positions tremble by
/// metres, so only their drift over the whole window counts.
class Standing {
public:
    Standing(std::span<const Fix* const> fixes, Sport sport) : fixes_(fixes), limit_(sport == Sport::Ride ? 1 : 0.5) {}

    std::vector<Pause> find() {
        for (std::size_t i = 0; i < fixes_.size(); ++i) stands_ ? leave(i) : enter(i);
        return std::move(found_);
    }

private:
    std::int64_t ms(std::size_t i) const { return fixes_[i]->timeMs; }

    Spot spot(std::size_t i, std::size_t origin) const {
        const Fix& fix = *fixes_[i];
        const Fix& from = *fixes_[origin];
        return {std::remainder(fix.lon - from.lon, 360) * RAD * EARTH_RADIUS_M * std::cos(from.lat * RAD),
                (fix.lat - from.lat) * RAD * EARTH_RADIUS_M, static_cast<double>(fix.timeMs - from.timeMs) / 1000};
    }

    Spot middle(std::size_t from, std::size_t to, std::size_t origin) const {
        Spot sum;
        for (std::size_t i = from; i < to; ++i) {
            const Spot s = spot(i, origin);
            sum.east += s.east, sum.north += s.north, sum.seconds += s.seconds;
        }
        const auto count = static_cast<double>(to - from);
        return {sum.east / count, sum.north / count, sum.seconds / count};
    }

    struct Drift {
        double speed = 0;
        /// How far off the speed may be when the positions scatter.
        double doubt = 0;
    };
    /// Of the straight line that fits the positions best.
    Drift drift(std::size_t from, std::size_t to) const {
        const Spot mid = middle(from, to, from);
        double tt = 0, te = 0, tn = 0, all = 0;
        for (std::size_t i = from; i < to; ++i) {
            const Spot s = spot(i, from);
            const double t = s.seconds - mid.seconds, e = s.east - mid.east, n = s.north - mid.north;
            tt += t * t, te += t * e, tn += t * n, all += e * e + n * n;
        }
        const double speed = std::hypot(te, tn) / tt;
        if (to - from < 4) return {speed};
        const double scatter = std::max(0.0, all - speed * speed * tt) / 2 / static_cast<double>(to - from - 2);
        return {speed, 3 * std::sqrt(scatter / tt)};
    }

    /// Where a window without the phone's speed began in which nobody moved; a trembling signal needs a longer one.
    std::optional<std::size_t> stillSince(std::size_t i) {
        while (ms(i) - ms(window_ + 1) >= STANDING_AFTER_MS) ++window_;
        const Drift now = drift(window_, i + 1);
        if (now.speed >= limit_) return std::nullopt;
        if (now.speed + now.doubt < limit_) return window_;
        if (ms(i) - ms(first_) < 2 * STANDING_AFTER_MS) return std::nullopt;
        std::size_t from = window_;
        while (ms(i) - ms(from) < 2 * STANDING_AFTER_MS) --from;
        const Drift longer = drift(from, i + 1);
        return longer.speed + longer.doubt < limit_ ? std::optional(from) : std::nullopt;
    }

    void enter(std::size_t i) {
        if (i > 0 && ms(i) - ms(i - 1) > GAP_MS) first_ = window_ = i;
        const std::optional<double>& speed = fixes_[i]->speed;
        if (speed && *speed >= limit_) {
            first_ = window_ = i + 1;
            return;
        }
        if (!speed) withoutSpeed_ = i;
        if (ms(i) - ms(first_) < STANDING_AFTER_MS) return;
        const bool measured = !withoutSpeed_ || *withoutSpeed_ < first_;
        const std::optional<std::size_t> since = measured ? first_ : stillSince(i);
        if (!since) return;
        start_ = *since;
        found_.push_back({.startMs = ms(start_)});
        stands_ = true;
        fastFrom_ = 0;
    }

    void leave(std::size_t i) {
        if (const std::optional<double>& speed = fixes_[i]->speed) {
            if (*speed < limit_) fastFrom_ = 0;
            else if (fastFrom_ == 0) fastFrom_ = i;
            if (fastFrom_ && ms(i) - ms(fastFrom_) >= MOVING_AFTER_MS) end(fastFrom_ - 1, i);
            return;
        }
        std::size_t recent = i;
        while (recent - 1 > start_ && ms(i) - ms(recent - 1) <= MOVING_AFTER_MS) --recent;
        std::size_t before = recent - 1;
        while (before > start_ && ms(recent) - ms(before - 1) <= STANDING_AFTER_MS) --before;
        const Spot now = middle(recent, i + 1, start_), then = middle(before, recent, start_);
        const auto away = [&then](const Spot& s) { return std::hypot(s.east - then.east, s.north - then.north); };
        if (away(now) <= limit_ * (now.seconds - then.seconds)) return;
        std::size_t last = i - 1;
        while (last > before && away(spot(last, start_)) > 4 * limit_) --last;
        end(last, i);
    }

    void end(std::size_t last, std::size_t i) {
        found_.back().endMs = ms(last);
        stands_ = false;
        first_ = window_ = i + 1;
    }

    std::span<const Fix* const> fixes_;
    double limit_;
    std::vector<Pause> found_;
    bool stands_ = false;
    std::size_t start_ = 0;
    /// Since the last fix known to be fast.
    std::size_t first_ = 0;
    std::size_t window_ = 0;
    std::size_t fastFrom_ = 0;
    std::optional<std::size_t> withoutSpeed_;
};

/// The altitude at each fix of an unbroken line, by a straight line through its neighbours.
std::vector<std::optional<double>> smoothed(const std::vector<Fix>& line) {
    std::vector<std::optional<double>> all(line.size());
    std::size_t from = 0, to = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        while (line[i].timeMs - line[from].timeMs > SMOOTH_MS) ++from;
        while (to < line.size() && line[to].timeMs - line[i].timeMs <= SMOOTH_MS) ++to;
        if (!altitudeOf(line[i])) continue;
        double count = 0, t = 0, a = 0, tt = 0, ta = 0, least = 0, most = 0;
        for (std::size_t k = from; k < to; ++k) {
            const auto altitude = altitudeOf(line[k]);
            if (!altitude) continue;
            const double x = static_cast<double>(line[k].timeMs - line[i].timeMs) / 1000;
            const double y = *altitude - *line[i].altitude;
            ++count, t += x, a += y, tt += x * x, ta += x * y;
            least = std::min(least, x), most = std::max(most, x);
        }
        // Too short a piece says nothing about a slope.
        const bool sloped = (most - least) * 1000 >= SMOOTH_MS;
        const double slope = sloped ? (count * ta - t * a) / (count * tt - t * t) : 0;
        all[i] = *line[i].altitude + (a - slope * t) / count;
    }
    return all;
}

/// Adds up climbs. Told only of changes, so height won across a break counts for nothing.
class Climbs {
public:
    void change(double by) {
        now_ += by;
        if (climbing_) {
            high_ = std::max(high_, now_);
            if (high_ - now_ > CLIMB_M) {
                done_ += high_ - low_;
                low_ = now_;
                climbing_ = false;
            }
        } else {
            low_ = std::min(low_, now_);
            if (now_ - low_ > CLIMB_M) {
                climbing_ = true;
                high_ = now_;
            }
        }
    }
    double meters() const { return done_ + (climbing_ ? high_ - low_ : 0); }

private:
    double now_ = 0, low_ = 0, high_ = 0, done_ = 0;
    bool climbing_ = false;
};
}  // namespace

double metersBetween(const Fix& a, const Fix& b) {
    const double sinLat = std::sin((b.lat - a.lat) * RAD / 2);
    const double sinLon = std::sin((b.lon - a.lon) * RAD / 2);
    const double h = sinLat * sinLat + std::cos(a.lat * RAD) * std::cos(b.lat * RAD) * sinLon * sinLon;
    return 2 * EARTH_RADIUS_M * std::asin(std::min(1.0, std::sqrt(h)));
}

Course course(std::span<const Fix> fixes, std::span<const Pause> pauses, Sport sport, bool autoPause) {
    Course c;
    TrackReport& r = c.total;
    std::vector<const Fix*> good;
    good.reserve(fixes.size());
    std::vector<Pause> stops(pauses.begin(), pauses.end());
    Pauses byHand(stops);
    const Fix* last = nullptr;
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
        if (!(fix.accuracy <= VAGUE_M) || !std::isfinite(fix.lat) || !std::isfinite(fix.lon)) continue;
        if (!good.empty()) {
            const std::int64_t step = fix.timeMs - good.back()->timeMs;
            if (step <= GAP_MS && !byHand.touch(good.back()->timeMs, fix.timeMs) &&
                metersBetween(*good.back(), fix) > fastest(sport) * static_cast<double>(step) / 1000)
                continue;
        }
        good.push_back(&fix);
    }

    if (autoPause) {
        c.standing = Standing(good, sport).find();
        stops.insert(stops.end(), c.standing.begin(), c.standing.end());
    }
    Pauses stopped(std::move(stops));
    Climbs climbs;
    c.marks.reserve(good.size());
    if (!good.empty()) c.marks.push_back({});
    // A line's first point shares its mark with the end of the line before.
    std::size_t lineMark = 0;
    const auto closeLine = [&] {
        if (c.lines.empty()) return;
        const auto altitudes = smoothed(c.lines.back());
        std::optional<double> before;
        for (std::size_t i = 0; i < altitudes.size(); ++i) {
            Mark& mark = c.marks[lineMark + i];
            if (!altitudes[i]) continue;
            if (!mark.altitude) mark.altitude = altitudes[i];
            if (before) climbs.change(*altitudes[i] - *before);
            before = altitudes[i];
        }
        if (c.lines.back().size() == 1) c.lines.pop_back();
        lineMark = c.marks.size() - 1;
    };
    for (std::size_t i = 0; i < good.size(); ++i) {
        const Fix& fix = *good[i];
        const std::int64_t step = i ? fix.timeMs - good[i - 1]->timeMs : 0;
        if (i == 0 || step > GAP_MS || stopped.touch(good[i - 1]->timeMs, fix.timeMs)) {
            closeLine();
            c.lines.push_back({fix});
            continue;
        }
        r.meters += metersBetween(*good[i - 1], fix);
        r.movingMs += step;
        c.lines.back().push_back(fix);
        c.marks.push_back({r.meters, r.movingMs});
    }
    if (!c.lines.empty()) {
        const std::vector<Fix> open = c.lines.back();
        closeLine();
        if (open.size() == 1) c.lines.push_back(open);
    }
    r.climbMeters = climbs.meters();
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
