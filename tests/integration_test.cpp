// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The whole way from keys to a simulated controller, with the buttons we believe the game uses.
#include "kbm/gfx/key_shapes.hpp"
#include "kbm/layouts.hpp"
#include "kbm/output.hpp"
#include "test.hpp"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
using namespace kbm;
using namespace std::chrono_literals;

namespace {
struct Pad : PadSink {
    std::vector<PadState> sent;
    bool works = true;
    bool send(const PadState& state, Time) override { if (works) sent.push_back(state); return works; }
};
struct Camera : AimSink {
    int releases = 0;
    bool works = true;
    bool publish(Angles, std::uint32_t) override { return works; }
    bool release() override { ++releases; return works; }
};
struct Says : GameStateSource {
    std::optional<GameState> next = GameState{};
    std::optional<GameState> poll(Time now) override {
        if (next) next->time = now;
        return next;
    }
};
struct Rig {
    Input input;
    Says game;
    Pad pad;
    Camera camera;
    GameLink link;
    Time t{0};
    std::vector<PromptView> prompts;
    explicit Rig(Context context = Context::Gameplay) : link(input, game, pad, camera, candidate_layout()) {
        game.next->context = context;
        tap(Key::F12);
        run(40ms);
    }
    void run(Time length) { for (const auto end = t + length; t < end;) prompts = link.update(t += 8ms); }
    void down(Key k) { input.key(k, true, t += 1ms); }
    void up(Key k) { input.key(k, false, t += 1ms); }
    void tap(Key k) { down(k); up(k); }
    [[nodiscard]] const PadState& now() const { return pad.sent.back(); }
    [[nodiscard]] bool only(std::initializer_list<PadOutput> buttons) const {
        std::bitset<pad_output_count> expected;
        for (const auto b : buttons) expected.set(index(b));
        return now().buttons == expected;
    }
    // How often a button went down since this many frames were sent.
    [[nodiscard]] int presses(PadOutput o, std::size_t since) const {
        int n = 0;
        for (auto i = since; i < pad.sent.size(); ++i) n += pad.sent[i].buttons[index(o)] && !pad.sent[i - 1].buttons[index(o)];
        return n;
    }
};
}  // namespace

