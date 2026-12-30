// SPDX-License-Identifier: GPL-3.0-only
// Ported to C++ from TrueKeys v0.6.2 (https://github.com/FiveNine/truekeys, commit 4393c80),
// crates/controls/src/meter.rs, by FiveNine and contributors.
// C++ version Copyright (C) 2026 fyrlin. Changed on 2026-12-23:
// see kbm/truekeys/pressure.hpp.
#include "kbm/truekeys/pressure.hpp"
#include <algorithm>
#include <cmath>

namespace kbm::truekeys {
bool Toggle::step(bool key, bool live, Time now, std::int64_t dy) {
    if (!live) { *this = {}; return false; }
    if (key && !down_at_) {
        down_at_ = now;
        moved_ = 0;
        was_latched_ = latched_;
    } else if (key) {
        moved_ += std::abs(dy);
    } else if (down_at_) {
        latched_ = now - *down_at_ < tap && moved_ <= slop && !was_latched_;
        down_at_.reset();
    }
    return key || latched_;
}

void Split::step(const In& in) {
    constexpr double recent_ms = 120;  // how long a movement counts towards its direction
    constexpr double mostly = 2;       // this much more one way: the other way is wobble
    if (in.forced && in.open && !levels_) {
        *this = {};
        levels_ = {0., 0.};
        forced_ = true;
    }
    if (!in.forced && !in.held[0] && !in.held[1] && (forced_ || !in.open)) {
        levels_.reset();
        forced_ = false;
    }
    if (!in.open) { recent_ = {}; run_ = 0; return; }
    const auto dx = static_cast<double>(in.mouse.x), dy = static_cast<double>(in.mouse.y);
    const auto keep = std::clamp(1 - static_cast<double>(in.dt.count()) / 1000 / recent_ms, 0., 1.);
    recent_ = {recent_.x * keep + std::abs(dx), recent_.y * keep + std::abs(dy)};
    if (recent_.x + recent_.y < 0.5) recent_ = {};
    const bool sideways = recent_.x > 0 && recent_.x >= mostly * recent_.y;
    const bool upright = recent_.y > 0 && recent_.y >= mostly * recent_.x;
    if (levels_) {
        auto& [left, right] = *levels_;
        if (!sideways) left = std::clamp(left - dy / in.counts, 0., 1.);
        if (!upright) right = std::clamp(right + dx / in.counts, 0., 1.);
    } else if (in.held[0] && in.held[1] && sideways) {
        run_ = run_ * dx < 0 ? dx : run_ + dx;  // one way only: shaking does not add up
        if (std::abs(run_) >= split_counts) {
            run_ = 0;
            levels_ = {in.shared, in.shared};
        }
    } else {
        run_ = 0;
    }
}

bool Repress::step(double level, Time now) {
    if (level > peak_ && peak_ - low_ < drop) {
        peak_ = low_ = level;  // still going up, or never came down far
    } else if (level < low_) {
        low_ = level;
    } else if (peak_ - low_ >= drop && level - low_ >= turn) {
        until_ = now + pause;
        peak_ = low_ = level;
    }
    return now < until_;
}
}  // namespace kbm::truekeys
