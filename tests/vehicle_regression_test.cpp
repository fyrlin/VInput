// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "test.hpp"
#include "kbm/devices.hpp"
#include "kbm/output.hpp"
#include <source_location>
#include <utility>

using namespace kbm;
using namespace std::chrono_literals;

namespace {
using A = Action;
using C = Context;
using K = Key;
using P = PadOutput;
constexpr C vehicles[]{C::Vehicle, C::Motorcycle, C::Boat, C::Bicycle, C::Passenger, C::Helicopter, C::Plane};
constexpr C radios[]{C::Vehicle, C::Motorcycle, C::Boat, C::Passenger, C::Helicopter, C::Plane};

// Separate outputs so a draw, wheel and aim cannot be mistaken for one another.
struct Pad : PadSink {
    PadState last;
    int rises = 0, falls = 0;
    bool send(const PadState& next, Time) override {
        if (next.l2 > last.l2) ++rises;
        if (next.l2 < last.l2) ++falls;
        last = next;
        return true;
    }
};
struct Ride {
    Input input;
    DeviceHub hub{input};
    GameState game;
    PadLayout layout;
    Pad pad;
    PadDriver driver{pad};
    Time t{10s};

    explicit Ride(C context, Config c = default_config()) : input(std::move(c)) {
        game.context = context;
        layout.at(context, A::DrawWeapon) = P::L3;
        layout.at(context, A::Inventory) = P::L1;
        layout.at(context, A::Aim) = P::L2;
        layout.at(context, A::Fire) = P::R2;
        layout.at(context, A::RadioMenu) = P::R1;
        layout.at(context, A::SharpTurn) = P::Square;
        layout.at(context, A::Handbrake) = P::Cross;
        layout.at(context, A::RearBrake) = P::Circle;
        hub.connect(1);
        hub.connect(2);
        tap(K::F12);
        frame();
        frame(16ms);
    }
    void down(K k, int id = 1) { hub.key(id, k, true, ++t); }
    void up(K k, int id = 1) { hub.key(id, k, false, ++t); }
    void tap(K k, int id = 1) { down(k, id); t += 10ms; up(k, id); }
    Snapshot frame(Time dt = 0us) {
        game.time = t += dt;
        apply_game_state(input, game, t);
        auto s = input.snapshot(t);
        CHECK(driver.update(s, layout, game, t));
        return s;
    }
    bool sent(P button) const { return pad.last.buttons[index(button)]; }
    void aim(bool on, Time dt = 0us, std::source_location at = std::source_location::current()) {
        frame(dt);
        if (sent(P::L2) != on || pad.last.l2 != (on ? 1 : 0))
            fail_check(at.file_name(), static_cast<int>(at.line()), std::string(context_id(*game.context)) + (on ? " missing aim" : " unexpected aim"));
    }
};
}  // namespace

TEST(vehicle_tab_and_aim_bindings_on_both_keyboards) {
    for (auto layout : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        const auto c = default_config(layout);
        for (auto scene : vehicles) {
            CHECK(c.keys(scene, A::DrawWeapon) == std::vector<Binding>{{K::Tab, Trigger::Short}});
            CHECK(c.keys(scene, A::Inventory) == std::vector<Binding>{{K::Tab, Trigger::Hold}});
            if (scene == C::Passenger || scene == C::Helicopter || scene == C::Plane) CHECK(c.keys(scene, A::Aim) == std::vector<Binding>{K::MouseRight});
            else CHECK(c.keys(scene, A::Aim).empty());
        }
        for (auto scene : radios) {
            if (scene == C::Plane || scene == C::Helicopter) CHECK(c.keys(scene, A::RadioMenu) == std::vector<Binding>{K::R, K::Left});
            else CHECK(c.keys(scene, A::RadioMenu) == std::vector<Binding>{{K::Q, Trigger::Hold}});
        }
        for (std::size_t n = 0; n < context_count; ++n)
            CHECK(action_available(A::SharpTurn, static_cast<C>(n)) == (static_cast<C>(n) == C::Boat));
    }
}

