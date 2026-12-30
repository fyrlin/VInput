// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Layers in front of a context, and when within a press an action happens.
#include "kbm/replay.hpp"
#include "test.hpp"
#include <algorithm>
#include <set>
using namespace kbm;
using namespace std::chrono_literals;

namespace {
struct Rig {
    Input input;
    Time t{0};
    FrameReader reader;
    explicit Rig(Context c = Context::Gameplay, Config config = default_config()) : input(std::move(config)), reader(input.snapshot(0us)) {
        input.key(Key::F12, true, tick()); input.key(Key::F12, false, tick());
        input.set_context(c, tick());
        frame();
    }
    Time tick(Time by = 1ms) { return t += by; }
    void down(Key k) { input.key(k, true, tick()); }
    void up(Key k) { input.key(k, false, tick()); }
    void tap(Key k) { down(k); up(k); }
    Frame frame() { return reader.read(input.snapshot(tick())); }
    bool held(Action a) { return input.snapshot(tick()).held[index(a)]; }
    bool open(Layer l) { return input.snapshot(tick()).layers[index(l)]; }
};
Config with(Scope s, Action a, std::vector<Binding> keys, Config c = default_config()) {
    c.edit(s, a) = std::move(keys);
    return c;
}
using A = Action;
using T = Trigger;
// The radio opens and closes with a tap, and RMB aims.
Config toggled_radio(Config c = default_config()) {
    return with(Context::Vehicle, A::Aim, {Key::MouseRight}, with(Context::Vehicle, A::RadioMenu, {{Key::Q, T::Toggle}}, std::move(c)));
}
}  // namespace

// ---- Layers ---------------------------------------------------------------------