TEST(candidate_layout_covers_the_first_playable_set) {
    const auto layout = candidate_layout();
    const auto has = [&](Context c, std::initializer_list<Action> actions) {
        for (const auto a : actions) CHECK(!layout.row(c, "")[index(a)].empty());
    };
    using A = Action;
    has(Context::Gameplay, {A::MoveForward, A::MoveBack, A::MoveLeft, A::MoveRight, A::Sprint, A::Jump, A::Aim, A::Fire,
                            A::Reload, A::TakeCover, A::EnterVehicle, A::PickUp, A::Interact, A::Inventory, A::Pause});
    has(Context::Vehicle, {A::Accelerate, A::Brake, A::SteerLeft, A::SteerRight, A::Handbrake, A::ExitVehicle, A::Pause});
    for (const auto& b : candidate_buttons()) {
        CHECK(action_performable(b.action, b.context) && !b.buttons.empty());
        CHECK(b.evidence != Evidence::Unknown && b.evidence != Evidence::OwnerVerified);
    }
    // The brake must never follow from aiming.
    CHECK(layout.row(Context::Vehicle, "")[index(A::Aim)].empty() && layout.row(Context::Motorcycle, "")[index(A::Aim)].empty());
}
TEST(holding_q_opens_the_radio_and_a_tap_is_one_r1) {
    for (const auto keys : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        Rig r(Context::Vehicle);
        r.input.set_config(default_config(keys), r.t);
        r.run(40ms);
        auto since = r.pad.sent.size();
        r.tap(Key::Q);
        r.run(400ms);
        r.down(Key::Q); r.run(100ms); r.up(Key::Q);
        r.run(400ms);
        CHECK(r.presses(PadOutput::R1, since) == 2 && !r.presses(PadOutput::Left, since) && r.now() == PadState{});
        since = r.pad.sent.size();
        r.down(Key::Q); r.run(400ms);
        CHECK(r.only({PadOutput::Left}));
        r.up(Key::Q); r.run(16ms);
        CHECK(r.now() == PadState{});
        r.run(200ms);
        CHECK(!r.presses(PadOutput::R1, since));
    }
}
TEST(station_keys_never_shoot_outside_the_radio) {
    Rig r(Context::Vehicle);
    auto since = r.pad.sent.size();
    r.tap(Key::Period); r.run(100ms); r.tap(Key::Comma); r.run(100ms);
    CHECK(!r.presses(PadOutput::R1, since) && !r.presses(PadOutput::L1, since));
    r.down(Key::Q); r.run(400ms);
    since = r.pad.sent.size();
    r.input.wheel(-2, r.t); r.run(100ms);
    CHECK(r.presses(PadOutput::R1, since) == 2 && r.now().buttons[index(PadOutput::Left)]);
    since = r.pad.sent.size();
    r.input.wheel(-3, r.t); r.up(Key::Q); r.run(200ms);  // closed before all of them were sent
    for (auto i = since; i < r.pad.sent.size(); ++i)
        CHECK(!r.pad.sent[i].buttons[index(PadOutput::R1)] || r.pad.sent[i].buttons[index(PadOutput::Left)]);
    r.down(Key::MouseLeft); r.run(16ms);
    CHECK(r.only({PadOutput::R1}));
}
TEST(a_key_held_while_a_layer_opens_or_closes_needs_a_fresh_press) {
    Rig r;
    r.down(Key::G); r.run(50ms);
    CHECK(r.now() == PadState{});  // no throw without aiming, and no cover either
    r.down(Key::MouseRight); r.run(50ms);
    CHECK(r.only({PadOutput::L2}));
    r.up(Key::G); r.down(Key::G); r.run(50ms);
    CHECK(r.only({PadOutput::L2, PadOutput::R1}));
    r.up(Key::MouseRight); r.run(50ms);
    CHECK(r.now() == PadState{});
    r.down(Key::MouseRight); r.run(50ms);
    CHECK(r.only({PadOutput::L2}));
}
TEST(a_press_just_before_a_layer_opens_does_not_count_inside_it) {
    for (const bool released : {false, true}) {
        Rig r;
        const auto since = r.pad.sent.size();
        r.down(Key::G);
        if (released) r.up(Key::G);
        r.down(Key::MouseRight); r.run(100ms);  // all before the next frame
        CHECK(!r.presses(PadOutput::R1, since) && r.only({PadOutput::L2}));
        r.down(Key::Q); r.run(16ms);  // taking cover while aiming still works
        CHECK(r.only({PadOutput::L2, PadOutput::R1}));
    }
}
TEST(shooting_and_drawing_do_not_reach_the_radio_menu) {
    Rig r(Context::Vehicle);
    r.down(Key::MouseLeft); r.run(16ms);
    CHECK(r.only({PadOutput::R1}));
    r.down(Key::W); r.down(Key::Q); r.run(300ms);
    CHECK(r.now().buttons[index(PadOutput::Left)] && !r.now().buttons[index(PadOutput::R1)] && r.now().r2 == 1);
    const auto since = r.pad.sent.size();
    r.tap(Key::Tab); r.run(200ms);
    CHECK(!r.presses(PadOutput::L1, since));  // that would be the station before
    r.up(Key::Q); r.run(100ms);
    CHECK(r.only({PadOutput::R2}));  // still driving, not shooting
    r.up(Key::MouseLeft); r.down(Key::MouseLeft); r.run(48ms);
    CHECK(r.only({PadOutput::R2, PadOutput::R1}));
}
TEST(tab_and_e_do_what_the_owner_decided) {
    Rig r;
    auto since = r.pad.sent.size();
    r.tap(Key::Tab); r.run(200ms);
    CHECK(r.presses(PadOutput::L1, since) == 1 && r.now() == PadState{});
    r.down(Key::Tab); r.run(400ms);
    CHECK(r.only({PadOutput::L1}));
    r.up(Key::Tab); r.run(30ms);
    since = r.pad.sent.size();
    r.tap(Key::E); r.run(100ms);
    CHECK(r.presses(PadOutput::Triangle, since) == 1 && !r.presses(PadOutput::L1, since));
    r.game.next->context = Context::Vehicle;
    r.run(100ms);
    since = r.pad.sent.size();
    r.tap(Key::Tab); r.run(200ms);
    CHECK(r.presses(PadOutput::L1, since) == 1 && r.now() == PadState{});
}

// ---- When the game says nothing -------------------------------------------------

TEST(without_a_game_state_nothing_happens_until_the_player_chooses) {
    Input input;
    Says game;
    Pad pad;
    AssumableSource source(&game);
    GameLink link(input, source, pad, candidate_layout());
    Time t{0};
    std::vector<PromptView> prompts;
    const auto run = [&](Time length) { for (const auto end = t + length; t < end;) prompts = link.update(t += 8ms); };
    for (const bool answers : {false, true}) {  // no game at all, and a game that does not know
        if (answers) game.next = GameState{}; else game.next.reset();
        input.key(Key::W, true, t += 1ms);
        run(300ms);
        CHECK(pad.sent.back() == PadState{});
        input.key(Key::W, false, t += 1ms);
    }
    game.next->prompts = {{1, Action::Interact, PadOutput::Triangle}};
    source.assume(Context::Gameplay);
    run(40ms);
    input.key(Key::W, true, t += 1ms);
    run(40ms);
    CHECK(pad.sent.back().left.y == 1);
    CHECK(prompts.size() == 1 && !prompts[0].key && prompts[0].reason == OriginalReason::StateAssumed);

    source.assume(Context::Vehicle);
    run(40ms);
    CHECK(pad.sent.back() == PadState{});  // chosen by hand: the held key must not accelerate by itself
    input.key(Key::W, false, t += 1ms);
    input.key(Key::W, true, t += 1ms);
    run(40ms);
    CHECK(pad.sent.back().r2 == 1);
    game.next->context = Context::Gameplay;  // now the game does say
    run(40ms);
    CHECK(pad.sent.back().r2 == 0 && pad.sent.back().left.y == 1 && !source.assumed());
    CHECK(prompts[0].key == Key::E);
    game.next.reset();  // and falls silent: the old choice does not come back
    run(400ms);
    CHECK(pad.sent.back() == PadState{});
    source.assume(Context::Gameplay);
    run(40ms);
    CHECK(pad.sent.back().left.y == 1);
    source.assume(std::nullopt);
    run(8ms);  // at once, not when the last answer is too old
    CHECK(pad.sent.back() == PadState{});
    run(400ms);
    CHECK(pad.sent.back() == PadState{});
}

