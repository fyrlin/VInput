// SPDX-License-Identifier: GPL-3.0-only
// Ported to C++ from TrueKeys v0.6.2 (https://github.com/FiveNine/truekeys, commit 4393c80),
// crates/controls/src/fishing.rs, by MaximusStalsky and contributors.
// C++ version Copyright (C) 2026 fyrlin. Changed on 2026-12-23:
// see kbm/truekeys/fishing_wheel.hpp.
#include "kbm/truekeys/fishing_wheel.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace kbm::truekeys {
std::optional<Vec2> FishingWheel::update(Time now, std::int64_t notches, bool faster) {
    using std::numbers::pi;
    const auto per_notch = faster ? pi / 2 : pi / 6;
    remaining_ = std::clamp(remaining_ - static_cast<double>(notches) * per_notch, -pi, pi);
    const auto dt = last_tick_ ? std::max(now - *last_tick_, Time{0}) : Time(16'000);
    last_tick_ = now;
    if (remaining_ != 0) {
        const auto limit = std::min(static_cast<double>(dt.count()) / 100'000 * per_notch, pi / 2);
        const auto step = std::clamp(remaining_, -limit, limit);
        angle_ = std::fmod(angle_ + step + 2 * pi, 2 * pi);
        remaining_ -= step;
        last_move_ = now;
    }
    if (!last_move_ || now - *last_move_ >= std::chrono::milliseconds(150)) return {};
    return Vec2{std::cos(angle_), -std::sin(angle_)};
}
}  // namespace kbm::truekeys
