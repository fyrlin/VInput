// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Device ownership and layer changes between controller frames. The pad layout is simulated.
#include "kbm/devices.hpp"
#include "kbm/output.hpp"
#include "test.hpp"
#include <utility>
#include <vector>

using namespace kbm;
using namespace std::chrono_literals;

namespace {
struct Rig final : PadSink {
    Input input;
    DeviceHub hub{input};
    PadLayout layout;
    GameState game;
    PadDriver driver{*this};
    PromptResolver prompts;
    Time now{0};
    PadState received;
    bool sent = false;

    explicit Rig(Context context = Context::Gameplay, const Config& config = default_config()) : input(config) {
        CHECK(!has_errors(validate(config)));
        for (int id : {1, 2, 3}) hub.connect(id);
        tap(3, Key::F12);  // take over from the controller
        game.context = context;
        input.set_context(context, tick());
        if (context == Context::Gameplay) bind(Action::Fire, PadOutput::R2);
        frame();
        frame();
    }
    void bind(Action action, PadOutput output) { layout.at(*game.context, action) = output; }
    Time tick(Time by = 1ms) { return now += by; }
    void down(int id, Key key) { hub.key(id, key, true, tick()); }
    void up(int id, Key key) { hub.key(id, key, false, tick()); }
    void tap(int id, Key key) { down(id, key); up(id, key); }
    void unplug(int id) { hub.disconnect(id, tick()); }

    bool send(const PadState& state, Time) override {
        CHECK(!sent);
        sent = true;
        received = state;
        return true;
    }
    PadState frame() {
        sent = false;
        game.time = tick(16ms);
        CHECK(driver.update(input.snapshot(now), layout, game, now));
        CHECK(sent);
        return received;
    }
    int frames_with_r2() {
        int count = 0;
        for (int i = 0; i < 8; ++i) count += frame().r2 > 0;
        return count;
    }
    unsigned completions() {
        game.prompts = {{1, Action::Fire, PadOutput::R2, 0ms, true}};
        game.time = tick();
        const auto view = prompts.update(input.view(now), layout, game, now);
        CHECK(view.size() == 1 && view.front().reason == OriginalReason::None);
        return view.front().completions;
    }
};

// The wheel opens the moment Tab goes down.
Config quick_wheel() {
    auto config = default_config();
    config.edit(Context::Gameplay, Action::Inventory) = {Key::Tab};
    config.edit(Context::Gameplay, Action::PickUp).clear();
    return config;
}
Config fire(std::vector<Binding> keys) {
    auto config = default_config();
    config.edit(Context::Gameplay, Action::Fire) = std::move(keys);
    return config;
}
}  // namespace

TEST(a_second_mouse_using_the_radio_does_not_take_ownership_of_toggled_fire) {
    for (int gone : {1, 2}) {
        Rig r(Context::Gameplay, fire({{Key::MouseLeft, Trigger::Toggle}}));
        r.bind(Action::RadioPower, PadOutput::Cross);
        r.tap(1, Key::MouseLeft);
        CHECK(r.frame().r2 == 1);
        r.down(3, Key::Left);
        r.frame();
        r.tap(2, Key::MouseLeft);
        CHECK(r.frame().buttons[index(PadOutput::Cross)]);
        r.up(3, Key::Left);
        CHECK(r.frame().r2 == 1);
        r.unplug(gone);
        r.tick(1s);
        for (int i = 0; i < 4; ++i) CHECK(r.frame().r2 == (gone == 1 ? 0 : 1));
    }
}

