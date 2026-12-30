// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic key events, game facts and pad assignments. No hardware captures.
// These check the workbench contract only. The game's response is unverified.
#include "test.hpp"
#include "kbm/devices.hpp"
#include "kbm/output.hpp"
#include <utility>

using namespace kbm;
using namespace std::chrono_literals;

namespace {
using A = Action;
using C = Context;
using K = Key;
using P = PadOutput;
constexpr KeyboardLayout layouts[]{KeyboardLayout::Standard, KeyboardLayout::Compact};

struct Pad : PadSink {
    PadState last;
    bool send(const PadState& next, Time) override {
        last = next;
        return true;
    }
    bool sent(P button) const { return last.buttons[index(button)]; }
};

struct Rig {
    Input input;
    DeviceHub hub{input};
    GameState game;
    PadLayout layout;
    Pad pad;
    PadDriver driver{pad};
    Time t{1s};

    explicit Rig(Config config, C scene = C::Gameplay) : input(std::move(config)) {
        game.context = scene;
        layout.at(scene, A::PickUp) = P::Square;
        layout.at(scene, A::Inventory) = P::L1;
        layout.at(scene, A::Interact) = P::Cross;
        hub.connect(1);
        hub.connect(2);
        key(K::F12, true);
        key(K::F12, false);
        frame();
        frame(16ms);
    }
    void key(K k, bool down, int id = 1) { hub.key(id, k, down, t); }
    Snapshot frame(Time delta = 0us) {
        game.time = t += delta;
        apply_game_state(input, game, t);
        auto s = input.snapshot(t);
        CHECK(driver.update(s, layout, game, t));
        return s;
    }
    void no_pickup() {
        for (auto delta : {0us, 16000us, 500000us}) {
            const auto s = frame(delta);
            CHECK(!s.presses[index(A::PickUp)] && !s.held[index(A::PickUp)]);
            CHECK(!pad.sent(P::Square));
        }
    }
};
}  // namespace

TEST(pickup_pending_tap_cannot_survive_a_wheel_opened_by_the_game) {
    for (auto layout : layouts) {
        Rig r(default_config(layout));
        r.key(K::Tab, true);
        r.game.facts.wheel_open = true;
        CHECK(r.frame(10ms).layers[index(Layer::WeaponWheel)]);
        r.game.facts.wheel_open = false;
        CHECK(!r.frame(10ms).layers[index(Layer::WeaponWheel)]);
        r.key(K::Tab, false);
        r.no_pickup();
    }
}

TEST(pickup_tapping_inside_an_open_wheel_does_nothing) {
    for (auto layout : layouts) {
        Rig r(default_config(layout));
        r.game.facts.wheel_open = true;
        CHECK(r.frame().layers[index(Layer::WeaponWheel)]);
        r.key(K::Tab, true);
        r.t += 10ms;
        r.key(K::Tab, false);
        r.no_pickup();
    }
}

