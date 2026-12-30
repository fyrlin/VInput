// SPDX-License-Identifier: GPL-3.0-only
// Ported to C++ from gta6-mnk-mod (https://github.com/PhialsBasement/gta6-mnk-mod, commit
// 018011c), mouse-pad/look_model.py and look_sender.py, by PhialsBasement.
// C++ version Copyright (C) 2026 fyrlin. Changed on 2026-12-25:
// - all speeds, the deadzone and the curves come from settings;
// - for a game that is not patched: undoes its axis snapping, and allows for the time its
//   turn speed needs to grow (formulas from their notes/input_pipeline.md);
// - movement faster than the stick can turn may finish shortly after, instead of being lost;
// - no look scale, because that needs a patch.
#pragma once
#include "kbm/config.hpp"
#include <deque>

namespace kbm::mnk {

// How the game answers the stick, as a part of its fastest turn. x right, y up.
class LookResponse {
public:
    LookResponse(const StickAimSettings& settings, bool aiming);
    // The turn for what the game reads from the stick, and the stick for a turn. A turn
    // faster than possible gives the stick at its edge.
    [[nodiscard]] Vec2 turn(Vec2 stick) const;
    [[nodiscard]] Vec2 stick(Vec2 turn) const;
    [[nodiscard]] double curve(double pushed) const;   // both 0..1; rising
    [[nodiscard]] double weight(double pushed) const;  // of the game's own magnitude, 0..1
    [[nodiscard]] double weight_at_edge() const { return edge_; }
private:
    [[nodiscard]] double unbend(double turn) const;  // the inverse of curve()
    double deadzone_, exponent_, edge_;
    bool measured_, aiming_, snaps_;
};

// Mouse movement in, right stick out, so that the camera turns as far as the mouse says.
// The game reads the stick once per frame, at a moment we do not know. So the stick shows the
// average over one frame of the game: whenever it looks, it gets the movement of one frame.
class LookStick {
public:
    // `moved`: radians since the last call, pitch up. The result converts to the stick's
    // bytes without rounding (see stick_byte).
    Vec2 update(Angles moved, bool aiming, const StickAimSettings& settings, Time now);
    [[nodiscard]] bool empty() const { return points_.empty(); }
private:
    struct Point { Time time; Vec2 total; };  // how far it should have turned by then
    std::deque<Point> points_;
    std::optional<Time> last_;
    Vec2 total_;
    Vec2 wanted_;        // parts of the fastest turn, over the time until the next call
    double ramp_ = 0;    // how far the game's turn speed has grown
    std::uint64_t random_ = 0x9e3779b97f4a7c15;
    double chance();
};

}  // namespace kbm::mnk
