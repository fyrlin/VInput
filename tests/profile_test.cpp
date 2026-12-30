// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/calibration.hpp"
#include "kbm/devices.hpp"
#include "kbm/hid.hpp"
#include "kbm/latency.hpp"
#include "kbm/replay.hpp"
#include "../apps/desktop/demo_game.hpp"
#include "test.hpp"
#include <cmath>
#include <set>
using namespace kbm;
using namespace std::chrono_literals;

namespace {
struct Rig {
    Input input;
    Time t{0};
    FrameReader reader;
    explicit Rig(Context c = Context::Gameplay) : reader(input.snapshot(0us)) {
        input.key(Key::F12, true, tick()); input.key(Key::F12, false, tick());  // keyboard and mouse active
        input.set_context(c, tick());
    }
    Time tick(Time by = 1ms) { return t += by; }
    void down(Key k) { input.key(k, true, tick()); }
    void up(Key k) { input.key(k, false, tick()); }
    void tap(Key k) { down(k); up(k); }
    Snapshot snap() { return input.snapshot(tick()); }
    Frame frame() { return reader.read(snap()); }
};
}  // namespace

// ---- Vehicle profiles -----------------------------------------------------------

TEST(motorcycle_leans_and_steers) {
    Rig r(Context::Motorcycle);
    r.down(Key::W); r.down(Key::D); r.down(Key::LShift);
    auto f = r.frame();
    CHECK(f.holding(Action::Accelerate) && f.steer == 1 && f.lean == 1);
    r.up(Key::LShift); r.down(Key::LCtrl);
    CHECK(r.frame().lean == -1);
}
TEST(aircraft_has_its_own_axes) {
    Rig r(Context::Helicopter);
    r.down(Key::LShift); r.down(Key::Q); r.down(Key::Kp6); r.down(Key::Kp8);
    const auto f = r.frame();
    CHECK(f.flight == Flight{1, -1, 1, -1});  // 8 pushes the nose down
    CHECK(f.steer == 0 && !f.holding(Action::Accelerate) && !f.pressed(Action::Phone));
}
TEST(compact_layout_flies_and_leans_without_a_number_pad) {
    Input input(default_config(KeyboardLayout::Compact));
    FrameReader reader(input.snapshot(Time{0}));
    input.focus_gained(Time{1});
    input.set_context(Context::Helicopter, Time{2});
    input.key(Key::W, true, Time{3}); input.key(Key::D, true, Time{4});
    CHECK((reader.read(input.snapshot(Time{5})).flight == Flight{0, 0, 1, -1}));
    input.key(Key::W, false, Time{6}); input.key(Key::D, false, Time{6});
    input.key(Key::S, true, Time{7}); input.key(Key::A, true, Time{8});
    CHECK((reader.read(input.snapshot(Time{9})).flight == Flight{0, 0, -1, 1}));
    input.set_context(Context::Motorcycle, Time{10});
    input.key(Key::LShift, true, Time{11});
    CHECK(reader.read(input.snapshot(Time{12})).lean == 1);
}
TEST(boat_has_no_handbrake) {
    Rig r(Context::Boat);
    r.tap(Key::Space);
    CHECK(!r.frame().pressed(Action::Handbrake));
    CHECK(!action_available(Action::Handbrake, Context::Boat) && action_available(Action::Horn, Context::Boat));
}
TEST(vehicle_profiles_rebind_independently) {
    Rig r(Context::Motorcycle);
    auto c = r.input.config();
    c.edit(Context::Motorcycle, Action::Horn) = {Key::B};
    r.input.set_config(c, r.tick());
    r.tap(Key::B);
    CHECK(r.frame().pressed(Action::Horn));
    r.input.set_context(Context::Vehicle, r.tick());
    r.tap(Key::B);
    CHECK(!r.frame().pressed(Action::Horn));
}
TEST(every_vehicle_aims_with_the_mouse) {
    for (const auto c : {Context::Vehicle, Context::Motorcycle, Context::Boat, Context::Helicopter, Context::Plane, Context::Bicycle, Context::Passenger}) {
        CHECK(is_vehicle(c));
        Rig r(c);
        r.input.mouse({100, 0}, r.tick());
        CHECK(r.frame().look.yaw > 0);
    }
    CHECK(!is_vehicle(Context::Gameplay) && !is_vehicle(Context::Minigame));
}
TEST(phase_1_config_without_the_new_profiles_still_loads) {
    const auto r = parse_config("version = 1\n[bindings.vehicle]\nhorn = J\n");
    CHECK(r.ok() && r.issues.size() == 1);  // only that it is an old file
    CHECK(r.config.keys(Context::Vehicle, Action::Horn) == std::vector<Binding>{Key::J});
    CHECK(r.config.keys(Context::Motorcycle, Action::Horn) == std::vector<Binding>{Key::G});
}

