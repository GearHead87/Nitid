# nitid-qt: the player with a Qt Quick interface, on the shared player logic (apps/core).
#
# Talks to the engine only through libnitid's public API (texture output). Builds inside the top-level project, or
# standalone against an installed libnitid:
#   cmake -S apps/nitid-qt -B build-qt -DCMAKE_PREFIX_PATH=<libnitid prefix>

cmake_minimum_required(VERSION 3.25)

project(nitid-qt VERSION 0.14.0 LANGUAGES CXX)

include(GNUInstallDirs)

if(NOT TARGET nitid::nitid)
  find_package(libnitid 0.14 CONFIG REQUIRED)
endif()
find_package(Qt6 6.7 REQUIRED COMPONENTS Gui Qml Quick QuickControls2)
find_package(Qt6 6.7 QUIET COMPONENTS WaylandClient)  # (if present) makes its Wayland platform plugin known to the deploy step
find_package(SDL3 REQUIRED CONFIG)   # key codes (keys.conf uses SDL's key names)

if(NOT TARGET nitid_app_core)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../core ${CMAKE_CURRENT_BINARY_DIR}/core)
endif()

qt_standard_project_setup(REQUIRES 6.7)
foreach(policy QTP0004 QTP0008)  # QTP0004: qmldir files for QML subfolders; QTP0008: deploy script text as written
  if(QT_KNOWN_POLICY_${policy})
    qt_policy(SET ${policy} NEW)
  endif()
endforeach()

qt_add_executable(nitid-qt
  src/main.cpp            # start-up: Qt on the engine's Vulkan device
  src/bridge.cpp          # QML <-> Player (commands to the render thread, snapshots back)
  src/qt_keys.cpp         # Qt keys -> SDL key codes
)
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(nitid-qt
  URI NitidQt
  VERSION 1.0
  SOURCES src/video_item.hpp src/video_item.cpp
  QML_FILES
    qml/Main.qml qml/ControlBar.qml qml/SettingsPanel.qml qml/LayerEditor.qml qml/StatsPanel.qml qml/KeysPanel.qml
    qml/OpenScreen.qml qml/Notice.qml qml/CompareOverlay.qml
    qml/Theme.qml qml/Panel.qml qml/Section.qml qml/Note.qml qml/Btn.qml qml/Check.qml qml/Choice.qml qml/Percent.qml qml/Num.qml qml/ColourChoice.qml qml/SubtitlePanel.qml
    qml/PlaylistPanel.qml
)
target_include_directories(nitid-qt PRIVATE src)
target_compile_options(nitid-qt PRIVATE -Wall -Wextra)
target_compile_features(nitid-qt PRIVATE cxx_std_23)
target_link_libraries(nitid-qt PRIVATE nitid_app_core nitid::nitid SDL3::SDL3 Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
set_target_properties(nitid-qt PROPERTIES INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")

install(TARGETS nitid-qt RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/../../packaging/desktop/nitid-qt.desktop
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)  # app menu entry (packaging/desktop/README.md)
# Its icon, under this app's name (the same picture as the other player's: split packages can't share a file)
set(_icons ${CMAKE_CURRENT_SOURCE_DIR}/../../packaging/desktop/icons)
install(FILES ${_icons}/nitid.svg DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps RENAME nitid-qt.svg)
foreach(_size 16 24 32 48 64 128 256 512)
  install(FILES ${_icons}/${_size}x${_size}/nitid.png
          DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/${_size}x${_size}/apps RENAME nitid-qt.png)
endforeach()

# Release tarball: copy the Qt libraries, plugins and QML modules nitid-qt uses (Qt's deployment API scans its QML
# imports) into the install prefix, in Qt's own layout (lib/, lib/qt6/plugins, lib/qt6/qml: the RPATHs Qt built them
# with stay valid), plus bin/qt.conf pointing at them.
option(NITID_DEPLOY_QT "Install the Qt libraries, plugins and QML modules nitid-qt needs (release tarball)" OFF)
if(NITID_DEPLOY_QT)
  qt_generate_deploy_script(
    TARGET nitid-qt
    OUTPUT_SCRIPT nitid_qt_deploy
    CONTENT "
qt_deploy_qml_imports(TARGET nitid-qt PLUGINS_FOUND plugins_found QML_DIR \"lib/qt6/qml\" PLUGINS_DIR \"lib/qt6/plugins\")
qt_deploy_runtime_dependencies(
    EXECUTABLE \"${CMAKE_INSTALL_BINDIR}/$<TARGET_FILE_NAME:nitid-qt>\"
    ADDITIONAL_MODULES \${plugins_found}
    LIB_DIR \"lib\" PLUGINS_DIR \"lib/qt6/plugins\" QML_DIR \"lib/qt6/qml\"
    EXCLUDE_PLUGIN_TYPES qmltooling networkinformation tls generic
    GENERATE_QT_CONF
    NO_TRANSLATIONS
    NO_COMPILER_RUNTIME
)")
  install(SCRIPT ${nitid_qt_deploy})
endif()
