// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/input.hpp"
#include "test.hpp"
#include <limits>
#include <numbers>
using namespace kbm;
using namespace std::chrono_literals;

namespace {
// Input plus one consumer and a clock that moves 1 ms per event.
struct Rig {
    Input input;
    Time t{0};
    FrameReader reader;
    explicit Rig(Config c = default_config()) : input(std::move(c)), reader(input.snapshot(0us)) {}
    Time tick(Time by = 1ms) { return t += by; }
    void down(Key k) { input.key(k, true, tick()); }
    void up(Key k) { input.key(k, false, tick()); }
    void tap(Key k) { down(k); up(k); }
    void mouse(std::int64_t x, std::int64_t y) { input.mouse({x, y}, tick()); }
    void context(Context c) { input.set_context(c, tick()); }
    void pad() { input.controller_button(tick()); }
    Snapshot snap() { return input.snapshot(tick()); }
    Frame frame() { return reader.read(snap()); }
};
constexpr double rad(double degrees) { return degrees * std::numbers::pi / 180; }
}  // namespace

// ---- Regressions: the six bugs found in the Phase 0 review ----------------------

TEST(a_view_shares_the_configuration_and_keeps_its_own_version) {
    Input input;
    const auto a = input.view(Time{1}), b = input.view(Time{2});
    CHECK(a.config == b.config);  // the same object: nothing is copied per frame
    auto c = *a.config;
    c.mouse.sensitivity = 2;
    CHECK(!has_errors(input.set_config(c, Time{3})));
    CHECK(a.config->mouse.sensitivity == 1 && input.view(Time{4}).config->mouse.sensitivity == 2);
}
TEST(regression_movement_survives_a_menu_visit) {
    Rig r;
    r.down(Key::W);
    CHECK(r.frame().move.y == 1);
    r.context(Context::Menu);
    CHECK(r.frame().move.y == 0);
    r.context(Context::Gameplay);
    CHECK(r.frame().move.y == 1);
    r.up(Key::W);
    CHECK(r.frame().move.y == 0);
}
TEST(regression_key_released_inside_menu_does_not_stick) {
    Rig r;
    r.down(Key::W);
    r.context(Context::Menu);
    r.up(Key::W);
    r.context(Context::Gameplay);
    CHECK(r.frame().held.none());
}
TEST(regression_press_is_kept_when_context_changes_in_the_same_frame) {
    Rig r;
    r.down(Key::M);
    r.context(Context::Map);
    const auto f = r.frame();
    CHECK(f.context == Context::Map);
    // M also closes the map. The press that opened it must not: it is still that one press.
    CHECK(f.presses[index(Action::Map)] == 1 && f.releases[index(Action::Map)] == 0);
    CHECK(!f.pressed(Action::BackMenu) && !r.frame().pressed(Action::Map));
    r.up(Key::M);
    CHECK(r.frame().releases[index(Action::Map)] == 1);
    r.down(Key::M);
    CHECK(r.frame().pressed(Action::Map));
}
TEST(regression_a_key_with_another_job_goes_stale_when_the_context_changes) {
    Rig r;
    r.down(Key::LCtrl);  // crouch, and "back" in menus
    r.context(Context::Menu);
    const auto f = r.frame();
    CHECK(f.presses[index(Action::Crouch)] == 1 && f.releases[index(Action::Crouch)] == 1 && !f.pressed(Action::BackMenu));
}
TEST(regression_controller_handoff_releases_held_actions) {
    Rig r;
    r.down(Key::W); r.down(Key::MouseLeft);
    r.frame();
    r.pad();
    const auto f = r.frame();
    CHECK(f.device == Device::Controller && f.held.none() && f.move == Vec2{});
    CHECK(f.released(Action::MoveForward) && f.released(Action::Fire));
}
TEST(regression_keyboard_takeover_resumes_movement_but_not_fire) {
    Rig r;
    r.down(Key::W); r.down(Key::MouseLeft);
    r.pad();
    r.frame();
    r.down(Key::R);
    const auto f = r.frame();
    CHECK(f.device == Device::KeyboardMouse && f.pressed(Action::Reload));
    CHECK(f.holding(Action::MoveForward) && !f.holding(Action::Fire) && !f.pressed(Action::Fire));
}
TEST(regression_mouse_jitter_does_not_take_over) {
    Rig r;
    for (int i = 0; i < 1000; ++i) r.mouse(i % 2 ? 1 : -1, 0);
    const auto f = r.frame();
    CHECK(f.device == Device::Controller && f.motion == MouseCounts{} && f.look == Angles{});
}
TEST(regression_slow_drift_does_not_take_over) {
    Rig r;
    for (int i = 0; i < 100; ++i) { r.tick(20ms); r.mouse(1, 0); }  // about 5 counts per window
    CHECK(r.frame().device == Device::Controller);
}
TEST(regression_rapid_taps_are_counted) {
    Rig r;
    r.tap(Key::Space); r.tap(Key::Space); r.tap(Key::Space);
    const auto f = r.frame();
    CHECK(f.presses[index(Action::Jump)] == 3 && f.releases[index(Action::Jump)] == 3);
    CHECK(!f.holding(Action::Jump));
    CHECK(!r.frame().pressed(Action::Jump));
}
TEST(regression_cursor_starts_centred) {
    Rig r;
    CHECK(r.snap().cursor.position == Vec2{960, 540});
    CHECK(r.input.set_viewport(3840, 2160, r.tick()));
    CHECK(r.snap().cursor.position == Vec2{1920, 1080});
}