TEST(the_radio_can_be_toggled_in_a_car_and_driving_goes_on) {
    Rig r(Context::Vehicle, toggled_radio());
    r.down(Key::W); r.down(Key::MouseLeft);
    r.tap(Key::Q);
    CHECK(r.open(Layer::Radio) && r.held(A::Accelerate));
    r.frame();
    r.input.wheel(-1, r.tick());
    auto f = r.frame();
    CHECK(f.pressed(A::NextRadio) && !f.pressed(A::NextWeapon) && !f.released(A::Accelerate));
    CHECK(r.held(A::Fire));  // a key keeps the job it was pressed for
    r.up(Key::MouseLeft); r.down(Key::MouseLeft);
    f = r.frame();
    CHECK(f.pressed(A::RadioPower) && !f.pressed(A::Fire));
    r.tap(Key::Q);  // closing: the button does not start to fire
    f = r.frame();
    CHECK(!r.open(Layer::Radio) && !f.holding(A::RadioPower) && !f.holding(A::Fire) && f.holding(A::Accelerate));
    r.up(Key::MouseLeft); r.down(Key::MouseLeft);
    CHECK(r.held(A::Fire));
}
TEST(the_radio_takes_a_right_button_already_down) {
    Rig r(Context::Vehicle, toggled_radio());
    r.down(Key::MouseRight);
    CHECK(r.held(A::Aim));
    r.tap(Key::Q);
    CHECK(!r.held(A::Aim) && r.held(A::RadioCategory) && r.open(Layer::RadioCategories));
    r.input.wheel(1, r.tick());
    CHECK(r.frame().pressed(A::CategoryUp));
    r.up(Key::MouseRight);
    CHECK(!r.open(Layer::RadioCategories) && r.open(Layer::Radio));
}
TEST(the_radio_is_held_on_foot) {
    Rig r;
    r.down(Key::Left);
    CHECK(r.open(Layer::Radio));
    r.up(Key::Left);
    CHECK(!r.open(Layer::Radio));
}
TEST(raw_dpad_left_does_not_open_the_radio) {
    for (const auto context : {Context::Gameplay, Context::Vehicle}) {
        Rig r(context, with(context, A::HoldLeft, {Key::J}));
        r.down(Key::J);
        r.tick(700ms);
        CHECK(r.held(A::HoldLeft) && !r.held(A::RadioMenu) && !r.open(Layer::Radio));
        r.up(Key::J);
        CHECK(!r.held(A::HoldLeft) && !r.open(Layer::Radio));
    }
}
TEST(talking_depends_on_which_key_came_first) {
    Rig r(Context::Passenger);
    // The driver's options are up (RMB), and E skips the ride: no reply may follow.
    r.down(Key::MouseRight); r.down(Key::E); r.up(Key::MouseRight); r.down(Key::MouseLeft);
    auto f = r.frame();
    CHECK(f.pressed(A::Talk) && !f.pressed(A::ReplyPositive) && !f.pressed(A::ReplyNegative) && !r.open(Layer::Talk));
    r.up(Key::MouseLeft); r.up(Key::E);
    r.down(Key::E); r.down(Key::MouseLeft);
    f = r.frame();
    CHECK(r.open(Layer::Talk) && f.pressed(A::ReplyPositive) && !f.pressed(A::Fire));
    r.up(Key::E);  // the layer closes under the button
    CHECK(!r.held(A::ReplyPositive) && !r.held(A::Fire));
}
TEST(nothing_fires_while_the_weapon_wheel_is_open) {
    Rig r;
    r.down(Key::MouseRight); r.down(Key::MouseLeft);
    CHECK(r.held(A::Fire) && r.open(Layer::Aim));
    r.down(Key::Tab); r.tick(300ms);
    CHECK(!r.held(A::Fire) && !r.held(A::Aim) && !r.open(Layer::Aim) && r.open(Layer::WeaponWheel));
    r.up(Key::MouseLeft); r.down(Key::MouseLeft);
    CHECK(r.held(A::WheelNextItem) && !r.held(A::Fire));
    r.up(Key::Tab);
    CHECK(!r.held(A::WheelNextItem) && !r.held(A::Fire) && !r.held(A::Aim));
    r.up(Key::MouseRight); r.down(Key::MouseRight);
    CHECK(r.held(A::Aim));
}
TEST(walking_survives_every_layer) {
    for (const Key opener : {Key::Tab, Key::Left, Key::MouseRight}) {
        Rig r;
        r.down(Key::W); r.down(Key::LShift);
        r.frame();
        r.down(opener); r.up(opener);
        const auto f = r.frame();
        CHECK(f.holding(A::MoveForward) && f.move.y == 1 && !f.released(A::MoveForward) && !f.pressed(A::MoveForward) && f.holding(A::Sprint));
    }
}
TEST(aiming_gives_keys_another_job_only_while_aiming) {
    Rig r;
    r.down(Key::MouseRight);
    r.tap(Key::V); r.tap(Key::X_);
    r.input.wheel(1, r.tick());
    auto f = r.frame();
    CHECK(f.pressed(A::AimDownSight) && f.pressed(A::SwitchShoulder) && f.pressed(A::ZoomIn));
    CHECK(!f.pressed(A::ChangeCamera) && !f.pressed(A::Holster) && !f.pressed(A::PreviousWeapon));
    r.up(Key::MouseRight);
    r.tap(Key::V); r.tap(Key::X_);
    f = r.frame();
    CHECK(f.pressed(A::ChangeCamera) && f.pressed(A::Holster) && !f.pressed(A::AimDownSight));
}
TEST(an_unknown_gun_is_not_no_gun) {
    Rig r;
    r.tap(Key::MouseLeft);
    CHECK(r.frame().pressed(A::Fire));
    r.input.set_facts({.gun_in_hand = false, .radio_open = {}, .wheel_open = {}, .split_triggers = {}}, r.tick());
    r.tap(Key::MouseLeft);
    auto f = r.frame();
    CHECK(f.pressed(A::Punch) && !f.pressed(A::Fire));
    for (const std::optional<bool> gun : {std::optional<bool>{}, std::optional<bool>{true}}) {
        r.input.set_facts({.gun_in_hand = gun, .radio_open = {}, .wheel_open = {}, .split_triggers = {}}, r.tick());
        r.tap(Key::MouseLeft);
        CHECK(r.frame().pressed(A::Fire));
    }
}
TEST(what_the_game_says_about_its_menus_wins_after_a_moment) {
    Rig r(Context::Vehicle, toggled_radio());
    const auto say = [&](std::optional<bool> open) {
        r.input.set_facts({.gun_in_hand = {}, .radio_open = open, .wheel_open = {}, .split_triggers = {}}, r.tick());
    };
    say(false);
    r.tap(Key::Q);
    say(false);
    CHECK(r.open(Layer::Radio));  // the game needs a moment to open it
    r.tick(Input::fact_delay);
    say(false);
    CHECK(!r.open(Layer::Radio) && !r.held(A::RadioMenu));  // it never did
    r.tap(Key::Q);
    say(true);
    say(false);
    CHECK(!r.open(Layer::Radio));  // confirmed and closed again: believed at once
    say(true);
    CHECK(r.open(Layer::Radio));  // opened by other means
    say({});
    CHECK(!r.open(Layer::Radio));
}
TEST(a_layer_can_block_a_key) {
    Rig r(Context::Vehicle, with(Layer::Radio, A::Nothing, {Key::F}, toggled_radio()));
    r.tap(Key::Q);
    r.frame();
    r.tap(Key::F);
    auto f = r.frame();
    CHECK(!f.pressed(A::ExitVehicle));
    r.tap(Key::Q); r.tap(Key::F);
    CHECK(r.frame().pressed(A::ExitVehicle));
}
TEST(interruptions_close_toggles_and_fire_nothing) {
    const auto after = [](auto change) {
        Rig r(Context::Vehicle);
        r.tap(Key::Q);
        r.frame();
        change(r);
        const auto s = r.input.snapshot(r.tick());
        const auto f = r.frame();
        for (std::size_t a = 0; a < action_count; ++a) CHECK(f.presses[a] == 0);
        return s.layers.none() && s.toggled.none() && s.held.none();
    };
    CHECK(after([](Rig& r) { r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick()); }));
    CHECK(after([](Rig& r) { r.input.controller_button(r.tick()); }));
    CHECK(after([](Rig& r) { r.input.set_context(Context::Boat, r.tick()); }));
    CHECK(after([](Rig& r) { r.input.set_config(r.input.config(), r.tick()); }));
    CHECK(after([](Rig& r) { r.input.start_capture(r.tick()); }));
}

