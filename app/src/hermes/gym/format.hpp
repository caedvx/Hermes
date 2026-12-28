// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym_store.hpp"

namespace hermes::gym {

/// "82.5"
QString kilos(std::int64_t grams);
/// "82,5" and "82.5" alike; nothing for text that is no weight from 0 to 9999 kg.
std::optional<std::int64_t> parseGrams(const QString& text);
/// "80 × 8", or "8 reps" without a weight.
QString setText(const GymSet& set);
/// How a set went against the same set last time: "+2.5 kg", "−1 rep", "Same".
QString against(const GymSet& now, const GymSet& before);
/// "Today", "Yesterday" or "Thu 24 Dec".
QString dayText(const QString& day, const QString& today);
/// "1:05"
QString clock(int seconds);

}  // namespace hermes::gym
