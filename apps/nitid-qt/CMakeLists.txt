# nitid-qt: the player with a Qt Quick interface, on the shared player logic (apps/core).
#
# Talks to the engine only through libnitid's public API (texture output). Builds inside the top-level project, or
# standalone against an installed libnitid:
#   cmake -S apps/nitid-qt -B build-qt -DCMAKE_PREFIX_PATH=<libnitid prefix>

cmake_minimum_required(VERSION 3.25)

project(nitid-qt VERSION 0.9.0 LANGUAGES CXX)

include(GNUInstallDirs)

if(NOT TARGET nitid::nitid)
  find_package(libnitid 0.9 CONFIG REQUIRED)
endif()
find_package(Qt6 6.7 REQUIRED COMPONENTS Gui Qml Quick QuickControls2)
find_package(SDL3 REQUIRED CONFIG)   # key codes (keys.conf uses SDL's key names)

if(NOT TARGET nitid_app_core)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../core ${CMAKE_CURRENT_BINARY_DIR}/core)
endif()

qt_standard_project_setup(REQUIRES 6.7)
if(QT_KNOWN_POLICY_QTP0004)
  qt_policy(SET QTP0004 NEW)  # (Qt 6.8+) qmldir files for QML subfolders
endif()

qt_add_executable(nitid-qt
  src/main.cpp            # start-up: Qt on the engine's Vulkan device
  src/bridge.cpp          # QML <-> Player (commands to the render thread, snapshots back)
  src/qt_keys.cpp         # Qt keys -> SDL key codes
)
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(nitid-qt
  URI NitidQt
  VERSION 1.0
  NO_RESOURCE_TARGET_PATH
  SOURCES src/video_item.hpp src/video_item.cpp
  QML_FILES
    qml/Main.qml qml/ControlBar.qml qml/SettingsPanel.qml qml/LayerEditor.qml qml/StatsPanel.qml qml/KeysPanel.qml
    qml/OpenScreen.qml qml/Notice.qml qml/CompareOverlay.qml
    qml/Theme.qml qml/Panel.qml qml/Section.qml qml/Note.qml qml/Btn.qml qml/Check.qml qml/Choice.qml qml/Percent.qml
)
target_include_directories(nitid-qt PRIVATE src)
target_compile_options(nitid-qt PRIVATE -Wall -Wextra)
target_compile_features(nitid-qt PRIVATE cxx_std_23)
target_link_libraries(nitid-qt PRIVATE nitid_app_core nitid::nitid SDL3::SDL3 Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
set_target_properties(nitid-qt PROPERTIES INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")

install(TARGETS nitid-qt RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