// ---- Within a press -------------------------------------------------------------

TEST(short_and_hold_are_decided_at_the_limit) {
    auto config = with(Context::Gameplay, A::Jump, {{Key::J, T::Short}});
    config = with(Context::Gameplay, A::Reload, {{Key::J, T::Hold}}, config);
    CHECK(find_conflicts(config).empty());
    for (const auto length : {219ms, 220ms, 221ms})
        for (const bool looked : {false, true}) {  // a snapshot in between changes nothing
            Rig r(Context::Gameplay, config);
            const auto start = r.tick();
            r.input.key(Key::J, true, start);
            if (looked) for (auto t = start; t < start + length; t += 7ms) r.input.snapshot(t);
            r.input.key(Key::J, false, r.t = start + length);
            const auto s = r.input.snapshot(r.t);
            const bool hold = length >= 220ms;
            CHECK(s.presses[index(A::Jump)] == !hold && s.presses[index(A::Reload)] == hold);
            if (hold) CHECK(s.pressed_at[index(A::Reload)] == start + 220ms && s.released_at[index(A::Reload)] == start + length);
            else CHECK(s.held[index(A::Jump)]);
            r.t += 120ms;
            const auto later = r.input.snapshot(r.t);
            CHECK(later.held.none() && (hold || later.released_at[index(A::Jump)] == start + length + 120ms));
        }
}
TEST(losing_the_key_during_a_press_fires_neither) {
    auto config = with(Context::Gameplay, A::Jump, {{Key::J, T::Short}});
    config = with(Context::Gameplay, A::Reload, {{Key::J, T::Hold}}, config);
    const auto quiet = [&](auto change) {
        Rig r(Context::Gameplay, config);
        r.down(Key::J);
        change(r);
        r.tick(300ms);
        r.up(Key::J);
        const auto f = r.frame();
        return !f.pressed(A::Jump) && !f.pressed(A::Reload);
    };
    CHECK(quiet([](Rig& r) { r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick()); }));
    CHECK(quiet([](Rig& r) { r.input.set_config(r.input.config(), r.tick()); }));
    CHECK(quiet([](Rig& r) { r.input.controller_button(r.tick()); }));
    CHECK(quiet([](Rig& r) { r.input.keyboard_disconnected(r.tick()); }));
    CHECK(quiet([](Rig& r) { r.input.set_context(Context::Boat, r.tick()); r.input.set_context(Context::Gameplay, r.tick()); }));
}
TEST(two_quick_short_presses_are_two) {
    Rig r(Context::Gameplay, with(Context::Gameplay, A::Jump, {{Key::J, T::Short}}));
    r.tap(Key::J); r.tap(Key::J);
    CHECK(r.frame().presses[index(A::Jump)] == 2);
}
TEST(click_and_drag_share_a_button_on_the_map) {
    const auto play = [](std::vector<MouseCounts> moves) {
        Rig r(Context::Map);
        r.down(Key::MouseLeft);
        for (const auto m : moves) r.input.mouse(m, r.tick());
        const bool dragging = r.held(A::DragMap);
        r.up(Key::MouseLeft);
        const auto f = r.frame();
        CHECK(f.pressed(A::SetWaypoint) != f.pressed(A::DragMap) && dragging == f.pressed(A::DragMap) && !f.holding(A::DragMap));
        return dragging;
    };
    CHECK(!play({}) && !play({{15, 0}, {0, 15}}) && play({{15, 0}, {0, 16}}));
    CHECK(play({{20, 0}, {-20, 0}}));  // back where it started is still a drag
}
TEST(dragging_moves_the_map_and_not_the_pointer) {
    Rig r(Context::Map);
    r.down(Key::MouseLeft);
    r.input.mouse({31, 0}, r.tick());
    r.frame();
    const auto at = r.input.snapshot(r.tick()).cursor.position;
    r.input.mouse({10, -5}, r.tick());
    const auto f = r.frame();
    CHECK(f.game_motion == MouseCounts{10, -5} && f.cursor.position == at);
    r.up(Key::MouseLeft);
    r.input.mouse({10, 0}, r.tick());
    CHECK(r.frame().game_motion == MouseCounts{});
}
TEST(a_combination_wins_over_the_plain_key) {
    Rig r(Context::Gameplay, with(Context::Gameplay, A::Ping, {{Key::R, T::Press, Key::LAlt}}));
    r.down(Key::LAlt); r.tap(Key::R);
    auto f = r.frame();
    CHECK(f.pressed(A::Ping) && !f.pressed(A::Reload));
    r.down(Key::R); r.up(Key::LAlt);
    CHECK(r.held(A::Ping));  // until its own key is released
    r.up(Key::R); r.tap(Key::R);
    f = r.frame();
    CHECK(f.pressed(A::Reload) && !f.holding(A::Ping));
}
TEST(a_toggle_stays_on_until_the_next_press) {
    Rig r(Context::Gameplay, with(Context::Gameplay, A::Crouch, {{Key::LCtrl, T::Toggle}}));
    r.tap(Key::LCtrl);
    CHECK(r.held(A::Crouch) && r.input.snapshot(r.tick()).toggled[index(A::Crouch)]);
    r.tap(Key::LCtrl);
    CHECK(!r.held(A::Crouch) && r.frame().presses[index(A::Crouch)] == 1);
}
TEST(a_toggled_aim_works_with_the_wheel_too) {
    Rig r(Context::Gameplay, with(Context::Gameplay, A::Aim, {{Key::WheelUp, T::Toggle}}, with(Context::Gameplay, A::PreviousWeapon, {})));
    r.input.wheel(1, r.tick());
    CHECK(r.held(A::Aim) && r.open(Layer::Aim));
}

