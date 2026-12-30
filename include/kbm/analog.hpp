// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Mouse movement as a controller stick. No game knowledge.
#include "kbm/types.hpp"

namespace kbm {

// The mouse moves a point inside the stick's circle, and it stays there.
class StickPosition {
public:
    Vec2 update(MouseCounts moved, double counts_to_edge);
    [[nodiscard]] Vec2 at() const { return at_; }
    [[nodiscard]] bool empty() const { return at_ == Vec2{}; }
private:
    Vec2 at_;
};

// The speed of the mouse sets the stick, and it returns to the centre when the mouse rests.
// What counts is stick times time: the same movement gives the same total at any frame rate.
// Movement too small for the game to notice is saved up, and sent as a short push of
// `least` once there is enough. How much that is does not depend on the frame rate.
class StickSpeed {
public:
    static constexpr double least = 0.25;
    static constexpr double saved = least * 0.05;  // stick times seconds: one frame at 20 fps
    // Moving this many counts equals the stick at its edge for a quarter of a second.
    Vec2 update(MouseCounts moved, double counts, Time now);
    [[nodiscard]] bool empty() const { return owed_ == Vec2{}; }  // nothing saved up either
private:
    Vec2 owed_;  // stick times seconds
    std::optional<Time> last_;
    bool pushing_ = false;
};

// Turning the wheel as one long pull of a trigger, which ends softly. For a zoom that goes on for
// as long as its trigger is down: a press for each notch would let go of it in between, and lose
// notches when the wheel turns quickly.
class WheelPull {
public:
    static constexpr double notch = 0.09, most = 0.25;  // seconds of a full pull; and what may still wait
    static constexpr double least = 0.35;               // less than this the game may not notice
    // Above 0: the way of the notches above 0. Turning back counts at once.
    double update(std::int64_t notches, Time now);
    [[nodiscard]] bool empty() const { return owed_ == 0; }
private:
    double owed_ = 0;
    std::optional<Time> last_;
};

}  // namespace kbm
