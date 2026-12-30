// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/context_rules.hpp"

namespace kbm {
std::string_view no_context_id(NoContext why) {
    switch (why) {
        case NoContext::None: return "none";
        case NoContext::NoFacts: return "no_facts";
        case NoContext::Incomplete: return "incomplete";
        case NoContext::NotInControl: return "not_in_control";
        case NoContext::Dead: return "dead";
        case NoContext::ChangingSeat: return "changing_seat";
        case NoContext::Settling: return "settling";
    }
    return "none";
}

ContextAnswer context_of(const GameFacts& f) {
    const auto none = [](NoContext why) { return ContextAnswer{{}, {}, why, false}; };
    const auto in = [](Context c) { return ContextAnswer{c, {}, NoContext::None, false}; };
    // Menus come first: they can be open during a cutscene, and after death.
    if (!f.map_open || !f.paused) return none(NoContext::Incomplete);
    if (*f.map_open) return in(Context::Map);
    if (*f.paused) return in(Context::Menu);
    if (!f.in_control || !f.alive) return none(NoContext::Incomplete);
    if (!*f.alive) return none(NoContext::Dead);
    if (!*f.in_control) return none(NoContext::NotInControl);
    if (!f.minigame || !f.seat || !f.parachuting || !f.phone_open) return none(NoContext::Incomplete);
    if (!f.minigame->empty()) return {Context::Minigame, *f.minigame, NoContext::None, false};
    if (*f.parachuting) return in(Context::Parachute);
    switch (*f.seat) {
        case Seat::GettingIn:
        case Seat::GettingOut: return none(NoContext::ChangingSeat);
        case Seat::Driver:  // also with the phone in hand: the car must stay under control
            if (!f.vehicle) return none(NoContext::Incomplete);
            switch (*f.vehicle) {
                case VehicleKind::Car: return in(Context::Vehicle);
                case VehicleKind::Motorcycle: return in(Context::Motorcycle);
                case VehicleKind::Bicycle: return in(Context::Bicycle);
                case VehicleKind::Boat: return in(Context::Boat);
                case VehicleKind::Helicopter: return in(Context::Helicopter);
                case VehicleKind::Plane: return in(Context::Plane);
                case VehicleKind::Count: break;
            }
            return none(NoContext::Incomplete);
        case Seat::Passenger: return in(*f.phone_open ? Context::Phone : Context::Passenger);
        case Seat::None: return in(*f.phone_open ? Context::Phone : Context::Gameplay);
    }
    return none(NoContext::Incomplete);
}

ContextAnswer partial_context_of(const GameFacts& facts) {
    const auto complete = context_of(facts);
    if (complete.why != NoContext::Incomplete) return complete;
    auto f = facts;
    if (!f.paused && f.gameplay_camera == false) f.paused = true;
    if (!f.seat && f.in_vehicle) {
        f.seat = *f.in_vehicle ? Seat::Driver : Seat::None;
        if (!f.vehicle) f.vehicle = VehicleKind::Car;
    }
    // Lockpicking stands or sits: known without the seat.
    if (!f.seat && f.minigame && !f.minigame->empty()) f.seat = Seat::None;
    if (f.seat == Seat::Driver && !f.vehicle) f.vehicle = VehicleKind::Car;
    for (auto* no : {&f.paused, &f.map_open, &f.phone_open, &f.parachuting}) *no = no->value_or(false);
    for (auto* yes : {&f.in_control, &f.alive}) *yes = yes->value_or(true);
    if (!f.minigame) f.minigame = "";
    auto answer = context_of(f);
    answer.assumed = answer.context.has_value();
    return answer;
}

std::optional<GameState> AutomaticContext::poll(Time now) {
    const auto facts = facts_.read(now);
    const bool usable = facts && facts->time <= now && now - facts->time <= game_state_lifetime;
    auto answer = usable ? (rules_ == ContextRules::Partial ? partial_context_of(*facts) : context_of(*facts)) : ContextAnswer{{}, {}, NoContext::NoFacts, false};
    // The time of the facts counts, so the same old reading cannot settle by being repeated.
    const auto time = usable ? facts->time : now;
    if (answer != candidate_ || time < seen_ || time - seen_ > game_state_lifetime) since_ = time;
    seen_ = time;
    candidate_ = answer;
    if (answer.context && time - since_ < settle_) answer = {{}, {}, NoContext::Settling, false};
    why_ = answer.why;
    given_ = answer;
    GameState state;  // without a context: silence would leave the last answer valid for a while
    state.time = usable ? facts->time : now;
    if (!answer.context) return state;
    state.context = answer.context;
    if (*answer.context == Context::Minigame) state.minigame = answer.minigame;
    state.ads = facts->ads;
    state.facts = facts->facts;
    return state;
}
}  // namespace kbm