TEST(pickup_tab_and_e_in_every_context_on_both_layouts) {
    // Stock assignments from the two profiles. Count stands for no binding.
    struct Expected { C scene; A tap, hold, e; };
    constexpr Expected cases[]{
        {C::Gameplay, A::PickUp, A::Inventory, A::Interact},
        {C::Vehicle, A::DrawWeapon, A::Inventory, A::Talk},
        {C::Menu, A::MenuExtra, A::MenuExtra, A::TabRight},
        {C::Map, A::MenuExtra, A::MenuExtra, A::TabRight},
        {C::Minigame, A::MinigamePrevious, A::MinigamePrevious, A::MinigameExtra},
        {C::Motorcycle, A::DrawWeapon, A::Inventory, A::Talk},
        {C::Boat, A::DrawWeapon, A::Inventory, A::Talk},
        {C::Helicopter, A::DrawWeapon, A::Inventory, A::YawRight},
        {C::Plane, A::DrawWeapon, A::Inventory, A::YawRight},
        {C::Bicycle, A::DrawWeapon, A::Inventory, A::Count},
        {C::Passenger, A::DrawWeapon, A::Inventory, A::Talk},
        {C::Parachute, A::Holster, A::Inventory, A::ChuteBrakeRight},
        {C::Phone, A::Count, A::Count, A::Count}
    };
    static_assert(std::size(cases) == context_count);
    CHECK(action_id(A::PickUp) == "pick_up" && action_label(A::PickUp) == "Pick up item");
    for (auto layout : layouts) for (auto [scene, tap, hold, e] : cases) {
        const auto config = default_config(layout);
        for (auto key : {K::Tab, K::E}) for (bool long_press : {false, true}) {
            Rig r(config, scene);
            const auto want = key == K::E ? e : long_press ? hold : tap;
            const bool delayed = key == K::Tab && tap != hold;
            r.key(key, true);
            const auto start = r.frame();
            if (delayed || want == A::Count) CHECK(start.held.none());
            else CHECK(start.held[index(want)]);
            const auto before = r.frame(long_press ? 220ms : 10ms);
            CHECK(before.layers[index(Layer::WeaponWheel)] == (want == A::Inventory));
            r.key(key, false);
            const auto end = r.frame();
            for (auto action : {tap, hold, e, A::PickUp, A::Inventory, A::DrawWeapon, A::Interact}) {
                if (action == A::Count) continue;
                if (end.presses[index(action)] != (action == want ? 1u : 0u))
                    fail_check(__FILE__, __LINE__, std::string(context_id(scene)) + " " + std::string(action_id(action)));
            }
            CHECK(r.pad.sent(P::Square) == (want == A::PickUp));
        }
    }
}

TEST(pickup_one_microsecond_either_side_of_hold_with_and_without_frames) {
    for (auto layout : layouts) for (int ms : {50, 220, 2000}) for (int pulse : {10, 120, 1000}) {
        auto config = default_config(layout);
        config.gestures.hold_ms = ms;
        config.gestures.pulse_ms = pulse;
        const auto threshold = std::chrono::milliseconds(ms);
        for (auto delta : {-1us, 0us, 1us}) for (bool sample : {false, true}) {
            Rig r(config);
            const auto down = r.t;
            r.key(K::Tab, true);
            r.t += threshold - 1us;
            r.key(K::Tab, true);  // repeat must not restart the timer
            if (sample) {
                const auto early = r.frame();
                CHECK(!early.held[index(A::PickUp)] && !early.held[index(A::Inventory)]);
            }
            r.t = down + threshold + delta;
            if (sample) CHECK(r.frame().layers[index(Layer::WeaponWheel)] == (delta >= 0us));
            r.key(K::Tab, false);
            const auto s = r.frame();
            CHECK(!s.layers[index(Layer::WeaponWheel)]);
            CHECK(!s.presses[index(A::Interact)] && !s.presses[index(A::DrawWeapon)]);
            if (delta < 0us) {
                CHECK(!s.presses[index(A::Inventory)] && s.presses[index(A::PickUp)] == 1);
                CHECK(r.pad.sent(P::Square) && !r.pad.sent(P::L1));
                CHECK(r.frame(std::chrono::milliseconds(pulse) - 1us).held[index(A::PickUp)]);
                CHECK(!r.frame(1us).held[index(A::PickUp)] && !r.pad.sent(P::Square));
            } else {
                CHECK(s.presses[index(A::Inventory)] == 1 && s.releases[index(A::Inventory)] == 1);
                CHECK(s.pressed_at[index(A::Inventory)] == down + threshold);
                r.no_pickup();
            }
        }
    }
}