// ---- Radial menus ---------------------------------------------------------------

TEST(radial_selects_clockwise_from_the_top) {
    const struct { MouseCounts push; int slot; } cases[]{
        {{0, -200}, 0}, {{200, -200}, 1}, {{200, 0}, 2}, {{200, 200}, 3},
        {{0, 200}, 4},  {{-200, 200}, 5}, {{-200, 0}, 6}, {{-200, -200}, 7}};
    for (const auto& c : cases) {
        Rig r;
        CHECK(r.input.open_radial(8, r.tick()));
        r.input.mouse(c.push, r.tick());
        CHECK(r.snap().radial.selected == c.slot);
    }
}
TEST(radial_holds_its_direction_and_does_not_move_the_camera) {
    Rig r;
    r.input.open_radial(8, r.tick());
    r.input.mouse({10, 0}, r.tick());
    CHECK(r.snap().radial.selected == -1);  // too small to be a choice
    r.input.mouse({5000, 0}, r.tick());
    r.tick(5s);
    auto f = r.frame();
    CHECK(f.radial.direction == Vec2{1, 0} && f.radial.selected == 2 && f.look == Angles{});
    r.input.mouse({-300, 0}, r.tick());  // the far edge is one diameter away, not 5000 counts
    CHECK(r.snap().radial.selected == 6);
}
TEST(radial_confirms_cancels_and_restores_aim) {
    Rig r;
    r.input.open_radial(4, r.tick());
    r.input.close_radial(true, r.tick());
    CHECK(r.snap().radial.confirmed == 0);  // nothing was selected
    r.input.open_radial(4, r.tick());
    r.input.mouse({0, 300}, r.tick());
    r.input.close_radial(true, r.tick());
    CHECK(r.snap().radial.confirmed == 1 && r.snap().radial.selected == 2 && !r.snap().radial.open);
    r.input.open_radial(4, r.tick());
    r.input.mouse({0, 300}, r.tick());
    r.input.set_context(Context::Menu, r.tick());
    CHECK(!r.snap().radial.open && r.snap().radial.confirmed == 1);
    CHECK(!r.input.open_radial(4, r.tick()));  // menus have a cursor instead
    r.input.set_context(Context::Gameplay, r.tick());
    CHECK(!r.input.open_radial(1, r.tick()) && !r.input.open_radial(17, r.tick()));
    r.frame();
    r.input.mouse({10, 0}, r.tick());
    CHECK(r.frame().look.yaw > 0);
}

// ---- Rebinding ------------------------------------------------------------------

