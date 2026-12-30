// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// GTA VI, PPSA38500 01.002.001: what the player sits in, and whether a parachute is open. It only reads, and it adds to what
// adapter.hpp knows without touching it. docs/CONTEXT-DETECTION.md
//
// That the camera's director has the vehicle at 0x298 is from PS5-Control-Hub v0.27 (ba8ac62), GPL-3.0-or-later. The kinds, and
// the names of the controls, are from our own look at the game's code.
#include "kbm/context_rules.hpp"
#include "kbm/gta6/process.hpp"
#include <array>
#include <string_view>

namespace kbm::gta6 {
// The numbers the game gives its vehicles.
enum class Kind : std::uint8_t { Car, Plane, Motorcycle, Drawn, Other, Helicopter, Airship, Quad, Bicycle, Boat, Boat2, Boat3, Ground, Ground2, Wheelchair, Count };
// Whose keys count. The game has one page of its controls for all that drives on land or water, one for all that flies, and one for
// bicycles; ours are the same, but two wheels with an engine are apart from cars. So a boat has the keys of a car, and a helicopter those of a plane.
constexpr VehicleKind keys_for(Kind kind) {
    switch (kind) {
        case Kind::Motorcycle: case Kind::Quad: return VehicleKind::Motorcycle;
        case Kind::Bicycle: return VehicleKind::Bicycle;
        case Kind::Plane: case Kind::Helicopter: case Kind::Airship: return VehicleKind::Plane;
        default: return VehicleKind::Car;
    }
}

class MoreFacts : public FactSource {
public:
    MoreFacts(FactSource& facts, GameProcess& game) : from_(facts), game_(game) {}
    std::optional<GameFacts> read(Time now) override;
    // JSON fields for the log, when they are others than the last time: the kind of vehicle, and which of some controls the game
    // listens to. From the latter one can learn what tells swimming. Empty: nothing new.
    std::string news(Time now);
    [[nodiscard]] std::optional<Kind> kind() const { return kind_; }

    static constexpr Time look_every = std::chrono::milliseconds(50), look_again = std::chrono::seconds(10), tell_every = std::chrono::milliseconds(250);
    // Names of the game's controls, as in "INPUT_JUMP".
    static constexpr std::array<std::string_view, 24> names{
        "JUMP", "PARACHUTE_TURN_LR", "PARACHUTE_DEPLOY", "PARACHUTE_DETACH", "PARACHUTE_PITCH_UD", "DIVE", "DIVE_ASCEND", "SPRINT", "MOVE_LR", "ENTER", "ATTACK", "AIM",
        "DUCK", "COVER", "RELOAD", "VEH_ACCELERATE", "VEH_CAR_ACCELERATE", "VEH_BOAT_ACCELERATE", "VEH_PUSHBIKE_PEDAL", "VEH_PLANE_THROTTLE_UP", "VEH_FLY_THROTTLE_UP",
        "VEH_HELI_AIM", "VEH_SUB_ASCEND", "VEH_DRAFT_ACCELERATE"};
private:
    void look_at_vehicle(const Identity& run);
    void look_at_controls(const Identity& run, Time now);
    [[nodiscard]] std::optional<bool> on(std::size_t control) const { return at_[control] ? std::optional(on_[control]) : std::nullopt; }
    template <class T> bool get(const Identity& run, std::uint64_t address, T& into) { return game_.read(run, address, std::as_writable_bytes(std::span(&into, 1))); }
    FactSource& from_;
    GameProcess& game_;
    std::optional<Identity> run_;
    Time seen_{-1};                  // the time of the facts that were added to last
    std::optional<Kind> kind_;
    std::array<std::optional<std::uint32_t>, names.size()> at_{};  // their places in the game's table
    std::array<bool, names.size()> on_{};
    std::size_t next_ = 0;           // the last one of those for the log that was looked at
    std::uint32_t searched_ = 0;     // up to here; the table is long, so it is looked through in parts
    bool all_searched_ = false;
    std::optional<Time> begun_, looked_, vehicle_at_, told_at_;
    std::string told_;
};
}  // namespace kbm::gta6
