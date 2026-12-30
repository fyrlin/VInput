// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/native_aim.hpp"
#include <algorithm>
#include <cmath>

namespace kbm {
std::string_view aim_status_id(AimStatus status) {
    switch (status) {
        case AimStatus::Unavailable: return "unavailable";
        case AimStatus::Available: return "available";
        case AimStatus::Failed: return "failed";
    }
    return "unavailable";
}
std::string_view aim_route_id(AimRoute route) {
    switch (route) {
        case AimRoute::None: return "none";
        case AimRoute::Stick: return "stick";
        case AimRoute::Native: return "native";
    }
    return "none";
}

std::string_view aim_delivery_id(AimDelivery delivery) {
    switch (delivery) {
        case AimDelivery::NoInterface: return "no_interface";
        case AimDelivery::Unknown: return "unknown";
        case AimDelivery::No: return "no";
        case AimDelivery::Yes: return "yes";
    }
    return "unknown";
}

Angles NativeAimFilter::update(Angles look, MouseCounts moved, Time now, const NativeAimSettings& settings) {
    using Seconds = std::chrono::duration<double>;
    const auto passed = last_ ? std::max(Seconds(now - *last_).count(), 0.) : 0.;
    last_ = now;
    if (settings.acceleration > 0 && passed > 0) {
        const auto speed = std::hypot(static_cast<double>(moved.x), static_cast<double>(moved.y)) / passed;
        const auto gain = std::min(1 + settings.acceleration * speed / 1000, most_gain);
        look = {look.yaw * gain, look.pitch * gain};
    }
    // Turning smoothing off makes new movement immediate. Let a pending turn
    // finish at its previous rate so it cannot jump to the end in one frame.
    if (settings.smoothing_ms > 0) {
        tail_ms_ = settings.smoothing_ms;
        waiting_ = {waiting_.yaw + look.yaw, waiting_.pitch + look.pitch};
        look = {};
    } else if (empty()) {
        return look;  // exactly
    }
    const auto part = 1 - std::exp(-passed * 1000 / tail_ms_);
    Angles out{waiting_.yaw * part, waiting_.pitch * part};
    constexpr double nothing = 1e-7;  // radians: far below a pixel, so that it ends
    if (std::hypot(waiting_.yaw, waiting_.pitch) < nothing) out = waiting_;
    waiting_ = {waiting_.yaw - out.yaw, waiting_.pitch - out.pitch};
    return {look.yaw + out.yaw, look.pitch + out.pitch};
}
}  // namespace kbm
