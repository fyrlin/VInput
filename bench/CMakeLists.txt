# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(kbm_bench EXCLUDE_FROM_ALL main.cpp allocations.cpp)
target_link_libraries(kbm_bench PRIVATE kbm_core kbm_options)

if(TARGET kbm_linux AND TARGET kbm_usb_simulated)
    add_executable(kbm_usb_bench EXCLUDE_FROM_ALL usb.cpp allocations.cpp)
    target_link_libraries(kbm_usb_bench PRIVATE kbm_linux kbm_core kbm_options)
endif()

add_executable(kbm_link_bench EXCLUDE_FROM_ALL link.cpp)
target_link_libraries(kbm_link_bench PRIVATE kbm_core kbm_options)
