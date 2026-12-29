# SPDX-License-Identifier: AGPL-3.0-or-later
add_executable(hermes_kill_child kill_child.cpp)
target_link_libraries(hermes_kill_child PRIVATE hermes_services hermes_warnings)

add_executable(hermes_services_tests coach_test.cpp fix_store_test.cpp gym_store_test.cpp kill_test.cpp recorder_test.cpp rest_timer_test.cpp transfer_test.cpp friends_test.cpp friends_server_test.cpp main.cpp)
target_link_libraries(hermes_services_tests PRIVATE Qt6::Sql hermes_services hermes_warnings Catch2::Catch2)
target_compile_definitions(hermes_services_tests PRIVATE KILL_CHILD="$<TARGET_FILE:hermes_kill_child>")
add_dependencies(hermes_services_tests hermes_kill_child)
catch_discover_tests(hermes_services_tests)