TEST(capture_takes_the_next_press_without_triggering_it) {
    Rig r;
    r.down(Key::W);
    r.frame();
    r.input.start_capture(r.tick());
    auto s = r.snap();
    CHECK(s.capture.waiting && s.held.none());
    r.down(Key::Space);
    s = r.snap();
    CHECK(!s.capture.waiting && s.capture.captured == 1 && s.capture.key == Key::Space);
    auto f = r.frame();
    CHECK(!f.pressed(Action::Jump) && f.holding(Action::MoveForward));
    r.up(Key::Space); r.down(Key::Space);
    CHECK(r.frame().pressed(Action::Jump));
}
TEST(captured_movement_key_stays_inert_until_released) {
    Rig r;
    r.input.start_capture(r.tick());
    r.down(Key::W);
    CHECK(r.frame().move == Vec2{});
    r.up(Key::W); r.down(Key::W);
    CHECK(r.frame().move.y == 1);
}
TEST(capture_accepts_mouse_buttons_and_wheel) {
    Rig r;
    r.input.start_capture(r.tick());
    r.down(Key::Mouse5);
    CHECK(r.snap().capture.key == Key::Mouse5);
    r.input.start_capture(r.tick());
    r.input.wheel(-1, r.tick());
    CHECK(r.snap().capture.key == Key::WheelDown && r.snap().capture.captured == 2);
    CHECK(!r.frame().pressed(Action::NextWeapon));
}
TEST(capture_is_cancelled_without_a_result) {
    const auto cancelled = [](auto how) {
        Rig r;
        r.input.start_capture(r.tick());
        how(r);
        const auto s = r.snap();
        return !s.capture.waiting && s.capture.captured == 0 && !r.frame().pressed(Action::Pause);
    };
    CHECK(cancelled([](Rig& r) { r.down(Key::Escape); }));
    CHECK(cancelled([](Rig& r) { r.input.cancel_capture(r.tick()); }));
    CHECK(cancelled([](Rig& r) { r.input.controller_button(r.tick()); }));
    CHECK(cancelled([](Rig& r) { r.input.focus_lost(r.tick()); }));
}
TEST(rebind_replaces_appends_removes_and_moves) {
    constexpr auto g = Context::Gameplay;
    auto c = default_config();
    c.edit(g, Action::Melee) = {Key::G, Key::Mouse4};
    const auto keys = [&](const RebindResult& r) { return r.config.keys(g, Action::Melee); };
    CHECK(keys(rebind(c, g, Action::Melee, 0, Key::J)) == std::vector<Binding>{Key::J, Key::Mouse4});
    CHECK(keys(rebind(c, g, Action::Melee, 2, Key::J)) == std::vector<Binding>{Key::G, Key::Mouse4, Key::J});
    CHECK(keys(rebind(c, g, Action::Melee, 0, std::nullopt)) == std::vector<Binding>{Key::Mouse4});
    CHECK(keys(rebind(c, g, Action::Melee, 0, Key::Mouse4)) == std::vector<Binding>{Key::Mouse4});
    CHECK(keys(rebind(c, g, Action::Melee, 1, Key::G)) == std::vector<Binding>{Key::G});
    CHECK(!rebind(c, g, Action::Melee, 3, Key::J).ok() && !rebind(c, g, Action::Melee, 2, std::nullopt).ok());
    CHECK(!rebind(c, g, Action::Horn, 0, Key::J).ok());
}
TEST(rebind_conflicts_warn_but_essentials_are_protected) {
    auto c = default_config();
    c.edit(Context::Gameplay, Action::Pause) = {Key::Escape};
    const auto shared = rebind(c, Context::Gameplay, Action::Melee, 0, Key::R);
    CHECK(shared.ok() && shared.conflicts.size() == 1 && shared.conflicts[0].actions.size() == 2);
    const auto locked = rebind(c, Context::Gameplay, Action::Pause, 0, std::nullopt);
    CHECK(!locked.ok() && locked.config == c);
}

// ---- Several devices ------------------------------------------------------------

