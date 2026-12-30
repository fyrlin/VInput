// SPDX-License-Identifier: GPL-3.0-only
// Ported to C++ from TrueKeys v0.6.2 (https://github.com/FiveNine/truekeys, commit 4393c80),
// crates/controls/src/meter.rs, by FiveNine and contributors.
// C++ version Copyright (C) 2026 fyrlin. Changed on 2026-12-23:
// - doubles and Time instead of f32 and milliseconds;
// - Toggle, Split and Repress only: no drawing, no game actions;
// - the caller says whether the triggers must be split; upstream reads that from the game.
#pragma once
#include "kbm/types.hpp"

namespace kbm::truekeys {

// The pressure key: tap to open or close the meter, or hold to adjust while held.
class Toggle {
public:
    static constexpr Time tap = std::chrono::milliseconds(300);
    static constexpr std::int64_t slop = 40;  // counts a press may move and still be a tap
    // `live`: in the game, focused. `dy`: counts since the last call. Returns whether the
    // meter is open, that is, has the mouse.
    bool step(bool key, bool live, Time now, std::int64_t dy);
private:
    std::optional<Time> down_at_;
    std::int64_t moved_ = 0;
    bool latched_ = false, was_latched_ = false;
};

// Each trigger at its own level, for what reads the two separately. `forced` splits an open
// meter at once, from empty. Otherwise, with both triggers held, moving clearly sideways splits
// them; up and down then sets the left one, sideways the right one. Up and down alone never
// splits. It lasts until the meter is closed and both triggers are let go.
class Split {
public:
    static constexpr double split_counts = 80;  // sideways, in one go
    struct In {
        bool open = false, forced = false;
        std::array<bool, 2> held{};  // left and right trigger
        MouseCounts mouse;           // since the last call, + right, + down
        double shared = 1;           // the level while not split
        double counts = 500;         // from empty to full
        Time dt{0};                  // since the last call
    };
    void step(const In& in);
    [[nodiscard]] const std::optional<std::array<double, 2>>& levels() const { return levels_; }
private:
    std::optional<std::array<double, 2>> levels_;
    bool forced_ = false;
    Vec2 recent_;
    double run_ = 0;
};

// The bottom of a repetition: the level came clearly down and then turned up. There the
// triggers are let go for a moment, so that the way up is a new press.
class Repress {
public:
    static constexpr double drop = 0.15, turn = 0.04;
    static constexpr Time pause = std::chrono::milliseconds(120);
    // Returns whether the triggers are let go right now.
    bool step(double level, Time now);
private:
    double peak_ = 1, low_ = 1;
    Time until_{0};
};

}  // namespace kbm::truekeys
