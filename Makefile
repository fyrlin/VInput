# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
# Dependency-free build of the core and its tests. Supports make -j.
# The desktop application needs CMake and SDL3.
CXX ?= c++
CPPFLAGS += -Iinclude -Iplatform/usb -Iapps/console -Iplatform/console -isystem third_party/control-hub/tests -DKBM_HOST_TEST -DKBM_SOURCE_DIR='"$(CURDIR)"'
CXXFLAGS += -std=c++20 -Wall -Wextra -Wpedantic -O2 -pthread
CORE := $(patsubst %.cpp,build/%.o,$(wildcard src/*.cpp src/usb/*.cpp src/truekeys/*.cpp src/mnk/*.cpp src/gta6/*.cpp) apps/desktop/demo_game.cpp)
TEST_SOURCES := $(wildcard tests/*.cpp platform/usb/*.cpp) apps/console/diagnostic.cpp apps/console/simulated_bus.cpp apps/console/pad_test.cpp platform/console/hid_pad.cpp
ifeq ($(shell uname -s),Linux)
LIVE := $(patsubst %.cpp,build/%.o,$(wildcard platform/live/*.cpp))
CPPFLAGS += -Iplatform/live
LIVE_TARGET := build/kbm_live
TEST_SOURCES += platform/linux/evdev_decoder.cpp platform/linux/evdev_reader.cpp
else
TEST_SOURCES := $(filter-out tests/evdev_test.cpp tests/live_test.cpp,$(TEST_SOURCES))
endif
TESTS := $(patsubst %.cpp,build/%.o,$(TEST_SOURCES))
PROBE := build/tools/probe.o
.PHONY: all test clean
all: build/kbm_probe build/kbm_tests $(LIVE_TARGET)
build/kbm_live: $(CORE) $(LIVE) build/tools/live.o
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ -o $@
build/kbm_probe: $(CORE) $(PROBE)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ -o $@
build/kbm_tests: $(CORE) $(LIVE) $(TESTS)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ -o $@
build/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
test: build/kbm_tests
	./build/kbm_tests
clean:
	$(RM) -r build
-include $(LIVE:.o=.d) build/tools/live.d $(CORE:.o=.d) $(TESTS:.o=.d) $(PROBE:.o=.d)