TEST(two_keyboards_share_one_key_state) {
    Rig r;
    DeviceHub hub(r.input);
    hub.connect(1); hub.connect(2);
    hub.key(1, Key::W, true, r.tick()); hub.key(2, Key::W, true, r.tick());
    hub.key(1, Key::W, false, r.tick());
    CHECK(r.frame().holding(Action::MoveForward));
    hub.key(2, Key::W, false, r.tick());
    CHECK(!r.frame().holding(Action::MoveForward));
}
TEST(unplugging_releases_only_that_devices_keys) {
    Rig r;
    DeviceHub hub(r.input);
    hub.connect(1); hub.connect(2);
    hub.key(1, Key::W, true, r.tick()); hub.key(1, Key::LShift, true, r.tick());
    hub.key(2, Key::W, true, r.tick());
    hub.disconnect(1, r.tick());
    const auto f = r.frame();
    CHECK(f.holding(Action::MoveForward) && !f.holding(Action::Sprint) && hub.size() == 1);
    hub.key(1, Key::Space, true, r.tick());  // a late event from the removed device
    CHECK(!r.frame().pressed(Action::Jump));
}
TEST(key_held_while_plugging_in_needs_a_fresh_press) {
    Rig r;
    DeviceHub hub(r.input);
    KeySet down;
    down.set(index(Key::Space));
    hub.connect(1, down);
    CHECK(!r.frame().pressed(Action::Jump));
    hub.key(1, Key::Space, false, r.tick()); hub.key(1, Key::Space, true, r.tick());
    CHECK(r.frame().pressed(Action::Jump));
}
TEST(hid_usages_map_to_the_right_keys) {
    CHECK(key_from_hid_usage(0x04) == Key::A && key_from_hid_usage(0x1B) == Key::X_ && key_from_hid_usage(0x1D) == Key::Z);
    CHECK(key_from_hid_usage(0x1E) == Key::Num1 && key_from_hid_usage(0x26) == Key::Num9 && key_from_hid_usage(0x27) == Key::Num0);
    CHECK(key_from_hid_usage(0x45) == Key::F12 && key_from_hid_usage(0x61) == Key::Kp9 && key_from_hid_usage(0xE5) == Key::RShift);
    CHECK(!key_from_hid_usage(0) && !key_from_hid_usage(0xE3) && !key_from_hid_usage(1000));
    std::set<Key> seen;
    for (unsigned u = 0; u < 256; ++u) if (const auto k = key_from_hid_usage(u)) seen.insert(*k);
    CHECK(seen.size() == key_count - 7);  // everything but 5 mouse buttons and 2 wheel directions
}

// ---- Diagnostics and calibration ------------------------------------------------

TEST(latency_percentiles_and_window) {
    LatencyStats s(100);
    CHECK(s.summary().samples == 0);
    for (int i = 1; i <= 100; ++i) s.add(Time{i});
    auto r = s.summary();
    CHECK(r.min == 1us && r.median == 50us && r.p95 == 95us && r.p99 == 99us && r.max == 100us);
    for (int i = 0; i < 100; ++i) s.add(7us);
    CHECK(s.summary().max == 7us && s.summary().samples == 100);
    s.add(-1us);
    CHECK(s.summary().rejected == 1 && s.summary().min == 7us);
}
TEST(report_rate_ignores_pauses) {
    ReportRate rate;
    Time t{0};
    for (int burst = 0; burst < 5; ++burst, t += 2s) for (int i = 0; i < 50; ++i) rate.add(t += 1ms);
    CHECK_NEAR(rate.hertz(), 1000);
    CHECK(ReportRate{}.hertz() == 0);
    ReportRate nudges;  // mostly standing still
    for (int i = 0; i < 40; ++i) { nudges.add(t += 1ms); nudges.add(t += 2s); nudges.add(t += 2s); }
    CHECK_NEAR(nudges.hertz(), 1000);
}
TEST(calibration_measures_dpi_and_solves_sensitivity) {
    const auto dpi = measured_dpi({3150, 0}, 10);  // 3150 counts over 10 cm
    CHECK(dpi && std::abs(*dpi - 800.1) < 1e-9);
    CHECK(!measured_dpi({50, 0}, 10) && !measured_dpi({3150, 0}, 0) && !measured_dpi({100000000, 0}, 1));
    MouseSettings m;
    const auto s = sensitivity_for_turn(m, 800, 30);
    CHECK(s);
    m.sensitivity = *s;
    CHECK_NEAR(cm_per_turn(m, 800), 30);
    // The turn really is 30 cm: feed that many counts through the core.
    auto c = default_config();
    c.mouse = m;
    Rig r;
    r.input.set_config(c, r.tick());
    r.input.mouse({std::llround(30 / 2.54 * 800), 0}, r.tick());
    CHECK(std::abs(r.frame().look.yaw - 2 * 3.14159265358979) < 1e-3);
    CHECK(!sensitivity_for_turn(m, 800, 0) && !sensitivity_for_turn(m, 0, 30) && !sensitivity_for_turn(m, 800, 1e9));
}

