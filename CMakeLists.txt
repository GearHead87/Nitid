# Nitid: top-level build.
#
# Builds the engine library and both apps in one go. Each component is also a
# standalone CMake project and can be configured and built on its own:
#
#   libnitid/        engine library  (installs a CMake package: find_package(libnitid))
#   apps/nitid/      GUI player      (links libnitid)
#   apps/nitid-cli/  headless tool   (links libnitid)
#   apps/nitid-qt/   Qt Quick player (links libnitid, Qt 6)
#
# Inside this combined build the apps link the in-tree engine target directly;
# when built standalone they locate an installed libnitid instead.

cmake_minimum_required(VERSION 3.25)

project(nitid_superbuild VERSION 0.12.0 LANGUAGES CXX)

option(NITID_BUILD_GUI "Build the nitid GUI player" ON)
option(NITID_BUILD_CLI "Build the nitid-cli headless tool" ON)
option(NITID_BUILD_QT "Build nitid-qt, the player with a Qt Quick interface (needs Qt 6.7+)" ON)
option(NITID_BUILD_TESTS "Build libnitid unit tests (ctest)" ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NITID_BUILD_TESTS)
  enable_testing()
endif()

add_subdirectory(libnitid)

if(NITID_BUILD_GUI)
  add_subdirectory(apps/nitid)
endif()

if(NITID_BUILD_CLI)
  add_subdirectory(apps/nitid-cli)
endif()

if(NITID_BUILD_QT)
  # Skipped with a warning when Qt 6.7+ is missing (e.g. Ubuntu 24.04 has 6.4), unless NITID_REQUIRE_QT is on.
  option(NITID_REQUIRE_QT "Fail when Qt 6.7+ for nitid-qt is not found" OFF)
  find_package(Qt6 6.7 QUIET COMPONENTS Gui Qml Quick QuickControls2)
  if(Qt6_FOUND)
    add_subdirectory(apps/nitid-qt)
  elseif(NITID_REQUIRE_QT)
    message(FATAL_ERROR "nitid-qt needs Qt 6.7 or newer (Gui, Qml, Quick, QuickControls2)")
  else()
    message(WARNING "Qt 6.7+ not found: building without nitid-qt (-DNITID_BUILD_QT=OFF silences this)")
  endif()
endif()