// ---- The end --------------------------------------------------------------------

TEST(stopping_lets_go_of_everything_and_says_whether_it_arrived) {
    Rig r;
    r.down(Key::W); r.down(Key::MouseLeft); r.down(Key::Space); r.run(40ms);
    CHECK(r.now().left.y == 1 && r.only({PadOutput::R2, PadOutput::Cross}));
    r.pad.works = false;
    CHECK(!r.link.stop(r.t));
    r.pad.works = true; r.camera.works = false;
    CHECK(!r.link.stop(r.t) && r.now() == PadState{});
    r.camera.works = true;
    const auto releases = r.camera.releases;
    CHECK(r.link.stop(r.t) && r.camera.releases == releases + 1);

    r.run(100ms);  // after a pause walking goes on, but nothing shoots or jumps
    CHECK(r.now().left.y == 1 && r.now().buttons.none());
    r.up(Key::MouseLeft); r.down(Key::MouseLeft); r.run(16ms);
    CHECK(r.only({PadOutput::R2}));
}

TEST(a_game_at_30_frames_sees_every_click_of_the_wheel_and_every_quick_tap) {
    // It looks every 33.3 ms, at any moment, and only at the buttons as they are then.
    for (const Time tick : {1ms, 4ms, 8ms})
        for (int phase = 0; phase < 33; ++phase) {
            Rig r(Context::Menu);
            r.input.set_config(rebind(default_config(), Context::Menu, Action::NavDown, 0, Binding{Key::WheelDown}).config, r.t);
            auto next = r.t + 40ms + phase * 1ms;
            int seen = 0;
            bool down = false;
            const auto play = [&](Time length) {
                for (const auto end = r.t + length; r.t < end;) {
                    r.link.update(r.t += tick);
                    if (r.t < next) continue;
                    next += 33333us;
                    const bool is = r.pad.sent.back().buttons[index(PadOutput::Down)];
                    seen += is && !down;
                    down = is;
                }
            };
            play(200ms);
            r.input.wheel(-1, r.t); play(300ms);
            CHECK(seen == 1);
            r.input.wheel(-1, r.t); play(10ms); r.input.wheel(-1, r.t); play(300ms);
            CHECK(seen == 3 && !down);
            r.input.key(Key::S, true, r.t); play(5ms); r.input.key(Key::S, false, r.t); play(300ms);
            CHECK(seen == 4 && !down);
        }
}
TEST(a_lengthened_press_ends_with_its_menu_and_with_its_device) {
    // On foot, R2 chooses in the wheel and shoots without it.
    Rig r;
    r.down(Key::Tab); r.run(400ms);
    r.tap(Key::MouseLeft); r.link.update(r.t += 8ms);
    r.up(Key::Tab); r.link.update(r.t += 8ms);
    CHECK(r.pad.sent.back().r2 == 0);
    r.run(200ms);
    r.down(Key::MouseLeft); r.link.update(r.t += 8ms);
    CHECK(r.pad.sent.back().r2 > 0);
    r.input.mouse_disconnected(r.t); r.link.update(r.t += 8ms);
    CHECK(r.pad.sent.back().r2 == 0);
}

TEST(a_lengthened_shot_does_not_change_the_station_when_the_radio_opens) {
    for (Time early = 0ms; early <= 60ms; early += 2ms) {
        Rig r(Context::Vehicle);
        const auto step = [&] { r.link.update(r.t += 2ms); };
        r.input.key(Key::Q, true, r.t);
        const auto pressed = r.t;
        while (r.t < pressed + 220ms - early) step();
        r.input.key(Key::MouseLeft, true, r.t); step();
        r.input.key(Key::MouseLeft, false, r.t);
        for (int i = 0; i < 60; ++i) {
            step();
            if (r.input.snapshot(r.t).layers[index(Layer::Radio)]) CHECK(!r.now().buttons[index(PadOutput::R1)]);
        }
        CHECK(r.only({PadOutput::Left}));
    }
}

// ---- The camera on a stick (its numbers: look_stick_test.cpp) --------------------

