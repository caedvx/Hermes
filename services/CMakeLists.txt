# SPDX-License-Identifier: AGPL-3.0-or-later
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core CorePrivate Network Sql)
set(CMAKE_AUTOMOC ON)

add_library(hermes_services STATIC
  src/hermes/account.cpp src/hermes/account.hpp
  src/hermes/coach.cpp src/hermes/coach.hpp
  src/hermes/fix_store.cpp src/hermes/fix_store.hpp
  src/hermes/gym_store.cpp src/hermes/gym_store.hpp
  src/hermes/location_source.hpp
  src/hermes/recorder.cpp src/hermes/recorder.hpp
  src/hermes/replay_source.cpp src/hermes/replay_source.hpp
  src/hermes/rest_timer.cpp src/hermes/rest_timer.hpp
  src/hermes/friends.cpp src/hermes/friends.hpp
  src/hermes/phone.hpp
  src/hermes/sql.hpp
  src/hermes/transfer.cpp src/hermes/transfer.hpp)
target_include_directories(hermes_services PUBLIC src)
target_link_libraries(hermes_services PUBLIC hermes_core Qt6::Core Qt6::Network PRIVATE Qt6::Sql hermes_warnings)
if(ANDROID)
  target_sources(hermes_services PRIVATE
    src/hermes/android/android_source.cpp src/hermes/android/android_source.hpp
    src/hermes/android/phone.cpp)
  target_link_libraries(hermes_services PRIVATE Qt6::CorePrivate)
elseif(IOS)
  target_sources(hermes_services PRIVATE src/hermes/ios/ios_source.mm src/hermes/ios/ios_source.hpp src/hermes/ios/phone.mm)
  set_source_files_properties(src/hermes/ios/ios_source.mm src/hermes/ios/phone.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
  target_link_libraries(hermes_services PRIVATE "-framework CoreLocation" "-framework UIKit"
    "-framework UserNotifications" "-framework UniformTypeIdentifiers")
else()
  target_sources(hermes_services PRIVATE src/hermes/desktop/phone.cpp)
endif()

if(NOT HERMES_PHONE)
  add_subdirectory(tests)
endif()