// ---- Prompts --------------------------------------------------------------------

// Presses the keys of a path the way a player would read it.
static void play(Rig& r, const std::vector<PromptStep>& path) {
    std::vector<Key> down;
    for (const auto& step : path) {
        const auto& b = step.binding;
        if (b.with != Key::Count) { r.down(b.with); down.push_back(b.with); }
        if (is_wheel(b.key)) { r.input.wheel(b.key == Key::WheelUp ? 1 : -1, r.tick()); continue; }
        r.down(b.key);
        if (b.trigger == T::Drag) r.input.mouse({100, 0}, r.tick());
        if (b.trigger == T::Hold) r.tick(300ms);
        if (step.keep) down.push_back(b.key);
        else r.up(b.key);
    }
    for (const auto k : down) r.up(k);
}
TEST(every_path_a_prompt_shows_really_works) {
    int paths = 0;
    for (const auto layout : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        const auto config = default_config(layout);
        for (std::size_t c = 0; c < context_count; ++c) {
            Rig r(static_cast<Context>(c), config);
            for (const Key opener : {Key::F12, Key::Tab, Key::Left, Key::Q, Key::E, Key::MouseRight}) {  // with a layer open already
                bool clean = false;
                for (std::size_t a = 0; a < action_count; ++a)
                    for (const auto hold : {0ms, 100ms}) {
                        if (!clean) {  // everything up, no layer open, then the opener down
                            r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick());
                            r.down(opener);
                            r.tick(300ms);  // long enough for a layer that opens by holding
                            r.frame();
                            clean = true;
                        }
                        const auto action = static_cast<Action>(a);
                        const auto now = r.input.snapshot(r.tick());
                        const auto path = prompt_path(config, now, action, hold);
                        const bool uses_opener = std::any_of(path.begin(), path.end(), [&](const auto& s) { return s.binding.key == opener; });
                        if (path.empty() || uses_opener || now.held[a]) continue;
                        r.frame();
                        play(r, path);
                        if (!r.frame().pressed(action))
                            fail_check(std::string(action_id(action)).c_str(), static_cast<int>(c), std::string(key_name(opener)));
                        ++paths;
                        clean = false;
                    }
            }
        }
    }
    CHECK(paths > 2000);
}
TEST(every_action_can_be_reached_in_both_layouts) {
    for (const auto layout : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        std::set<Action> reached;
        for (std::size_t c = 0; c < context_count; ++c) {
            Rig r(static_cast<Context>(c), default_config(layout));
            for (const bool gun : {true, false}) {
                r.input.set_facts({.gun_in_hand = gun, .radio_open = {}, .wheel_open = {}, .split_triggers = {}}, r.tick());
                for (std::size_t a = 0; a < action_count; ++a) {
                    const auto action = static_cast<Action>(a);
                    const auto path = prompt_path(r.input.config(), r.input.snapshot(r.tick()), action, 0ms);
                    for (const auto& s : path) CHECK(layout == KeyboardLayout::Standard || !is_numpad(s.binding.key));
                    if (!path.empty()) reached.insert(action);
                }
            }
        }
        for (std::size_t a = 0; a < action_count; ++a) {
            const auto action = static_cast<Action>(a);
            const bool open = action == A::FlightMode || action == A::Nothing || (is_raw(action) && action != A::TapCross);
            if (is_raw(action)) {
                const auto config = default_config(layout);
                for (std::size_t i = 0; i < scope_count; ++i) {
                    const auto& keys = config.keys(Scope::at(i), action);
                    if (action == A::TapCross && (in(Scope::at(i)) & ctx::Air)) CHECK(keys == std::vector<Binding>{Key::Space});
                    else CHECK(keys.empty());
                }
            }
            if (reached.contains(action) == open) fail_check(std::string(action_id(action)).c_str(), 0, "reachable: wrong");
        }
    }
}
TEST(a_prompt_skips_a_key_that_a_layer_took) {
    auto config = with(Context::Gameplay, A::ChangeCamera, {Key::V, Key::B}, with(Context::Gameplay, A::Ping, {}));
    Rig r(Context::Gameplay, config);
    const auto key = [&] { return single_key(prompt_path(config, r.input.snapshot(r.tick()), A::ChangeCamera, 0ms)); };
    CHECK(key() == Key::V);
    r.down(Key::MouseRight);
    CHECK(key() == Key::B);  // V aims down the sight now
    const auto ui = r.input.ui_state(r.tick());
    for (const auto& b : ui.bindings) if (b.action == A::Holster) CHECK(!b.usable);
    CHECK(to_json(ui).find("\"layers\":[\"aiming\"]") != std::string::npos);
}