TEST(vehicle_taps_toggle_aim_once_and_hold_opens_only_the_wheel) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.down(K::Tab);
        r.aim(false, 219998us);
        CHECK(!r.sent(P::L1) && !r.sent(P::L3));
        r.up(K::Tab);
        r.aim(true);  // 1 us short of a hold
        CHECK(!r.sent(P::L1) && r.sent(P::L3));
        r.aim(true, 200ms);
        r.down(K::Tab);
        r.aim(true, 219999us);
        r.aim(false, 1us);
        CHECK(r.sent(P::L1) && !r.sent(P::L3));
        r.tap(K::MouseLeft, 2);
        r.aim(false, 16ms);
        CHECK(!r.sent(P::R2));
        r.up(K::Tab);
        r.aim(true);
        CHECK(!r.sent(P::L1) && !r.sent(P::L3));
        r.aim(true, 16ms);
        r.tap(K::Tab);
        r.aim(false);
        r.aim(false, 1s);
        CHECK(r.pad.rises == 2 && r.pad.falls == 2);
        const auto s = r.input.snapshot(r.t);
        CHECK(s.presses[index(A::Aim)] == 2 && s.releases[index(A::Aim)] == 2);
        CHECK(s.presses[index(A::DrawWeapon)] == 2 && s.presses[index(A::Inventory)] == 1);
    }
}

TEST(vehicle_facts_can_confirm_early_or_override_at_exactly_half_a_second) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.game.facts.gun_in_hand = false;
        r.frame();
        r.tap(K::Tab);
        r.aim(true);
        r.aim(true, 499999us);
        r.aim(false, 1us);
        r.game.facts.gun_in_hand = true;
        r.aim(true, 16ms);
        r.tap(K::Tab);
        r.aim(false);
        r.aim(false, 499999us);
        r.aim(true, 1us);
        r.tap(K::Tab);
        r.aim(false);
        r.game.facts.gun_in_hand = false;
        r.aim(false, 30ms);
        r.game.facts.gun_in_hand = true;
        r.aim(true, 1ms);  // agreement ended the wait
        r.game.facts.gun_in_hand.reset();
        r.aim(false, 16ms);  // the game drew it
    }
}

TEST(vehicle_late_fact_uses_the_most_recent_tap) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.tap(K::Tab);
        r.aim(true);
        r.aim(true, 400ms);
        r.tap(K::Tab);
        r.aim(false);
        r.game.facts.gun_in_hand = true;
        r.aim(false, 100ms);
        r.aim(true, 400ms);
    }
}

TEST(vehicle_only_the_keyboard_that_drew_the_weapon_can_lose_it) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.tap(K::Tab, 2);
        r.aim(true);
        r.game.facts.gun_in_hand = true;
        r.aim(true, 20ms);
        r.game.facts.gun_in_hand.reset();
        r.aim(true, 20ms);
        r.hub.disconnect(1, ++r.t);
        r.aim(true);
        r.hub.disconnect(2, ++r.t);
        r.aim(false);
        r.hub.connect(2);
        r.aim(false, 1s);
    }
}

TEST(vehicle_settings_and_capture_preserve_a_draw_without_a_new_tap) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.tap(K::Tab);
        r.aim(true);
        auto changed = r.input.config();
        changed.mouse.sensitivity = 2;
        CHECK(!has_errors(r.input.set_config(changed, ++r.t)));
        r.aim(false);  // neutral between configurations
        r.aim(true, 16ms);
        CHECK(r.input.start_capture(++r.t));
        r.aim(false);
        r.tap(K::Tab, 2);
        r.aim(true);
        CHECK(r.input.start_capture(++r.t));
        r.aim(false);
        CHECK(r.input.cancel_capture(++r.t));
        r.aim(true);
        r.aim(true, 1s);
    }
}