TEST(a_second_keyboard_using_the_wheel_does_not_take_ownership_of_the_radio) {
    auto config = default_config();
    config.edit(Context::Vehicle, Action::RadioMenu) = {{Key::Q, Trigger::Toggle}};
    config.edit(Context::Vehicle, Action::Inventory) = {Key::Tab};
    for (int gone : {1, 2}) {
        Rig r(Context::Vehicle, config);
        r.bind(Action::RadioMenu, PadOutput::L2);
        r.bind(Action::WheelNextView, PadOutput::Cross);
        r.tap(1, Key::Q);
        CHECK(r.frame().l2 == 1);
        r.down(3, Key::Tab);
        r.frame();
        r.tap(2, Key::Q);
        CHECK(r.frame().buttons[index(PadOutput::Cross)]);
        r.up(3, Key::Tab);
        CHECK(r.frame().l2 == 1);
        r.unplug(gone);
        CHECK(r.frame().l2 == (gone == 1 ? 0 : 1));
    }
}

TEST(a_partial_notch_on_another_mouse_does_not_move_a_toggle) {
    for (int gone : {1, 2}) {
        Rig r(Context::Gameplay, fire({{Key::WheelUp, Trigger::Toggle}}));
        r.hub.wheel(1, 1, r.tick());
        CHECK(r.frame().r2 == 1);
        r.hub.wheel(2, 0.1, r.tick());
        r.unplug(gone);
        CHECK(r.frame().r2 == (gone == 1 ? 0 : 1));
    }
}

TEST(an_unread_combination_ends_with_either_device_even_after_key_up) {
    for (const auto trigger : {Trigger::Toggle, Trigger::Short, Trigger::Press, Trigger::Hold})
        for (const bool mouse_first : {false, true})
            for (int gone : {3, 2, 1}) {
                const auto modifier = mouse_first ? Key::Mouse4 : Key::LCtrl;
                const auto key = mouse_first ? Key::J : Key::MouseLeft;
                Rig r(Context::Gameplay, fire({{key, trigger, modifier}}));
                CHECK(r.completions() == 0);
                r.down(1, modifier);
                r.down(2, key);
                if (trigger == Trigger::Hold) r.tick(250ms);
                r.up(2, key);
                r.up(1, modifier);
                r.unplug(gone);
                if (gone == 3) {  // the combination still works
                    CHECK(r.frame().r2 == 1);
                    CHECK(r.completions() == 1);
                } else {
                    CHECK(r.frames_with_r2() == 0);
                    CHECK(r.completions() == 0);
                }
            }
}

TEST(two_devices_tapping_one_action_leave_exactly_the_surviving_tap) {
    for (const auto& [one, two] : {std::pair{Key::J, Key::K}, std::pair{Key::MouseLeft, Key::Mouse4},
                                  std::pair{Key::MouseLeft, Key::MouseLeft}})
        for (int gone : {3, 1, 2}) {
            Rig r(Context::Gameplay, one == two ? fire({one}) : fire({one, two}));
            CHECK(r.completions() == 0);
            r.tap(1, one);
            r.tap(2, two);
            r.unplug(gone);
            CHECK(r.frames_with_r2() == (gone == 3 ? 2 : 1));
            CHECK(r.completions() == (gone == 3 ? 2u : 1u));
        }
}

TEST(an_unread_press_ends_when_both_devices_holding_it_are_gone) {
    for (int first : {1, 2}) {
        Rig r(Context::Gameplay, fire({Key::J, Key::K}));
        CHECK(r.completions() == 0);
        r.down(1, Key::J);
        r.down(2, Key::K);
        r.unplug(first);
        r.unplug(3 - first);
        CHECK(r.frames_with_r2() == 0);
        CHECK(r.completions() == 0);
    }
}

TEST(mouse_movement_and_wheel_turns_are_cancelled_independently) {
    // Separate sticks make both streams observable in the same frame.
    for (const bool wheel_first : {false, true})
        for (int gone : {3, 1, 2}) {
            Rig r(Context::Minigame);
            r.game.minigame = "two_sticks";
            auto& motion = r.layout.motions["two_sticks"];
            motion.mouse = MinigameMotion::Mouse::StickPosition;
            motion.mouse_stick = PadLayout::Stick::Left;
            motion.wheel_turns = PadLayout::Stick::Right;
            r.frame();
            r.frame();
            if (wheel_first) r.hub.wheel(2, -1, r.tick());
            r.hub.mouse(1, {100, 0}, r.tick());
            if (!wheel_first) r.hub.wheel(2, -1, r.tick());
            r.unplug(gone);
            const auto pad = r.frame();
            CHECK_NEAR(pad.left.x, gone == 1 ? 0. : 0.25);
            CHECK((pad.right != Vec2{}) == (gone != 2));
        }
}

