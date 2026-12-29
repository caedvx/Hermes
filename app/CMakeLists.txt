# SPDX-License-Identifier: AGPL-3.0-or-later
# QuickPrivate: the text input has no public C++ class.
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 6.9 REQUIRED COMPONENTS Quick QuickPrivate ShaderTools Network Sql)
set(CMAKE_AUTOMOC ON)

file(GLOB_RECURSE ui_sources CONFIGURE_DEPENDS src/hermes/ui/*.cpp src/hermes/ui/*.hpp)
add_library(hermes_ui STATIC ${ui_sources})
target_include_directories(hermes_ui PUBLIC src)
target_link_libraries(hermes_ui PUBLIC Qt6::Quick PRIVATE Qt6::QuickPrivate hermes_warnings)

qt_add_shaders(hermes_ui "hermes_shaders" BATCHABLE
  GLSL "300es,120,150"
  PREFIX "/shaders" BASE shaders
  FILES shaders/rounded.vert shaders/rounded.frag)
qt_add_resources(hermes_ui "hermes_fonts" PREFIX "/"
  FILES fonts/geist_medium.ttf fonts/geist_semi_bold.ttf fonts/geist_bold.ttf)

add_library(hermes_map STATIC
  src/hermes/map/map_item.cpp src/hermes/map/map_item.hpp
  src/hermes/map/map_style.cpp src/hermes/map/map_style.hpp)
target_include_directories(hermes_map PUBLIC src)
target_link_libraries(hermes_map PUBLIC Qt6::Quick hermes_core
  PRIVATE QMapLibre::Core QMapLibre::QuickPrivate hermes_warnings)
if(HERMES_SANITIZE)
  # MapLibre has no runtime type information, which this one check looks up.
  target_compile_options(hermes_map PRIVATE -fno-sanitize=vptr)
endif()
# The library's texture nodes are private headers without an install path.
target_include_directories(hermes_map SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/maplibre-native-qt/src/quick)
target_compile_definitions(hermes_map PRIVATE $<$<BOOL:${APPLE}>:HERMES_METAL>)
qt_add_resources(hermes_map "hermes_map_styles" PREFIX "/map" BASE src/hermes/map
  FILES src/hermes/map/night.json src/hermes/map/day.json)

file(GLOB gym_sources CONFIGURE_DEPENDS src/hermes/gym/*.cpp src/hermes/gym/*.hpp)
add_library(hermes_gym STATIC ${gym_sources})
target_include_directories(hermes_gym PUBLIC src)
target_link_libraries(hermes_gym PUBLIC hermes_ui hermes_services PRIVATE hermes_warnings)

file(GLOB figure_files RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS figure/*.jpg figure/*.png figure/*.txt)
qt_add_resources(hermes_gym "hermes_figure" PREFIX "/" FILES ${figure_files})

file(GLOB run_sources CONFIGURE_DEPENDS src/hermes/run/*.cpp src/hermes/run/*.hpp)
add_library(hermes_run STATIC ${run_sources})
target_include_directories(hermes_run PUBLIC src)
target_link_libraries(hermes_run PUBLIC hermes_gym hermes_map PRIVATE hermes_warnings)

foreach(part history friends)
  file(GLOB part_sources CONFIGURE_DEPENDS src/hermes/${part}/*.cpp src/hermes/${part}/*.hpp)
  add_library(hermes_${part} STATIC ${part_sources})
  target_include_directories(hermes_${part} PUBLIC src)
  target_link_libraries(hermes_${part} PUBLIC hermes_gym hermes_map PRIVATE hermes_warnings)
endforeach()

add_library(hermes_proof_screens STATIC
  proof/app.cpp proof/app.hpp
  proof/background.cpp proof/background.hpp
  proof/frame_meter.cpp proof/frame_meter.hpp
  proof/map_screen.cpp proof/map_screen.hpp
  proof/proof_window.cpp proof/proof_window.hpp)
target_include_directories(hermes_proof_screens PUBLIC proof)
target_link_libraries(hermes_proof_screens PUBLIC hermes_run hermes_history hermes_friends PRIVATE hermes_warnings)

qt_add_executable(hermes-proof proof/main.cpp)
# Sql by name: Qt packages a module's plugins, here the SQLite driver, only for modules the program itself links.
target_link_libraries(hermes-proof PRIVATE hermes_proof_screens hermes_warnings Qt6::Network Qt6::Sql)
if(ANDROID)
  include(android.cmake)
elseif(IOS)
  include(ios.cmake)
endif()

if(NOT HERMES_PHONE)
  add_subdirectory(tests)
endif()
