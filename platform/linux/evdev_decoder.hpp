// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Turns raw kernel input events into DeviceHub calls. No file access, so it is
// tested with made-up events.
#include "kbm/devices.hpp"
#include <linux/input.h>
#include <optional>
#include <vector>

namespace kbm::evdev {

std::optional<Key> key_from_code(unsigned code);
Time event_time(const input_event& e);

class Decoder {
public:
    Decoder(DeviceHub::Id id, bool high_resolution_wheel) : id_(id), hires_(high_resolution_wheel) {}
    struct Result {
        bool report = false;  // a complete report was delivered
        bool motion = false;  // it moved the mouse
        bool resync = false;  // the kernel dropped events: re-read the key state now
    };
    // Changes are applied together at the end of each kernel report.
    Result feed(const input_event& e, DeviceHub& hub);
private:
    struct Change { Key key; bool down; };
    DeviceHub::Id id_;
    bool hires_, dropped_ = false;
    std::vector<Change> keys_;
    MouseCounts motion_;
    double wheel_ = 0;
    void clear() { keys_.clear(); motion_ = {}; wheel_ = 0; }
};

}  // namespace kbm::evdev
