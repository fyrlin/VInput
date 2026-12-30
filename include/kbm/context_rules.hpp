// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// From facts about the game to the context whose keys apply. No console code, and no guessing
// from pressed keys: an adapter reports what it has read, and what it could not read stays empty.
// docs/CONTEXT-DETECTION.md
#include "kbm/game.hpp"

namespace kbm {

enum class VehicleKind : std::uint8_t { Car, Motorcycle, Bicycle, Boat, Helicopter, Plane, Count };
enum class Seat : std::uint8_t { None, GettingIn, Driver, Passenger, GettingOut };

// Read at one moment, all of it. Empty means unknown, never "no".
struct GameFacts {
    Time time{0};
    std::optional<bool> paused, map_open;  // the map also counts where it is part of the pause menu
    std::optional<bool> in_control;        // false: cutscene, loading, fade, change of character
    std::optional<bool> alive;             // false until the player stands again
    std::optional<bool> phone_open;
    std::optional<std::string> minigame;   // "": none
    std::optional<bool> parachuting;
    std::optional<Seat> seat;
    std::optional<VehicleKind> vehicle;    // only needed in a seat
    // Less than the rules want, for games that tell no more. Only the partial rules use them.
    std::optional<bool> in_vehicle;       // the camera follows a vehicle: neither its kind nor the seat
    std::optional<bool> gameplay_camera;  // false: a menu, the map, loading or a cutscene
    std::optional<bool> ads;
    Facts facts;                           // radio, weapon wheel, gun: these open layers
};

enum class NoContext : std::uint8_t { None, NoFacts, Incomplete, NotInControl, Dead, ChangingSeat, Settling };
std::string_view no_context_id(NoContext why);

struct ContextAnswer {
    std::optional<Context> context;  // empty: a neutral controller
    std::string minigame;
    NoContext why = NoContext::None;
    bool assumed = false;  // the partial rules filled a gap
    bool operator==(const ContextAnswer&) const = default;
};
// What lies in front wins: map, pause, then the game itself. A fact that is needed and
// missing gives no context, even if the rest looks clear.
ContextAnswer context_of(const GameFacts& facts);

// For an adapter that knows only part of it. Where context_of() has an answer or a reason against
// one, that counts. A gap is filled by what is usual: driving a car, no menu, alive. So a menu
// that nobody reports still needs the player's F1, and a boat has the keys of a car.
// It needs to know at least whether the player is in a vehicle, or in a minigame.
ContextAnswer partial_context_of(const GameFacts& facts);
enum class ContextRules : std::uint8_t { Complete, Partial };

class FactSource {
public:
    virtual ~FactSource() = default;
    virtual std::optional<GameFacts> read(Time now) = 0;
};

// A context counts once it has been the answer for `settle`. Until then, and whenever there is
// no answer, there is none: losing a context takes effect at once, gaining one does not.
class AutomaticContext : public GameStateSource {
public:
    static constexpr Time default_settle = std::chrono::milliseconds(50);
    explicit AutomaticContext(FactSource& facts, Time settle = default_settle, ContextRules rules = ContextRules::Complete)
        : facts_(facts), settle_(settle), rules_(rules) {}
    std::optional<GameState> poll(Time now) override;
    [[nodiscard]] NoContext why() const { return why_; }
    // Empty context while settling or without facts.
    [[nodiscard]] const ContextAnswer& answer() const { return given_; }
    // While settling: what it will be, if that stays so. Only for showing something, never for what keys do.
    [[nodiscard]] const ContextAnswer& soon() const { return candidate_; }
    [[nodiscard]] bool assumed() const { return why_ == NoContext::None && candidate_.assumed; }
private:
    FactSource& facts_;
    Time settle_;
    ContextRules rules_;
    ContextAnswer candidate_{{}, {}, NoContext::NoFacts, false};
    ContextAnswer given_{{}, {}, NoContext::NoFacts, false};
    Time since_{0}, seen_{0};
    NoContext why_ = NoContext::NoFacts;
};

}  // namespace kbm
