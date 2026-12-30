// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "kbm/types.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace stick_model {
using kbm::Vec2;
inline constexpr double radians = std::numbers::pi / 180;

// Independent forward model from third_party/gta6-mnk-mod/notes/input_pipeline.md,
// sections 1, 2, 4 and 5 (01.002.001). Default deadzone slider 0, scale 1,
// no outer deadzone, no target assist or edge acceleration. +pitch looks up.
inline Vec2 read_pad(Vec2 pad) {
    const auto decode = [](double axis) {
        const auto byte = std::clamp(std::lround(127.5 * (1 + axis)), 0L, 255L);
        return std::clamp((static_cast<double>(byte) - 127.5) / 127, -1., 1.);
    };
    const double x = decode(pad.x), y = -decode(-pad.y);
    const double length = std::hypot(x, y);
    if (length <= 0.01) return {};
    const double factor = std::min(1., (length - 0.01) / 0.99) / length;
    return {x * factor, y * factor};
}

struct Game {
    bool unpatched;
    Vec2 previous{}, speed{};

    // One game tick. Integrate both angles in degrees.
    Vec2 step(Vec2 pad, bool aiming, double dt) {
        auto v = read_pad(pad);
        const auto norm = std::hypot(v.x, v.y);
        if (unpatched && norm > 0) {
            const auto snap = [norm](double major, double degrees) {
                return std::clamp((1 - std::abs(major) / norm) / (1 - std::cos(degrees * radians)), 0., 1.);
            };
            v = {v.x * snap(v.y, 20), v.y * snap(v.x, 10)};
        }
        const double m = std::min(1., std::hypot(v.x, v.y));
        // Set 1, A. Free aim uses the documented 1.25 power with a 0.6 ceiling.
        const double response = aiming ? 0.6 * std::pow(m, 1.25)
            : m <= 0.9 ? 0.7 * (m / 0.9) * (m / 0.9)
                       : 0.7 + 0.05 * std::sqrt((m - 0.9) * 10);
        if (unpatched) {
            const double last = std::hypot(previous.x, previous.y);
            if (m > 0 && last > 0 && std::hypot(v.x - previous.x, v.y - previous.y) > std::min(2., 13.5 * dt)
                && v.x * previous.x + v.y * previous.y < -0.1 * m * last) {
                speed.x *= 1 - std::abs(v.x) / m;
                speed.y *= 1 - std::abs(v.y) / m;
            }
            speed.x += std::clamp(response - speed.x, -9 * dt, 8.4 * dt);
            speed.y += std::clamp(response - speed.y, -9 * dt, 8.4 * dt);
        } else {
            speed = {response, response};
        }
        previous = v;
        return {dt * speed.x * v.x * 1.65 * (aiming ? 216 : 170),
                dt * speed.y * v.y * 1.65 * (aiming ? 138 : 108)};
    }
};
}  // namespace stick_model
