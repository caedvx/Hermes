# SPDX-License-Identifier: AGPL-3.0-or-later
add_executable(hermes_core_tests exercise_library_test.cpp track_test.cpp effort_test.cpp)
target_link_libraries(hermes_core_tests PRIVATE hermes_core hermes_warnings Catch2::Catch2WithMain)
catch_discover_tests(hermes_core_tests)
