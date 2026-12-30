cmake_minimum_required(VERSION 3.21)
project(clippie VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.9 REQUIRED COMPONENTS Core Gui Network Qml Quick Sql Test)
# Makes the key and certificate of a device; Qt itself uses OpenSSL for the connection.
find_package(OpenSSL 3 REQUIRED)
qt_standard_project_setup(REQUIRES 6.9)

# QML compiled in advance runs only with exactly the Qt it was built with. Ubuntu's package
# has to work with later ones too, so there Qt compiles it at the first start.
option(CLIPPIE_FOR_UBUNTU "Build it for the Ubuntu package" OFF)
if(CLIPPIE_FOR_UBUNTU)
    set(qml_compilation NO_CACHEGEN)
endif()

# Everything but main.cpp, shared by the app and the tests.
qt_add_library(clippie_core STATIC)
qt_add_qml_module(clippie_core
    URI Clippie
    VERSION 1.0
    ${qml_compilation}
    SOURCES
        src/core/bar_controller.h src/core/bar_controller.cpp
        src/core/bar_side.h src/core/bar_side.cpp
        src/core/clip_files.h src/core/clip_files.cpp
        src/core/clip_image.h src/core/clip_image.cpp
        src/core/files_reader.h src/core/files_reader.cpp
        src/core/hex_color.h src/core/hex_color.cpp
        src/core/chord_tracker.h src/core/chord_tracker.cpp
        src/core/history_cipher.h src/core/history_cipher.cpp
        src/core/history_model.h src/core/history_model.cpp
        src/core/history_store.h src/core/history_store.cpp
        src/core/image_previews.h src/core/image_previews.cpp
        src/core/letter_places.h src/core/letter_places.cpp
        src/core/local_files.h src/core/local_files.cpp
        src/core/private_copies.h src/core/private_copies.cpp
        src/core/private_file.h src/core/private_file.cpp
        src/core/received_files.h src/core/received_files.cpp
        src/core/release.h src/core/release.cpp
        src/core/settings.h src/core/settings.cpp
        src/core/shortcut_keys.h src/core/shortcut_keys.cpp
        src/core/theme.h src/core/theme.cpp
        src/core/translator.h src/core/translator.cpp
        src/platform/autostart.h src/platform/autostart.cpp
        src/platform/clipboard_monitor.h src/platform/clipboard_monitor.cpp
        src/platform/clipboard_reader.h src/platform/clipboard_reader.cpp
        src/platform/copy_reader.h src/platform/copy_reader.cpp
        src/platform/firewall.h src/platform/firewall.cpp
        src/platform/history_key.h
        src/platform/overlay_window.h src/platform/overlay_window.cpp
        src/platform/qt_clipboard.h src/platform/qt_clipboard.cpp
        src/platform/quit_signals.h src/platform/quit_signals.cpp
        src/platform/shortcuts.h src/platform/shortcuts.cpp
        src/platform/single_instance.h src/platform/single_instance.cpp
        src/platform/system_clipboard.h
        src/platform/text_paster.h src/platform/text_paster.cpp
        src/platform/this_computer.h src/platform/this_computer.cpp
        src/platform/updater.h src/platform/updater.cpp
        src/sync/device_finder.h src/sync/device_finder.cpp
        src/sync/device_identity.h src/sync/device_identity.cpp
        src/sync/device_kind.h src/sync/device_kind.cpp
        src/sync/device_list.h src/sync/device_list.cpp
        src/sync/device_sync.h src/sync/device_sync.cpp
        src/sync/large_copy_receiver.h src/sync/large_copy_receiver.cpp
        src/sync/large_copy_sender.h src/sync/large_copy_sender.cpp
        src/sync/message_names.h
        src/sync/pairing_code.h src/sync/pairing_code.cpp
        src/sync/peer_connection.h src/sync/peer_connection.cpp
        src/sync/share_picker.h src/sync/share_picker.cpp
    QML_FILES
        src/qml/Main.qml
        src/qml/BarButton.qml
        src/qml/BarQuestion.qml
        src/qml/ButtonRow.qml
        src/qml/ClipCard.qml
        src/qml/CopyCard.qml
        src/qml/CopyDetails.qml
        src/qml/CopyFlight.qml
        src/qml/CopyLetters.qml
        src/qml/CopyPulse.qml
        src/qml/CopyArrival.qml
        src/qml/ChoiceButton.qml
        src/qml/ColorChoice.qml
        src/qml/ColorDropdown.qml
        src/qml/AppearanceSettings.qml
        src/qml/DevicePicture.qml
        src/qml/DeviceRequest.qml
        src/qml/DevicesSection.qml
        src/qml/Dock.qml
        src/qml/FlightPreview.qml
        src/qml/FlightStyles.qml
        src/qml/FlyingLetters.qml
        src/qml/FileSymbol.qml
        src/qml/FirewallQuestion.qml
        src/qml/FriendsDevices.qml
        src/qml/GeneralSettings.qml
        src/qml/HeldKeys.qml
        src/qml/GlidingWheel.qml
        src/qml/HiddenText.qml
        src/qml/HintCard.qml
        src/qml/HistoryView.qml
        src/qml/ImagePreview.qml
        src/qml/KeyCap.qml
        src/qml/KeyHints.qml
        src/qml/KeyPicker.qml
        src/qml/PasteFlight.qml
        src/qml/RemoveDeviceButton.qml
        src/qml/SettingsSection.qml
        src/qml/SettingsTab.qml
        src/qml/SlidingLine.qml
        src/qml/SettingsWindow.qml
        src/qml/ShortcutSettings.qml
        src/qml/SettingSwitch.qml
        src/qml/SettingsText.qml
        src/qml/ShareView.qml
        src/qml/SettingField.qml
        src/qml/Symbol.qml
        src/qml/Tokens.qml
        src/qml/UpdateQuestion.qml
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Clippie
)
qt_add_resources(clippie_core translations
    PREFIX /clippie
    BASE src
    FILES src/i18n/nl.json
)
target_include_directories(clippie_core PUBLIC src src/core src/platform src/sync)
target_link_libraries(clippie_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::Sql OpenSSL::Crypto)

