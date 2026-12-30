// SPDX-License-Identifier: GPL-3.0-only
// Ported to C++ from TrueKeys v0.6.2 (https://github.com/FiveNine/truekeys, commit 4393c80),
// crates/controls/src/fishing.rs, by MaximusStalsky and contributors.
// C++ version Copyright (C) 2026 fyrlin. Changed on 2026-12-23:
// - doubles and Time, whole notches, y up instead of down;
// - upstream turns at most 0.45 rad per frame, which reels slower below 35 frames a second.
//   Here the speed is the same at every frame rate, and one call turns at most a quarter;
// - without FishingPhase, which knows the game's actions.
#pragma once
#include "kbm/types.hpp"

namespace kbm::truekeys {

// Turns a stick round and round from the mouse wheel. Wheel down reels in.
class FishingWheel {
public:
    // Each notch is a twelfth of a turn, or a quarter if `faster`, spread over 100 ms. At most
    // half a turn waits. Empty: leave the stick alone; it returns to neutral 150 ms after the
    // last movement, and the angle is kept.
    std::optional<Vec2> update(Time now, std::int64_t notches, bool faster);
private:
    double angle_ = 0, remaining_ = 0;
    std::optional<Time> last_tick_, last_move_;
};

}  // namespace kbm::truekeys
