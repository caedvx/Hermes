// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/exercise_library.hpp"

#include <algorithm>
#include <array>

namespace hermes {

std::span<const LibraryExercise> exerciseLibrary() {
    using enum Equipment;
    using enum Muscle;
    static const std::vector<LibraryExercise> all{
        {"Barbell Bench Press", BodyPart::Chest, Barbell, {Chest}, {FrontDelts, Triceps}},
        {"Incline Barbell Bench Press", BodyPart::Chest, Barbell, {Chest, FrontDelts}, {Triceps}},
        {"Decline Barbell Bench Press", BodyPart::Chest, Barbell, {Chest}, {Triceps, FrontDelts}},
        {"Close Grip Bench Press", BodyPart::Chest, Barbell, {Triceps}, {Chest, FrontDelts}},
        {"Dumbbell Bench Press", BodyPart::Chest, Dumbbell, {Chest}, {FrontDelts, Triceps}},
        {"Incline Dumbbell Bench Press", BodyPart::Chest, Dumbbell, {Chest, FrontDelts}, {Triceps}},
        {"Decline Dumbbell Bench Press", BodyPart::Chest, Dumbbell, {Chest}, {Triceps, FrontDelts}},
        {"Dumbbell Chest Fly", BodyPart::Chest, Dumbbell, {Chest}, {FrontDelts}},
        {"Incline Dumbbell Fly", BodyPart::Chest, Dumbbell, {Chest}, {FrontDelts}},
        {"Cable Chest Fly", BodyPart::Chest, Cable, {Chest}, {FrontDelts}},
        {"Low To High Cable Fly", BodyPart::Chest, Cable, {Chest, FrontDelts}, {}},
        {"High To Low Cable Fly", BodyPart::Chest, Cable, {Chest}, {FrontDelts}},
        {"Pec Deck Machine", BodyPart::Chest, Machine, {Chest}, {FrontDelts}},
        {"Chest Press Machine", BodyPart::Chest, Machine, {Chest}, {FrontDelts, Triceps}},
        {"Incline Chest Press Machine", BodyPart::Chest, Machine, {Chest, FrontDelts}, {Triceps}},
        {"Smith Machine Bench Press", BodyPart::Chest, Machine, {Chest}, {FrontDelts, Triceps}},
        {"Smith Machine Incline Press", BodyPart::Chest, Machine, {Chest, FrontDelts}, {Triceps}},
        {"Push Up", BodyPart::Chest, Bodyweight, {Chest}, {FrontDelts, Triceps, Abs}},
        {"Chest Dip", BodyPart::Chest, Bodyweight, {Chest, Triceps}, {FrontDelts}},
        {"Dumbbell Pullover", BodyPart::Chest, Dumbbell, {Chest, Lats}, {Triceps}},
        {"Svend Press", BodyPart::Chest, Other, {Chest}, {FrontDelts}},
        {"Pull Up", BodyPart::Back, Bodyweight, {Lats}, {Biceps, UpperBack}},
        {"Chin Up", BodyPart::Back, Bodyweight, {Lats, Biceps}, {UpperBack}},
        {"Assisted Pull Up Machine", BodyPart::Back, Machine, {Lats}, {Biceps, UpperBack}},
        {"Lat Pulldown Machine", BodyPart::Back, Machine, {Lats}, {Biceps, UpperBack}},
        {"Cable Lat Pulldown", BodyPart::Back, Cable, {Lats}, {Biceps, UpperBack}},
        {"Close Grip Lat Pulldown", BodyPart::Back, Cable, {Lats}, {Biceps, UpperBack}},
        {"Straight Arm Pulldown", BodyPart::Back, Cable, {Lats}, {Triceps}},
        {"Cable Seated Row", BodyPart::Back, Cable, {UpperBack, Lats}, {Biceps, RearDelts}},
        {"Seated Row Machine", BodyPart::Back, Machine, {UpperBack, Lats}, {Biceps, RearDelts}},
        {"Barbell Row", BodyPart::Back, Barbell, {UpperBack, Lats}, {Biceps, LowerBack}},
        {"Pendlay Row", BodyPart::Back, Barbell, {UpperBack, Lats}, {Biceps, LowerBack}},
        {"Dumbbell Row", BodyPart::Back, Dumbbell, {Lats, UpperBack}, {Biceps}},
        {"Chest Supported Dumbbell Row", BodyPart::Back, Dumbbell, {UpperBack, Lats}, {Biceps, RearDelts}},
        {"T Bar Row", BodyPart::Back, Other, {UpperBack, Lats}, {Biceps, LowerBack}},
        {"Inverted Row", BodyPart::Back, Bodyweight, {UpperBack, Lats}, {Biceps}},
        {"Single Arm Cable Row", BodyPart::Back, Cable, {Lats, UpperBack}, {Biceps}},
        {"Deadlift", BodyPart::Back, Barbell, {Glutes, Hamstrings, LowerBack}, {Quads, Traps, Forearms}},
        {"Rack Pull", BodyPart::Back, Barbell, {LowerBack, Traps}, {Glutes, Forearms}},
        {"Back Extension", BodyPart::Back, Bodyweight, {LowerBack}, {Glutes, Hamstrings}},
        {"Good Morning", BodyPart::Back, Barbell, {Hamstrings, LowerBack}, {Glutes}},
        {"Barbell Shrug", BodyPart::Back, Barbell, {Traps}, {Forearms}},
        {"Dumbbell Shrug", BodyPart::Back, Dumbbell, {Traps}, {Forearms}},
        {"Cable Shrug", BodyPart::Back, Cable, {Traps}, {Forearms}},
        {"Overhead Press", BodyPart::Shoulders, Barbell, {FrontDelts}, {SideDelts, Triceps}},
        {"Seated Barbell Shoulder Press", BodyPart::Shoulders, Barbell, {FrontDelts}, {SideDelts, Triceps}},
        {"Dumbbell Shoulder Press", BodyPart::Shoulders, Dumbbell, {FrontDelts}, {SideDelts, Triceps}},
        {"Arnold Press", BodyPart::Shoulders, Dumbbell, {FrontDelts, SideDelts}, {Triceps}},
        {"Shoulder Press Machine", BodyPart::Shoulders, Machine, {FrontDelts}, {SideDelts, Triceps}},
        {"Smith Machine Shoulder Press", BodyPart::Shoulders, Machine, {FrontDelts}, {SideDelts, Triceps}},
        {"Landmine Press", BodyPart::Shoulders, Barbell, {FrontDelts}, {Chest, Triceps}},
        {"Push Press", BodyPart::Shoulders, Barbell, {FrontDelts}, {SideDelts, Triceps, Quads}},
        {"Dumbbell Lateral Raise", BodyPart::Shoulders, Dumbbell, {SideDelts}, {Traps}},
        {"Cable Lateral Raise", BodyPart::Shoulders, Cable, {SideDelts}, {Traps}},
        {"Lateral Raise Machine", BodyPart::Shoulders, Machine, {SideDelts}, {Traps}},
        {"Dumbbell Front Raise", BodyPart::Shoulders, Dumbbell, {FrontDelts}, {SideDelts}},
        {"Cable Front Raise", BodyPart::Shoulders, Cable, {FrontDelts}, {SideDelts}},
        {"Plate Front Raise", BodyPart::Shoulders, Other, {FrontDelts}, {SideDelts}},
        {"Rear Deltoid Fly Machine", BodyPart::Shoulders, Machine, {RearDelts}, {UpperBack}},
        {"Dumbbell Rear Delt Fly", BodyPart::Shoulders, Dumbbell, {RearDelts}, {UpperBack}},
        {"Cable Rear Delt Fly", BodyPart::Shoulders, Cable, {RearDelts}, {UpperBack}},
        {"Face Pull", BodyPart::Shoulders, Cable, {RearDelts}, {UpperBack, Traps}},
        {"Upright Row", BodyPart::Shoulders, Barbell, {SideDelts, Traps}, {Biceps}},
        {"Cable Upright Row", BodyPart::Shoulders, Cable, {SideDelts, Traps}, {Biceps}},
        {"Handstand Hold", BodyPart::Shoulders, Bodyweight, {FrontDelts}, {SideDelts, Triceps, Traps}},
        {"Barbell Curl", BodyPart::Arms, Barbell, {Biceps}, {Forearms}},
        {"EZ Bar Curl", BodyPart::Arms, Barbell, {Biceps}, {Forearms}},
        {"Dumbbell Curl", BodyPart::Arms, Dumbbell, {Biceps}, {Forearms}},
        {"Incline Dumbbell Curl", BodyPart::Arms, Dumbbell, {Biceps}, {Forearms}},
        {"Dumbbell Hammer Curl", BodyPart::Arms, Dumbbell, {Biceps, Forearms}, {}},
        {"Concentration Curl", BodyPart::Arms, Dumbbell, {Biceps}, {}},
        {"Cable Curl", BodyPart::Arms, Cable, {Biceps}, {Forearms}},
        {"Cable Hammer Curl", BodyPart::Arms, Cable, {Biceps, Forearms}, {}},
        {"Preacher Curl", BodyPart::Arms, Barbell, {Biceps}, {Forearms}},
        {"Preacher Curl Machine", BodyPart::Arms, Machine, {Biceps}, {Forearms}},
        {"Spider Curl", BodyPart::Arms, Dumbbell, {Biceps}, {}},
        {"Reverse Curl", BodyPart::Arms, Barbell, {Forearms}, {Biceps}},
        {"Cable Tricep Pushdown", BodyPart::Arms, Cable, {Triceps}, {}},
        {"Rope Tricep Pushdown", BodyPart::Arms, Cable, {Triceps}, {}},
        {"Cable Overhead Tricep Extension", BodyPart::Arms, Cable, {Triceps}, {}},
        {"Dumbbell Overhead Tricep Extension", BodyPart::Arms, Dumbbell, {Triceps}, {}},
        {"Skull Crusher", BodyPart::Arms, Barbell, {Triceps}, {}},
        {"Dumbbell Tricep Kickback", BodyPart::Arms, Dumbbell, {Triceps}, {}},
        {"Tricep Extension Machine", BodyPart::Arms, Machine, {Triceps}, {}},
        {"Tricep Dip", BodyPart::Arms, Bodyweight, {Triceps}, {Chest, FrontDelts}},
        {"Assisted Dip Machine", BodyPart::Arms, Machine, {Triceps, Chest}, {FrontDelts}},
        {"Bench Dip", BodyPart::Arms, Bodyweight, {Triceps}, {Chest, FrontDelts}},
        {"Diamond Push Up", BodyPart::Arms, Bodyweight, {Triceps}, {Chest, FrontDelts}},
        {"Dumbbell Wrist Curl", BodyPart::Arms, Dumbbell, {Forearms}, {}},
        {"Barbell Wrist Curl", BodyPart::Arms, Barbell, {Forearms}, {}},
        {"Reverse Wrist Curl", BodyPart::Arms, Dumbbell, {Forearms}, {}},
        {"Farmer's Walk", BodyPart::Arms, Dumbbell, {Forearms, Traps}, {Abs}},
        {"Dead Hang", BodyPart::Arms, Bodyweight, {Forearms}, {Lats}},
        {"Barbell Squat", BodyPart::Legs, Barbell, {Quads, Glutes}, {Hamstrings, Adductors, LowerBack}},
        {"Front Squat", BodyPart::Legs, Barbell, {Quads}, {Glutes, UpperBack}},
        {"Goblet Squat", BodyPart::Legs, Dumbbell, {Quads, Glutes}, {Adductors}},
        {"Hack Squat Machine", BodyPart::Legs, Machine, {Quads}, {Glutes}},
        {"Smith Machine Squat", BodyPart::Legs, Machine, {Quads, Glutes}, {Hamstrings}},
        {"Pendulum Squat Machine", BodyPart::Legs, Machine, {Quads}, {Glutes}},
        {"Bulgarian Split Squat", BodyPart::Legs, Dumbbell, {Quads, Glutes}, {Hamstrings, Adductors}},
        {"Dumbbell Lunge", BodyPart::Legs, Dumbbell, {Quads, Glutes}, {Hamstrings, Adductors}},
        {"Walking Lunge", BodyPart::Legs, Dumbbell, {Quads, Glutes}, {Hamstrings, Adductors}},
        {"Barbell Lunge", BodyPart::Legs, Barbell, {Quads, Glutes}, {Hamstrings, Adductors}},
        {"Step Up", BodyPart::Legs, Dumbbell, {Quads, Glutes}, {Hamstrings}},
        {"Inclined Leg Press Machine", BodyPart::Legs, Machine, {Quads, Glutes}, {Hamstrings, Adductors}},
        {"Seated Leg Press Machine", BodyPart::Legs, Machine, {Quads, Glutes}, {Hamstrings}},
        {"Seated Leg Extension Machine", BodyPart::Legs, Machine, {Quads}, {}},
        {"Lying Leg Curl Machine", BodyPart::Legs, Machine, {Hamstrings}, {Calves}},
        {"Seated Leg Curl Machine", BodyPart::Legs, Machine, {Hamstrings}, {Calves}},
        {"Nordic Curl", BodyPart::Legs, Bodyweight, {Hamstrings}, {Calves}},
        {"Romanian Deadlift", BodyPart::Legs, Barbell, {Hamstrings, Glutes}, {LowerBack}},
        {"Dumbbell Romanian Deadlift", BodyPart::Legs, Dumbbell, {Hamstrings, Glutes}, {LowerBack}},
        {"Stiff Leg Deadlift", BodyPart::Legs, Barbell, {Hamstrings}, {Glutes, LowerBack}},
        {"Sumo Deadlift", BodyPart::Legs, Barbell, {Glutes, Adductors, Hamstrings}, {Quads, LowerBack}},
        {"Trap Bar Deadlift", BodyPart::Legs, Barbell, {Quads, Glutes, Hamstrings}, {LowerBack, Traps}},
        {"Barbell Hip Thrust", BodyPart::Legs, Barbell, {Glutes}, {Hamstrings}},
        {"Hip Thrust Machine", BodyPart::Legs, Machine, {Glutes}, {Hamstrings}},
        {"Glute Bridge", BodyPart::Legs, Bodyweight, {Glutes}, {Hamstrings}},
        {"Cable Pull Through", BodyPart::Legs, Cable, {Glutes, Hamstrings}, {LowerBack}},
        {"Cable Glute Kickback", BodyPart::Legs, Cable, {Glutes}, {Hamstrings}},
        {"Glute Kickback Machine", BodyPart::Legs, Machine, {Glutes}, {Hamstrings}},
        {"Hip Abduction Machine", BodyPart::Legs, Machine, {Abductors}, {Glutes}},
        {"Hip Adduction Machine", BodyPart::Legs, Machine, {Adductors}, {}},
        {"Seated Calf Raise Machine", BodyPart::Legs, Machine, {Calves}, {}},
        {"Standing Calf Raise Machine", BodyPart::Legs, Machine, {Calves}, {}},
        {"Leg Press Calf Raise", BodyPart::Legs, Machine, {Calves}, {}},
        {"Dumbbell Calf Raise", BodyPart::Legs, Dumbbell, {Calves}, {}},
        {"Bodyweight Squat", BodyPart::Legs, Bodyweight, {Quads, Glutes}, {Hamstrings}},
        {"Wall Sit", BodyPart::Legs, Bodyweight, {Quads}, {Glutes, Adductors}},
        {"Kettlebell Swing", BodyPart::Legs, Other, {Glutes, Hamstrings}, {LowerBack, FrontDelts}},
        {"Cable Crunch", BodyPart::Core, Cable, {Abs}, {Obliques}},
        {"Crunch", BodyPart::Core, Bodyweight, {Abs}, {}},
        {"Sit Up", BodyPart::Core, Bodyweight, {Abs}, {}},
        {"Crunch Machine", BodyPart::Core, Machine, {Abs}, {}},
        {"Decline Sit Up", BodyPart::Core, Bodyweight, {Abs}, {}},
        {"Hanging Leg Raise", BodyPart::Core, Bodyweight, {Abs}, {Obliques, Forearms}},
        {"Hanging Knee Raise", BodyPart::Core, Bodyweight, {Abs}, {Obliques}},
        {"Lying Leg Raise", BodyPart::Core, Bodyweight, {Abs}, {}},
        {"Captain's Chair Leg Raise", BodyPart::Core, Bodyweight, {Abs}, {Obliques}},
        {"Ab Wheel Rollout", BodyPart::Core, Bodyweight, {Abs}, {Lats, Obliques}},
        {"Plank", BodyPart::Core, Bodyweight, {Abs}, {Obliques}},
        {"Side Plank", BodyPart::Core, Bodyweight, {Obliques}, {Abs}},
        {"Hollow Hold", BodyPart::Core, Bodyweight, {Abs}, {Obliques, Quads}},
        {"L Sit", BodyPart::Core, Bodyweight, {Abs}, {Quads, Triceps}},
        {"Reverse Plank", BodyPart::Core, Bodyweight, {Glutes, LowerBack}, {Hamstrings, Abs}},
        {"Copenhagen Plank", BodyPart::Core, Bodyweight, {Adductors, Obliques}, {Abs}},
        {"Russian Twist", BodyPart::Core, Bodyweight, {Obliques}, {Abs}},
        {"Cable Woodchop", BodyPart::Core, Cable, {Obliques}, {Abs}},
        {"Pallof Press", BodyPart::Core, Cable, {Obliques, Abs}, {}},
        {"Bicycle Crunch", BodyPart::Core, Bodyweight, {Abs, Obliques}, {}},
        {"Dead Bug", BodyPart::Core, Bodyweight, {Abs}, {Obliques}},
        {"Mountain Climber", BodyPart::Core, Bodyweight, {Abs}, {Obliques, Quads}},
        {"Dumbbell Side Bend", BodyPart::Core, Dumbbell, {Obliques}, {}},
        {"Bird Dog", BodyPart::Core, Bodyweight, {LowerBack, Abs}, {Glutes}},
        {"Superman Hold", BodyPart::Core, Bodyweight, {LowerBack}, {Glutes, Hamstrings}},
    };
    return all;
}

namespace {

bool same(std::string_view a, std::string_view b) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
    return std::ranges::equal(a, b, {}, lower, lower);
}

}  // namespace

