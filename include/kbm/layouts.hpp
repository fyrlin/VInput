// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The controller buttons we believe GTA VI uses by default on PS5, and how sure we are.
// The sources are in data/prompt-map.json, which tools/check_prompt_map.py compares with this.
#include "kbm/game.hpp"
#include <span>

namespace kbm {
enum class Evidence : std::uint8_t {
    OwnerVerified,  // the owner tried exactly this, on our build of the game
    OwnerReported,  // the owner says so, without a recorded test
    Researched,     // published by others; not tried on our build
    Assumed,        // carried over from something similar
    Unknown
};
std::string_view evidence_id(Evidence evidence);

struct CandidateButton {
    Context context;
    std::optional<Layer> layer;  // only while it is open
    Action action;
    PadOutputs buttons;
    Evidence evidence;
};
std::span<const CandidateButton> candidate_buttons();
// All of the above as a layout. What it does not list has no button: its key does nothing.
PadLayout candidate_layout();

std::string_view pad_output_id(PadOutput output);
std::string pad_outputs_text(const PadOutputs& outputs);  // "L3+R3"
}  // namespace kbm