namespace {
struct StickRig {
    Input input;
    Says game;
    Pad pad;
    PadLayout layout = candidate_layout();
    Time t{0};
};
}  // namespace
TEST(camera_is_on_the_right_stick_only_without_raw_aim) {
    for (const bool raw : {false, true}) {
        StickRig r;
        Camera camera;
        GameLink link = raw ? GameLink(r.input, r.game, r.pad, camera, r.layout) : GameLink(r.input, r.game, r.pad, r.layout);
        r.game.next->context = Context::Gameplay;
        bool pushed = false;
        for (int i = 0; i < 20; ++i) {
            r.input.mouse({300, 40}, r.t);
            link.update(r.t += 8ms);
            const auto v = r.pad.sent.back().right;
            CHECK(v.x >= 0 && v.y <= 0);
            pushed |= v.x > 0;
        }
        CHECK(pushed == !raw);
    }
}
TEST(a_prompt_behind_the_open_radio_keeps_its_picture) {
    // The radio uses R1 and Cross for its stations, so the keys of what is behind it do nothing.
    auto config = default_config();
    config = rebind(config, Context::Vehicle, Action::Fire, 0, Binding{Key::F8}).config;
    Input input{config};
    const auto layout = candidate_layout();
    input.set_context(Context::Vehicle, 0us);
    input.key(Key::F12, true, 0us); input.key(Key::F12, false, 0us);
    PromptResolver prompts;
    const auto ask = [&](Action a, PadOutput b, Time now) {
        GameState game;
        game.time = now; game.context = Context::Vehicle;
        game.prompts = {{.id = 1, .action = a, .button = b}};
        return prompts.update(input.view(now), layout, game, now).front().reason;
    };
    CHECK(ask(Action::Fire, PadOutput::R1, 1ms) == OriginalReason::None);
    input.key(Key::Q, true, 10ms);
    const auto open = 1s;
    CHECK(input.snapshot(open).layers[index(Layer::Radio)]);
    CHECK(ask(Action::Fire, PadOutput::R1, open) == OriginalReason::ButtonMismatch);
    CHECK(ask(Action::Handbrake, PadOutput::Cross, open) == OriginalReason::ButtonMismatch);
    CHECK(ask(Action::NextRadio, PadOutput::R1, open) == OriginalReason::None);
    CHECK(ask(Action::Accelerate, PadOutput::R2, open) == OriginalReason::None);
}
TEST(nothing_is_left_on_the_camera_stick_after_its_mouse_or_the_focus_goes) {
    for (const bool focus : {false, true}) {
        StickRig r;
        GameLink link(r.input, r.game, r.pad, r.layout);
        r.game.next->context = Context::Gameplay;
        r.input.key(Key::F12, true, r.t); r.input.key(Key::F12, false, r.t);
        for (int i = 0; i < 5; ++i) link.update(r.t += 8ms);
        r.input.mouse({5000, 0}, r.t);
        link.update(r.t += 8ms);
        CHECK(r.pad.sent.back().right.x > 0);
        if (focus) r.input.focus_lost(r.t); else r.input.mouse_disconnected(r.t);
        link.update(r.t += 8ms);
        CHECK(r.pad.sent.back().right == Vec2{});
        if (focus) r.input.focus_gained(r.t);
        for (int i = 0; i < 5; ++i) { link.update(r.t += 8ms); CHECK(r.pad.sent.back().right == Vec2{}); }
    }
}

TEST(review_station_key_requires_transmitted_radio_opener) {
    Rig r(Context::Vehicle);
    r.down(Key::Right);
    r.run(48ms);
    r.down(Key::Q);
    r.run(400ms);
    CHECK(r.only({}));  // Left and Right cancel by the current D-pad policy.
    const auto since = r.pad.sent.size();
    r.input.wheel(-1, r.t);
    r.run(80ms);
    for (auto i = since; i < r.pad.sent.size(); ++i)
        CHECK(!r.pad.sent[i].buttons[index(PadOutput::R1)] || r.pad.sent[i].buttons[index(PadOutput::Left)]);
}

TEST(review_radio_power_requires_transmitted_radio_opener) {
    Rig r(Context::Vehicle);
    r.down(Key::Right);
    r.run(48ms);
    r.down(Key::Q);
    r.run(400ms);
    CHECK(r.only({}));
    const auto since = r.pad.sent.size();
    r.down(Key::MouseLeft);
    r.run(80ms);
    for (auto i = since; i < r.pad.sent.size(); ++i)
        CHECK(!r.pad.sent[i].buttons[index(PadOutput::Cross)] || r.pad.sent[i].buttons[index(PadOutput::Left)]);
}

TEST(review_consecutive_up_down_taps_preserve_both_edges) {
    Rig r(Context::Gameplay);
    const auto since = r.pad.sent.size();
    r.input.key(Key::Up, true, r.t + 1ms);
    r.input.key(Key::Up, false, r.t + 2ms);
    r.input.key(Key::Down, true, r.t + 3ms);
    r.input.key(Key::Down, false, r.t + 4ms);
    r.run(160ms);
    CHECK(r.presses(PadOutput::Up, since) == 1);
    CHECK(r.presses(PadOutput::Down, since) == 1);
}

TEST(radio_commands_end_for_good_when_the_opener_is_cancelled) {
    for (const bool right_first : {false, true})
        for (const auto k : {Key::MouseLeft, Key::WheelDown}) {
            Rig r(Context::Vehicle);
            r.down(right_first ? Key::Right : Key::Q);
            r.run(400ms);
            r.down(right_first ? Key::Q : Key::Right);
            r.run(400ms);
            CHECK(r.only({}));
            const auto since = r.pad.sent.size();
            const auto turn = [&] { if (k == Key::WheelDown) r.input.wheel(-1, r.t); else r.down(k); };
            turn();
            r.run(16ms);
            r.up(Key::Right);  // Left is alone again: the radio opens now
            r.run(400ms);
            for (auto i = since; i < r.pad.sent.size(); ++i)
                CHECK(!r.pad.sent[i].buttons[index(PadOutput::R1)] && !r.pad.sent[i].buttons[index(PadOutput::Cross)]);
            r.up(k);
            turn();
            r.run(80ms);
            CHECK(r.presses(k == Key::WheelDown ? PadOutput::R1 : PadOutput::Cross, since) == 1);
        }
}