// ---- Physical state and logical actions -----------------------------------------

TEST(diagonal_movement_is_normalized_and_opposites_cancel) {
    Rig r;
    r.down(Key::W); r.down(Key::D);
    auto f = r.frame();
    CHECK_NEAR(std::hypot(f.move.x, f.move.y), 1);
    r.down(Key::A);
    f = r.frame();
    CHECK(f.move == Vec2{0, 1});
}
TEST(auto_repeat_is_ignored_even_across_contexts) {
    Rig r;
    r.down(Key::MouseLeft); r.down(Key::MouseLeft);
    CHECK(r.frame().presses[index(Action::Fire)] == 1);
    r.context(Context::Menu);
    r.down(Key::MouseLeft);
    CHECK(!r.frame().pressed(Action::Select));
    r.up(Key::MouseLeft); r.down(Key::MouseLeft);
    CHECK(r.frame().pressed(Action::Select));
}
TEST(click_that_closes_a_menu_does_not_fire) {
    Rig r;
    r.context(Context::Menu);
    r.down(Key::MouseLeft);
    r.context(Context::Gameplay);
    auto f = r.frame();
    CHECK(!f.pressed(Action::Fire) && !f.holding(Action::Fire));
    r.up(Key::MouseLeft); r.down(Key::MouseLeft);
    CHECK(r.frame().pressed(Action::Fire));
}
TEST(entering_a_vehicle_continues_the_same_action_but_not_walking_as_driving) {
    Rig r;
    r.down(Key::MouseLeft); r.down(Key::W);
    r.frame();
    r.context(Context::Vehicle);
    const auto f = r.frame();
    CHECK(f.holding(Action::Fire) && !f.pressed(Action::Fire) && !f.released(Action::Fire));
    CHECK(!f.holding(Action::Accelerate) && f.released(Action::MoveForward));
    r.up(Key::W); r.down(Key::W);
    CHECK(r.frame().pressed(Action::Accelerate));
    r.context(Context::Motorcycle);  // there the key means the same
    CHECK(r.frame().holding(Action::Accelerate));
}
TEST(enter_vehicle_key_does_not_immediately_exit) {
    Rig r;
    r.down(Key::F);
    r.context(Context::Vehicle);
    CHECK(!r.frame().pressed(Action::ExitVehicle));
    r.up(Key::F); r.down(Key::F);
    CHECK(r.frame().pressed(Action::ExitVehicle));
}
TEST(two_keys_for_one_action_act_as_one_button) {
    Rig r;
    auto c = r.input.config();
    c.edit(Context::Gameplay, Action::Melee) = {Key::G, Key::Mouse4};
    r.input.set_config(c, r.tick());
    r.down(Key::G); r.down(Key::Mouse4);
    CHECK(r.frame().presses[index(Action::Melee)] == 1);
    r.up(Key::G);
    CHECK(r.frame().holding(Action::Melee));
    r.up(Key::Mouse4);
    CHECK(r.frame().releases[index(Action::Melee)] == 1);
}
TEST(vehicle_steering) {
    Rig r;
    r.context(Context::Vehicle);
    r.down(Key::A);
    CHECK(r.frame().steer == -1);
    r.down(Key::D);
    CHECK(r.frame().steer == 0);
}
TEST(minigame_mouse_is_raw_only) {
    Rig r;
    r.context(Context::Minigame);
    r.down(Key::A);
    r.mouse(30, 4);
    const auto f = r.frame();
    CHECK(f.holding(Action::MinigameLeft) && f.motion == MouseCounts{30, 4});
    CHECK(f.look == Angles{} && !f.cursor.visible && f.cursor.position == Vec2{960, 540});
}
TEST(focus_loss_releases_and_ignores_until_regained) {
    Rig r;
    r.down(Key::W); r.down(Key::MouseLeft);
    r.frame();
    r.input.focus_lost(r.tick());
    r.down(Key::Space); r.mouse(100, 0); r.input.wheel(1, r.tick());
    auto f = r.frame();
    CHECK(f.held.none() && f.released(Action::Fire) && !f.pressed(Action::Jump) && f.motion == MouseCounts{} && f.wheel == 0);
    KeySet down;
    down.set(index(Key::W)); down.set(index(Key::MouseLeft));
    r.input.focus_gained(r.tick(), down);
    f = r.frame();
    CHECK(f.holding(Action::MoveForward) && !f.holding(Action::Fire));
}
TEST(disconnect_only_releases_that_device) {
    Rig r;
    r.down(Key::W); r.down(Key::MouseLeft);
    r.input.mouse_disconnected(r.tick());
    auto f = r.frame();
    CHECK(f.holding(Action::MoveForward) && !f.holding(Action::Fire));
    r.down(Key::MouseLeft);
    r.input.keyboard_disconnected(r.tick());
    f = r.frame();
    CHECK(!f.holding(Action::MoveForward) && f.holding(Action::Fire));
}

