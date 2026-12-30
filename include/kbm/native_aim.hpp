// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Mouse movement for a game whose camera takes angles directly. Without settings it passes
// through unchanged: no dead zone, no curve, no limit. Knows nothing about any game.
#include "kbm/config.hpp"

namespace kbm {

// Whether an adapter can turn the camera at all. Found out by the adapter, never assumed.
enum class AimStatus : std::uint8_t { Unavailable, Available, Failed };
std::string_view aim_status_id(AimStatus status);

// Which way mouse movement goes in this frame. Never both.
enum class AimRoute : std::uint8_t { None, Stick, Native };
std::string_view aim_route_id(AimRoute route);

// Whether the game takes what an adapter gives it. Sending something proves nothing.
enum class AimDelivery : std::uint8_t {
    NoInterface,  // nothing in the game could take it
    Unknown,      // the adapter cannot tell
    No, Yes,      // seen in the game
};
std::string_view aim_delivery_id(AimDelivery delivery);

class NativeAimFilter {
public:
    // `look`: the turn since the last call; `moved`: the counts behind it; `now` never goes back.
    // Smoothing delays movement but loses none: what is left arrives in later calls.
    Angles update(Angles look, MouseCounts moved, Time now, const NativeAimSettings& settings);
    void reset() { *this = {}; }
    [[nodiscard]] bool empty() const { return waiting_ == Angles{}; }
    static constexpr double most_gain = 4;
private:
    Angles waiting_;
    double tail_ms_ = 0;  // time constant for movement already waiting
    std::optional<Time> last_;
};

}  // namespace kbm
