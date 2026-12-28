cmake_minimum_required(VERSION 3.21)
project(clippie VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Qml Quick Sql Test)
qt_standard_project_setup(REQUIRES 6.8)

# Everything but main.cpp, shared by the app and the tests.
qt_add_library(clippie_core STATIC)
qt_add_qml_module(clippie_core
    URI Clippie
    VERSION 1.0
    SOURCES
        src/core/bar_controller.h src/core/bar_controller.cpp
        src/core/history_model.h src/core/history_model.cpp
        src/core/history_store.h src/core/history_store.cpp
        src/core/settings.h src/core/settings.cpp
        src/core/theme.h src/core/theme.cpp
        src/core/translator.h src/core/translator.cpp
        src/platform/autostart.h src/platform/autostart.cpp
        src/platform/clipboard_monitor.h src/platform/clipboard_monitor.cpp
        src/platform/hyprctl.h src/platform/hyprctl.cpp
        src/platform/hyprland_shortcuts.h src/platform/hyprland_shortcuts.cpp
        src/platform/overlay_window.h src/platform/overlay_window.cpp
        src/platform/quit_signals.h src/platform/quit_signals.cpp
        src/platform/single_instance.h src/platform/single_instance.cpp
        src/platform/text_paster.h src/platform/text_paster.cpp
    QML_FILES
        src/qml/Main.qml
        src/qml/BarButton.qml
        src/qml/ButtonRow.qml
        src/qml/ClipCard.qml
        src/qml/CopyFlight.qml
        src/qml/ChoiceButton.qml
        src/qml/ColorChoice.qml
        src/qml/HistoryView.qml
        src/qml/SettingsSection.qml
        src/qml/SettingsWindow.qml
        src/qml/SettingSwitch.qml
        src/qml/SettingsText.qml
        src/qml/SettingField.qml
        src/qml/Tokens.qml
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Clippie
)
qt_add_resources(clippie_core session_script
    PREFIX /clippie
    BASE src/platform
    FILES src/platform/hyprland_session.lua
)
qt_add_resources(clippie_core translations
    PREFIX /clippie
    BASE src
    FILES src/i18n/nl.json
)
target_include_directories(clippie_core PUBLIC src src/core src/platform)
target_link_libraries(clippie_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::Sql)

if(MSVC)
    target_compile_options(clippie_core PRIVATE /W4)
else()
    target_compile_options(clippie_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Overlay layers and background clipboard access on Linux desktops.
if(UNIX AND NOT APPLE)
    find_package(LayerShellQt REQUIRED)
    find_package(KF6GuiAddons REQUIRED)
    target_link_libraries(clippie_core PUBLIC LayerShellQt::Interface KF6::GuiAddons)
    target_compile_definitions(clippie_core PUBLIC CLIPPIE_LINUX_DESKTOP)
endif()

qt_add_executable(clippie WIN32 src/main.cpp)
target_compile_definitions(clippie PRIVATE CLIPPIE_VERSION="${PROJECT_VERSION}")
target_link_libraries(clippie PRIVATE clippie_core clippie_coreplugin)

enable_testing()
foreach(test core_tests platform_tests bar_ui_tests)
    qt_add_executable(${test} tests/${test}.cpp)
    target_link_libraries(${test} PRIVATE clippie_core clippie_coreplugin Qt6::Test)
    add_test(NAME ${test} COMMAND ${test})
    set_tests_properties(${test} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1")
endforeach()

target_compile_definitions(core_tests PRIVATE CLIPPIE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

install(TARGETS clippie RUNTIME DESTINATION bin)
if(UNIX AND NOT APPLE)
    install(FILES share/clippie.desktop DESTINATION share/applications)
    install(FILES share/clippie.svg DESTINATION share/icons/hicolor/scalable/apps)
endif()