TEST(a_gesture_does_not_finish_after_the_game_state_was_unknown) {
    Rig r;
    r.down(Key::Tab);
    r.run(16ms);
    r.game.next.reset();
    r.run(1s);
    r.up(Key::Tab);  // also not while it is unknown
    r.down(Key::Tab);
    r.game.next = GameState{};
    r.game.next->context = Context::Gameplay;
    const auto since = r.pad.sent.size();
    r.run(24ms);
    r.up(Key::Tab);
    r.run(400ms);
    CHECK(r.presses(PadOutput::L1, since) == 0);
    r.tap(Key::Tab);
    r.run(100ms);
    CHECK(r.presses(PadOutput::L1, since) == 1);
}

TEST(menu_options_and_sub_tabs_send_only_their_own_button_on_tap_and_hold) {
    struct Row { PadOutput button; Key original, changed; };
    constexpr Row rows[]{
        {PadOutput::Square, Key::R, Key::H},
        {PadOutput::Triangle, Key::Y, Key::J},
        {PadOutput::Triangle, Key::Tab, Key::U},
        {PadOutput::L2, Key::PageUp, Key::K},
        {PadOutput::R2, Key::PageDown, Key::L},
    };
    for (auto keyboard : {KeyboardLayout::Standard, KeyboardLayout::Compact}) for (bool changed : {false, true}) {
        auto config = default_config(keyboard);
        if (changed) {
            config.edit(Context::Menu, Action::MenuOption) = {Key::H};
            config.edit(Context::Menu, Action::MenuExtra) = {Key::J, Key::U};
            config.edit(Context::Menu, Action::SubTabLeft) = {Key::K};
            config.edit(Context::Menu, Action::SubTabRight) = {Key::L};
        }
        Rig r(Context::Menu);
        CHECK(!has_errors(r.input.set_config(config, r.t)));
        r.run(40ms);
        for (const auto& row : rows) {
            PadState expected;
            expected.buttons.set(index(row.button));
            if (row.button == PadOutput::L2) expected.l2 = 1;
            if (row.button == PadOutput::R2) expected.r2 = 1;
            for (const auto held : {0ms, 480ms}) {
                const auto key = changed ? row.changed : row.original;
                const auto since = r.pad.sent.size();
                r.down(key); r.run(held);
                if (held > 0ms) CHECK(r.now() == expected);
                for (auto i = since; i < r.pad.sent.size(); ++i) CHECK(r.pad.sent[i] == expected);
                r.up(key); r.run(120ms);
                CHECK(r.presses(row.button, since) == 1 && r.now() == PadState{});
                for (auto i = since; i < r.pad.sent.size(); ++i)
                    CHECK(r.pad.sent[i] == expected || r.pad.sent[i] == PadState{});
                if (changed) {
                    const auto before = r.pad.sent.size();
                    r.down(row.original); r.run(held); r.up(row.original); r.run(120ms);
                    for (auto i = before; i < r.pad.sent.size(); ++i) CHECK(r.pad.sent[i] == PadState{});
                }
            }
        }
    }
}

TEST(opening_the_menu_drops_held_buttons_and_requires_a_fresh_press) {
    for (auto keyboard : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        for (const auto context : {Context::Gameplay, Context::Vehicle}) {
            Rig r(context);
            CHECK(!has_errors(r.input.set_config(default_config(keyboard), r.t)));
            r.run(40ms);
            r.down(Key::W); r.down(Key::Tab); r.run(400ms);
            r.down(Key::R); r.run(8ms);
            CHECK(r.now().buttons[index(PadOutput::L1)] && r.now().buttons[index(PadOutput::Square)]);
            const auto since = r.pad.sent.size();
            r.game.next->context = Context::Menu;
            r.run(400ms);
            r.up(Key::R); r.up(Key::Tab); r.up(Key::W); r.run(120ms);
            for (auto i = since; i < r.pad.sent.size(); ++i) CHECK(r.pad.sent[i] == PadState{});
            r.down(Key::Tab); r.run(80ms);
            CHECK(r.only({PadOutput::Triangle}));
            r.up(Key::Tab); r.run(80ms);
            CHECK(r.now() == PadState{});
        }
    }
}

TEST(helmet_space_equips_with_l1_held_and_is_the_handbrake_without_tab) {
    for (auto keyboard : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        Rig r(Context::Vehicle);
        const auto config = default_config(keyboard);
        r.input.set_config(config, r.t);
        r.run(40ms);
        const auto pictures = gfx::button_pictures(config, candidate_layout(), Context::Vehicle, Layer::WeaponWheel);
        const auto icon = std::ranges::find(pictures, 30u, &gfx::ButtonPicture::number);
        CHECK(icon != pictures.end() && icon->key == "Space");
        CHECK(std::ranges::equal(icon->shape, gfx::key_shape(key_glyph(Key::Space))));
        for (bool open : {false, true, false}) {
            if (open) { r.down(Key::Tab); r.run(320ms); CHECK(r.only({PadOutput::L1})); }
            r.down(Key::Space);
            r.run(120ms);
            const auto state = r.input.snapshot(r.t);
            CHECK(state.held[index(Action::WheelEquip)] == open && state.held[index(Action::Handbrake)] == !open);
            if (open) CHECK(r.only({PadOutput::L1, PadOutput::Cross}));
            else CHECK(r.only({PadOutput::Cross}));
            r.up(Key::Space);
            r.run(80ms);
            if (open) { CHECK(r.only({PadOutput::L1})); r.up(Key::Tab); r.run(80ms); }
            CHECK(r.now() == PadState{});
        }
    }
}

