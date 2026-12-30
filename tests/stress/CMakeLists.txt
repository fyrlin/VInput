# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(kbm_stress main.cpp scenarios.cpp)
target_link_libraries(kbm_stress PRIVATE kbm_core kbm_options)

foreach(suite IN ITEMS buttons devices mixed rate shared limits)
    add_test(NAME stress_${suite} COMMAND kbm_stress --quick --suite ${suite})
    set_tests_properties(stress_${suite} PROPERTIES TIMEOUT 60 LABELS stress)
endforeach()

if(Python3_FOUND AND TARGET kbm_live)
    add_test(NAME pickup_live_settings
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/pickup_live.py $<TARGET_FILE:kbm_live>)
    set_tests_properties(pickup_live_settings PROPERTIES TIMEOUT 30)
endif()

if(TARGET kbm_usb_simulated)
    add_executable(kbm_usb_stress usb.cpp)
    target_link_libraries(kbm_usb_stress PRIVATE kbm_usb_simulated kbm_options)
    add_test(NAME stress_usb COMMAND kbm_usb_stress 800 1000)
    set_tests_properties(stress_usb PROPERTIES TIMEOUT 60 LABELS stress)
endif()

add_executable(kbm_stick_reads stick.cpp)
target_link_libraries(kbm_stick_reads PRIVATE kbm_core kbm_options)
add_test(NAME simulated_stick_reads COMMAND kbm_stick_reads)
set_tests_properties(simulated_stick_reads PROPERTIES TIMEOUT 60 LABELS stress)
add_test(NAME simulated_stick_exact_window COMMAND kbm_stick_reads --exact)
set_tests_properties(simulated_stick_exact_window PROPERTIES TIMEOUT 60 LABELS stress)
