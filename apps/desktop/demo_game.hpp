// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Stands in for a game: decides the context, prompts and radial menu from the actions
// it receives, the way a real game adapter would. No platform code.
#include "kbm/input.hpp"

namespace kbm {

class DemoGame {
public:
    // Call once per frame, with the frame just read.
    void update(Input& input, const Frame& frame, Time now);
    void cycle_context(Input& input, Context current, Time now);
    [[nodiscard]] int wheel_choice() const { return choice_; }  // last confirmed slot, or -1
    static constexpr int radial_slots = 8;
private:
    Context vehicle_ = Context::Vehicle;     // what F enters next
    Context back_to_ = Context::Gameplay;    // where Back leads
    std::optional<Context> prompted_;
    std::uint32_t confirmed_ = 0;
    int choice_ = -1;
    bool gun_out_ = false;  // in a vehicle
    void go(Input& input, Context to, Time now) { input.set_context(to, now); }
};

}  // namespace kbm
