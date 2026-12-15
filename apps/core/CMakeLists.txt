# nitid_app_core: the player logic shared by the GUI apps (nitid, nitid-qt): command-line options, the Player
# (opening sources, actions and keys, presets, recording / camera toggles, notices, test hooks), keys.conf, and
# the stats text. No drawing and no window: each app adds its own interface on top.
#
# Built as part of the top-level project, or pulled in by an app's standalone build (add_subdirectory).

cmake_minimum_required(VERSION 3.25)

if(NOT TARGET nitid::nitid)
  find_package(libnitid 0.14 CONFIG REQUIRED)
endif()
find_package(SDL3 REQUIRED CONFIG)    # key names and key codes (keys.conf)
find_package(CLI11 REQUIRED CONFIG)
find_package(PkgConfig REQUIRED)
pkg_check_modules(NITID_APP_DBUS REQUIRED dbus-1)   # headers only: libdbus is loaded at run time (src/mpris.cpp)

add_library(nitid_app_core STATIC
  src/app_options.cpp     # the GUI apps' command line
  src/player.cpp          # the player logic
  src/camera_setup.cpp    # the virtual camera's device (v4l2loopback; polkit when it needs root)
  src/key_bindings.cpp    # actions and keys.conf
  src/stats_text.cpp      # title / terminal stats
  src/playlist.cpp        # the playlist: files from the command line or the video's folder (0.13)
  src/resume.cpp          # where each file was left (0.13)
  src/mpris.cpp           # the desktop's media controls (0.14; libdbus loaded at run time)
  src/fatal_error.cpp     # why a player stops: printed, and a message box when started without a terminal (0.14.1)
)
target_include_directories(nitid_app_core PUBLIC src ${CMAKE_CURRENT_LIST_DIR}/../common)  # common: options shared with nitid-cli
target_include_directories(nitid_app_core PRIVATE ${NITID_APP_DBUS_INCLUDE_DIRS})
target_compile_features(nitid_app_core PUBLIC cxx_std_23)
target_compile_options(nitid_app_core PRIVATE -Wall -Wextra)
target_link_libraries(nitid_app_core PUBLIC nitid::nitid SDL3::SDL3 CLI11::CLI11)
set_target_properties(nitid_app_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
