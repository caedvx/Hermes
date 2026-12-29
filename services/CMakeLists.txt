# SPDX-License-Identifier: AGPL-3.0-or-later
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Core CorePrivate Gui Network Sql)
find_package(ZLIB REQUIRED)
set(CMAKE_AUTOMOC ON)

file(GLOB service_sources CONFIGURE_DEPENDS src/hermes/*.cpp src/hermes/*.hpp)
add_library(hermes_services STATIC ${service_sources})
target_include_directories(hermes_services PUBLIC src)
target_link_libraries(hermes_services PUBLIC hermes_core Qt6::Core Qt6::Network PRIVATE Qt6::Sql ZLIB::ZLIB hermes_warnings)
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
  target_link_libraries(hermes_services PRIVATE Qt6::Gui)
endif()

if(NOT HERMES_PHONE)
  add_subdirectory(tests)
endif()