// Missing in the first tests in the game.
TEST(menus_the_weapon_wheel_and_the_phone_have_their_shoulder_and_back_buttons) {
    for (const auto keys : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        Rig menu(Context::Menu);
        menu.input.set_config(default_config(keys), menu.t);
        menu.run(40ms);
        for (const auto& [key, button] : {std::pair{Key::Q, PadOutput::L1}, std::pair{Key::E, PadOutput::R1}}) {
            menu.down(key); menu.run(16ms);
            CHECK(menu.only({button}));
            menu.up(key); menu.run(60ms);
            CHECK(menu.now() == PadState{});
        }
        for (const auto context : {Context::Gameplay, Context::Vehicle}) {
            Rig r(context);
            r.input.set_config(default_config(keys), r.t);
            r.run(40ms);
            r.down(Key::Tab); r.run(400ms);
            for (const auto& [key, button] : {std::pair{Key::LCtrl, PadOutput::Circle}, std::pair{Key::Q, PadOutput::R1}}) {
                r.down(key); r.run(60ms);
                CHECK(r.only({PadOutput::L1, button}));
                r.up(key); r.run(60ms);
                CHECK(r.only({PadOutput::L1}));
            }
            // Letting go of the wheel first: no cover, shot or crouch is left behind.
            const auto since = r.pad.sent.size();
            r.down(Key::Q); r.run(8ms); r.up(Key::Tab);
            r.run(400ms);
            for (auto i = since; i < r.pad.sent.size(); ++i)
                CHECK(!r.pad.sent[i].buttons[index(PadOutput::R1)] || r.pad.sent[i].buttons[index(PadOutput::L1)]);
            CHECK(r.now() == PadState{});
        }
        Rig car(Context::Vehicle);
        car.input.set_config(default_config(keys), car.t);
        car.run(40ms);
        car.down(Key::W); car.run(40ms);
        car.tap(Key::N); car.run(100ms);
        const auto since = car.pad.sent.size();
        car.tap(Key::LCtrl); car.run(100ms);
        CHECK(car.presses(PadOutput::Circle, since) == 1 && car.only({PadOutput::R2}));
    }
}
TEST(a_button_inside_a_layer_needs_a_button_that_opens_it) {
    const auto layout = candidate_layout();
    for (const auto& [where, row] : layout.layers)
        if (const auto opener = layer_opener(where.second))
            for (const auto& buttons : row) {
                // The arrows are the directional pad with or without the wheel.
                const auto directions = PadOutputs({PadOutput::Up, PadOutput::Down, PadOutput::Left, PadOutput::Right}).set;
                CHECK((buttons.set & ~directions).none() || !layout.row(where.first, "")[index(*opener)].empty());
            }
    for (const auto context : {Context::Motorcycle, Context::Bicycle, Context::Boat, Context::Helicopter, Context::Plane, Context::Passenger}) {
        Rig r(context);
        r.down(Key::Tab); r.run(400ms);
        const auto since = r.pad.sent.size();
        r.tap(Key::LCtrl); r.run(100ms); r.tap(Key::Q); r.run(100ms);
        const bool opens = context != Context::Boat && context != Context::Passenger;
        CHECK(r.presses(PadOutput::Circle, since) == (opens ? 1 : 0));
        CHECK(r.presses(PadOutput::R1, since) == (opens ? 1 : 0));
    }
}