std::vector<Muscle> likelyMuscles(std::string_view name) {
    std::vector<Muscle> shared;
    if (name.empty()) return shared;
    for (const LibraryExercise& each : exerciseLibrary()) {
        if (each.name.size() <= name.size()) continue;
        const std::size_t start = each.name.size() - name.size();
        if (each.name[start - 1] != ' ' || !same(each.name.substr(start), name)) continue;
        if (!shared.empty() && shared != each.main) return {};
        shared = each.main;
    }
    return shared;
}

const LibraryExercise* findExercise(std::string_view name) {
    const auto all = exerciseLibrary();
    const auto found = std::ranges::find_if(all, [&](const LibraryExercise& each) { return same(each.name, name); });
    return found == all.end() ? nullptr : &*found;
}

std::string_view nameOf(BodyPart part) {
    static constexpr std::array<std::string_view, 6> names{"Chest", "Back", "Shoulders", "Arms", "Legs", "Core"};
    return names[static_cast<std::size_t>(part)];
}

std::string_view nameOf(Equipment equipment) {
    static constexpr std::array<std::string_view, 6> names{"Barbell", "Dumbbell", "Cable", "Machine", "Bodyweight", "Other"};
    return names[static_cast<std::size_t>(equipment)];
}

std::string_view nameOf(Muscle muscle) {
    static constexpr std::array<std::string_view, MUSCLES> names{
        "Chest", "Front delts", "Side delts", "Rear delts", "Lats", "Upper back", "Traps", "Lower back", "Biceps", "Triceps",
        "Forearms", "Abs", "Obliques", "Glutes", "Quads", "Hamstrings", "Calves", "Adductors", "Abductors"};
    return names[static_cast<std::size_t>(muscle)];
}

