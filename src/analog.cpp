// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/analog.hpp"
#include <algorithm>
#include <cmath>

namespace kbm {
Vec2 StickPosition::update(MouseCounts moved, double counts_to_edge) {
    at_.x += static_cast<double>(moved.x) / counts_to_edge;
    at_.y -= static_cast<double>(moved.y) / counts_to_edge;
    if (const auto length = std::hypot(at_.x, at_.y); length > 1) at_ = {at_.x / length, at_.y / length};
    return at_;
}
Vec2 StickSpeed::update(MouseCounts moved, double counts, Time now) {
    constexpr double push = 0.25;  // seconds
    constexpr double most = 0.1;   // seconds; what a flick may keep the stick busy after it
    const auto dt = last_ ? std::clamp(static_cast<double>((now - *last_).count()) / 1e6, 0., 0.1) : 0.;
    last_ = now;
    owed_ = {owed_.x + static_cast<double>(moved.x) / counts * push, owed_.y - static_cast<double>(moved.y) / counts * push};
    const auto length = std::hypot(owed_.x, owed_.y);
    pushing_ = length >= least * dt && (pushing_ || length >= saved);
    if (!pushing_ || dt == 0) return {};
    const Vec2 way{owed_.x / length, owed_.y / length};
    const auto out = std::clamp((length - saved) / dt, least, 1.);  // the last bit goes slowly
    const auto left = std::min(length - out * dt, most);
    owed_ = {way.x * left, way.y * left};
    return {way.x * out, way.y * out};
}
double WheelPull::update(std::int64_t notches, Time now) {
    if (last_ && now - *last_ >= std::chrono::milliseconds(100)) owed_ = 0;  // nobody asked for so long: it is over
    constexpr double soft = 0.12;  // seconds: with less than this left it slows down
    const auto dt = last_ ? std::clamp(static_cast<double>((now - *last_).count()) / 1e6, 0., 0.1) : 0.;
    last_ = now;
    // What the last value has done since then.
    const auto level = [&] { return std::clamp(std::abs(owed_) / soft, least, 1.); };
    if (owed_ != 0) {
        const auto left = std::abs(owed_) - level() * dt;
        owed_ = left > 1e-9 ? std::copysign(left, owed_) : 0;
    }
    if (notches != 0) {
        const auto way = static_cast<double>(notches);
        if (owed_ * way < 0) owed_ = 0;
        owed_ = std::clamp(owed_ + way * notch, -most, most);
    }
    return owed_ == 0 ? 0 : std::copysign(level(), owed_);
}
}  // namespace kbm
