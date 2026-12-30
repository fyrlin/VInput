// SPDX-License-Identifier: GPL-3.0-only
// Ported to C++ from TrueKeys v0.6.2 (https://github.com/FiveNine/truekeys, commit 4393c80),
// crates/controls/src/phone_navigation.rs, by MaximusStalsky and contributors.
// C++ version Copyright (C) 2026 fyrlin. Changed on 2026-12-23:
// - directions instead of Windows key numbers, and Time instead of milliseconds;
// - reports the start of each step once, and when to call again. The caller holds the
//   direction for `pulse`; upstream is asked every frame instead;
// - a step takes at least one count, because our sensitivity goes further up.
#pragma once
#include "kbm/types.hpp"

namespace kbm::truekeys {

// Turns mouse movement into single steps up, down, left or right.
class PhoneNavigation {
public:
    enum class Step : std::uint8_t { Up, Down, Left, Right };
    static constexpr double distance = 36;  // counts for one step at sensitivity 1
    static constexpr Time pulse = std::chrono::milliseconds(65), repeat = std::chrono::milliseconds(120);

    std::optional<Step> update(Time now, MouseCounts delta, double sensitivity);
    // While selecting or scrolling, so that a small movement does not change the choice.
    void clear() { motion_ = {}; last_motion_.reset(); }
    // When update() with no movement would make a step that had to wait.
    [[nodiscard]] std::optional<Time> due(double sensitivity) const;
private:
    [[nodiscard]] std::optional<Step> direction(double sensitivity) const;
    MouseCounts motion_;
    std::optional<Time> last_motion_;
    Time next_step_{0};
};

}  // namespace kbm::truekeys
