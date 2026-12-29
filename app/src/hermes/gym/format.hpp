// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "hermes/gym_store.hpp"

namespace hermes::gym {

/// "82.5"
QString kilos(std::int64_t grams);
/// "82,5" and "82.5" alike; nothing for text that is no weight from 0 to 9999 kg.
std::optional<std::int64_t> parseGrams(const QString& text);
/// Those that count: without the warm-ups, numbered from 1.
GymSets working(const GymSets& sets);
/// How many of the planned sets are still to do.
int setsLeft(const GymExercise& exercise, const GymSets& done);
/// "Set 2" among those that count, "Warm-up" or "Drop set".
QString kindText(SetKind kind, int number);
/// What a set just done beats: "Heaviest yet", "Best estimated max, 112 kg", "Most reps yet", "Longest yet", or
/// nothing. `best` is from before it.
QString bestText(ExerciseKind kind, const GymSet& set, const GymBest& best);
/// Seconds written as "1:05" or "65"; nothing for no sensible time.
std::optional<int> parseSeconds(const QString& text);
/// "80 × 8", "8 reps" without a weight, "0:45" for a hold.
QString setText(const GymSet& set);
/// How a set went against the same set last time: "+2.5 kg", "−1 rep", "Same".
QString against(const GymSet& now, const GymSet& before);
/// "Today", "Yesterday" or "Thu 24 Dec".
QString dayText(const QString& day, const QString& today);
/// "80 kg × 8, 8, 7" when the weight stayed, else every set; warm-ups only when there is nothing else.
QString setsText(const GymSets& sets);
/// What got better since last time: "2.5 kg more", "3 reps more", or nothing.
QString gainText(const GymSets& now, const GymSets& before);
/// "12 min in"; "Just started" at first and nothing for a session that began long ago or never.
QString sessionText(std::int64_t startedMs, std::int64_t nowMs);
/// "Today" as it stands inside a sentence. Dates stay as they are.
QString inSentence(const QString& day);
QString nameText(Muscle muscle);
/// A muscle shown better on the figure's back.
bool seenFromBehind(Muscle muscle);
/// "1:05"
QString clock(int seconds);

}  // namespace hermes::gym
