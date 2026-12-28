// SPDX-License-Identifier: AGPL-3.0-or-later
#include "hermes/exercise_library.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <set>

using namespace hermes;

TEST_CASE("every exercise in the library has its own name and a muscle it trains") {
    std::set<std::string_view> names;
    for (const LibraryExercise& each : exerciseLibrary()) {
        INFO(each.name);
        CHECK(names.insert(each.name).second);
        CHECK_FALSE(each.main.empty());
        for (const Muscle muscle : each.assisting) CHECK(std::ranges::find(each.main, muscle) == each.main.end());
        CHECK(findExercise(each.name) == &each);
    }
    CHECK(names.size() > 120);
}

TEST_CASE("exercises are found whatever the case, and unknown ones are not") {
    REQUIRE(findExercise("cable crunch"));
    CHECK(findExercise("cable crunch")->part == BodyPart::Core);
    CHECK_FALSE(findExercise("Cable"));
    CHECK_FALSE(findExercise(""));
}

TEST_CASE("an exercise of the user's own trains what all of that ending train") {
    CHECK(likelyMuscles("leg raise") == std::vector{Muscle::Abs});
    CHECK(likelyMuscles("Raise").empty());
    CHECK(likelyMuscles("aise").empty());
    CHECK(likelyMuscles("").empty());
}

TEST_CASE("plates make the weight on one side of a 20 kg bar") {
    CHECK(platesPerSide(80'000) == std::vector<std::int64_t>{25'000, 5'000});
    CHECK(platesPerSide(142'500) == std::vector<std::int64_t>{25'000, 25'000, 10'000, 1'250});
    CHECK(platesPerSide(20'000).empty());
    CHECK(platesPerSide(15'000).empty());
    CHECK(platesPerSide(81'000).empty());
}
