# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.21)
project(kbm_workbench VERSION 1.0.3 LANGUAGES CXX)

option(KBM_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
set(KBM_SANITIZE "" CACHE STRING "Sanitizers for every target, e.g. address,undefined or thread")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
find_package(Threads REQUIRED)

add_library(kbm_options INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(kbm_options INTERFACE
        -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow
        $<$<BOOL:${KBM_WARNINGS_AS_ERRORS}>:-Werror>)
    if(KBM_SANITIZE)
        target_compile_options(kbm_options INTERFACE
            -fsanitize=${KBM_SANITIZE} -fno-sanitize-recover=all -fno-omit-frame-pointer)
        target_link_options(kbm_options INTERFACE -fsanitize=${KBM_SANITIZE})
    endif()
endif()

option(KBM_DESKTOP_APP "Build the desktop test application if SDL3 is available" ON)
option(KBM_UINPUT_TESTS "Test the evdev reader with a virtual device; needs /dev/uinput" OFF)

add_library(kbm_core
    src/analog.cpp src/calibration.cpp src/config.cpp src/config_file.cpp src/devices.cpp src/context_rules.cpp src/game.cpp src/hid.cpp src/input.cpp
    src/json.cpp src/latency.cpp src/layouts.cpp src/output.cpp src/replay.cpp src/settings.cpp src/snapshot.cpp src/types.cpp src/ui.cpp
    src/mnk/look_stick.cpp
    src/native_aim.cpp
    src/aim_meter.cpp
    src/gta6/adapter.cpp src/gta6/camera_hook.cpp src/gta6/more_facts.cpp
    src/gfx/icon_movie.cpp src/gfx/movie_search.cpp src/gfx/search_report.cpp src/gfx/menu_list.cpp src/gfx/menu_rows.cpp src/gfx/menu_snapshot.cpp src/gfx/prompt_keys.cpp src/gfx/key_shapes.cpp src/gfx/settings_tab.cpp
    src/usb/descriptor.cpp src/usb/report.cpp
    src/truekeys/fishing_wheel.cpp src/truekeys/phone_navigation.cpp src/truekeys/pressure.cpp)
target_include_directories(kbm_core PUBLIC include)
target_compile_features(kbm_core PUBLIC cxx_std_20)
target_link_libraries(kbm_core PUBLIC Threads::Threads PRIVATE $<BUILD_INTERFACE:kbm_options>)

add_executable(kbm_probe tools/probe.cpp)
target_link_libraries(kbm_probe PRIVATE kbm_core kbm_options)

add_library(kbm_demo_game STATIC apps/desktop/demo_game.cpp)
target_link_libraries(kbm_demo_game PUBLIC kbm_core PRIVATE kbm_options)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(KBM_LIVE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}" CACHE PATH "Directory containing ui/ and assets/")
    add_library(kbm_server STATIC platform/live/access.cpp platform/live/http.cpp platform/live/server.cpp)
    target_include_directories(kbm_server PUBLIC platform/live)
    target_link_libraries(kbm_server PUBLIC kbm_core PRIVATE kbm_options)
    add_executable(kbm_live tools/live.cpp)
    target_link_libraries(kbm_live PRIVATE kbm_server kbm_options)
    target_compile_definitions(kbm_live PRIVATE KBM_SOURCE_DIR="${KBM_LIVE_ROOT}")
    add_library(kbm_linux STATIC platform/linux/evdev_decoder.cpp platform/linux/evdev_reader.cpp)
    target_include_directories(kbm_linux PUBLIC platform/linux)
    target_link_libraries(kbm_linux PUBLIC kbm_core PRIVATE kbm_options)
    if(KBM_DESKTOP_APP)
        find_package(SDL3 QUIET CONFIG)
        if(SDL3_FOUND)
            add_executable(kbm_desktop apps/desktop/main.cpp)
            target_compile_definitions(kbm_desktop PRIVATE KBM_VERSION="${PROJECT_VERSION}" KBM_SOURCE_DIR="${KBM_LIVE_ROOT}")
            target_link_libraries(kbm_desktop PRIVATE kbm_linux kbm_server kbm_demo_game kbm_options SDL3::SDL3)
        else()
            message(STATUS "SDL3 not found: kbm_desktop will not be built")
        endif()
    endif()
endif()

enable_testing()
set(test_sources tests/analog_test.cpp tests/config_test.cpp tests/consumer_test.cpp tests/device_regression_test.cpp tests/diagnostic_test.cpp tests/game_test.cpp tests/input_test.cpp tests/integration_test.cpp tests/layers_test.cpp tests/look_stick_test.cpp tests/profile_test.cpp
    tests/partial_context_test.cpp tests/measured_aim_test.cpp
    tests/settings_test.cpp tests/thread_test.cpp tests/truekeys_test.cpp tests/ui_test.cpp tests/usbfs_test.cpp)
if(TARGET kbm_linux)
    list(APPEND test_sources tests/evdev_test.cpp tests/live_test.cpp)
endif()
add_executable(kbm_tests tests/main.cpp ${test_sources})
target_link_libraries(kbm_tests PRIVATE kbm_core kbm_demo_game kbm_options)
if(TARGET kbm_linux)
    target_link_libraries(kbm_tests PRIVATE kbm_linux kbm_server)
endif()
if(TARGET kbm_linux AND KBM_UINPUT_TESTS)
    add_executable(kbm_uinput_loopback tests/uinput/loopback.cpp)
    target_link_libraries(kbm_uinput_loopback PRIVATE kbm_linux kbm_options)
    add_test(NAME uinput_loopback COMMAND kbm_uinput_loopback)
    set_tests_properties(uinput_loopback PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30 RUN_SERIAL TRUE)
endif()
target_compile_definitions(kbm_tests PRIVATE KBM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

# The PS5's USB calls, against a simulated kernel.
add_library(kbm_usb_simulated STATIC platform/usb/usbfs.cpp platform/usb/reader.cpp)
target_include_directories(kbm_usb_simulated PUBLIC platform/usb)
target_include_directories(kbm_usb_simulated SYSTEM PUBLIC third_party/control-hub/tests)
target_compile_definitions(kbm_usb_simulated PUBLIC KBM_HOST_TEST)
target_link_libraries(kbm_usb_simulated PUBLIC kbm_core PRIVATE kbm_options)
target_link_libraries(kbm_tests PRIVATE kbm_usb_simulated)

# The diagnostic program with simulated devices. The one for the console: tools/build_console_diag.sh
if(UNIX)
    add_library(kbm_diag_simulation STATIC apps/console/diagnostic.cpp apps/console/simulated_bus.cpp apps/console/pad_test.cpp platform/console/hid_pad.cpp)
    target_include_directories(kbm_diag_simulation PUBLIC apps/console platform/console)
    target_link_libraries(kbm_diag_simulation PUBLIC kbm_usb_simulated PRIVATE kbm_options)
    target_link_libraries(kbm_tests PRIVATE kbm_diag_simulation)
    add_executable(kbm_diag_simulated tools/diag_simulated.cpp)
    target_link_libraries(kbm_diag_simulated PRIVATE kbm_diag_simulation kbm_options)
    target_compile_definitions(kbm_diag_simulated PRIVATE KBM_VERSION="${PROJECT_VERSION}" KBM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_executable(kbm_pad_simulated tools/pad_simulated.cpp)
    target_link_libraries(kbm_pad_simulated PRIVATE kbm_diag_simulation kbm_options)
    target_compile_definitions(kbm_pad_simulated PRIVATE KBM_VERSION="${PROJECT_VERSION}" KBM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
endif()

# These arrive with other branches.
foreach(source tests/page_keys_test.cpp tests/vehicle_regression_test.cpp tests/usb_test.cpp tests/pickup_regression_test.cpp
        tests/prompt_map_test.cpp tests/usb_diagnostic_test.cpp tests/pad_test.cpp tests/arrows_test.cpp tests/context_rules_test.cpp tests/minigame_test.cpp tests/play_test.cpp tests/carried_test.cpp tests/unintended_test.cpp tests/native_aim_test.cpp tests/aim_accuracy_test.cpp tests/gta6_adapter_test.cpp tests/gta6_hook_test.cpp
        tests/report_invariants_test.cpp tests/motion_history_test.cpp tests/scenario_test.cpp tests/icon_movie_test.cpp tests/menu_list_test.cpp tests/menu_rows_test.cpp tests/menu_snapshot_test.cpp tests/prompt_keys_test.cpp tests/settings_tab_test.cpp)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${source})
        list(APPEND test_sources ${source})
        target_sources(kbm_tests PRIVATE ${source})
    endif()
endforeach()

# The code for the game's Settings runs in the tests as it is, at its place in a pretend game.
set(tab_code ${CMAKE_CURRENT_BINARY_DIR}/tab/tab_code.inc)
add_custom_command(OUTPUT ${tab_code}
    COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tools/tab_agent.sh ${CMAKE_CXX_COMPILER} ${CMAKE_LINKER} ${CMAKE_OBJCOPY} ${CMAKE_CURRENT_BINARY_DIR}/tab
    DEPENDS src/gfx/tab_agent.cpp include/kbm/gfx/tab_agent.hpp tools/tab_agent.ld tools/tab_agent.sh)
target_sources(kbm_tests PRIVATE ${tab_code})
target_include_directories(kbm_tests PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/tab)

# Every TEST(name) becomes its own CTest entry and its own process.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${test_sources})
foreach(source IN LISTS test_sources)
    file(STRINGS ${source} declarations REGEX "^TEST\\([a-z0-9_]+\\)")
    foreach(declaration IN LISTS declarations)
        string(REGEX REPLACE "^TEST\\(([a-z0-9_]+)\\).*" "\\1" name "${declaration}")
        add_test(NAME ${name} COMMAND kbm_tests ${name})
        set_tests_properties(${name} PROPERTIES TIMEOUT 150 SKIP_RETURN_CODE 77)  # the longest need 50 s with the thread sanitizer
    endforeach()
endforeach()
if(TARGET kbm_desktop)
    # SDL's offscreen driver has focus but cannot capture a pointer, so nothing may be read.
    # Leak checking is off because SDL itself leaks 128 bytes at exit, even in an empty program.
    add_test(NAME desktop_reads_nothing_without_pointer_capture
        COMMAND kbm_desktop --backend wayland --config ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/default.cfg --self-check)
    set_tests_properties(desktop_reads_nothing_without_pointer_capture PROPERTIES TIMEOUT 30
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen;SDL_RENDER_DRIVER=software;ASAN_OPTIONS=detect_leaks=0"
        PASS_REGULAR_EXPRESSION "window focused: yes\npointer capture: no\ncore receiving input: no")
endif()
add_test(NAME probe_default_config_is_valid COMMAND kbm_probe --check-config ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/default.cfg)

# The UI and the artwork for all default keys are on a branch of their own, so these tests
# exist only once the branches have met.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND AND TARGET kbm_live)
    add_test(NAME live_loopback COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/live/server_test.py $<TARGET_FILE:kbm_live>)
    set_tests_properties(live_loopback PROPERTIES TIMEOUT 60)
endif()
if(Python3_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/ui/web)
    add_test(NAME glyphs_resolve_for_every_default_binding
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_glyphs.py $<TARGET_FILE:kbm_probe>)
endif()

find_program(KBM_NODE node)
foreach(name IN ITEMS replay settings requirements scenarios play_replay)
    set(script ${CMAKE_CURRENT_SOURCE_DIR}/tests/ui/${name}.test.js)
    if(KBM_NODE AND EXISTS ${script})
        add_test(NAME ui_${name} COMMAND ${KBM_NODE} ${script} $<TARGET_FILE:kbm_probe>)
    endif()
endforeach()

# Stress tests and benchmarks have a branch of their own.
foreach(extra IN ITEMS tests/stress bench)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${extra}/CMakeLists.txt)
        add_subdirectory(${extra})
    endif()
endforeach()
