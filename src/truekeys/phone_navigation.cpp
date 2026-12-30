// SPDX-License-Identifier: GPL-3.0-only
// Ported to C++ from TrueKeys v0.6.2 (https://github.com/FiveNine/truekeys, commit 4393c80),
// crates/controls/src/phone_navigation.rs, by MaximusStalsky and contributors.
// C++ version Copyright (C) 2026 fyrlin. Changed on 2026-12-23:
// see kbm/truekeys/phone_navigation.hpp.
#include "kbm/truekeys/phone_navigation.hpp"
#include <algorithm>
#include <cmath>

namespace kbm::truekeys {
namespace {
std::int64_t counts_per_step(double sensitivity) {
    return std::max<std::int64_t>(1, static_cast<std::int64_t>(PhoneNavigation::distance / std::max(sensitivity, 0.05) + 0.5));
}
}  // namespace

std::optional<PhoneNavigation::Step> PhoneNavigation::direction(double sensitivity) const {
    const auto need = counts_per_step(sensitivity);
    const auto x = std::abs(motion_.x), y = std::abs(motion_.y);
    if (x >= need && x >= y) return motion_.x < 0 ? Step::Left : Step::Right;
    if (y >= need) return motion_.y < 0 ? Step::Up : Step::Down;
    return {};
}
std::optional<Time> PhoneNavigation::due(double sensitivity) const {
    if (!direction(sensitivity) || !last_motion_ || next_step_ - *last_motion_ >= repeat) return {};
    return next_step_;
}
std::optional<PhoneNavigation::Step> PhoneNavigation::update(Time now, MouseCounts delta, double sensitivity) {
    if (last_motion_ && now - *last_motion_ >= repeat) motion_ = {};
    if (delta != MouseCounts{}) {
        last_motion_ = now;
        const auto limit = counts_per_step(sensitivity) * 4;
        motion_ = {std::clamp(motion_.x + delta.x, -limit, limit), std::clamp(motion_.y + delta.y, -limit, limit)};
    }
    if (now < next_step_) return {};
    const auto step = direction(sensitivity);
    if (step) {
        motion_ = {};
        next_step_ = now + repeat;
    }
    return step;
}
}  // namespace kbm::truekeys