// ---- The demo game used by the test application ---------------------------------

TEST(demo_game_walks_through_every_transition) {
    Rig r;
    DemoGame game;
    const auto step = [&] { const auto f = r.frame(); game.update(r.input, f, r.tick()); return r.snap(); };
    CHECK(step().prompt_count == 2);
    r.tap(Key::F);
    CHECK(step().context == Context::Vehicle);
    r.tap(Key::M);
    CHECK(step().context == Context::Map);
    r.tap(Key::Escape);
    CHECK(step().context == Context::Vehicle);
    r.tap(Key::F);
    CHECK(step().context == Context::Gameplay);
    CHECK(step().prompt_count == 2);
    r.down(Key::Tab); r.tick(300ms);
    CHECK(step().radial.open);
    r.input.mouse({300, 0}, r.tick());
    step();
    r.up(Key::Tab);
    CHECK(!step().radial.open);
    step();
    CHECK(game.wheel_choice() == 2);
    std::set<Context> seen;
    for (std::size_t i = 0; i < context_count; ++i) {
        game.cycle_context(r.input, r.snap().context, r.tick());
        seen.insert(r.snap().context);
    }
    CHECK(seen.size() == context_count);
}
TEST(new_replay_commands) {
    const auto parsed = parse_replay("down F12\nradial 8\nmouse 200 0\nradial confirm\ncapture\ndown Space\n");
    CHECK(parsed.error.empty());
    Input input;
    run_at_fps(input, parsed.events, 60);
    const auto s = input.snapshot(1s);
    CHECK(s.radial.confirmed == 1 && s.radial.selected == 2 && s.capture.key == Key::Space);
    CHECK(!parse_replay("radial 1").error.empty() && !parse_replay("radial").error.empty() && !parse_replay("radial 8x").error.empty());
}

// ---- Regressions found in the 0.3.0 review --------------------------------------

