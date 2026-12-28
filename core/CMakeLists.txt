# SPDX-License-Identifier: AGPL-3.0-or-later
add_library(hermes_core INTERFACE)
target_include_directories(hermes_core INTERFACE src)

if(NOT HERMES_PHONE)
  add_subdirectory(tests)
endif()