if(MSVC)
    target_compile_options(clippie_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(clippie_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    target_sources(clippie_core PRIVATE
        src/platform/windows_clipboard.h src/platform/windows_clipboard.cpp
        src/platform/windows_history_key.cpp
        src/platform/windows_field.h src/platform/windows_field.cpp
        src/platform/windows_input.h src/platform/windows_input.cpp
        src/platform/windows_paster.h src/platform/windows_paster.cpp
        src/platform/windows_shortcuts.h src/platform/windows_shortcuts.cpp
    )
    target_compile_definitions(clippie_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
    target_link_libraries(clippie_core PUBLIC user32 shell32 crypt32 advapi32 ws2_32 powrprof ole32 oleaut32 shcore)
else()
    target_sources(clippie_core PRIVATE
        src/platform/gnome_colors.h src/platform/gnome_colors.cpp
        src/platform/gnome_paster.h src/platform/gnome_paster.cpp
        src/platform/gnome_shell.h src/platform/gnome_shell.cpp
        src/platform/gnome_shortcuts.h src/platform/gnome_shortcuts.cpp
        src/platform/hyprctl.h src/platform/hyprctl.cpp
        src/platform/hyprland_keys.h src/platform/hyprland_keys.cpp
        src/platform/hyprland_paster.h src/platform/hyprland_paster.cpp
        src/platform/hyprland_shortcuts.h src/platform/hyprland_shortcuts.cpp
        src/platform/linux_history_key.cpp
        src/platform/terminal_names.h src/platform/terminal_names.cpp
    )
    qt_add_resources(clippie_core session_script
        PREFIX /clippie
        BASE src/platform
        FILES src/platform/hyprland_session.lua
    )
endif()

# Overlay layers and background clipboard access on Linux desktops.
if(UNIX AND NOT APPLE)
    find_package(LayerShellQt REQUIRED)
    find_package(KF6GuiAddons REQUIRED)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(KeyboardLibraries REQUIRED IMPORTED_TARGET wayland-client xcb xkbcommon libsecret-1)
    find_package(Qt6 6.9 REQUIRED COMPONENTS DBus)
    target_link_libraries(clippie_core PUBLIC Qt6::DBus LayerShellQt::Interface KF6::GuiAddons PkgConfig::KeyboardLibraries)
    target_compile_definitions(clippie_core PUBLIC CLIPPIE_LINUX_DESKTOP)

    # Reading the clipboard: Wayland's protocol for it as C code, made from its description.
    enable_language(C)
    pkg_check_modules(WaylandScanner REQUIRED wayland-scanner)
    pkg_get_variable(wayland_scanner wayland-scanner wayland_scanner)
    # The tests make a desktop of their own with this.
    pkg_check_modules(WaylandServer REQUIRED IMPORTED_TARGET wayland-server)
    pkg_check_modules(WaylandProtocols REQUIRED wayland-protocols>=1.39)
    pkg_get_variable(wayland_protocols wayland-protocols pkgdatadir)
    set(data_control ${wayland_protocols}/staging/ext-data-control/ext-data-control-v1.xml)
    set(generated ${CMAKE_CURRENT_BINARY_DIR}/wayland)
    file(MAKE_DIRECTORY ${generated})
    add_custom_command(
        OUTPUT ${generated}/ext-data-control-v1-client.h ${generated}/ext-data-control-v1-server.h ${generated}/ext-data-control-v1.c
        COMMAND ${wayland_scanner} client-header ${data_control} ${generated}/ext-data-control-v1-client.h
        COMMAND ${wayland_scanner} server-header ${data_control} ${generated}/ext-data-control-v1-server.h
        COMMAND ${wayland_scanner} private-code ${data_control} ${generated}/ext-data-control-v1.c
        DEPENDS ${data_control}
        VERBATIM
    )
    target_sources(clippie_core PRIVATE
        ${generated}/ext-data-control-v1-client.h ${generated}/ext-data-control-v1.c
        src/platform/wayland_clipboard.h src/platform/wayland_clipboard.cpp
        src/platform/x11_clipboard.h src/platform/x11_clipboard.cpp
    )
    target_include_directories(clippie_core PRIVATE ${generated})
endif()

qt_add_executable(clippie WIN32 src/main.cpp)
target_compile_definitions(clippie PRIVATE CLIPPIE_VERSION="${PROJECT_VERSION}")
target_link_libraries(clippie PRIVATE clippie_core clippie_coreplugin)
if(WIN32)
    target_sources(clippie PRIVATE share/windows/clippie.rc)
endif()

enable_testing()
set(tests core_tests platform_tests bar_ui_tests sync_tests)
if(WIN32)
    list(APPEND tests windows_tests)
else()
    list(APPEND tests linux_tests)
endif()
foreach(test ${tests})
    qt_add_executable(${test} tests/${test}.cpp)
    target_link_libraries(${test} PRIVATE clippie_core clippie_coreplugin Qt6::Test)
    add_test(NAME ${test} COMMAND ${test})
    set_tests_properties(${test} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_FORCE_STDERR_LOGGING=1")
endforeach()
if(UNIX AND NOT APPLE)
    target_link_libraries(linux_tests PRIVATE PkgConfig::WaylandServer)
    target_include_directories(linux_tests PRIVATE ${generated})
endif()
if(NOT WIN32)
    # What the tests of the Android app talk to; bin/android starts them.
    qt_add_executable(sync_peer EXCLUDE_FROM_ALL tests/sync_peer.cpp)
    target_link_libraries(sync_peer PRIVATE clippie_core clippie_coreplugin)
endif()
target_compile_definitions(core_tests PRIVATE CLIPPIE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
if(MSVC)
    target_compile_options(clippie PRIVATE /utf-8)
    foreach(test ${tests})
        target_compile_options(${test} PRIVATE /utf-8)
    endforeach()
endif()
if(WIN32)
    # Presses real keys in real windows, so it needs the desktop for itself.
    set_tests_properties(windows_tests PROPERTIES RUN_SERIAL ON TIMEOUT 120 ENVIRONMENT "QT_FORCE_STDERR_LOGGING=1")
endif()

install(TARGETS clippie RUNTIME DESTINATION bin)
if(WIN32)
    # Everything Clippie needs goes beside it, for the installer to pick up.
    # The tool leaves out Qt's OpenSSL plugin unless told otherwise. Windows' own
    # encryption, which Qt then uses, cannot make the connections between devices.
    qt_generate_deploy_qml_app_script(TARGET clippie OUTPUT_SCRIPT deploy_script NO_TRANSLATIONS
        DEPLOY_TOOL_OPTIONS --force-openssl)
    install(SCRIPT ${deploy_script})
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION bin)
    include(InstallRequiredSystemLibraries)
    # That plugin loads OpenSSL itself by name, at the first connection.
    cmake_path(GET OPENSSL_INCLUDE_DIR PARENT_PATH openssl_folder)
    install(FILES ${openssl_folder}/bin/libcrypto-3-x64.dll ${openssl_folder}/bin/libssl-3-x64.dll DESTINATION bin)
    install(FILES ${openssl_folder}/license.txt DESTINATION licenses RENAME openssl.txt)
    install(DIRECTORY share/windows/licenses/ DESTINATION licenses)
    install(FILES LICENSE DESTINATION licenses RENAME clippie.txt)
    install(FILES LICENSE.omacut DESTINATION licenses RENAME omacut.txt)
    install(FILES NOTICE DESTINATION licenses RENAME notice.txt)
elseif(NOT APPLE)
    install(FILES share/clippie.desktop DESTINATION share/applications)
    # GNOME finds it here, and Clippie turns it on.
    install(DIRECTORY share/gnome/clippie@thermedwolf.github.io DESTINATION share/gnome-shell/extensions)
    install(FILES share/clippie.svg DESTINATION share/icons/hicolor/scalable/apps)

    # The package for Ubuntu, which bin/ubuntu makes.
    if(CLIPPIE_FOR_UBUNTU)
        install(FILES NOTICE DESTINATION share/doc/clippie RENAME copyright)
        install(FILES LICENSE LICENSE.omacut DESTINATION share/doc/clippie)
    endif()
    set(CPACK_GENERATOR DEB)
    set(CPACK_PACKAGE_NAME clippie)
    set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
    set(CPACK_PACKAGE_CONTACT "ThermedWolf <ThermedWolf@users.noreply.github.com>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Clipboard history in a bar at the edge of your screen")
    set(CPACK_PACKAGE_DESCRIPTION "Keeps the text, images and files you copy within reach, and shares them between your devices.")
    set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
    set(CPACK_STRIP_FILES ON)
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_DEBIAN_PACKAGE_SECTION utils)
    set(CPACK_DEBIAN_PACKAGE_HOMEPAGE https://github.com/ThermedWolf/Clippie)
    # It finds the libraries itself, but not what Clippie loads while it runs.
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "libqt6sql6-sqlite, qml6-module-qtquick, qml6-module-qtquick-layouts, qml6-module-qtquick-shapes, qml6-module-qtquick-templates, qml6-module-qtquick-window, qml6-module-qtqml-workerscript, qt6-wayland")
    set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "gnome-shell (>= 50), libglib2.0-bin, pkexec")
    include(CPack)
endif()