TEST(a_disconnected_mouse_cannot_send_a_late_wheel_or_motion_report) {
    Rig r(Context::Minigame);
    r.game.minigame = "lockpicking";
    r.bind(Action::MinigameReel, PadOutput::Cross);
    r.frame();
    r.frame();
    r.unplug(1);
    r.hub.mouse(1, {100, 0}, r.tick());
    r.hub.wheel(1, -1, r.tick());
    for (int i = 0; i < 4; ++i) CHECK(r.frame() == PadState{});
}

TEST(unplugging_a_short_pressure_key_stops_the_mouse_adjusting_the_trigger) {
    auto config = default_config();
    config.edit(Context::Vehicle, Action::Pressure) = {{Key::LAlt, Trigger::Short}};
    for (const auto wait : {0ms, 200ms})
        for (int gone : {3, 1}) {
            Rig r(Context::Vehicle, config);
            r.bind(Action::Accelerate, PadOutput::R2);
            r.down(2, Key::W);
            r.tap(1, Key::LAlt);
            CHECK(r.frame().r2 == 1);
            r.tick(wait);  // unplug during the pulse or after the meter has latched
            r.unplug(gone);
            r.tick(1s);
            r.hub.mouse(2, {0, 250}, r.tick());
            CHECK_NEAR(r.frame().r2, gone == 1 ? 1. : 0.5);
        }
}

TEST(an_equip_tap_never_fires_during_the_up_frame_between_wheel_presses) {
    Rig r(Context::Gameplay, quick_wheel());
    r.bind(Action::Inventory, PadOutput::L1);
    r.bind(Action::WheelNextItem, PadOutput::R2);
    r.tap(1, Key::Tab);
    CHECK(r.frame().buttons[index(PadOutput::L1)]);
    r.down(1, Key::Tab);
    r.tap(2, Key::MouseLeft);
    int equips = 0;
    for (int i = 0; i < 8; ++i) {
        const auto pad = r.frame();
        if (pad.r2 == 0) continue;
        CHECK(pad.buttons[index(PadOutput::L1)]);
        ++equips;
    }
    CHECK(equips == 1);
    r.up(1, Key::Tab);
    CHECK(r.frames_with_r2() == 0);
}

TEST(a_late_wheel_tap_cannot_operate_the_radio_but_a_unique_button_still_works) {
    for (const bool queued : {false, true}) {
        Rig r(Context::Gameplay, quick_wheel());
        r.bind(Action::WheelNextItem, PadOutput::Cross);
        r.bind(Action::RadioPower, PadOutput::Cross);
        r.bind(Action::WheelNextView, PadOutput::Triangle);
        r.bind(Action::RadioMenu, PadOutput::L2);
        r.down(1, Key::Tab);
        r.frame();
        r.tap(2, Key::MouseLeft);
        if (queued) {
            r.tap(2, Key::MouseLeft);
            CHECK(r.frame().buttons[index(PadOutput::Cross)]);
        }
        r.tap(1, Key::Q);
        r.up(1, Key::Tab);
        r.down(1, Key::Left);
        int next = 0;
        for (int i = 0; i < 6; ++i) {
            const auto pad = r.frame();
            CHECK(pad.l2 == 1);
            CHECK(!pad.buttons[index(PadOutput::Cross)]);
            next += pad.buttons[index(PadOutput::Triangle)];
        }
        CHECK(next == 1);
        r.up(1, Key::Left);
        for (int i = 0; i < 4; ++i) CHECK(!r.frame().buttons[index(PadOutput::Cross)]);
    }
}
