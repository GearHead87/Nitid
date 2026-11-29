# Spike Q1: Qt Quick on Nitid's Vulkan device, showing the engine's frames (texture output), driven by the shared
# player logic (apps/core). Standalone, against an installed libnitid:
#   cmake --install build --prefix /tmp/nitid-prefix
#   cmake -S tools/spikes/q1-qt-quick -B build-q1 -G Ninja -DCMAKE_PREFIX_PATH=/tmp/nitid-prefix && cmake --build build-q1

cmake_minimum_required(VERSION 3.25)
project(q1_qt_quick LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

find_package(libnitid 0.10 CONFIG REQUIRED)
find_package(Qt6 6.6 REQUIRED COMPONENTS Gui Quick)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../../apps/core core)

qt_standard_project_setup()
qt_add_executable(q1-qt-quick main.cpp video_item.cpp video_item.hpp)
target_compile_definitions(q1-qt-quick PRIVATE Q1_QML="${CMAKE_CURRENT_SOURCE_DIR}/main.qml")
target_compile_options(q1-qt-quick PRIVATE -Wall -Wextra)
target_link_libraries(q1-qt-quick PRIVATE nitid_app_core Qt6::Gui Qt6::Quick)
set_target_properties(q1-qt-quick PROPERTIES BUILD_RPATH "${libnitid_DIR}/../..")
