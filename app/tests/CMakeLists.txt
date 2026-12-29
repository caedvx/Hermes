# SPDX-License-Identifier: AGPL-3.0-or-later
# One program per part, so each builds without the others.
function(hermes_app_test part libraries)
  add_executable(hermes_${part}_tests main.cpp ${ARGN})
  target_link_libraries(hermes_${part}_tests PRIVATE ${libraries} hermes_warnings Catch2::Catch2)
  catch_discover_tests(hermes_${part}_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()
hermes_app_test(gym hermes_gym gym_test.cpp figure_test.cpp parts_test.cpp theme_test.cpp)
hermes_app_test(run "hermes_run;hermes_history" run_test.cpp)
hermes_app_test(history hermes_history history_test.cpp)
hermes_app_test(friends hermes_friends friends_screen_test.cpp)
hermes_app_test(window "hermes_proof_screens;Qt6::Sql" window_test.cpp app_test.cpp frame_meter_test.cpp map_style_test.cpp)
