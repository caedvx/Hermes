# SPDX-License-Identifier: AGPL-3.0-or-later
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Sql)
set(CMAKE_AUTOMOC ON)

add_library(hermes_services STATIC
  src/hermes/fix_store.cpp src/hermes/fix_store.hpp
  src/hermes/gym_store.cpp src/hermes/gym_store.hpp
  src/hermes/location_source.hpp
  src/hermes/recorder.cpp src/hermes/recorder.hpp
  src/hermes/replay_source.cpp src/hermes/replay_source.hpp
  src/hermes/sql.hpp)
target_include_directories(hermes_services PUBLIC src)
target_link_libraries(hermes_services PUBLIC hermes_core Qt6::Core PRIVATE Qt6::Sql hermes_warnings)
if(ANDROID)
  target_sources(hermes_services PRIVATE
    src/hermes/android/android_source.cpp src/hermes/android/android_source.hpp)
elseif(IOS)
  target_sources(hermes_services PRIVATE src/hermes/ios/ios_source.mm src/hermes/ios/ios_source.hpp)
  set_source_files_properties(src/hermes/ios/ios_source.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
  target_link_libraries(hermes_services PRIVATE "-framework CoreLocation" "-framework UIKit")
endif()

if(NOT HERMES_PHONE)
  add_subdirectory(tests)
endif()
