# SPDX-License-Identifier: AGPL-3.0-or-later
add_library(hermes_core STATIC src/hermes/exercise_library.cpp src/hermes/exercise_library.hpp
  src/hermes/track.cpp src/hermes/track.hpp src/hermes/effort.cpp src/hermes/effort.hpp)
target_include_directories(hermes_core PUBLIC src)
target_link_libraries(hermes_core PRIVATE hermes_warnings)

if(NOT HERMES_PHONE)
  add_subdirectory(tests)
endif()