// ---- The same at any frame rate -------------------------------------------------

TEST(layers_and_gestures_do_not_depend_on_the_frame_rate) {
    const auto recording = parse_replay(
        "down F12\n@1 context vehicle\n@10 down W\n@20 down Q\n@25 up Q\n@30 wheel -1\n@32 down RMB\n@33 wheel 1\n@34 up RMB\n"
        "@40 down LMB\n@41 up LMB\n@50 down Q\n@51 up Q\n@60 down LMB\n@61 up LMB\n@70 down LAlt\n@71 mouse 0 125\n@400 up LAlt\n"
        "@500 context map\n@510 down LMB\n@512 up LMB\n@520 down LMB\n@521 mouse 40 0\n@523 up LMB\n@900 up W\n");
    CHECK(recording.error.empty());
    std::vector<ActionCounts> totals;
    for (const int fps : {24, 30, 60, 120, 1000}) {
        Input input(toggled_radio());
        ActionCounts sum{};
        run_at_fps(input, recording.events, fps, [&](Time, const Frame& f) { for (std::size_t a = 0; a < action_count; ++a) sum[a] += f.presses[a]; });
        totals.push_back(sum);
    }
    for (const auto& t : totals) CHECK(t == totals[0]);
    CHECK(totals[0][index(A::NextRadio)] == 1 && totals[0][index(A::CategoryUp)] == 1 && totals[0][index(A::RadioPower)] == 1);
    CHECK(totals[0][index(A::Fire)] == 1 && totals[0][index(A::SetWaypoint)] == 1 && totals[0][index(A::DragMap)] == 1);
}

// ---- Regressions from the review of b3fdf0f -------------------------------------