std::int64_t weightStep(const LibraryExercise* exercise) {
    return exercise && exercise->equipment == Equipment::Dumbbell ? 2'000 : 2'500;
}

std::vector<std::int64_t> platesPerSide(std::int64_t grams) {
    std::int64_t left = grams - 20'000;
    if (left <= 0 || left % 2 != 0) return {};
    left /= 2;
    std::vector<std::int64_t> plates;
    for (const std::int64_t plate : {25'000, 20'000, 15'000, 10'000, 5'000, 2'500, 1'250})
        for (; left >= plate; left -= plate) plates.push_back(plate);
    if (left > 0) return {};
    return plates;
}

ExerciseKind kindOf(const LibraryExercise& exercise) {
    static constexpr std::array<std::string_view, 10> held{
        "Handstand Hold", "Dead Hang", "Wall Sit", "Plank", "Side Plank", "Hollow Hold", "L Sit", "Reverse Plank",
        "Copenhagen Plank", "Superman Hold"};
    if (std::ranges::find(held, exercise.name) != held.end()) return ExerciseKind::Timed;
    return exercise.equipment == Equipment::Bodyweight ? ExerciseKind::Bodyweight : ExerciseKind::Weighted;
}

bool weightHelps(const LibraryExercise& exercise) {
    return exercise.name == "Assisted Pull Up Machine" || exercise.name == "Assisted Dip Machine";
}

}  // namespace hermes
