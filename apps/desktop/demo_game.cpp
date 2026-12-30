// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "demo_game.hpp"

namespace kbm {
void DemoGame::update(Input& input, const Frame& f, Time now) {
    using namespace std::chrono_literals;
    // Offer the interactions again whenever walking starts; the core clears them.
    if (f.context != prompted_) {
        prompted_ = f.context;
        gun_out_ = false;  // every ride starts holstered; elsewhere this game does not say
        input.set_facts({.gun_in_hand = in(f.context) & ctx::Draw ? std::optional(false) : std::nullopt,
                         .radio_open = {}, .wheel_open = {}, .split_triggers = {}}, now);
        if (f.context == Context::Gameplay) {
            input.show_prompt(Action::Interact, 800ms, true, now);
            input.show_prompt(Action::EnterVehicle, 0ms, true, now);
        }
    }
    if (f.presses[index(Action::DrawWeapon)] % 2) {
        gun_out_ = !gun_out_;
        input.set_facts({.gun_in_hand = gun_out_, .radio_open = {}, .wheel_open = {}, .split_triggers = {}}, now);
    }
    if (f.radial.confirmed != confirmed_) {
        confirmed_ = f.radial.confirmed;
        choice_ = f.radial.confirmed_slot;
    }
    if (f.radial.open && !f.holding(Action::Inventory)) input.close_radial(true, now);

    if (f.pressed(Action::Phone)) {
        if (f.context != Context::Phone) back_to_ = f.context;
        go(input, f.context == Context::Phone ? back_to_ : Context::Phone, now);
    } else if (has_aim(f.context)) {
        if (f.pressed(Action::Map) || f.pressed(Action::Pause)) {
            back_to_ = f.context;
            go(input, f.pressed(Action::Map) ? Context::Map : Context::Menu, now);
        } else if (f.context == Context::Gameplay && f.pressed(Action::EnterVehicle)) {
            go(input, vehicle_, now);
        } else if (f.pressed(Action::ExitVehicle)) {
            go(input, Context::Gameplay, now);
        } else if (f.pressed(Action::Inventory) && f.holding(Action::Inventory)) {
            input.open_radial(radial_slots, now);
        }
    } else if (f.pressed(Action::BackMenu) || (f.context == Context::Map && f.pressed(Action::Map))) {
        go(input, back_to_, now);
    } else if (f.pressed(Action::MinigameExit)) {
        go(input, Context::Gameplay, now);
    } else if (f.pressed(Action::Pause)) {  // in a minigame
        back_to_ = f.context;
        go(input, Context::Menu, now);
    }
}
void DemoGame::cycle_context(Input& input, Context current, Time now) {
    const auto next = static_cast<Context>((index(current) + 1) % context_count);
    if (is_vehicle(next)) vehicle_ = next;
    back_to_ = Context::Gameplay;
    go(input, next, now);
}
}  // namespace kbm
