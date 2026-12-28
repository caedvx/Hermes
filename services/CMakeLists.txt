# SPDX-License-Identifier: AGPL-3.0-or-later
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Sql)
set(CMAKE_AUTOMOC ON)

add_library(hermes_services STATIC
  src/hermes/fix_store.cpp src/hermes/fix_store.hpp
  src/hermes/location_source.hpp
  src/hermes/recorder.cpp src/hermes/recorder.hpp
  src/hermes/replay_source.cpp src/hermes/replay_source.hpp)
target_include_directories(hermes_services PUBLIC src)
target_link_libraries(hermes_services PUBLIC hermes_core Qt6::Core PRIVATE Qt6::Sql hermes_warnings)

if(NOT HERMES_PHONE)
  add_subdirectory(tests)
endif()