TEST(pickup_cancelled_taps_do_not_appear_after_recovery) {
    enum Stop { Unplug, Focus, Capture, Settings, ContextSwitch, Controller };
    for (auto layout : layouts) for (auto stop : {Unplug, Focus, Capture, Settings, ContextSwitch, Controller}) {
        for (auto age : {20ms, 220ms, 700ms}) {
            Rig r(default_config(layout));
            r.key(K::Tab, true);
            CHECK(r.frame(age).layers[index(Layer::WeaponWheel)] == (age >= 220ms));
            switch (stop) {
                case Unplug:
                    r.hub.disconnect(1, r.t);
                    r.hub.connect(1);
                    break;
                case Focus: {
                    r.hub.focus_lost(r.t);
                    KeySet down;
                    down.set(index(K::Tab));
                    r.hub.connect(1, down);
                    r.hub.focus_gained(r.t);
                    break;
                }
                case Capture:
                    CHECK(r.input.start_capture(r.t));
                    CHECK(r.input.cancel_capture(r.t));
                    break;
                case Settings: {
                    auto config = r.input.config();
                    config.gestures.hold_ms = 2000;
                    CHECK(!has_errors(r.input.set_config(config, r.t)));
                    break;
                }
                case ContextSwitch:
                    r.game.context = C::Menu;
                    r.frame();
                    r.game.context = C::Gameplay;
                    r.frame();
                    break;
                case Controller:
                    r.input.controller_button(r.t);
                    break;
            }
            r.key(K::Tab, false);
            r.no_pickup();
            r.key(K::Tab, true);
            r.t += 10ms;
            r.key(K::Tab, false);
            CHECK(r.frame().presses[index(A::PickUp)] == 1);
            CHECK(r.pad.sent(P::Square));
        }
    }
}

TEST(pickup_shared_tab_has_one_timer_and_a_captured_press_has_none) {
    for (auto layout : layouts) {
        Rig r(default_config(layout));
        CHECK(r.input.start_capture(r.t));
        r.key(K::Tab, true);
        r.key(K::Tab, false);
        CHECK(!r.frame().capture.waiting);
        r.no_pickup();
        r.key(K::Tab, true);
        r.t += 100ms;
        r.key(K::Tab, true, 2);
        r.hub.disconnect(1, r.t);
        CHECK(!r.frame(119999us).held[index(A::Inventory)]);
        CHECK(r.frame(1us).held[index(A::Inventory)]);
        r.key(K::Tab, false, 2);
        r.no_pickup();
    }
}

TEST(pickup_aim_and_no_gun_allow_taps_and_the_wheel_routes_e) {
    for (auto layout : layouts) for (bool armed : {false, true}) {
        Rig r(default_config(layout));
        r.game.facts.gun_in_hand = armed;
        r.frame();
        if (armed) r.key(K::MouseRight, true, 2);
        CHECK(r.frame().layers[index(armed ? Layer::Aim : Layer::NoGun)]);
        r.key(K::Tab, true);
        r.t += 10ms;
        r.key(K::Tab, false);
        CHECK(r.frame().held[index(A::PickUp)] && r.pad.sent(P::Square));
        r.frame(120ms);
        r.key(K::Tab, true);
        CHECK(r.frame(220ms).layers[index(Layer::WeaponWheel)]);
        r.key(K::E, true);
        const auto wheel = r.frame();
        CHECK(wheel.held[index(A::WheelNextItem)] && !wheel.held[index(A::Interact)]);
        CHECK(r.pad.sent(P::L1) && !r.pad.sent(P::Cross) && !r.pad.sent(P::Square));
        r.key(K::E, false);
        r.key(K::Tab, false);
        CHECK(r.frame().presses[index(A::PickUp)] == 1);
        CHECK(!r.pad.sent(P::Square));
    }
}

TEST(pickup_wheel_cancels_an_unread_tap_before_the_next_pad_frame) {
    for (auto layout : layouts) {
        Rig r(default_config(layout));
        r.key(K::Tab, true);
        r.t += 10ms;
        r.key(K::Tab, false);
        const auto tap = r.input.snapshot(r.t);
        CHECK(tap.held[index(A::PickUp)]);
        r.game.facts.wheel_open = true;
        const auto s = r.frame(1ms);
        CHECK(!r.pad.sent(P::Square));
        CHECK(!s.held[index(A::PickUp)] && press_cancelled(s, tap.last_press[index(A::PickUp)]));
        r.game.facts.wheel_open = false;
        for (int i = 0; i < 10; ++i) {
            r.frame(16ms);
            CHECK(!r.pad.sent(P::Square));
        }
    }
}
