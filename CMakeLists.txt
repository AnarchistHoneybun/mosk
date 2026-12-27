cmake_minimum_required(VERSION 3.25)
project(mosk VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
add_compile_options(-Wall -Wextra)

include(GNUInstallDirs)
find_package(Qt6 6.6 REQUIRED COMPONENTS Core Gui Widgets Quick QuickControls2 DBus Test)
find_package(LayerShellQt REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND REQUIRED IMPORTED_TARGET wayland-client)
pkg_check_modules(EVDEV REQUIRED IMPORTED_TARGET libevdev)
pkg_check_modules(XKBCOMMON REQUIRED IMPORTED_TARGET xkbcommon)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)

# Generates C client bindings for a Wayland protocol and adds them to a target.
function(mosk_wayland_protocol target xml name)
    set(header ${CMAKE_CURRENT_BINARY_DIR}/${name}-client-protocol.h)
    set(code ${CMAKE_CURRENT_BINARY_DIR}/${name}-protocol.c)
    add_custom_command(OUTPUT ${header} DEPENDS ${xml}
        COMMAND ${WAYLAND_SCANNER} client-header ${xml} ${header})
    add_custom_command(OUTPUT ${code} DEPENDS ${xml}
        COMMAND ${WAYLAND_SCANNER} private-code ${xml} ${code})
    target_sources(${target} PRIVATE ${header} ${code})
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
endfunction()

# Layouts and key handling: no window, so the tests can use it directly.
add_library(moskcore STATIC
    src/autostart.cpp src/autostart.h
    src/editor.cpp src/editor.h
    src/keyengine.cpp src/keyengine.h
    src/keymap.cpp src/keymap.h
    src/keysink.cpp src/keysink.h
    src/jsonreader.h
    src/layout.cpp src/layout.h
    src/layoutstore.cpp src/layoutstore.h
    src/theme.cpp src/theme.h
)
target_include_directories(moskcore PUBLIC src)
target_link_libraries(moskcore PUBLIC Qt6::Core Qt6::Gui PRIVATE PkgConfig::EVDEV PkgConfig::XKBCOMMON)

add_executable(mosk
    src/main.cpp
    src/editorapp.cpp src/editorapp.h
    src/keymapwatcher.cpp src/keymapwatcher.h
    src/keyrecorder.cpp src/keyrecorder.h
    src/panel.cpp src/panel.h
    src/pointerdrag.cpp src/pointerdrag.h
    src/service.cpp src/service.h
)
mosk_wayland_protocol(mosk ${CMAKE_SOURCE_DIR}/protocols/relative-pointer-unstable-v1.xml relative-pointer)
target_compile_definitions(mosk PRIVATE MOSK_VERSION="${PROJECT_VERSION}")
target_link_libraries(mosk PRIVATE moskcore Qt6::Widgets Qt6::Quick Qt6::QuickControls2 Qt6::DBus
    LayerShellQt::Interface PkgConfig::WAYLAND)
qt_add_resources(mosk mosk_resources PREFIX / FILES
    qml/Panel.qml qml/Key.qml qml/KeyCap.qml qml/Editor.qml qml/EditorKey.qml qml/KeyDrag.qml
    layouts/arrows.json layouts/player.json layouts/full.json
    themes/dark.json themes/light.json themes/contrast.json themes/clear.json)

install(TARGETS mosk RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/mosk.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/mosk.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES data/70-mosk-uinput.rules DESTINATION lib/udev/rules.d)

enable_testing()
add_executable(test_core tests/test_core.cpp)
target_compile_definitions(test_core PRIVATE LAYOUT_DIR="${CMAKE_SOURCE_DIR}/layouts" THEME_DIR="${CMAKE_SOURCE_DIR}/themes")
target_link_libraries(test_core PRIVATE moskcore Qt6::Test)
add_test(NAME core COMMAND test_core)
add_executable(test_editor tests/test_editor.cpp)
target_compile_definitions(test_editor PRIVATE LAYOUT_DIR="${CMAKE_SOURCE_DIR}/layouts")
target_link_libraries(test_editor PRIVATE moskcore Qt6::Test)
add_test(NAME editor COMMAND test_editor)

# Clicks and types inside the nested KWin that tests/nested.sh starts.
add_executable(fakeinput EXCLUDE_FROM_ALL tests/fakeinput.c)
mosk_wayland_protocol(fakeinput ${CMAKE_SOURCE_DIR}/tests/fake-input.xml fake-input)
target_link_libraries(fakeinput PRIVATE PkgConfig::WAYLAND)
