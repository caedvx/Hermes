// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace hermes {

enum class BodyPart { Chest, Back, Shoulders, Arms, Legs, Core };

enum class Muscle {
    Chest, FrontDelts, SideDelts, RearDelts, Lats, UpperBack, Traps, LowerBack, Biceps, Triceps, Forearms,
    Abs, Obliques, Glutes, Quads, Hamstrings, Calves, Adductors, Abductors,
};

inline constexpr int MUSCLES = 19;

enum class Equipment { Barbell, Dumbbell, Cable, Machine, Bodyweight, Other };

/// Timed ones are held, not repeated. Bodyweight ones may carry extra weight.
enum class ExerciseKind { Weighted, Bodyweight, Timed };

struct LibraryExercise {
    std::string_view name;
    BodyPart part;
    Equipment equipment;
    std::vector<Muscle> main;
    std::vector<Muscle> assisting;
};

/// By body part, the common ones first.
std::span<const LibraryExercise> exerciseLibrary();
/// Upper and lower case count as the same; null for an exercise of the user's own.
const LibraryExercise* findExercise(std::string_view name);
/// For a name like "Leg raise": what every exercise ending in it trains, or nothing when they differ.
std::vector<Muscle> likelyMuscles(std::string_view name);

ExerciseKind kindOf(const LibraryExercise& exercise);
/// On the assisted machines, where more weight is more help.
bool weightHelps(const LibraryExercise& exercise);

std::string_view nameOf(BodyPart part);
std::string_view nameOf(Equipment equipment);
std::string_view nameOf(Muscle muscle);

/// What one tap on plus or minus changes, in grams.
std::int64_t weightStep(const LibraryExercise* exercise);
/// Plates for one side of a 20 kg bar, heaviest first; empty when they cannot make the weight.
std::vector<std::int64_t> platesPerSide(std::int64_t grams);

}  // namespace hermes