// ---- The key to show for a button ----------------------------------------------
namespace {
// Read the picture's label as a player would. Use the pad alone, with no camera or game adapter.
void press_picture(const Config& config, const PadLayout& layout, Context context, std::optional<Layer> layer,
                   const gfx::ButtonPicture& picture) {
    using P = PadOutput;
    constexpr std::pair<unsigned, P> ids[]{
        {4, P::Up}, {5, P::Down}, {6, P::Left}, {7, P::Right},
        {12, P::LeftStickUp}, {13, P::LeftStickDown}, {14, P::LeftStickLeft}, {15, P::LeftStickRight},
        {16, P::L3}, {25, P::R3}, {30, P::Cross}, {31, P::Circle}, {32, P::Square}, {33, P::Triangle},
        {34, P::L1}, {35, P::L2}, {36, P::R1}, {37, P::R2}, {38, P::Options}, {39, P::Touchpad},
    };
    const auto id = std::ranges::find(ids, picture.number, &std::pair<unsigned, P>::first);
    CHECK(id != std::end(ids));
    const auto key = parse_key(picture.key).value();
    CHECK(!picture.shape.empty() && std::ranges::equal(picture.shape, gfx::key_shape(key_glyph(key))));

    Pad pad;
    PadDriver driver(pad);
    Input input(config);
    GameState game;
    game.context = context;
    if (context == Context::Minigame) game.minigame = "hotwire";
    Time t{};
    const auto run = [&](Time length) {
        for (const auto end = t + length; t < end;) {
            game.time = t += 8ms;
            CHECK(driver.update(input.snapshot(t), layout, game, t));
        }
    };
    input.set_context(context, t);
    input.key(Key::F12, true, ++t);
    input.key(Key::F12, false, ++t);
    run(40ms);
    PadState expected;
    const auto opener = layer == Layer::Aim ? Key::MouseRight : Key::E;
    if (layer) {
        input.key(opener, true, ++t);
        run(400ms);
        CHECK(input.snapshot(t).layers[index(*layer)]);
        if (layer == Layer::Aim) {
            expected.buttons.set(index(P::L2));
            expected.l2 = 1;
        }
    }
    CHECK(pad.sent.back() == expected);

    const auto button = id->second;
    // A picture for a button already held must name the key that opened the layer.
    CHECK(expected.buttons[index(button)] == (layer && key == opener));
    if (button >= P::LeftStickUp) {
        constexpr Vec2 directions[]{{0, 1}, {0, -1}, {-1, 0}, {1, 0}};
        expected.left = directions[index(button) - index(P::LeftStickUp)];
    } else {
        expected.buttons.set(index(button));
        if (button == P::L2) expected.l2 = 1;
        if (button == P::R2) expected.r2 = 1;
        if (layer == Layer::Aim && button == P::L1) {  // holding Tab opens the wheel and releases L2
            expected.buttons.reset(index(P::L2));
            expected.l2 = 0;
        }
    }
    if (!layer || key != opener) input.key(key, true, ++t);
    run(600ms);
    if (pad.sent.back() != expected)
        fail_check(__FILE__, __LINE__, std::string(context_id(context)) + " " + picture.key + " for " + std::string(pad_output_id(button)));
    input.key(key, false, ++t);
    if (layer && key != opener) input.key(opener, false, ++t);
    run(200ms);
    CHECK(pad.sent.back() == PadState{});
}

// Presses every key that would be shown and looks at what the game gets.
int press_what_is_shown(const Config& config, Context context, std::optional<Layer> open, Key opener) {
    const auto keys = button_keys(config, candidate_layout(), context, open);
    int shown = 0;
    for (std::size_t o = 0; o < pad_output_count; ++o) {
        if (!keys[o]) continue;
        Rig r(context);
        r.input.set_config(config, r.t);
        r.run(40ms);
        if (open) { r.down(opener); r.run(400ms); CHECK(r.input.snapshot(r.t).layers[index(*open)]); }
        if (o >= index(PadOutput::LeftStickUp)) {  // directions are not buttons
            CHECK(r.now().left == Vec2{});
            r.down(keys[o]->key); r.run(600ms);
            constexpr std::array<Vec2, 4> ways{{{0, 1}, {0, -1}, {-1, 0}, {1, 0}}};
            CHECK(o <= index(PadOutput::LeftStickRight) && r.now().left == ways[o - index(PadOutput::LeftStickUp)] && r.now().buttons.none() == !open);
            ++shown;
            continue;
        }
        const auto before = r.now().buttons;
        if (before[o]) continue;  // the opener itself
        ++shown;
        CHECK(keys[o]->trigger == Trigger::Press && keys[o]->with == Key::Count);
        auto after = before;
        after.set(o);
        const auto since = r.pad.sent.size();
        r.down(keys[o]->key); r.run(600ms);
        // The weapon wheel ends aiming, so L2 comes up while Tab is held.
        const bool ends_aim = open == Layer::Aim && o == index(PadOutput::L1);
        if (ends_aim) after.reset(index(PadOutput::L2));
        if (r.now().buttons != after)  // still down: a prompt may want it held
            fail_check(__FILE__, __LINE__, std::string(context_id(context)) + (open ? " " + std::string(scope_id(*open)) : "") + " " +
                       std::string(pad_output_id(static_cast<PadOutput>(o))) + " with " + std::string(key_name(keys[o]->key)) + ": " + r.now().buttons.to_string());
        for (auto i = since; i < r.pad.sent.size(); ++i) CHECK((r.pad.sent[i].buttons & ~(after | before)).none());
        r.up(keys[o]->key); r.run(200ms);
        if (ends_aim) { CHECK(r.now().buttons.none()); continue; }  // and stays up until RMB is pressed again
        CHECK(r.now().buttons == before);
        r.down(keys[o]->key); r.run(24ms); r.up(keys[o]->key); r.run(200ms);  // and a tap
        CHECK(r.presses(static_cast<PadOutput>(o), since) == 2);
    }
    return shown;
}
}  // namespace
TEST(prompt_pictures_send_the_named_button_in_rmb_talk_and_minigame_states) {
    auto layout = candidate_layout();
    layout.camera.reset();
    for (const auto keyboard : {KeyboardLayout::Standard, KeyboardLayout::Compact}) for (bool changed : {false, true}) {
        auto config = default_config(keyboard);
        if (changed) {
            config.edit(Context::Gameplay, Action::Jump) = {Key::J};
            config.edit(Context::Vehicle, Action::Handbrake) = {Key::U};
            config.edit(Context::Minigame, Action::MinigameConfirm) = {Key::I};
        }
        const auto check = [&](Context context, std::optional<Layer> layer, std::size_t count, Key rebound) {
            const auto pictures = gfx::button_pictures(config, layout, context, layer);
            CHECK(pictures.size() == count);
            const auto cross = std::ranges::find(pictures, 30u, &gfx::ButtonPicture::number);
            CHECK(cross != pictures.end() && cross->key == key_name(changed ? rebound : Key::Space));
            // A group names alternatives. Each component is pressed separately below on its own icon.
            const auto group = [&](const gfx::ButtonPicture& picture, std::initializer_list<unsigned> directions) {
                std::string label;
                for (auto number : directions) {
                    const auto single = std::ranges::find(pictures, number, &gfx::ButtonPicture::number);
                    CHECK(single != pictures.end());
                    if (!label.empty()) label += (picture.number == 11 || picture.number == 18) ? '/' : '+';
                    label += single->key;
                }
                CHECK(picture.key == label && !picture.shape.empty());
            };
            for (const auto& picture : pictures) {
                CHECK(std::ranges::count(pictures, picture.number, &gfx::ButtonPicture::number) == 1);
                switch (picture.number) {
                    case 8: case 9: group(picture, {4, 5, 6, 7}); break;
                    case 10: group(picture, {6, 7}); break;
                    case 11: group(picture, {4, 5}); break;
                    case 17: case 20: case 58:
                        if (context == Context::Vehicle) group(picture, {14, 15});
                        else group(picture, {12, 13, 14, 15});
                        break;
                    case 18: group(picture, {12, 13}); break;
                    case 19: group(picture, {14, 15}); break;
                    default: press_picture(config, layout, context, layer, picture);
                }
            }
        };
        check(Context::Gameplay, Layer::Aim, 29, Key::J);
        check(Context::Vehicle, Layer::Talk, 25, Key::U);
        check(Context::Minigame, {}, 12, Key::I);
    }
}