// ---- Mouse, units and sensitivity -----------------------------------------------

TEST(aim_uses_radians_and_documented_signs) {
    Rig r;
    r.down(Key::W);
    r.mouse(100, 50);
    const auto f = r.frame();
    CHECK_NEAR(f.look.yaw, rad(2.2));     // right is positive
    CHECK_NEAR(f.look.pitch, rad(-1.1));  // mouse towards the user looks down
    CHECK(f.motion == MouseCounts{100, 50});
}
TEST(sensitivity_ads_vertical_scale_and_inversion) {
    auto c = default_config();
    c.mouse.sensitivity = 2; c.mouse.ads_sensitivity = 0.5; c.mouse.vertical_scale = 0.75;
    c.mouse.invert_x = c.mouse.invert_y = true;
    Rig r(c);
    r.down(Key::W);
    r.mouse(100, 100);
    auto f = r.frame();
    CHECK_NEAR(f.look.yaw, rad(-4.4));
    CHECK_NEAR(f.look.pitch, rad(3.3));
    r.down(Key::MouseRight);
    r.mouse(100, 100);
    f = r.frame();
    CHECK_NEAR(f.look.yaw, rad(-2.2));
    CHECK_NEAR(f.look.pitch, rad(1.65));
}
TEST(ads_change_does_not_rescale_earlier_motion) {
    auto c = default_config();
    c.mouse.ads_sensitivity = 0.5;
    Rig r(c);
    r.down(Key::W);
    r.mouse(100, 0); r.down(Key::MouseRight); r.mouse(100, 0);
    CHECK_NEAR(r.frame().look.yaw, rad(2.2 + 1.1));
}
TEST(ads_override_and_aim_scale) {
    auto c = default_config();
    c.mouse.ads_sensitivity = 0.5;
    Rig r(c);
    r.down(Key::W);
    r.input.set_ads(true, r.tick());
    CHECK(r.input.set_aim_scale(0.25, r.tick()));
    r.mouse(100, 0);
    CHECK(r.snap().ads);
    CHECK_NEAR(r.frame().look.yaw, rad(2.2 * 0.5 * 0.25));
    r.input.set_ads(std::nullopt, r.tick());
    CHECK(!r.snap().ads);
    CHECK(!r.input.set_aim_scale(0, r.tick()));
    CHECK(!r.input.set_aim_scale(std::numeric_limits<double>::quiet_NaN(), r.tick()));
}
TEST(cursor_moves_clamps_and_scales_with_viewport) {
    Rig r;
    r.down(Key::W);
    r.context(Context::Menu);
    r.mouse(10, -20);
    CHECK(r.frame().cursor.position == Vec2{970, 520});
    r.mouse(100000, 100000);
    CHECK(r.frame().cursor.position == Vec2{1919, 1079});
    r.input.set_viewport(3840, 2160, r.tick());
    r.context(Context::Gameplay); r.context(Context::Map);
    CHECK(r.frame().cursor.position == Vec2{1920, 1080});  // recentred on opening
    r.mouse(10, 0);
    CHECK(r.frame().cursor.position == Vec2{1940, 1080});
    CHECK(!r.input.set_viewport(0, 100, r.tick()));
}
TEST(cursor_is_visible_only_in_menus_with_keyboard_and_mouse) {
    Rig r;
    r.context(Context::Menu);
    CHECK(!r.frame().cursor.visible);
    r.mouse(50, 0);
    CHECK(r.frame().cursor.visible);
    r.pad();
    CHECK(!r.frame().cursor.visible);
    r.tick(1s); r.mouse(50, 0);
    r.context(Context::Gameplay);
    CHECK(!r.frame().cursor.visible);
}
TEST(pointer_click_stays_swallowed_until_release_but_can_be_captured_for_rebinding) {
    Rig r;
    r.context(Context::Menu);
    r.input.menu_pointer(true, false);
    r.down(Key::MouseLeft);
    CHECK(!r.frame().pressed(Action::Select));
    r.input.menu_pointer(false, false);
    r.tick(1s);
    CHECK(!r.frame().holding(Action::Select));
    r.up(Key::MouseLeft);
    CHECK(!r.frame().pressed(Action::Select));
    r.tap(Key::MouseLeft);
    CHECK(r.frame().pressed(Action::Select));
    r.input.menu_pointer(true, false);
    r.input.start_capture(r.tick());
    r.down(Key::MouseLeft);
    const auto capture = r.snap().capture;
    CHECK(!capture.waiting && capture.captured == 1 && capture.key == Key::MouseLeft);
    CHECK(!r.frame().pressed(Action::Select));
    r.up(Key::MouseLeft);
    r.context(Context::Gameplay);
    r.tap(Key::MouseLeft);
    CHECK(r.frame().pressed(Action::Fire));
}

