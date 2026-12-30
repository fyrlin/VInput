// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Timestamped input recordings, and consumers that read them at a fixed frame rate.
// Format: docs/REPLAY-FORMAT.md
#include "kbm/input.hpp"
#include <functional>
#include <string>
#include <vector>

namespace kbm {

struct ReplayEvent {
    Time time{0};
    int line = 0;
    bool frame = false;                // an explicit "frame" marker
    std::function<void(Input&)> apply; // empty for markers
};
struct ReplayResult {
    std::vector<ReplayEvent> events;
    std::string error;  // empty on success; otherwise includes the line number
};
ReplayResult parse_replay(std::string_view text);

// Applies events in time order and reads one frame every 1/fps seconds, until a frame
// has seen the last event. Frame markers are ignored. fps must be positive.
std::vector<Frame> run_at_fps(Input& input, const std::vector<ReplayEvent>& events, int fps,
                              const std::function<void(Time, const Frame&)>& on_frame = {});

}  // namespace kbm
