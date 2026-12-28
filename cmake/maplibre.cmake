# SPDX-License-Identifier: AGPL-3.0-or-later
# MapLibre Native Qt at a pinned commit: its last release predates Metal and current Qt.
execute_process(COMMAND ${PROJECT_SOURCE_DIR}/scripts/fetch-maplibre.sh COMMAND_ERROR_IS_FATAL ANY)

function(hermes_add_maplibre)
  set(MLN_QT_WITH_LOCATION OFF CACHE BOOL "" FORCE)
  set(MLN_QT_WITH_WIDGETS OFF CACHE BOOL "" FORCE)
  set(MLN_QT_WITH_QUICK_PLUGIN ON CACHE BOOL "" FORCE)
  set(MLN_QT_STATIC ON CACHE BOOL "" FORCE)
  set(MLN_WITH_WERROR OFF CACHE BOOL "" FORCE)
  if(APPLE)
    set(MLN_WITH_METAL ON CACHE BOOL "" FORCE)
  else()
    set(MLN_WITH_OPENGL ON CACHE BOOL "" FORCE)
  endif()
  # Always optimised: a debug build of it is too slow to judge anything by.
  set(CMAKE_CXX_FLAGS_DEBUG "-O2 -DNDEBUG")
  set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")
  set(QT_NO_PRIVATE_MODULE_WARNING ON)
  add_subdirectory(${PROJECT_SOURCE_DIR}/third_party/maplibre-native-qt ${CMAKE_BINARY_DIR}/maplibre
    EXCLUDE_FROM_ALL SYSTEM)
endfunction()
hermes_add_maplibre()
