// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/friends.hpp"

#include <algorithm>

namespace hermes::friends {

/// Whether two of what a page shows look the same, so news that change nothing leave the page as it is.
template <typename T>
bool same(const std::vector<T>& a, const std::vector<T>& b);

inline bool same(const Standing& a, const Standing& b) { return a.who == b.who && a.value == b.value; }

inline bool same(const Comment& a, const Comment& b) {
    return a.id == b.id && a.who == b.who && a.text == b.text && a.atMs == b.atMs;
}

inline bool same(const Challenge& a, const Challenge& b) {
    return a.id == b.id && a.title == b.title && a.measure == b.measure && a.startMs == b.startMs && a.endMs == b.endMs &&
           a.mine == b.mine && a.joined == b.joined && same(a.standings, b.standings);
}

inline bool same(const Plan& a, const Plan& b) {
    return a.id == b.id && a.who == b.who && a.title == b.title && a.atMs == b.atMs && a.cardio == b.cardio && a.sport == b.sport &&
           a.meters == b.meters && a.exercises == b.exercises && a.going == b.going && a.imGoing == b.imGoing;
}

inline bool same(const SharedSession& a, const SharedSession& b) {
    return a.uid == b.uid && a.who == b.who && a.cardio == b.cardio && a.sport == b.sport && a.startMs == b.startMs &&
           a.activeMs == b.activeMs && a.meters == b.meters && a.climbMeters == b.climbMeters && a.sets == b.sets &&
           a.grams == b.grams && a.title == b.title && a.note == b.note && a.splits == b.splits && a.route == b.route &&
           a.lines == b.lines && a.muscles == b.muscles && a.claps == b.claps && a.clapped == b.clapped && a.comments == b.comments;
}

template <typename T>
bool same(const std::vector<T>& a, const std::vector<T>& b) {
    return std::ranges::equal(a, b, [](const T& x, const T& y) { return same(x, y); });
}

/// Times on a page are told to the minute.
inline bool sameMinute(std::int64_t a, std::int64_t b) { return a / 60'000 == b / 60'000; }

}  // namespace hermes::friends