TEST(vehicle_interruption_forgets_an_unconfirmed_draw) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.tap(K::Tab);
        r.aim(true);
        r.hub.focus_lost(++r.t);
        r.aim(false);
        r.hub.connect(1);
        r.hub.focus_gained(++r.t);
        r.tap(K::F12);
        r.aim(false);
        r.tap(K::Tab);
        r.aim(true);
        r.input.controller_button(++r.t);
        r.aim(false);
        r.tap(K::F12);
        r.aim(false);
        r.tap(K::Tab);
        r.aim(true);
        r.game.context = C::Gameplay;
        r.frame();
        r.game.context = scene;
        r.aim(false);
        r.aim(false, 16ms);
    }
}

TEST(vehicle_radio_follows_its_key_unless_explicitly_toggled) {
    for (auto scene : radios) for (bool toggle : {false, true}) {
        auto c = default_config();
        const bool flies = scene == C::Plane || scene == C::Helicopter;
        const auto key = flies ? K::R : K::Q;
        if (toggle) {
            // Inside the radio R already opens episodes. Free it for the second toggle press.
            if (flies) c.edit(Layer::Radio, A::RadioEpisodes).clear();
            c.edit(scene, A::RadioMenu) = {{key, Trigger::Toggle}};
        }
        Ride r(scene, std::move(c));
        r.down(key);
        CHECK(r.frame().layers[index(Layer::Radio)] == (flies || toggle) && r.sent(P::R1) == (flies || toggle));
        CHECK(r.frame(1s).layers[index(Layer::Radio)] && r.sent(P::R1));
        r.up(key);
        CHECK(r.frame().layers[index(Layer::Radio)] == toggle && r.sent(P::R1) == toggle);
        if (toggle) r.tap(key);
        const auto after = r.frame(200ms);
        if (after.layers[index(Layer::Radio)] || r.sent(P::R1))
            fail_check(__FILE__, __LINE__, std::string(context_id(scene)) + (toggle ? " toggle" : " press") +
                       (after.layers[index(Layer::Radio)] ? " still in Radio" : " still sending R1"));
    }
    Ride bicycle(C::Bicycle);
    bicycle.down(K::Q);
    CHECK(!bicycle.frame().layers[index(Layer::Radio)] && bicycle.sent(P::Circle));
}

TEST(vehicle_boat_turn_and_handbrake_stay_distinct) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.down(K::Space);
        r.frame();
        CHECK(r.sent(P::Square) == (scene == C::Boat));
        CHECK(r.sent(P::Cross) == (scene == C::Vehicle || scene == C::Motorcycle));
        r.up(K::Space);
        r.frame();
        CHECK(!r.sent(P::Square) && !r.sent(P::Cross));
    }
}

TEST(vehicle_rmb_default_and_custom_aim_work_without_a_draw) {
    for (auto scene : vehicles) for (bool custom : {false, true}) {
        auto c = default_config();
        if (custom) c.edit(scene, A::Aim) = {K::MouseRight};
        Ride r(scene, std::move(c));
        r.down(K::MouseRight);
        r.aim(custom || scene == C::Passenger || scene == C::Helicopter || scene == C::Plane);
        r.up(K::MouseRight);
        r.aim(false);
    }
}

TEST(on_foot_and_aircraft_open_the_wheel_on_hold_and_accept_mouse_aim) {
    for (auto scene : {C::Gameplay, C::Helicopter, C::Plane}) {
        Ride r(scene);
        r.game.facts.gun_in_hand = scene == C::Gameplay;
        r.aim(false);
        r.down(K::Tab);
        r.t += 300ms;  // on foot a tap picks up, in the air it draws
        r.aim(false);
        CHECK(r.sent(P::L1) && !r.sent(P::L3));
        r.up(K::Tab);
        r.aim(false);
        CHECK(!r.sent(P::L1) && !r.sent(P::L3));
        r.down(K::MouseRight);
        r.aim(true);
        r.up(K::MouseRight);
        r.aim(false);
    }
}

TEST(vehicle_each_tap_counts_even_within_the_previous_pulse) {
    for (auto scene : vehicles) {
        Ride r(scene);
        for (int i = 0; i < 10; ++i) {
            r.tap(K::Tab);
            r.aim(i % 2 == 0);
            r.aim(i % 2 == 0, 10ms);
        }
        CHECK(r.pad.rises == 5 && r.pad.falls == 5);
    }
}