TEST(controller_cancels_a_capture_even_when_it_was_already_active) {
    for (const bool stick : {false, true}) {
        Input input;  // no keyboard or mouse used yet, so the controller is active
        input.start_capture(1ms);
        CHECK(input.snapshot(2ms).device == Device::Controller && input.snapshot(2ms).capture.waiting);
        if (stick) input.controller_stick(1, 3ms);
        else input.controller_button(3ms);
        const auto s = input.snapshot(4ms);
        CHECK(!s.capture.waiting && s.capture.captured == 0);
        input.key(Key::W, true, 5ms);  // and the next key plays normally
        CHECK(input.snapshot(6ms).held[index(Action::MoveForward)]);
    }
}
TEST(waiting_for_a_key_does_not_turn_the_camera_or_scroll) {
    Rig r;
    r.input.start_capture(r.tick());
    r.input.mouse({30, 10}, r.tick());
    CHECK(r.frame().look == Angles{});
    r.input.wheel(1, r.tick());
    const auto f = r.frame();
    CHECK(f.wheel == 0 && r.snap().capture.key == Key::WheelUp);
    r.input.mouse({30, 0}, r.tick());  // aiming resumes, without the motion made while waiting
    const auto yaw = r.frame().look.yaw;
    Rig fresh;
    fresh.input.mouse({30, 0}, fresh.tick());
    CHECK(yaw > 0 && std::abs(yaw - fresh.frame().look.yaw) < 1e-12);
}
TEST(waiting_for_a_key_does_not_move_a_radial_selection) {
    Rig r;
    r.input.open_radial(8, r.tick());
    r.input.start_capture(r.tick());
    r.input.mouse({150, 0}, r.tick());
    CHECK(r.snap().radial.selected == -1);
}
TEST(the_cursor_still_moves_while_waiting_for_a_key) {
    Rig r(Context::Menu);
    const auto before = r.snap().cursor.position;
    r.input.start_capture(r.tick());
    r.input.mouse({40, 0}, r.tick());
    CHECK(r.snap().cursor.position.x > before.x);
}
TEST(confirmed_radial_slot_survives_reopening) {
    Rig r;
    CHECK(r.snap().radial.confirmed_slot == -1);
    r.input.open_radial(8, r.tick());
    r.input.mouse({150, 0}, r.tick());
    r.input.close_radial(true, r.tick());
    r.input.open_radial(8, r.tick());  // before anyone read the choice
    auto f = r.frame();
    CHECK(f.radial.open && f.radial.selected == -1 && f.radial.confirmed == 1 && f.radial.confirmed_slot == 2);
    r.input.mouse({0, -300}, r.tick());
    r.input.close_radial(false, r.tick());  // cancelling is not a choice
    CHECK(r.snap().radial.confirmed == 1 && r.snap().radial.confirmed_slot == 2);
}
TEST(partial_mouse_and_wheel_input_does_not_outlive_a_capture) {
    Input input;  // the controller is active
    const auto before = input.snapshot(0us);
    input.start_capture(1ms);
    input.mouse({10, 0}, 2ms);  // below the threshold for switching device
    input.controller_button(3ms);
    input.mouse({2, 0}, 4ms);
    CHECK(input.snapshot(5ms).aim == before.aim && input.snapshot(5ms).device == Device::Controller);

    for (const bool cancel : {false, true}) {
        Rig r;
        r.input.start_capture(r.tick());
        r.input.wheel(0.75, r.tick());
        if (cancel) r.input.cancel_capture(r.tick());
        else r.tap(Key::E);
        r.input.wheel(0.25, r.tick());
        CHECK(r.frame().wheel == 0);
        r.input.wheel(0.75, r.tick());
        CHECK(r.frame().wheel == 1);
    }
    Rig r;
    r.input.wheel(0.75, r.tick());  // nor does a partial notch from before it complete one
    r.input.start_capture(r.tick());
    r.input.wheel(0.25, r.tick());
    CHECK(r.snap().capture.waiting);
}
TEST(minigames_see_no_raw_motion_while_waiting_for_a_key) {
    Rig r(Context::Minigame);
    r.input.start_capture(r.tick());
    r.input.mouse({30, 10}, r.tick());
    CHECK(r.frame().motion == MouseCounts{});
    r.input.cancel_capture(r.tick());
    r.input.mouse({5, 0}, r.tick());
    CHECK(r.frame().motion == MouseCounts{5, 0});
}
TEST(switching_device_during_a_capture_presses_nothing) {
    Rig r;
    r.down(Key::W);
    r.input.start_capture(r.tick());
    r.frame();
    r.input.controller_button(r.tick());
    const auto f = r.frame();
    CHECK(f.device == Device::Controller && !r.snap().capture.waiting);
    CHECK(!f.pressed(Action::MoveForward) && !f.released(Action::MoveForward) && f.move == Vec2{});
}

TEST(demo_map_closes_with_m_and_a_paused_minigame_comes_back) {
    Input input;
    DemoGame game;
    FrameReader reader(input.snapshot(Time{0}));
    Time t{0};
    const auto tap = [&](Key key) {
        input.key(key, true, t += Time{1000});
        game.update(input, reader.read(input.snapshot(t += Time{1000})), t);
        input.key(key, false, t += Time{1000});
        game.update(input, reader.read(input.snapshot(t += Time{1000})), t);
        return input.snapshot(t).context;
    };
    CHECK(tap(Key::M) == Context::Map && tap(Key::M) == Context::Gameplay);
    input.set_context(Context::Minigame, t += Time{1000});
    CHECK(tap(Key::Escape) == Context::Menu && tap(Key::Escape) == Context::Minigame);
    CHECK(tap(Key::LCtrl) == Context::Gameplay);
}
