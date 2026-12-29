# SPDX-License-Identifier: AGPL-3.0-or-later
add_executable(hermes_app_tests main.cpp frame_meter_test.cpp map_style_test.cpp record_test.cpp figure_test.cpp gym_test.cpp)
target_link_libraries(hermes_app_tests PRIVATE hermes_proof_screens hermes_warnings Catch2::Catch2)
catch_discover_tests(hermes_app_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