TEST(vehicle_opening_the_wheel_cancels_unread_aim) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.tap(K::Tab);
        r.down(K::Tab);
        r.aim(false, 220ms);
        CHECK(r.sent(P::L1));
        r.aim(false, 16ms);
        r.up(K::Tab);
        r.aim(true);
    }
}

TEST(vehicle_unplug_before_the_first_frame_cancels_the_draw_and_aim_together) {
    for (auto scene : vehicles) for (int gone : {1, 2}) {
        Ride r(scene);
        r.tap(K::Tab);
        r.hub.disconnect(gone, ++r.t);
        r.aim(gone != 1);
        CHECK(r.sent(P::L3) == (gone != 1));
        r.aim(gone != 1, 16ms);
    }
}

TEST(vehicle_unplug_before_the_first_resumed_frame_cancels_aim) {
    for (auto scene : vehicles) for (bool wheel : {true, false}) {
        Ride r(scene);
        r.tap(K::Tab, 2);
        r.aim(true);
        if (wheel) {
            r.down(K::Tab);
            r.aim(false, 220ms);
            CHECK(r.sent(P::L1));
            r.up(K::Tab);
        } else {
            CHECK(r.input.start_capture(++r.t));
            r.aim(false);
            r.tap(K::R);
        }
        r.hub.disconnect(2, ++r.t);
        r.aim(false);
        r.aim(false, 16ms);
    }
}

TEST(vehicle_taps_during_wheel_open_by_game) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.game.facts.wheel_open = true;
        CHECK(r.frame().layers[index(Layer::WeaponWheel)]);
        r.tap(K::Tab);
        r.aim(false);
        r.aim(false, 1s);
    }
}

TEST(vehicle_switching_vehicles_forgets_an_unconfirmed_draw) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.tap(K::Tab);
        r.aim(true);
        const auto other = scene == C::Boat ? C::Passenger : C::Boat;
        r.layout.at(other, A::Aim) = P::L2;
        r.game.context = other;
        r.aim(false);
        r.aim(false, 16ms);
    }
}

TEST(vehicle_known_gun_survives_focus_and_controller) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.game.facts.gun_in_hand = true;
        r.aim(true);
        r.hub.focus_lost(++r.t);
        r.aim(false);
        r.hub.connect(1);
        r.hub.focus_gained(++r.t);
        r.tap(K::F12);
        r.aim(true);
        r.input.controller_button(++r.t);
        r.aim(false);
        r.tap(K::F12);
        r.aim(true);
    }
}

TEST(vehicle_settings_preserve_which_keyboard_drew_the_weapon) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.tap(K::Tab, 2);
        r.aim(true);
        auto changed = r.input.config();
        changed.mouse.sensitivity = 2;
        CHECK(!has_errors(r.input.set_config(changed, ++r.t)));
        r.aim(false);
        r.aim(true, 16ms);
        r.hub.disconnect(2, ++r.t);
        r.aim(false);
    }
}

TEST(vehicle_facts_agree_then_disagree_on_drawing) {
    for (auto scene : vehicles) {
        Ride r(scene);
        r.tap(K::Tab);
        r.aim(true);
        r.game.facts.gun_in_hand = true;
        r.aim(true, 1ms);
        r.game.facts.gun_in_hand = false;
        r.aim(false, 1ms);
    }
}

TEST(vehicle_release_held_aim_while_weapon_out) {
    for (auto scene : vehicles) {
        auto c = default_config();
        c.edit(scene, A::Aim) = {K::F11};
        Ride r(scene, std::move(c));
        r.down(K::F11);
        r.aim(true);
        r.tap(K::Tab, 2);
        r.aim(true);
        r.up(K::F11);
        r.aim(true);
        r.tap(K::Tab, 2);
        r.aim(false);
        CHECK(r.pad.rises == 1 && r.pad.falls == 1);
    }
}