TEST(extreme_motion_is_bounded) {
    Rig r;
    r.down(Key::W);
    for (int i = 0; i < 10; ++i)
        r.mouse(std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::max());
    const auto f = r.frame();
    CHECK(f.motion == MouseCounts{-10'000'000, 10'000'000} && std::isfinite(f.look.yaw));
}

// ---- Wheel ----------------------------------------------------------------------

TEST(wheel_notches_are_presses) {
    Rig r;
    r.input.wheel(-3, r.tick());
    const auto f = r.frame();
    CHECK(f.wheel == -3 && f.device == Device::KeyboardMouse);
    CHECK(f.presses[index(Action::NextWeapon)] == 3 && f.releases[index(Action::NextWeapon)] == 3);
    CHECK(!f.holding(Action::NextWeapon));
}
TEST(fractional_wheel_accumulates_and_reversal_resets) {
    Rig r;
    for (int i = 0; i < 9; ++i) r.input.wheel(0.1, r.tick());
    CHECK(r.frame().wheel == 0);
    r.input.wheel(0.1, r.tick());
    CHECK(r.frame().wheel == 1);
    r.input.wheel(0.9, r.tick()); r.input.wheel(-0.9, r.tick());
    CHECK(r.frame().wheel == 0);
    r.input.wheel(-0.1, r.tick());
    CHECK(r.frame().wheel == -1);
    r.input.wheel(std::numeric_limits<double>::infinity(), r.tick());
    CHECK(r.frame().wheel == 0);
}
TEST(wheel_is_not_accepted_as_a_held_key) {
    Rig r;
    r.down(Key::WheelUp);
    CHECK(r.frame().held.none());
}

// ---- Device switching -----------------------------------------------------------