TEST(every_key_shown_for_a_button_presses_exactly_that_button) {
    for (const auto layout : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        const auto config = default_config(layout);
        CHECK(press_what_is_shown(config, Context::Gameplay, {}, {}) >= 16);
        CHECK(press_what_is_shown(config, Context::Vehicle, {}, {}) >= 15);
        CHECK(press_what_is_shown(config, Context::Menu, {}, {}) >= 8);
        press_what_is_shown(config, Context::Map, {}, {});
        CHECK(press_what_is_shown(config, Context::Gameplay, Layer::WeaponWheel, Key::Tab) >= 10);
        CHECK(press_what_is_shown(config, Context::Vehicle, Layer::WeaponWheel, Key::Tab) >= 7);
        CHECK(press_what_is_shown(config, Context::Gameplay, Layer::Radio, Key::Left) >= 2);
        CHECK(press_what_is_shown(config, Context::Vehicle, Layer::Radio, Key::Q) >= 2);
        CHECK(press_what_is_shown(config, Context::Gameplay, Layer::Aim, Key::MouseRight) >= 2);
    }
}
TEST(the_key_shown_for_a_button_follows_the_player) {
    const auto shown = [](const Config& c, Context context, PadOutput o, std::optional<Layer> open = {}) {
        const auto b = button_keys(c, candidate_layout(), context, open)[index(o)];
        return b ? std::string(key_name(b->key)) : std::string();
    };
    auto c = default_config();
    CHECK(shown(c, Context::Gameplay, PadOutput::Triangle) == "E" && shown(c, Context::Gameplay, PadOutput::L1) == "Tab");
    CHECK(shown(c, Context::Vehicle, PadOutput::R1) == "LMB");  // Q is only a tap there
    CHECK(shown(c, Context::Gameplay, PadOutput::Triangle, Layer::WeaponWheel) == "F");
    CHECK(shown(c, Context::Vehicle, PadOutput::Cross, Layer::Radio) == "LMB" || shown(c, Context::Vehicle, PadOutput::Cross, Layer::Radio) == "Space");
    CHECK(shown(c, Context::Gameplay, PadOutput::Create).empty());  // no key: the game's own picture stays
    c.edit(Context::Gameplay, Action::Interact) = {Key::G};
    c.edit(Context::Gameplay, Action::QuickThrow) = {};
    CHECK(shown(c, Context::Gameplay, PadOutput::Triangle) == "G");
    c.edit(Context::Gameplay, Action::Interact) = {};
    CHECK(shown(c, Context::Gameplay, PadOutput::Triangle) == "F");
    c.edit(Context::Gameplay, Action::EnterVehicle) = {{Key::F, Trigger::Hold}};  // a tap would do nothing
    CHECK(shown(c, Context::Gameplay, PadOutput::Triangle).empty());
}

TEST(the_left_arrow_while_aiming_keeps_the_aim_and_opens_no_radio) {
    Rig r;
    r.down(Key::MouseRight); r.run(200ms);
    r.down(Key::Left); r.run(400ms);
    CHECK(r.only({PadOutput::L2, PadOutput::Left}) && !r.input.snapshot(r.t).layers[index(Layer::Radio)]);
    r.down(Key::MouseLeft); r.run(100ms);
    CHECK(r.only({PadOutput::L2, PadOutput::R2, PadOutput::Left}));  // a shot, not the radio's Cross
    r.up(Key::MouseLeft); r.up(Key::MouseRight); r.run(200ms);
    CHECK(r.only({PadOutput::Left}) && !r.input.snapshot(r.t).layers[index(Layer::Radio)]);  // not before a new press
    r.up(Key::Left); r.run(100ms);
    r.down(Key::Left); r.run(100ms);
    CHECK(r.input.snapshot(r.t).layers[index(Layer::Radio)]);
}