TEST(the_weapon_wheel_stops_firing_from_any_key_and_from_a_toggle) {
    Rig r(Context::Gameplay, with(Context::Gameplay, A::Fire, {Key::J, {Key::MouseLeft, T::Toggle}}));
    r.down(Key::J); r.down(Key::Tab); r.tick(300ms);
    CHECK(!r.held(A::Fire));
    r.up(Key::Tab);
    CHECK(!r.held(A::Fire));
    r.up(Key::J);
    r.tap(Key::MouseLeft);
    CHECK(r.held(A::Fire));
    r.down(Key::Tab); r.tick(300ms); r.up(Key::Tab);
    CHECK(!r.held(A::Fire));
    // The button that opens the wheel must not close it again.
    Rig side(Context::Gameplay, with(Context::Gameplay, A::Inventory, {Key::Mouse5}));
    side.down(Key::Mouse5);
    CHECK(side.open(Layer::WeaponWheel));
}
TEST(a_closing_layer_ends_its_toggles) {
    Rig r(Context::Vehicle, with(Layer::Radio, A::RadioPower, {{Key::MouseLeft, T::Toggle}}, toggled_radio()));
    r.tap(Key::Q); r.tap(Key::MouseLeft);
    CHECK(r.held(A::RadioPower));
    r.tap(Key::Q);
    CHECK(!r.held(A::RadioPower));
    r.tap(Key::Q);
    CHECK(!r.held(A::RadioPower) && r.input.snapshot(r.tick()).toggled.count() == 1);
}
TEST(a_combination_whose_first_key_opens_a_layer_is_not_shown) {
    auto config = with(Layer::Radio, A::RadioPower, {{Key::MouseLeft, T::Press, Key::Tab}});
    Rig r(Context::Vehicle, config);
    CHECK(prompt_path(config, r.input.snapshot(r.tick()), A::RadioPower, 0ms).empty());
    config = with(Layer::Radio, A::NextRadio, {{Key::WheelDown, T::Press, Key::MouseRight}}, with(Context::Vehicle, A::NextRadio, {}));
    Rig q(Context::Vehicle, config);
    q.tap(Key::Q);
    CHECK(prompt_path(config, q.input.snapshot(q.tick()), A::NextRadio, 0ms).empty());
}
TEST(a_menu_the_game_never_opened_ends_on_time_by_itself) {
    for (const bool wheel : {false, true}) {
        Rig r(Context::Vehicle);
        r.input.set_facts({.gun_in_hand = {}, .radio_open = false, .wheel_open = {}, .split_triggers = {}}, r.tick());
        r.tap(Key::Q);
        r.frame();
        r.tick(Input::fact_delay);
        if (wheel) r.input.wheel(-1, r.tick());  // the first thing to happen must already meet the closed menu
        const auto f = r.frame();
        CHECK(f.presses[index(A::NextWeapon)] == wheel && !f.pressed(A::NextRadio) && !f.holding(A::RadioMenu) && !r.open(Layer::Radio));
    }
}
TEST(every_path_works_with_random_bindings_too) {
    std::uint32_t seed = 1;
    const auto random = [&](std::size_t n) { seed = seed * 1664525 + 1013904223; return (seed >> 8) % n; };
    const std::array keys{Key::W, Key::E, Key::Q, Key::Tab, Key::LAlt, Key::LCtrl, Key::MouseLeft, Key::MouseRight, Key::Mouse4, Key::WheelUp, Key::WheelDown, Key::Left};
    int paths = 0;
    for (int round = 0; round < 600; ++round) {
        auto config = default_config();
        const auto first = seed;
        for (int i = 0; i < 12; ++i) {
            const auto scope = Scope::at(random(scope_count));
            const auto action = static_cast<Action>(random(action_count));
            if (!action_available(action, scope)) continue;
            Binding b{keys[random(keys.size())], static_cast<Trigger>(random(4)), random(3) ? Key::Count : keys[random(keys.size())]};
            config.edit(scope, action) = {b};
        }
        for (const Layer l : {Layer::Talk, Layer::Radio, Layer::WeaponWheel}) {  // openers too
            const auto c = static_cast<Context>(random(context_count));
            if (random(2) && action_available(*layer_opener(l), c)) config.edit(c, *layer_opener(l)) = {{keys[random(keys.size())], static_cast<Trigger>(random(4))}};
        }
        if (has_errors(validate(config))) continue;
        const auto context = static_cast<Context>(random(context_count));
        const std::array before{keys[random(9)], keys[random(9)]};
        for (std::size_t a = 0; a < action_count; ++a) {
            const auto action = static_cast<Action>(a);
            if (!action_performable(action, context) || random(6)) continue;
            Rig r(context, config);
            r.tap(before[0]);
            r.down(before[1]);
            r.tick(400ms);
            const auto now = r.input.snapshot(r.tick());
            const auto path = prompt_path(config, now, action, 0ms);
            const bool busy = std::any_of(path.begin(), path.end(), [&](const auto& s) { return s.binding.key == before[1] || s.binding.with == before[1]; });
            if (path.empty() || busy || now.held[a]) continue;
            r.frame();
            play(r, path);
            if (!r.frame().pressed(action)) {
                std::string text = std::string(context_id(context)) + "." + std::string(action_id(action)) + " after " + std::string(key_name(before[0])) + ", " +
                                   std::string(key_name(before[1])) + ":";
                for (const auto& s : path) text += " " + binding_text(s.binding) + (s.keep ? "(keep)" : "");
                fail_check("seed", static_cast<int>(first), text + "\n" + serialize_config(config));
            }
            ++paths;
        }
    }
    CHECK(paths > 1000);
}
TEST(one_button_may_open_the_wheel_and_fire) {
    Rig r(Context::Gameplay, with(Context::Gameplay, A::Inventory, {Key::MouseLeft}));
    r.down(Key::MouseLeft);
    CHECK(r.open(Layer::WeaponWheel) && !r.held(A::Fire));
    r.up(Key::MouseLeft);
    CHECK(!r.open(Layer::WeaponWheel) && !r.held(A::Fire));
}
TEST(random_input_gives_the_same_result_however_often_someone_looks) {
    std::uint32_t seed = 7;
    const auto random = [&](std::size_t n) { seed = seed * 1664525 + 1013904223; return (seed >> 8) % n; };
    for (int round = 0; round < 60; ++round) {
        auto config = default_config();
        for (int i = 0; i < 30; ++i) {
            const auto scope = Scope::at(random(scope_count));
            const auto action = static_cast<Action>(random(action_count));
            if (action_available(action, scope)) config.edit(scope, action) = {{static_cast<Key>(random(index(Key::Mouse5) + 1)), static_cast<Trigger>(random(4))}};
        }
        if (has_errors(validate(config))) continue;
        struct Event { Time time; std::function<void(Input&, Time)> apply; };
        std::vector<Event> events;
        Time t{0};
        for (int i = 0; i < 300; ++i) {
            t += Time{static_cast<std::int64_t>(random(random(4) ? 20'000 : 700'000))};
            const auto key = static_cast<Key>(random(index(Key::Mouse5) + 1));
            const auto down = random(2) == 0;
            const auto a = static_cast<std::int64_t>(random(60)) - 30, b = static_cast<std::int64_t>(random(60)) - 30;
            const auto what = random(42);
            events.push_back({t, [=](Input& in, Time now) {
                if (what == 0) in.set_context(static_cast<Context>((a + 30) % static_cast<std::int64_t>(context_count)), now);
                else if (what == 1) { in.focus_lost(now); in.focus_gained(now); }
                else if (what == 2) in.controller_button(now);
                else if (what == 3) in.set_facts({.gun_in_hand = down, .radio_open = down, .wheel_open = a > 0, .split_triggers = b > 0}, now);
                else if (what == 40) in.keyboard_disconnected(now);
                else if (what == 41) in.mouse_disconnected(now);
                else if (what < 8) in.wheel(down ? 1 : -1, now);
                else if (what < 15) in.mouse({a, b}, now);
                else in.key(key, down, now);
            }});
        }
        const auto run = [&](Time look) {
            Input input(config);
            Time next = look;
            for (const auto& e : events) {
                for (; look > Time{0} && next < e.time; next += look) input.snapshot(next);
                e.apply(input, e.time);
            }
            return input.snapshot(t + 2s);
        };
        const auto never = run(0ms);
        for (const auto look : {1ms, 7ms, 33ms}) {
            const auto s = run(look);
            CHECK(s.presses == never.presses && s.releases == never.releases && s.held == never.held && s.toggled == never.toggled);
            CHECK(s.pressed_at == never.pressed_at && s.released_at == never.released_at && s.layers == never.layers);
            CHECK(s.aim == never.aim && s.game_motion == never.game_motion && std::abs(s.pressure.left - never.pressure.left) < 1e-12);
        }
        for (std::size_t a = 0; a < action_count; ++a) CHECK(never.presses[a] - never.releases[a] == never.held[a]);
        // Whatever happened before: with everything unplugged, nothing stays on or still waits.
        Input input(config);
        for (const auto& e : events) e.apply(input, e.time);
        input.set_facts({}, t);
        const auto read = input.snapshot(t);
        input.keyboard_disconnected(t); input.mouse_disconnected(t);
        const auto s = input.snapshot(t);
        CHECK(s.held.none() && s.toggled.none() && s.layers.none() && !s.pressure.open);
        FrameReader reader(read);
        CHECK(reader.read(s).presses == ActionCounts{} && input.snapshot(t + 2s).presses == s.presses);
    }
}