TEST(deliberate_motion_takes_over_and_is_not_lost) {
    Rig r;
    r.mouse(6, 0); r.mouse(6, 0); r.mouse(5, 0);
    const auto f = r.frame();
    CHECK(f.device == Device::KeyboardMouse && f.motion == MouseCounts{17, 0});
}
TEST(cooldown_blocks_motion_but_not_presses) {
    Rig r;
    r.down(Key::W); r.pad();
    r.mouse(500, 0);
    CHECK(r.frame().device == Device::Controller);
    r.tap(Key::E);
    auto f = r.frame();
    CHECK(f.device == Device::KeyboardMouse && f.pressed(Action::Interact));
    r.pad();
    r.tick(250ms); r.mouse(500, 0);
    CHECK(r.frame().device == Device::KeyboardMouse);
}
TEST(stick_needs_threshold_and_must_recentre) {
    Rig r;
    const auto stick = [&](double v) { r.input.controller_stick(v, r.tick()); return r.frame().device; };
    r.down(Key::W); r.tick(1s);
    CHECK(stick(0.30) == Device::KeyboardMouse);
    CHECK(stick(0.40) == Device::Controller);
    r.tick(1s); r.tap(Key::E); r.tick(1s);
    CHECK(stick(0.40) == Device::KeyboardMouse);  // still deflected, never recentred
    CHECK(stick(0.25) == Device::KeyboardMouse);
    CHECK(stick(0.40) == Device::KeyboardMouse);  // 0.25 is not below the release level
    CHECK(stick(0.10) == Device::KeyboardMouse);
    CHECK(stick(0.40) == Device::Controller);
    CHECK(stick(std::numeric_limits<double>::quiet_NaN()) == Device::Controller);
}
TEST(stick_pushed_during_cooldown_claims_afterwards) {
    Rig r;
    r.tap(Key::W);
    r.input.controller_stick(1, r.tick());
    CHECK(r.frame().device == Device::KeyboardMouse);
    r.input.controller_stick(1, r.tick(300ms));
    CHECK(r.frame().device == Device::Controller);
}
TEST(key_release_does_not_change_device) {
    Rig r;
    r.down(Key::W); r.pad(); r.up(Key::W);
    CHECK(r.frame().device == Device::Controller);
}

// ---- Configuration at run time --------------------------------------------------

TEST(rebinding_applies_live_and_invalid_config_is_refused) {
    Rig r;
    auto c = r.input.config();
    c.edit(Context::Gameplay, Action::Jump) = {Key::J};
    CHECK(!has_errors(r.input.set_config(c, r.tick())));
    r.tap(Key::Space);
    CHECK(!r.frame().pressed(Action::Jump));
    r.tap(Key::J);
    CHECK(r.frame().pressed(Action::Jump));
    auto bad = c;
    bad.mouse.sensitivity = -1;
    CHECK(has_errors(r.input.set_config(bad, r.tick())));
    CHECK(r.input.config() == c && r.snap().config_revision == 1);
}
TEST(rebinding_a_held_key_needs_a_fresh_press) {
    Rig r;
    r.down(Key::J);
    auto c = r.input.config();
    c.edit(Context::Gameplay, Action::Jump) = {Key::J};
    r.input.set_config(c, r.tick());
    CHECK(!r.frame().pressed(Action::Jump));
}
TEST(time_never_runs_backwards) {
    Rig r;
    r.input.key(Key::W, true, 100ms);
    r.input.key(Key::W, false, 50ms);
    CHECK(r.input.snapshot(10ms).time == 100ms);
    CHECK(r.frame().releases[index(Action::MoveForward)] == 1);
}

// ---- Regressions from the review of 10fb614 -------------------------------------

TEST(unplugging_the_mouse_keeps_a_key_tap_of_the_same_action) {
    Input input;
    auto c = input.config();
    c.edit(Context::Gameplay, Action::Interact) = {Key::Mouse4, Key::E};
    c.edit(Context::Gameplay, Action::Melee).clear();
    input.set_config(c, 0us);
    FrameReader reader(input.snapshot(1ms));
    PulsedButtons pulses;
    input.key(Key::Mouse4, true, 2ms); input.key(Key::Mouse4, false, 3ms);
    CHECK(reader.read(input.snapshot(4ms)).presses[index(Action::Interact)] == 1);
    input.key(Key::E, true, 5ms); input.key(Key::E, false, 6ms);
    input.mouse_disconnected(7ms);
    const auto f = reader.read(input.snapshot(8ms));
    CHECK(f.presses[index(Action::Interact)] == 1 && pulses.update(f)[index(Action::Interact)]);
    // The other way round, only the mouse's own tap goes.
    input.key(Key::Mouse4, true, 9ms); input.key(Key::Mouse4, false, 10ms);
    input.key(Key::E, true, 11ms); input.key(Key::E, false, 12ms);
    input.mouse_disconnected(13ms);
    CHECK(reader.read(input.snapshot(14ms)).presses[index(Action::Interact)] == 1);
}