// ---- Vehicles ---------------------------------------------------------------------

TEST(the_radio_is_held_in_every_vehicle) {
    for (const auto context : {Context::Vehicle, Context::Motorcycle, Context::Boat, Context::Helicopter, Context::Plane, Context::Passenger}) {
        Rig r(context);
        const bool flies = context == Context::Plane || context == Context::Helicopter;
        const auto key = flies ? Key::R : Key::Q;
        r.down(Key::Q);
        CHECK(!r.open(Layer::Radio));  // in the air Q is yaw, elsewhere it could still be a tap
        r.up(Key::Q);
        CHECK(!r.open(Layer::Radio) && !r.frame().pressed(A::RadioMenu));
        r.down(key);
        r.tick(300ms);
        CHECK(r.open(Layer::Radio));
        r.frame();
        r.input.wheel(-1, r.tick());
        CHECK(r.frame().pressed(A::NextRadio));
        r.tick(5s);
        CHECK(r.open(Layer::Radio));
        r.up(key);
        CHECK(!r.open(Layer::Radio) && !r.held(A::RadioMenu));
    }
}
TEST(a_tap_draws_and_holsters_and_a_drawn_weapon_aims) {
    for (const auto context : {Context::Vehicle, Context::Motorcycle, Context::Boat, Context::Bicycle, Context::Passenger}) {
        Rig r(context);
        r.tap(Key::Tab);
        auto f = r.frame();
        CHECK(f.pressed(A::DrawWeapon) && f.pressed(A::Aim) && f.holding(A::Aim) && !f.pressed(A::Inventory));
        r.tick(5s);
        f = r.frame();
        CHECK(!f.pressed(A::Aim) && f.holding(A::Aim) && r.input.snapshot(r.tick()).ads);
        r.tap(Key::Tab);
        f = r.frame();
        CHECK(f.pressed(A::DrawWeapon) && !f.holding(A::Aim) && !r.input.snapshot(r.tick()).weapon_out);
    }
    Rig foot;
    foot.down(Key::Tab); foot.tick(300ms);
    CHECK(foot.open(Layer::WeaponWheel) && !foot.held(A::DrawWeapon));
    foot.up(Key::Tab);
    CHECK(!foot.held(A::Aim));
    foot.down(Key::MouseRight);
    CHECK(foot.held(A::Aim));
}
TEST(holding_the_draw_key_opens_the_wheel_and_the_weapon_stays_out) {
    Rig r(Context::Vehicle);
    r.down(Key::Tab); r.tick(300ms);
    CHECK(r.open(Layer::WeaponWheel) && !r.held(A::Aim));
    r.up(Key::Tab);
    CHECK(!r.open(Layer::WeaponWheel) && !r.held(A::Aim) && !r.held(A::DrawWeapon));  // a hold draws nothing
    r.tap(Key::Tab);
    CHECK(r.frame().pressed(A::Aim));
    r.down(Key::Tab); r.tick(300ms);
    CHECK(r.open(Layer::WeaponWheel) && !r.held(A::Aim));
    r.frame();
    r.up(Key::Tab);
    const auto f = r.frame();
    CHECK(f.pressed(A::Aim) && f.holding(A::Aim));
}
TEST(the_game_decides_whether_the_weapon_is_drawn) {
    Rig r(Context::Vehicle);
    const auto say = [&](std::optional<bool> gun) {
        r.input.set_facts({.gun_in_hand = gun, .radio_open = {}, .wheel_open = {}, .split_triggers = {}}, r.tick());
    };
    say(false);
    r.tap(Key::Tab);
    CHECK(r.held(A::Aim));  // it needs a moment
    say(true); say(false);
    CHECK(!r.held(A::Aim));  // confirmed, then holstered by the game: at once
    r.tap(Key::Tab);
    r.tick(Input::fact_delay);
    CHECK(!r.held(A::Aim));  // it never drew
    say(true);
    CHECK(r.held(A::Aim));  // drawn by other means
    say({});
    CHECK(!r.held(A::Aim));  // nobody here drew it
}
TEST(what_ends_and_what_keeps_a_drawn_weapon) {
    const auto after = [](auto act) {
        Rig r(Context::Vehicle);
        r.tap(Key::Tab);
        act(r);
        r.down(Key::F12); r.tick(1s);
        return r.held(A::Aim);
    };
    CHECK(after([](Rig&) {}));
    CHECK(after([](Rig& r) { r.input.set_config(r.input.config(), r.tick()); }));
    CHECK(after([](Rig& r) { const auto id = r.input.start_capture(r.tick()); CHECK(!r.held(A::Aim)); r.input.cancel_capture(r.tick(), id); }));
    CHECK(after([](Rig& r) { r.input.mouse_disconnected(r.tick()); }));
    CHECK(!after([](Rig& r) { r.input.keyboard_disconnected(r.tick()); }));
    CHECK(!after([](Rig& r) { r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick()); }));
    CHECK(!after([](Rig& r) { r.input.controller_button(r.tick()); }));
    CHECK(!after([](Rig& r) { r.input.set_context(Context::Gameplay, r.tick()); r.input.set_context(Context::Vehicle, r.tick()); }));
}
TEST(space_turns_a_boat_sharply_and_stays_the_handbrake_elsewhere) {
    for (const auto context : {Context::Vehicle, Context::Motorcycle, Context::Boat}) {
        Rig r(context);
        r.down(Key::Space);
        const bool boat = context == Context::Boat;
        CHECK(r.held(A::SharpTurn) == boat && r.held(A::Handbrake) == !boat);
    }
}
TEST(regression_aim_not_sent_yet_goes_with_the_keyboard_that_drew) {
    for (const bool resumed : {false, true}) for (const bool confirmed : {false, true}) {
        Rig r(Context::Vehicle);
        r.tap(Key::Tab);
        if (resumed) {
            r.frame();
            r.down(Key::Tab); r.tick(300ms);
            r.frame();
            r.up(Key::Tab);
        }
        if (confirmed) r.input.set_facts({.gun_in_hand = true, .radio_open = {}, .wheel_open = {}, .split_triggers = {}}, r.tick());
        r.input.keyboard_disconnected(r.tick());
        const auto f = r.frame();
        CHECK(f.pressed(A::Aim) == confirmed && f.holding(A::Aim) == confirmed);  // the game's word outlives a keyboard
    }
}
TEST(on_foot_a_tap_picks_up_and_holding_opens_the_wheel) {
    for (const auto layout : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        Rig r(Context::Gameplay, default_config(layout));
        r.down(Key::Tab);
        CHECK(!r.open(Layer::WeaponWheel) && !r.held(A::PickUp));  // not known yet which one it is
        r.up(Key::Tab);
        auto f = r.frame();
        CHECK(f.pressed(A::PickUp) && !f.pressed(A::Inventory) && !f.pressed(A::Interact) && !f.pressed(A::DrawWeapon));
        r.tick(300ms);
        CHECK(!r.held(A::PickUp));
        r.frame();
        r.down(Key::Tab); r.tick(300ms);
        CHECK(r.open(Layer::WeaponWheel));
        r.up(Key::Tab);
        f = r.frame();
        CHECK(!f.pressed(A::PickUp) && !r.open(Layer::WeaponWheel));
        r.tap(Key::E);
        f = r.frame();
        CHECK(f.pressed(A::Interact) && !f.pressed(A::PickUp));
    }
}
TEST(regression_nothing_is_picked_up_while_the_game_has_the_wheel_open) {
    const auto wheel = [](Rig& r, bool open) {
        r.input.set_facts({.gun_in_hand = {}, .radio_open = {}, .wheel_open = open, .split_triggers = {}}, r.tick(10ms));
    };
    for (const int when : {0, 1, 2, 3}) {
        Rig r;
        if (when == 0) wheel(r, true);
        r.down(Key::Tab);
        if (when == 1) wheel(r, true);
        if (when == 2) { wheel(r, true); wheel(r, false); }
        r.up(Key::Tab);
        if (when == 3) wheel(r, true);  // tapped, but not sent yet
        CHECK(!r.frame().pressed(A::PickUp) && !r.held(A::PickUp));
        wheel(r, false);
        r.tick(1s);
        r.frame();
        r.tap(Key::Tab);
        CHECK(r.frame().pressed(A::PickUp));
    }
}
