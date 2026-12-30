// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/devices.hpp"
#include "kbm/output.hpp"
#include "test.hpp"
using namespace kbm;
using namespace std::chrono_literals;

namespace {
struct FakePad : PadSink {
    std::vector<PadState> sent;
    bool works = true;
    bool send(const PadState& state, Time) override { if (works) sent.push_back(state); return works; }
    [[nodiscard]] bool down(PadOutput o) const { return sent.back().buttons[index(o)]; }
};
// Behaves like a game camera: a new epoch sets the starting point and does not move it.
struct FakeCamera : AimSink {
    Angles camera, last;
    std::uint32_t epoch = 0;
    int releases = 0;
    bool starts_at_zero = true;
    bool works = true;
    bool publish(Angles total, std::uint32_t e) override {
        if (!works) return false;
        if (e != epoch) starts_at_zero = starts_at_zero && total == Angles{};
        else { camera.yaw += total.yaw - last.yaw; camera.pitch += total.pitch - last.pitch; }
        epoch = e;
        last = total;
        return true;
    }
    bool release() override { ++releases; return works; }
};

// These buttons are made up. The game's real layout is not known.
PadLayout made_up_layout() {
    PadLayout l;
    l.at(Context::Gameplay, Action::Fire) = PadOutput::R2;
    l.at(Context::Vehicle, Action::Fire) = PadOutput::R1;
    l.at(Context::Gameplay, Action::MoveForward) = PadOutput::LeftStickUp;
    l.at(Context::Gameplay, Action::MoveRight) = PadOutput::LeftStickRight;
    l.at(Context::Gameplay, Action::Jump) = PadOutput::Square;
    l.at(Context::Gameplay, Action::Interact) = PadOutput::Triangle;
    l.at(Context::Gameplay, Action::EnterVehicle) = PadOutput::Triangle;  // one button, two keys
    l.at(Context::Gameplay, Action::NextWeapon) = PadOutput::Right;
    l.at(Context::Vehicle, Action::Accelerate) = PadOutput::R2;
    l.at(Context::Vehicle, Action::ExitVehicle) = PadOutput::Triangle;
    l.at(Context::Minigame, Action::MinigameUp) = PadOutput::Up;
    l.minigames["made_up"][index(Action::MinigameUp)] = PadOutput::Cross;
    return l;
}

struct Rig {
    Input input;
    Time t{0};
    PadLayout layout = made_up_layout();
    GameState game;
    FakePad pad;
    FakeCamera camera;
    PadDriver pads{pad};
    AimDriver aim{camera};
    PromptResolver resolver;
    Rig() {
        game.context = Context::Gameplay;
        input.key(Key::F12, true, tick()); input.key(Key::F12, false, tick());  // keyboard and mouse active
        frame(); frame();
    }
    Time tick(Time by = 1ms) { return t += by; }
    void down(Key k) { input.key(k, true, tick()); }
    void up(Key k) { input.key(k, false, tick()); }
    void frame(bool fresh = true) {
        tick();
        if (fresh) game.time = t;
        apply_game_state(input, game, t);
        const auto s = input.snapshot(t);
        pads.update(s, layout, game, t);
        aim.update(s, game, t);
    }
    std::vector<PromptView> prompts() { game.time = tick(); return resolver.update(input.view(t), layout, game, t); }
    PromptView prompt() { return prompts().at(0); }
};
GamePrompt interact(std::uint32_t id = 1, Time hold = 0ms) { return {id, Action::Interact, PadOutput::Triangle, hold, true}; }
}  // namespace

// ---- Prompts in the game --------------------------------------------------------

TEST(two_prompts_on_one_button_show_their_own_keys) {
    Rig r;
    r.game.prompts = {interact(1), {2, Action::EnterVehicle, PadOutput::Triangle, 0ms, true}};
    const auto v = r.prompts();
    CHECK(v.size() == 2 && v[0].key == Key::E && v[1].key == Key::F);
}
TEST(game_prompt_follows_a_rebind_while_shown) {
    Rig r;
    r.game.prompts = {interact()};
    CHECK(r.prompt().key == Key::E);
    r.input.set_config(rebind(r.input.config(), Context::Gameplay, Action::Interact, 0, Key::Mouse4).config, r.tick());
    CHECK(r.prompt().key == Key::Mouse4);
    r.input.set_config(rebind(r.input.config(), Context::Gameplay, Action::Interact, 0, std::nullopt).config, r.tick());
    CHECK(!r.prompt().key && r.prompt().reason == OriginalReason::Unbound);
}
TEST(uncertain_game_prompts_keep_the_controller_icon) {
    const auto reason = [](auto change) {
        Rig r;
        r.game.prompts = {interact()};
        change(r);
        const auto v = r.prompt();
        CHECK(!v.key);
        return v.reason;
    };
    CHECK(reason([](Rig& r) { r.input.controller_button(r.tick()); }) == OriginalReason::ControllerActive);
    CHECK(reason([](Rig& r) { r.input.focus_lost(r.tick()); }) == OriginalReason::Unfocused);
    CHECK(reason([](Rig& r) { r.input.start_capture(r.tick()); }) == OriginalReason::CaptureWaiting);
    CHECK(reason([](Rig& r) { r.game.context.reset(); }) == OriginalReason::ContextUnknown);
    CHECK(reason([](Rig& r) { r.game.context = Context::Vehicle; }) == OriginalReason::ContextMismatch);
    CHECK(reason([](Rig& r) { r.game.prompts->at(0).action.reset(); }) == OriginalReason::ActionUnknown);
    CHECK(reason([](Rig& r) { r.game.prompts->at(0).action = Action::Horn; }) == OriginalReason::ActionUnavailable);
    CHECK(reason([](Rig& r) { r.game.prompts->at(0).button = PadOutput::Cross; }) == OriginalReason::ButtonMismatch);
    CHECK(reason([](Rig& r) { r.layout.at(Context::Gameplay, Action::Interact)= {}; }) == OriginalReason::ButtonMismatch);
    CHECK(reason([](Rig& r) { r.game.prompts->push_back(interact()); }) == OriginalReason::DuplicateId);
}
TEST(old_and_future_game_states_are_not_trusted) {
    Rig r;
    r.game.prompts = {interact()};
    r.game.time = r.t;
    const auto reason = [&](Time now) { return r.resolver.update(r.input.view(r.t), r.layout, r.game, now).at(0).reason; };
    CHECK(reason(r.t + 250ms) == OriginalReason::None);
    CHECK(reason(r.t + 251ms) == OriginalReason::NoGameState);
    CHECK(reason(r.t - 1us) == OriginalReason::NoGameState);
    CHECK(r.resolver.update(r.input.view(r.t), r.layout, std::nullopt, r.t).empty());
}
TEST(hold_progress_belongs_to_one_prompt) {
    Rig r;
    r.game.prompts = {interact(1, 400ms)};
    r.prompt();
    r.down(Key::E);
    r.prompt();
    r.tick(200ms);
    CHECK(r.prompt().state == PromptState::Holding && r.prompt().progress > 0.45);
    r.game.prompts = {interact(1, 400ms), interact(2, 400ms)};  // a second one for the same action
    const auto v = r.prompts();
    CHECK(v[0].progress == 0 && v[1].progress == 0 && v[1].state == PromptState::Idle);
    r.game.prompts = {interact(3, 400ms)};
    r.tick(400ms);
    CHECK(r.prompt().progress == 0);  // the key is still held, but was not pressed for this one
    r.up(Key::E); r.prompt(); r.down(Key::E); r.prompt();
    r.tick(400ms);
    CHECK(r.prompt().state == PromptState::Completed);
}
TEST(hold_prompt_never_shows_the_wheel) {
    Rig r;
    auto c = r.input.config();
    c.edit(Context::Gameplay, Action::Interact) = {Key::WheelUp, Key::E};
    r.input.set_config(c, r.tick());
    r.game.prompts = {interact(1, 400ms)};
    CHECK(r.prompt().key == Key::E);
    r.game.prompts = {interact(1)};
    CHECK(r.prompt().key == Key::WheelUp);
}
TEST(minigame_icons_follow_rebinding) {
    Rig r;
    r.game.context = Context::Minigame;
    r.game.minigame = "made_up";
    r.frame();
    r.game.prompts = {{1, Action::MinigameUp, PadOutput::Cross, 0ms, true}};
    CHECK(r.prompt().key.has_value());
    r.input.set_config(rebind(r.input.config(), Context::Minigame, Action::MinigameUp, 0, Key::Z).config, r.tick());
    CHECK(r.prompt().key == Key::Z);
    r.game.minigame = "another";  // uses the general row, where this is a different button
    CHECK(r.prompt().reason == OriginalReason::ButtonMismatch);
}

// ---- Virtual controller ---------------------------------------------------------

TEST(pad_receives_buttons_and_normalised_sticks) {
    Rig r;
    r.down(Key::W); r.down(Key::D); r.down(Key::Space);
    r.frame();
    CHECK(r.pad.down(PadOutput::Square) && !r.pad.down(PadOutput::LeftStickUp));
    CHECK_NEAR(std::hypot(r.pad.sent.back().left.x, r.pad.sent.back().left.y), 1.);
}
TEST(pad_never_misses_a_short_tap) {
    Rig r;
    r.input.wheel(-1, r.tick());  // press and release in the same instant
    r.down(Key::Space); r.up(Key::Space);
    r.frame();
    CHECK(r.pad.down(PadOutput::Square));
    r.frame();
    CHECK(r.pad.sent.back() == PadState{});
}
namespace {
struct TriggerRig : Rig {
    TriggerRig() {
        layout.at(Context::Gameplay, Action::Aim) = PadOutput::L2;
        layout.at(Context::Vehicle, Action::Brake) = PadOutput::L2;
        layout.at(Context::Map, Action::ZoomIn) = PadOutput::R2;
        layout.at(Context::Map, Action::ZoomOut) = PadOutput::L2;
        frame();
    }
    void hold(bool left, bool right) {
        input.key(Key::MouseRight, left, t);
        input.key(Key::MouseLeft, right, t);
    }
    void after(Time elapsed, double l2, double r2) {
        tick(elapsed - 1ms);
        frame();
        const auto& state = pad.sent.back();
        CHECK_NEAR(state.l2, l2);
        CHECK_NEAR(state.r2, r2);
        if (l2 == 0) CHECK(state.l2 == 0);
        if (r2 == 0) CHECK(state.r2 == 0);
        CHECK(pad.down(PadOutput::L2) == (l2 > 0) && pad.down(PadOutput::R2) == (r2 > 0));
    }
    void hold_both(bool slow = true) {
        pads.slow_triggers(slow);
        hold(true, true);
        after(1ms, 1, 1);
        for (int i = 0; i < 5; ++i) after(50ms, 1, 1);
    }
};
}  // namespace

TEST(slow_triggers_after_a_quarter_second_together_both_fully_release_in_1500_ms) {
    TriggerRig r;
    r.hold_both();
    r.hold(false, false);
    for (int i = 1; i <= 30; ++i) r.after(50ms, (30 - i) / 30., (30 - i) / 30.);
    CHECK(r.pad.sent.back() == PadState{});
}

TEST(slow_triggers_one_trigger_alone_always_starts_and_stops_at_once) {
    TriggerRig r;
    r.pads.slow_triggers(true);
    for (bool left : {true, false}) {
        r.hold(left, !left);
        r.after(1ms, left, !left);
        r.hold(false, false);
        r.after(1ms, 0, 0);
    }
}

TEST(slow_triggers_with_aim_held_a_tap_ends_at_once_and_a_long_press_ends_within_300_ms) {
    TriggerRig r;
    r.pads.slow_triggers(true);
    r.hold(true, false);
    r.after(1ms, 1, 0);
    r.hold(true, true);
    r.after(1ms, 1, 1);
    for (int i = 0; i < 3; ++i) r.after(75ms, 1, 1);
    r.hold(true, false);
    r.after(24ms, 1, 0);  // only 249 ms together
    r.hold_both();
    r.hold(true, false);
    r.after(15ms, 1, .99);
    for (int i = 1; i <= 5; ++i) r.after(50ms, 1, .99 - i / 30.);
    r.after(50ms, 1, 0);
    r.hold(false, false);
    r.after(1ms, 0, 0);
}

TEST(slow_triggers_only_releases_close_together_keep_falling_after_both_keys_are_up) {
    for (int delay : {0, 100, 290, 300, 310}) for (bool left_first : {false, true}) {
        TriggerRig r;
        r.hold_both();
        const auto level = [](int ms) { return ms >= 1500 ? 0. : (1500 - ms) / 1500.; };
        int previous = -10;
        if (delay) r.hold(!left_first, left_first);
        for (int ms = 0; ms < 1500 + delay; ms += 10) {
            if (ms == 300 && delay == 310) continue;  // the next sample crosses the deadline with both up
            if (ms == delay) r.hold(false, false);
            const bool late = delay >= 300 && ms >= delay;
            const double first = late ? 0 : level(ms + 10);
            const double second = ms < delay ? 1 : late ? 0 : level(ms + 10 - delay);
            r.after(std::chrono::milliseconds(ms - previous), left_first ? first : second, left_first ? second : first);
            previous = ms;
        }
        CHECK(r.pad.sent.back() == PadState{});
    }
}

TEST(slow_triggers_a_second_press_halfway_continues_from_the_level_already_sent) {
    TriggerRig r;
    r.hold_both();
    r.hold(false, false);
    for (int i = 1; i <= 10; ++i) r.after(75ms, 1 - i / 20., 1 - i / 20.);
    r.hold(true, true);
    r.after(30ms, .7, .7);
    r.after(45ms, 1, 1);
    r.hold(false, false);
    for (int i = 1; i <= 10; ++i) r.after(75ms, 1 - i / 20., 1 - i / 20.);
    r.pads.slow_triggers(false);
    r.after(1ms, 0, 0);
}

TEST(slow_triggers_starting_while_held_keeps_full_pressure_and_ending_restores_both_real_keys) {
    TriggerRig r;
    r.hold_both(false);
    r.hold_both();
    r.hold(false, true);
    r.after(75ms, .95, 1);
    r.pads.slow_triggers(false);
    r.after(1ms, 0, 1);
    r.hold(false, false);
    r.after(1ms, 0, 0);
}

TEST(slow_triggers_never_change_driving_or_map_zoom_and_do_not_carry_over_between_contexts) {
    for (bool slow : {false, true}) {
        TriggerRig r;
        r.hold_both(slow);
        r.hold(false, false);
        r.after(75ms, slow ? .95 : 0, slow ? .95 : 0);
        r.game.context = Context::Vehicle;
        r.after(1ms, 0, 0);
        r.after(1ms, 0, 0);
        r.down(Key::W);
        r.after(1ms, 0, 1);
        r.up(Key::W);
        r.down(Key::S);
        r.after(1ms, 1, 0);
        r.up(Key::S);
        r.after(1ms, 0, 0);
        r.game.context = Context::Map;
        r.after(1ms, 0, 0);
        r.after(1ms, 0, 0);
        r.input.wheel(1, r.t);
        r.after(8ms, 0, .75);
        r.input.wheel(-1, r.t);
        r.after(8ms, .75, 0);
        r.game.context = Context::Gameplay;
        r.after(1ms, 0, 0);
        r.after(1ms, 0, 0);
    }
}

TEST(slow_triggers_stop_and_a_failed_send_discard_the_rest_of_a_release) {
    for (bool stop : {false, true}) {
        TriggerRig r;
        r.hold_both();
        r.hold(false, false);
        r.after(75ms, .95, .95);
        if (stop) {
            CHECK(r.pads.stop(r.tick()) && r.pad.sent.back() == PadState{});
        } else {
            const auto sent = r.pad.sent.size();
            r.pad.works = false;
            r.frame();
            CHECK(r.pad.sent.size() == sent && r.pads.interrupted());
            r.pad.works = true;
        }
        for (int i = 0; i < 10; ++i) r.after(8ms, 0, 0);
    }
}

TEST(pad_goes_neutral_whenever_it_may_not_drive) {
    const auto neutral = [](auto change) {
        Rig r;
        r.down(Key::W); r.down(Key::MouseLeft);
        r.frame();
        CHECK(r.pad.down(PadOutput::R2));
        change(r);
        return r.pad.sent.back() == PadState{};
    };
    CHECK(neutral([](Rig& r) { r.input.controller_button(r.tick()); r.frame(); }));
    CHECK(neutral([](Rig& r) { r.input.focus_lost(r.tick()); r.frame(); }));
    CHECK(neutral([](Rig& r) { r.input.start_capture(r.tick()); r.frame(); }));
    CHECK(neutral([](Rig& r) { r.tick(300ms); r.frame(false); }));  // the adapter stopped reporting
}
TEST(fire_needs_a_new_press_after_an_interruption_but_walking_resumes) {
    Rig r;
    r.down(Key::W); r.down(Key::MouseLeft);
    r.frame();
    r.tick(300ms); r.frame(false);
    for (int i = 0; i < 3; ++i) r.frame();
    CHECK(!r.pad.down(PadOutput::R2) && r.pad.sent.back().left.y == 1);
    r.up(Key::MouseLeft); r.down(Key::MouseLeft);
    r.frame();
    CHECK(r.pad.down(PadOutput::R2));
}
TEST(presses_made_during_an_interruption_never_arrive_late) {
    Rig r;
    r.tick(300ms); r.frame(false);
    for (int i = 0; i < 3; ++i) { r.down(Key::Space); r.up(Key::Space); }
    r.tick(300ms); r.frame(false);
    const auto from = r.pad.sent.size();
    for (int i = 0; i < 6; ++i) r.frame();
    for (auto i = from; i < r.pad.sent.size(); ++i) CHECK(r.pad.sent[i] == PadState{});
}
TEST(context_change_separates_the_meanings_of_a_button) {
    Rig r;
    r.down(Key::MouseLeft);
    r.frame();
    CHECK(r.pad.down(PadOutput::R2));  // fire
    r.down(Key::W);
    r.game.context = Context::Vehicle;
    r.frame();
    CHECK(r.pad.sent.back() == PadState{});
    r.frame();
    // W was held for walking, so it does not drive. Fire is the same key and action: it goes on, on R1.
    CHECK(!r.pad.down(PadOutput::R2) && r.pad.down(PadOutput::R1));
    r.up(Key::W); r.down(Key::W);
    r.frame();
    CHECK(r.pad.down(PadOutput::R2) && r.pad.down(PadOutput::R1));
    r.up(Key::W);
    r.frame();
    CHECK(!r.pad.down(PadOutput::R2) && r.pad.down(PadOutput::R1));
}
TEST(failed_send_is_followed_by_neutral_before_anything_else) {
    Rig r;
    r.down(Key::Space);
    r.frame();
    r.pad.works = false;
    r.up(Key::Space);  // the game never hears of this release
    r.frame(); r.frame();
    r.down(Key::W);
    r.pad.works = true;
    const auto from = r.pad.sent.size();
    r.frame(); r.frame();
    CHECK(r.pad.sent.at(from) == PadState{} && r.pad.sent.at(from + 1).left.y == 1 && !r.pad.down(PadOutput::Square));

    r.pad.works = false;  // the neutral frame of a handoff may fail too
    r.input.controller_button(r.tick());
    r.frame();
    r.down(Key::Space);
    r.pad.works = true;
    const auto again = r.pad.sent.size();
    r.frame();
    CHECK(r.pad.sent.at(again) == PadState{});
}
TEST(open_radial_drives_the_configured_stick) {
    Rig r;
    r.input.open_radial(8, r.tick());
    r.input.mouse({150, 0}, r.tick());
    r.frame();
    CHECK(r.pad.sent.back().right == Vec2{1, 0});
    r.input.close_radial(true, r.tick());
    r.frame();
    CHECK(r.pad.sent.back().right == Vec2{});
}

// ---- Raw aim --------------------------------------------------------------------

TEST(camera_receives_every_count_exactly_once) {
    Rig r;
    for (int i = 0; i < 50; ++i) { r.input.mouse({7, -3}, r.tick()); if (i % 3 == 0) r.frame(); }
    r.frame();
    Input plain;
    plain.key(Key::F12, true, 1ms);
    plain.mouse({350, -150}, 2ms);
    const auto want = plain.snapshot(3ms).aim;
    CHECK_NEAR(r.camera.camera.yaw, want.yaw);
    CHECK_NEAR(r.camera.camera.pitch, want.pitch);
}
TEST(camera_never_jumps_after_an_interruption) {
    const auto still = [](auto interrupt) {
        Rig r;
        r.input.mouse({100, 0}, r.tick());
        r.frame();
        const auto before = r.camera.camera;
        CHECK(before.yaw > 0);
        interrupt(r);
        r.frame(); r.frame();
        return r.camera.camera == before && r.camera.starts_at_zero;
    };
    CHECK(still([](Rig& r) { r.tick(300ms); r.input.mouse({500, 0}, r.tick()); r.frame(false); r.input.mouse({500, 0}, r.tick()); }));
    CHECK(still([](Rig& r) { r.camera.works = false; r.input.mouse({500, 0}, r.tick()); r.frame(); r.camera.works = true; }));
    CHECK(still([](Rig& r) { r.game.context = Context::Menu; r.frame(); r.input.mouse({500, 0}, r.tick()); r.frame(); r.game.context = Context::Gameplay; }));
}
TEST(camera_is_given_back_once_and_retried_if_that_fails) {
    Rig r;
    const auto before = r.camera.releases;
    r.game.context = Context::Menu;
    r.frame(); r.frame(); r.frame();
    CHECK(r.camera.releases == before + 1);
    r.game.context = Context::Gameplay;
    r.frame(); r.frame();
    r.camera.works = false;
    r.game.context = Context::Menu;
    r.frame(); r.frame();
    CHECK(r.camera.releases == before + 3);
}
TEST(game_can_set_ads_and_zoom) {
    Rig r;
    r.game.ads = true;
    r.game.aim_scale = 0.5;
    r.frame();
    CHECK(r.input.snapshot(r.t).ads);
    r.tick(300ms); r.frame(false);
    CHECK(!r.input.snapshot(r.t).ads);  // unknown again: only the aim key counts
}

// ---- Regressions from the review of 633e12f -------------------------------------

TEST(fire_does_not_restart_after_a_failed_send) {
    Rig r;
    r.down(Key::W); r.down(Key::MouseLeft);
    r.frame();
    r.pad.works = false;
    r.frame();
    r.pad.works = true;
    for (int i = 0; i < 4; ++i) { r.frame(); CHECK(!r.pad.down(PadOutput::R2)); }
    CHECK(r.pad.sent.back().left.y == 1);
}
TEST(tap_made_while_the_game_state_was_old_is_dropped) {
    Rig r;
    r.tick(300ms); r.frame(false);
    r.down(Key::Space); r.up(Key::Space);
    const auto from = r.pad.sent.size();
    for (int i = 0; i < 4; ++i) r.frame();
    for (auto i = from; i < r.pad.sent.size(); ++i) CHECK(r.pad.sent[i] == PadState{});
}
TEST(tap_that_takes_over_from_the_controller_is_delivered) {
    Rig r;
    r.input.controller_button(r.tick());
    r.frame();
    r.down(Key::Space); r.up(Key::Space);
    r.frame();
    CHECK(r.pad.down(PadOutput::Square));
}
TEST(nothing_is_sent_while_the_context_is_unknown) {
    Rig r;
    r.game.context.reset();
    r.down(Key::MouseLeft);
    r.input.mouse({100, 0}, r.tick());
    const auto camera = r.camera.camera;
    r.frame(); r.frame();
    CHECK(r.pad.sent.back() == PadState{} && r.camera.camera == camera);
}
TEST(hold_ring_starts_when_the_key_went_down) {
    Rig r;
    r.game.prompts = {interact(1, 400ms)};
    r.prompt();
    r.down(Key::E);
    r.tick(298ms);
    CHECK(std::abs(r.prompt().progress - 0.75) < 0.01);  // first look, 300 ms later
}
TEST(hold_does_not_carry_into_another_scene) {
    Rig r;
    auto c = r.input.config();
    c.edit(Context::Vehicle, Action::Aim) = c.edit(Context::Gameplay, Action::Aim) = {Key::E};
    c.edit(Context::Gameplay, Action::Interact) = {Key::G};
    r.input.set_config(c, r.tick());
    r.layout.at(Context::Gameplay, Action::Aim) = r.layout.at(Context::Vehicle, Action::Aim) = PadOutput::L2;
    r.game.prompts = {{1, Action::Aim, PadOutput::L2, 400ms, true}};
    r.prompt(); r.down(Key::E); r.prompt();
    r.tick(200ms);
    CHECK(r.prompt().progress > 0.4);
    r.game.context = Context::Vehicle;
    r.frame();
    r.tick(100ms);
    CHECK(r.input.snapshot(r.t).held[index(Action::Aim)] && r.prompt().progress == 0);
}
TEST(two_prompts_for_one_action_claim_no_progress) {
    Rig r;
    r.game.prompts = {interact(1, 400ms), interact(2, 400ms)};
    r.prompts(); r.down(Key::E); r.prompts();
    r.tick(400ms);
    for (const auto& v : r.prompts()) CHECK(v.key == Key::E && v.progress == 0 && v.state == PromptState::Idle);
}
TEST(zoom_ends_when_the_game_stops_reporting_it) {
    const auto yaw = [](auto prepare) {
        Rig r;
        prepare(r);
        const auto before = r.input.snapshot(r.t).aim.yaw;
        r.input.mouse({100, 0}, r.tick());
        return r.input.snapshot(r.t).aim.yaw - before;
    };
    const auto normal = yaw([](Rig&) {});
    CHECK_NEAR(yaw([](Rig& r) { r.game.aim_scale = 0.5; r.frame(); }), normal / 2);
    CHECK_NEAR(yaw([](Rig& r) { r.game.aim_scale = 0.5; r.frame(); r.game.aim_scale.reset(); r.frame(); }), normal);
    CHECK_NEAR(yaw([](Rig& r) { r.game.aim_scale = 0.5; r.frame(); r.tick(300ms); r.frame(false); }), normal);
}
TEST(held_key_does_not_press_another_minigames_button) {
    Rig r;
    r.game.context = Context::Minigame;
    r.game.minigame = "made_up";
    r.frame(); r.frame();
    r.down(Key::W);
    r.frame();
    CHECK(r.pad.down(PadOutput::Cross));
    r.game.minigame = "another";
    const auto from = r.pad.sent.size();
    for (int i = 0; i < 4; ++i) r.frame();
    for (auto i = from; i < r.pad.sent.size(); ++i) CHECK(r.pad.sent[i] == PadState{});
    r.up(Key::W); r.down(Key::W);
    r.frame();
    CHECK(r.pad.down(PadOutput::Up));
}
TEST(taps_and_holds_between_two_updates_are_counted) {
    Rig r;
    r.game.prompts = {interact()};
    r.prompt();
    r.down(Key::E); r.up(Key::E); r.down(Key::E); r.up(Key::E);
    CHECK(r.prompt().completions == 2 && r.prompt().completions == 2);
    r.game.prompts = {interact(2, 400ms)};
    r.prompt();
    r.down(Key::E); r.tick(200ms); r.up(Key::E);
    CHECK(r.prompt().completions == 0);
    r.down(Key::E); r.tick(400ms); r.up(Key::E);
    CHECK(r.prompt().completions == 1 && r.prompt().state == PromptState::Idle);
}

// ---- Interruptions between two controller frames (independent review, bugs 1 and 2) ----

namespace {
void click(Rig& r) { r.down(Key::MouseLeft); r.up(Key::MouseLeft); }
bool silent(Rig& r) {  // several frames, because a pending press could arrive late
    const auto yaw = r.camera.camera.yaw;
    bool fired = false;
    for (int i = 0; i < 6; ++i) { r.frame(); fired = fired || r.pad.down(PadOutput::R2); }
    return !fired && r.camera.camera.yaw == yaw;
}
}  // namespace
TEST(regression_focus_loss_between_frames_discards_shots_and_camera_motion) {
    Rig r;
    click(r);
    r.input.mouse({120, 0}, r.tick());
    r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick());
    CHECK(silent(r));
    click(r);  // a new click works
    r.frame();
    CHECK(r.pad.down(PadOutput::R2));
}
TEST(regression_queued_clicks_do_not_survive_an_interruption) {
    Rig r;
    click(r); click(r); click(r);
    r.frame();
    CHECK(r.pad.down(PadOutput::R2));  // the first of three; two are waiting
    r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick());
    CHECK(silent(r));
}
TEST(regression_press_after_the_interruption_still_counts) {
    Rig r;
    click(r);
    r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick());
    r.down(Key::Space);
    r.frame(); r.frame();
    CHECK(r.pad.down(PadOutput::Square) && !r.pad.down(PadOutput::R2));
}
TEST(regression_mouse_disconnection_discards_its_pending_actions_only) {
    Rig r;
    click(r);
    r.input.wheel(-1, r.tick());
    r.input.mouse({120, 0}, r.tick());
    r.down(Key::Space); r.up(Key::Space);
    r.input.mouse_disconnected(r.tick());
    const auto yaw = r.camera.camera.yaw;
    bool jumped = false;
    for (int i = 0; i < 6; ++i) {
        r.frame();
        jumped = jumped || r.pad.down(PadOutput::Square);
        CHECK(!r.pad.down(PadOutput::R2) && !r.pad.down(PadOutput::Right));
    }
    CHECK(jumped && r.camera.camera.yaw == yaw);
}
TEST(regression_keyboard_disconnection_discards_its_pending_actions_only) {
    Rig r;
    click(r);
    r.down(Key::Space); r.up(Key::Space);
    r.input.keyboard_disconnected(r.tick());
    bool fired = false;
    for (int i = 0; i < 6; ++i) { r.frame(); fired = fired || r.pad.down(PadOutput::R2); CHECK(!r.pad.down(PadOutput::Square)); }
    CHECK(fired);
}
TEST(regression_short_controller_use_or_key_capture_discards_pending_shots) {
    {
        Rig r;
        click(r);
        r.input.controller_button(r.tick());
        r.down(Key::W);
        CHECK(silent(r));
    }
    Rig r;
    click(r);
    r.input.start_capture(r.tick()); r.input.cancel_capture(r.tick());
    CHECK(silent(r));
}
TEST(a_configuration_change_never_fires) {
    for (const bool held : {false, true}) {
        Rig r;
        r.down(Key::MouseLeft);
        r.frame();
        CHECK(r.pad.down(PadOutput::R2));
        if (!held) { r.up(Key::MouseLeft); r.frame(); click(r); }
        auto c = r.input.config();
        c.mouse.sensitivity = 2;
        r.down(Key::W);
        r.input.set_config(c, r.tick());
        CHECK(silent(r));                             // a held trigger needs a fresh press
        CHECK(r.pad.sent.back().left.y == 1);         // walking resumes by itself
        r.up(Key::MouseLeft); r.down(Key::MouseLeft);
        r.frame();
        CHECK(r.pad.down(PadOutput::R2));
    }
}
TEST(regression_changing_a_finished_hold_does_not_rewind_it) {
    Rig r;
    r.game.prompts = {interact(1, 100ms)};
    r.prompt();
    r.down(Key::E);
    r.tick(150ms);
    CHECK(r.prompt().completions == 1);
    r.game.prompts->at(0).hold = 500ms;
    auto v = r.prompt();
    CHECK(v.completions == 1 && v.progress == 1 && v.state == PromptState::Completed);
    r.up(Key::E);
    CHECK(r.prompt().progress == 0);
    r.down(Key::E);  // the next press uses the new time
    r.tick(150ms);
    v = r.prompt();
    CHECK(v.completions == 1 && v.state == PromptState::Holding && v.progress < 0.5);
    // Changed before it is complete: the new time counts from the same press.
    r.game.prompts->at(0).hold = 120ms;
    CHECK(r.prompt().completions == 2);
}
TEST(regression_a_prompt_tap_before_focus_loss_does_not_complete) {
    Rig r;
    r.game.prompts = {interact()};
    r.prompt();
    r.down(Key::E); r.up(Key::E);
    r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick());
    CHECK(r.prompt().completions == 0);
    r.down(Key::E);
    CHECK(r.prompt().completions == 1);
}

// ---- The whole path: a game that is asked, input, and what reaches the game ---------

namespace {
struct ScriptedGame : GameStateSource {
    std::optional<GameState> next;
    int asked = 0;
    std::optional<GameState> poll(Time) override { ++asked; return next; }
};
}  // namespace
TEST(game_link_runs_the_whole_path_from_polling_to_output) {
    for (const auto period : {33ms, 16ms, 8ms}) {
        Input input;
        ScriptedGame game;
        FakePad pad;
        FakeCamera camera;
        GameLink link(input, game, pad, camera, made_up_layout());
        Time t{0};
        const auto run = [&](Time length, bool answers = true) {
            std::vector<PromptView> prompts;
            for (const auto end = t + length; t < end;) {
                t += period;
                if (game.next) game.next->time = t;
                const auto keep = game.next;
                if (!answers) game.next.reset();
                prompts = link.update(t);
                game.next = keep;
            }
            return prompts;
        };
        input.key(Key::W, true, t);
        run(100ms);  // no answer yet: nothing may reach the game
        CHECK(game.asked > 0 && pad.sent.back() == PadState{} && camera.epoch == 0);

        game.next = GameState{};
        game.next->context = Context::Gameplay;
        game.next->prompts = {interact(1, 100ms)};
        auto prompts = run(100ms);
        CHECK(pad.sent.back().left.y == 1 && prompts.at(0).key == Key::E);
        input.key(Key::E, true, t);
        prompts = run(200ms);
        CHECK(prompts.at(0).completions == 1);
        input.mouse({100, 0}, t);
        run(period);
        CHECK(camera.camera.yaw > 0);

        game.next->context = Context::Vehicle;  // the game moves the player into a car
        game.next->prompts.reset();
        run(100ms);
        CHECK(input.snapshot(t).context == Context::Vehicle && pad.sent.back() == PadState{});  // W walked
        input.key(Key::W, false, t); input.key(Key::W, true, t);
        run(100ms);
        CHECK(pad.down(PadOutput::R2));

        run(200ms, false);  // a short silence is bridged, a long one lets go
        CHECK(pad.down(PadOutput::R2));
        run(200ms, false);
        CHECK(pad.sent.back() == PadState{} && link.update(t).empty());
        run(100ms);
        CHECK(pad.sent.back() == PadState{});  // nor does accelerating go on after a silence
        input.key(Key::W, false, t); input.key(Key::W, true, t);
        run(100ms);
        CHECK(pad.down(PadOutput::R2));
        game.next->time = t + 10s;       // an answer from the future is not believed
        link.update(t += 300ms);
        CHECK(pad.sent.back() == PadState{});
    }
}

// ---- Regressions from the review of 10fb614 -------------------------------------

TEST(a_tap_before_new_bindings_does_not_complete_a_prompt) {
    Rig r;
    r.game.prompts = {interact()};
    r.prompt();
    r.down(Key::E); r.up(Key::E);
    r.input.set_config(rebind(r.input.config(), Context::Gameplay, Action::Interact, 0, Key::J).config, r.tick());
    CHECK(r.prompt().completions == 0 && r.prompt().key == Key::J);
    r.down(Key::J);
    CHECK(r.prompt().completions == 1);
}
TEST(movement_after_an_interruption_arrives_and_movement_before_does_not) {
    Rig r;
    r.input.mouse({100, 0}, r.tick());
    r.frame();
    const auto before = r.camera.camera.yaw;
    r.input.mouse({50, 0}, r.tick());
    r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick());
    r.input.mouse({25, 0}, r.tick());
    r.frame(); r.frame();
    CHECK(std::abs(r.camera.camera.yaw - before - before / 4) < 1e-12 && r.camera.starts_at_zero);
    r.frame();
    CHECK(std::abs(r.camera.camera.yaw - before - before / 4) < 1e-12);
}

// ---- Prompts and layers ---------------------------------------------------------

TEST(game_prompt_shows_a_short_path_and_refuses_a_long_one) {
    Rig r;
    auto config = r.input.config();
    config.edit(Context::Vehicle, Action::RadioMenu) = {{Key::Q, Trigger::Toggle}};
    r.input.set_config(config, r.tick());
    r.game.context = Context::Vehicle;
    r.layout.at(Context::Vehicle, Action::RadioPower) = PadOutput::L3;
    r.layout.at(Context::Vehicle, Action::CategoryDown) = PadOutput::Down;
    r.frame(); r.frame();
    r.game.prompts = {{1, Action::RadioPower, PadOutput::L3, 0ms, true}, {2, Action::CategoryDown, PadOutput::Down, 0ms, true}};
    auto v = r.prompts();
    CHECK(!v[0].key && v[0].path.size() == 2 && v[0].reason == OriginalReason::None);
    CHECK((v[0].path[0] == PromptStep{{Key::Q, Trigger::Toggle}, false}) && v[0].path[1].binding.key == Key::MouseLeft);
    CHECK(v[1].path.empty() && v[1].reason == OriginalReason::PathTooLong);
    r.down(Key::Q); r.up(Key::Q);  // radio open: now both are near
    v = r.prompts();
    CHECK(v[0].key == Key::MouseLeft && v[1].path.size() == 2 && v[1].path[0].keep);
}
TEST(a_key_that_must_be_held_first_is_not_shown_as_a_plain_key) {
    Rig r;
    auto c = r.input.config();
    c.edit(Context::Gameplay, Action::Interact) = {{Key::E, Trigger::Hold}};
    c.edit(Context::Gameplay, Action::Jump) = {{Key::E, Trigger::Short}};
    r.input.set_config(c, r.tick());
    r.game.prompts = {interact()};
    CHECK(!r.prompt().key && r.prompt().path.at(0).binding.trigger == Trigger::Hold);
}
TEST(one_action_can_press_two_buttons) {
    Rig r;
    r.layout.at(Context::Gameplay, Action::FocusMode) = {PadOutput::L3, PadOutput::R3};
    r.down(Key::CapsLock);
    r.frame();
    CHECK(r.pad.down(PadOutput::L3) && r.pad.down(PadOutput::R3));
}
TEST(buttons_with_several_actions_are_listed) {
    auto l = made_up_layout();
    const auto shared = shared_buttons(l, Context::Gameplay);
    CHECK(shared.size() == 1 && shared[0].button == PadOutput::Triangle);
    CHECK(shared[0].actions.size() == 2);
    CHECK(shared_buttons(l, Context::Vehicle).empty() && shared_buttons(l, Context::Minigame, "made_up").empty());
}

// ---- Final stabilization: what actually reaches the PadSink --------------------
namespace {
Config bound(Scope c, Action a, std::vector<Binding> keys) {
    auto config = default_config();
    config.edit(c, a) = std::move(keys);
    return config;
}
double r2(Rig& r, int frames = 1) {  // the most that was sent
    double most = 0;
    for (int i = 0; i < frames; ++i) { r.frame(); most = std::max(most, r.pad.sent.back().r2); }
    return most;
}
}  // namespace
TEST(regression_a_toggle_ends_when_its_device_is_unplugged) {
    const auto on = [](Rig& r, Binding b, Key press) {
        r.input.set_config(bound(Context::Gameplay, Action::Fire, {b}), r.tick());
        if (b.with != Key::Count) r.down(b.with);
        r.down(press); r.up(press);
        if (b.with != Key::Count) r.up(b.with);
        r.frame(); r.frame();
        CHECK(r.pad.sent.back().r2 == 1);
    };
    for (const auto key : {Key::MouseLeft, Key::J}) {
        const bool mouse = key == Key::MouseLeft;
        Rig r;
        on(r, {key, Trigger::Toggle}, key);
        mouse ? r.input.keyboard_disconnected(r.tick()) : r.input.mouse_disconnected(r.tick());
        CHECK(r2(r) == 1);  // the other device has nothing to do with it
        mouse ? r.input.mouse_disconnected(r.tick()) : r.input.keyboard_disconnected(r.tick());
        CHECK(r2(r) == 0);
        r.tick(1s);
        CHECK(r2(r, 3) == 0);
        r.down(key); r.up(key);  // plugged in again: one press switches it on, not off
        CHECK(r2(r, 3) == 1);
    }
    // A combination needs both devices, so either one ends it.
    for (const bool mouse : {false, true}) {
        Rig r;
        on(r, {Key::MouseLeft, Trigger::Toggle, Key::LCtrl}, Key::MouseLeft);
        mouse ? r.input.mouse_disconnected(r.tick()) : r.input.keyboard_disconnected(r.tick());
        CHECK(r2(r, 3) == 0);
    }
    Rig r;  // the wheel is part of the mouse
    r.input.set_config(bound(Context::Gameplay, Action::Fire, {{Key::WheelUp, Trigger::Toggle}}), r.tick());
    r.input.wheel(1, r.tick());
    CHECK(r2(r, 2) == 1);
    r.input.keyboard_disconnected(r.tick());
    CHECK(r2(r) == 1);
    r.input.mouse_disconnected(r.tick());
    CHECK(r2(r, 3) == 0);
}
TEST(regression_unplugging_ends_a_short_press_and_the_meter_too) {
    Rig r;
    r.input.set_config(bound(Context::Gameplay, Action::Fire, {{Key::J, Trigger::Short}}), r.tick());
    r.frame();
    r.down(Key::J); r.up(Key::J);
    CHECK(r2(r) == 1);
    r.input.keyboard_disconnected(r.tick());
    CHECK(r2(r, 5) == 0);
    Rig m;  // an open meter keeps the camera still, so it must not stay behind
    m.game.context = Context::Vehicle;
    m.frame();
    m.down(Key::LAlt); m.up(Key::LAlt);
    CHECK(m.input.snapshot(m.tick()).pressure.open);
    m.input.keyboard_disconnected(m.tick());
    CHECK(!m.input.snapshot(m.tick()).pressure.open);
    m.down(Key::LAlt);
    m.input.keyboard_disconnected(m.tick());
    CHECK(!m.input.snapshot(m.tick()).pressure.open);
}
TEST(regression_the_open_wheel_never_fires_what_was_pressed_before) {
    {
        Rig r;
        r.down(Key::MouseLeft); r.down(Key::Tab); r.tick(300ms);
        CHECK(r2(r, 6) == 0);
        r.up(Key::Tab);
        CHECK(r2(r, 6) == 0);  // nor after closing, although the button is still down
        r.up(Key::MouseLeft); r.down(Key::MouseLeft);
        CHECK(r2(r) == 1);
    }
    {
        Rig r;
        click(r); click(r);
        CHECK(r2(r) == 1);
        r.down(Key::Tab); r.tick(300ms);
        CHECK(r2(r, 4) == 0);
        r.up(Key::Tab);
        CHECK(r2(r, 6) == 0);
    }
    {
        Rig r;  // the game opens it
        click(r); click(r);
        r.game.facts.wheel_open = true;
        CHECK(r2(r, 6) == 0);
        r.game.facts.wheel_open = false;
        CHECK(r2(r, 6) == 0);
    }
    {
        Rig r;  // what else was waiting is still wanted
        r.down(Key::Space); r.up(Key::Space);
        r.down(Key::Tab); r.tick(300ms);
        r.frame();
        CHECK(r.pad.down(PadOutput::Square));
    }
}
TEST(regression_no_key_fires_while_the_wheel_is_open) {
    for (const auto trigger : {Trigger::Press, Trigger::Short, Trigger::Hold, Trigger::Toggle}) {
        Rig r;
        r.input.set_config(bound(Context::Gameplay, Action::Fire, {{Key::J, trigger}}), r.tick());
        r.frame();
        r.down(Key::Tab); r.tick(300ms);
        r.down(Key::J); r.tick(100ms);
        CHECK(r2(r, 3) == 0);
        r.tick(300ms);
        CHECK(r2(r, 3) == 0);
        r.up(Key::J);
        CHECK(r2(r, 3) == 0);
        r.up(Key::Tab);
        CHECK(r2(r, 6) == 0);
    }
}
TEST(regression_a_wheel_choice_is_not_sent_as_a_shot_after_closing) {
    Rig r;
    r.layout.at(Context::Gameplay, Action::WheelNextItem) = PadOutput::R2;
    r.layout.at(Context::Gameplay, Action::WheelNextView) = PadOutput::Cross;
    r.down(Key::Tab); r.tick(300ms); r.frame();
    click(r);
    CHECK(r2(r) == 1);  // with the wheel open it is what the player wants
    click(r); click(r);
    r.down(Key::Q); r.up(Key::Q);
    r.up(Key::Tab);
    bool next = false;
    for (int i = 0; i < 6; ++i) { r.frame(); next = next || r.pad.down(PadOutput::Cross); CHECK(r.pad.sent.back().r2 == 0); }
    CHECK(next);  // its button does nothing else here, so it is still sent
}
// Through DeviceHub, as with real devices: two keyboards or mice, one is unplugged.
TEST(regression_unplugging_one_of_two_devices_ends_only_what_it_started) {
    for (const auto trigger : {Trigger::Press, Trigger::Short, Trigger::Hold, Trigger::Toggle, Trigger::Click})
        for (const auto key : {Key::J, Key::MouseLeft})
            for (const int gone : {1, 2})
                for (const bool let_go : {false, true}) {
                    if (trigger == Trigger::Click && !is_mouse_button(key)) continue;
                    Rig r;
                    DeviceHub hub(r.input);
                    hub.connect(1); hub.connect(2); hub.connect(3);
                    if (has_errors(r.input.set_config(bound(Context::Gameplay, Action::Fire, {{key, trigger}}), r.tick()))) continue;
                    r.frame();
                    hub.key(2, Key::W, true, r.tick());
                    hub.key(1, key, true, r.tick());
                    if (let_go) hub.key(1, key, false, r.tick());
                    hub.disconnect(gone, r.tick());
                    const double most = r2(r, 6);
                    CHECK(most == (gone == 2 && (let_go ? trigger != Trigger::Hold : trigger == Trigger::Press || trigger == Trigger::Toggle) ? 1 : 0));
                    CHECK(r.pad.sent.back().left.y == (gone == 1 ? 1 : 0));
                }
}
TEST(regression_a_key_held_on_two_keyboards_survives_losing_one) {
    Rig r;
    DeviceHub hub(r.input);
    hub.connect(1); hub.connect(2);
    r.input.set_config(bound(Context::Gameplay, Action::Fire, {Key::J, Key::K}), r.tick());
    r.frame();
    hub.key(1, Key::J, true, r.tick()); hub.key(2, Key::K, true, r.tick());
    hub.disconnect(1, r.tick());
    CHECK(r2(r) == 1 && r.pad.sent.back().r2 == 1);  // the first press was never seen, but K is down
    hub.disconnect(2, r.tick());
    CHECK(r2(r, 3) == 0);
}
TEST(regression_the_wheel_and_movement_of_an_unplugged_mouse_are_dropped) {
    Rig r;
    DeviceHub hub(r.input);
    hub.connect(1); hub.connect(2);
    const auto yaw = r.camera.camera.yaw;
    hub.mouse(1, {200, 0}, r.tick());
    hub.wheel(1, -1, r.tick());
    hub.disconnect(1, r.tick());
    for (int i = 0; i < 4; ++i) { r.frame(); CHECK(!r.pad.down(PadOutput::Right) && r.camera.camera.yaw == yaw); }
    hub.mouse(2, {200, 0}, r.tick());
    hub.connect(3); hub.disconnect(3, r.tick());
    r.frame(); r.frame();
    CHECK(r.camera.camera.yaw != yaw);
}
TEST(regression_a_waiting_phone_step_ends_with_every_interruption) {
    const auto after = [](auto interrupt) {
        Rig r;
        r.layout.at(Context::Phone, Action::NavDown) = PadOutput::Down;
        r.game.context = Context::Phone;
        r.frame(); r.frame();
        r.input.mouse({50, 0}, r.tick());
        r.input.mouse({0, 50}, r.tick());  // too soon after the first, so it waits
        interrupt(r);
        r.tick(130ms);
        bool stepped = false;
        for (int i = 0; i < 4; ++i) { r.frame(); stepped = stepped || r.pad.down(PadOutput::Down); }
        return stepped;
    };
    CHECK(after([](Rig&) {}));
    CHECK(after([](Rig& r) { r.input.keyboard_disconnected(r.tick()); }));
    CHECK(!after([](Rig& r) { r.input.mouse_disconnected(r.tick()); }));
    CHECK(!after([](Rig& r) { r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick()); }));
    CHECK(!after([](Rig& r) { r.input.start_capture(r.tick()); r.input.cancel_capture(r.tick()); }));
    CHECK(!after([](Rig& r) { r.input.controller_button(r.tick()); r.down(Key::F12); }));
    CHECK(!after([](Rig& r) { r.input.set_config(r.input.config(), r.tick()); }));
}
TEST(regression_layers_and_toggles_in_every_vehicle_end_with_the_keyboard) {
    for (const auto context : {Context::Vehicle, Context::Motorcycle, Context::Boat, Context::Helicopter, Context::Plane}) {
        Rig r;
        r.input.set_config(bound(context, Action::RadioMenu, {{Key::Q, Trigger::Toggle}}), r.tick());
        r.game.context = context;
        r.frame(); r.frame();
        r.down(Key::Q); r.up(Key::Q);
        const auto open = [&]() -> bool { return r.input.snapshot(r.tick()).layers[index(Layer::Radio)]; };
        CHECK(open());
        r.input.mouse_disconnected(r.tick());
        CHECK(open());
        r.input.keyboard_disconnected(r.tick());
        CHECK(!open());
    }
    for (std::size_t c = 0; c < context_count; ++c)  // any toggle, anywhere
        for (std::size_t a = 0; a < action_count; ++a) {
            const auto context = static_cast<Context>(c);
            const auto action = static_cast<Action>(a);
            if (!action_available(action, context)) continue;
            Input input(bound(context, action, {{Key::F11, Trigger::Toggle}}));
            input.key(Key::F12, true, 1ms); input.key(Key::F12, false, 2ms);
            input.set_context(context, 3ms);
            input.key(Key::F11, true, 4ms); input.key(Key::F11, false, 5ms);
            CHECK(input.snapshot(6ms).toggled[a]);
            input.keyboard_disconnected(7ms);
            const auto s = input.snapshot(1s);
            CHECK(s.toggled.none() && !s.held[a] && s.layers.none());
        }
}
TEST(regression_the_wheel_stops_shots_in_every_context_that_has_one) {
    int tested = 0;
    for (std::size_t c = 0; c < context_count; ++c)
        for (const auto action : {Action::Fire, Action::Aim, Action::Punch, Action::Grab}) {
            const auto context = static_cast<Context>(c);
            if (!(layer_contexts(Layer::WeaponWheel) & in(context)) || !action_available(action, context)) continue;
            Rig r;
            r.game.context = context;
            r.layout = {};
            r.layout.at(context, action) = PadOutput::R2;
            auto config = bound(context, action, {Key::J});
            config.edit(context, Action::Inventory) = {Key::Tab};
            if (action_available(Action::DrawWeapon, context)) config.edit(context, Action::DrawWeapon).clear();
            r.input.set_config(config, r.tick());
            r.frame(); r.frame();
            r.down(Key::J); r.up(Key::J); r.down(Key::J); r.up(Key::J);
            CHECK(r2(r) == 1);
            r.down(Key::Tab);
            CHECK(r2(r, 4) == 0);
            r.down(Key::J);
            CHECK(r2(r, 4) == 0);
            r.up(Key::Tab);
            CHECK(r2(r, 4) == 0);
            ++tested;
        }
    CHECK(tested >= 4);
}
TEST(regression_a_quick_visit_to_another_context_delivers_no_old_shot) {
    for (const bool seen : {false, true}) {
        Rig r;
        r.game.prompts = {{1, Action::Fire, PadOutput::R2, 0ms, true}};
        r.prompts();
        click(r);
        if (seen) { click(r); CHECK(r2(r) == 1); r.prompts(); }
        const auto before = r.prompts().at(0).completions;
        click(r);
        r.input.set_context(Context::Map, r.tick()); r.input.set_context(Context::Gameplay, r.tick());
        CHECK(r2(r, 6) == 0);
        CHECK(r.prompts().at(0).completions <= before);
        click(r);
        CHECK(r2(r) == 1);
    }
}
TEST(regression_a_wheel_opened_and_closed_between_two_frames_still_stops_shots) {
    Rig r;
    click(r);
    r.down(Key::Tab); r.tick(300ms); r.up(Key::Tab);
    CHECK(r2(r, 6) == 0);
}
TEST(regression_a_short_press_in_a_layer_ends_with_it) {
    Rig r;
    r.layout.at(Context::Gameplay, Action::WheelEquip) = PadOutput::R2;
    r.input.set_config(bound(Layer::WeaponWheel, Action::WheelEquip, {{Key::MouseLeft, Trigger::Short}}), r.tick());
    r.frame();
    r.down(Key::Tab); r.tick(300ms); r.frame();
    click(r); r.frame();
    CHECK(r.pad.sent.back().r2 == 1);
    r.up(Key::Tab);
    CHECK(!r.input.snapshot(r.tick()).held[index(Action::WheelEquip)] && r2(r, 6) == 0);
}
TEST(regression_the_radio_takes_only_a_button_that_is_its_own) {
    const auto start = [](Rig& r) {
        auto config = r.input.config();
        config.edit(Context::Vehicle, Action::RadioMenu) = {{Key::Q, Trigger::Toggle}};
        config.edit(Context::Vehicle, Action::Inventory) = {Key::Tab};
        config.edit(Context::Vehicle, Action::Aim) = {Key::MouseRight};
        r.input.set_config(config, r.tick());
        r.game.context = Context::Vehicle;
        r.layout.at(Context::Vehicle, Action::Aim) = PadOutput::L2;
        r.frame(); r.frame();
    };
    {
        Rig r;  // half a combination is not one
        start(r);
        auto config = r.input.config();
        config.edit(Layer::Radio, Action::RadioCategory) = {{Key::MouseRight, Trigger::Press, Key::LCtrl}};
        r.input.set_config(config, r.tick());
        r.frame();
        r.down(Key::MouseRight); r.frame();
        r.down(Key::Q); r.up(Key::Q);
        for (int i = 0; i < 4; ++i) { r.frame(); CHECK(r.pad.sent.back().l2 == 1); }
    }
    {
        Rig r;  // the wheel is in front of it
        start(r);
        r.down(Key::MouseRight); r.down(Key::Tab); r.frame();
        r.game.facts.radio_open = true;
        r.frame();
        CHECK(!r.input.snapshot(r.tick()).held[index(Action::WheelNextView)]);
    }
    {
        Rig r;  // taken over: the aim that was not sent yet is not sent any more
        start(r);
        click(r);
        r.down(Key::MouseRight); r.down(Key::Q); r.up(Key::Q);
        r.frame();
        const auto s = r.input.snapshot(r.tick());
        CHECK(s.layers[index(Layer::RadioCategories)] && !s.held[index(Action::Aim)] && r.pad.sent.back().l2 == 0);
    }
}
TEST(regression_part_of_a_notch_does_not_outlive_the_controller) {
    Rig r;
    r.input.wheel(-0.75, r.tick());
    r.input.controller_button(r.tick());
    r.input.wheel(-0.25, r.tick());
    const auto s = r.input.snapshot(r.tick());
    CHECK(s.device == Device::Controller && s.wheel == 0);
}
TEST(regression_losing_one_device_does_not_restart_a_hold_on_the_other) {
    for (const bool mouse : {false, true}) {
        Rig r;
        r.input.set_config(bound(Context::Gameplay, Action::Fire, {Key::J, Key::MouseLeft}), r.tick());
        r.frame();
        r.game.prompts = {{1, Action::Fire, PadOutput::R2, 50ms, true}};
        r.prompts();
        const auto key = mouse ? Key::MouseLeft : Key::J;
        r.down(key);
        CHECK(r.prompts().at(0).state == PromptState::Holding);
        mouse ? r.input.keyboard_disconnected(r.tick()) : r.input.mouse_disconnected(r.tick());
        r.tick(100ms);
        CHECK(r.prompts().at(0).completions == 1);
    }
}

// ---- Found by vito's stress review ----------------------------------------------
TEST(regression_no_prompt_through_aiming_that_the_game_refuses) {
    Rig r;
    r.layout.at(Context::Gameplay, Action::AimDownSight) = PadOutput::R3;
    r.game.prompts = {{1, Action::AimDownSight, PadOutput::R3, 0ms, true}};
    CHECK(r.prompt().path.size() == 2);
    r.game.ads = false;
    r.frame();
    CHECK(r.prompt().path.empty());
    r.down(Key::MouseRight); r.frame();
    CHECK(r.prompt().path.empty());
}
TEST(regression_one_key_may_do_many_things) {
    Rig r;
    auto c = r.input.config();
    for (const auto a : {Action::Jump, Action::Interact, Action::PickUp, Action::Reload, Action::TakeCover, Action::Melee, Action::Fire})
        c.edit(Context::Gameplay, a) = {Key::J};
    r.input.set_config(c, r.tick());
    r.frame();
    r.down(Key::J);
    CHECK(r2(r) == 1);
}
TEST(regression_an_open_radial_forgets_the_mouse_when_that_goes) {
    for (const bool unplug : {false, true}) {
        Rig r;
        r.input.open_radial(8, r.tick());
        r.input.mouse({150, 0}, r.tick());
        r.frame();
        CHECK(r.pad.sent.back().right.x > 0.9);
        if (unplug) r.input.mouse_disconnected(r.tick());
        else { r.input.controller_button(r.tick()); r.frame(); r.down(Key::F12); r.frame(); }
        r.frame();
        const auto s = r.input.snapshot(r.tick());
        CHECK(r.pad.sent.back().right == Vec2{} && s.radial.open && s.radial.selected == -1);
    }
}
TEST(regression_part_of_a_notch_does_not_outlive_new_settings) {
    Input input;
    input.key(Key::F12, true, 1ms);
    input.wheel(0.5, 2ms);
    input.set_config(input.config(), 3ms);
    input.wheel(0.5, 4ms);
    CHECK(input.snapshot(5ms).wheel == 0);
}

// ---- Found by lana's review of the device ownership change ---------------------
namespace {
// Two mice (1, 2) and a keyboard (3).
struct Hubbed : Rig {
    DeviceHub hub{input};
    Hubbed() { for (const int id : {1, 2, 3}) hub.connect(id); }
    void press(int id, Key k) { hub.key(id, k, true, tick()); }
    void let_go(int id, Key k) { hub.key(id, k, false, tick()); }
    void tap(int id, Key k, Time held = 1ms) { press(id, k); hub.key(id, k, false, tick(held)); }
    // L1 and R2 in each frame, such as "11 01".
    std::string l1_r2(int frames) {
        std::string out;
        for (int i = 0; i < frames; ++i) {
            frame();
            out += i ? " " : "";
            out += pad.sent.back().buttons[index(PadOutput::L1)] ? '1' : '0';
            out += pad.sent.back().r2 > 0 ? '1' : '0';
        }
        return out;
    }
};
}  // namespace
TEST(regression_an_unplugged_press_stays_cancelled_however_many_follow) {
    for (const int others : {0, 63, 64, 200})
        for (const bool holding : {false, true}) {
            Hubbed r;
            r.game.prompts = {{1, Action::Fire, PadOutput::R2, 0ms, true}};
            r.prompts();
            r.press(1, Key::MouseLeft);
            if (!holding) r.let_go(1, Key::MouseLeft);
            for (int i = 0; i < others; ++i) r.tap(3, Key::Space, 0ms);
            r.hub.disconnect(1, r.tick());
            CHECK(r.prompt().completions == 0 && r2(r, 6) == 0);
        }
    Hubbed r;  // the second click still waits when its device goes
    r.tap(1, Key::MouseLeft); r.tap(1, Key::MouseLeft);
    r.frame();
    for (int i = 0; i < 64; ++i) r.tap(3, Key::Space, 0ms);
    r.hub.disconnect(1, r.tick());
    CHECK(r2(r, 6) == 0);
}
TEST(regression_a_hold_survives_others_being_unplugged_however_many_presses_follow) {
    for (const bool framed : {false, true}) {
        Hubbed r;
        r.game.prompts = {{1, Action::Fire, PadOutput::R2, 500ms, true}};
        r.prompts();
        r.press(1, Key::MouseLeft);
        if (framed) { r.frame(); r.prompts(); }
        for (int i = 0; i < 100; ++i) r.tap(3, Key::Space, 0ms);
        r.hub.disconnect(3, r.tick());
        CHECK(r.l1_r2(4) == "01 01 01 01");
        CHECK(r.prompt().state == PromptState::Holding);
        r.tick(500ms);
        CHECK(r.prompt().completions == 1);
    }
}
TEST(regression_a_waiting_choice_in_the_wheel_never_overtakes_the_wheel) {
    Hubbed r;
    auto config = bound(Context::Gameplay, Action::Inventory, {Key::Tab});  // opens at once
    config.edit(Context::Gameplay, Action::PickUp).clear();
    r.input.set_config(config, r.tick());
    r.frame();
    r.layout.at(Context::Gameplay, Action::Inventory) = PadOutput::L1;
    r.layout.at(Context::Gameplay, Action::WheelNextItem) = PadOutput::R2;
    r.press(3, Key::Tab); r.frame();
    r.press(1, Key::MouseLeft);
    CHECK(r.l1_r2(1) == "11");
    r.let_go(1, Key::MouseLeft); r.let_go(3, Key::Tab);
    r.press(3, Key::Tab); r.press(1, Key::MouseLeft);
    CHECK(r.l1_r2(5) == "00 10 11 11 11");
}
TEST(regression_a_hold_prompt_measures_the_presses_that_count) {
    for (const bool longer_stays : {false, true}) {
        Hubbed r;
        r.game.prompts = {{1, Action::Fire, PadOutput::R2, 50ms, true}};
        r.prompts();
        r.tap(1, Key::MouseLeft, longer_stays ? 75ms : 1ms);
        r.tap(2, Key::MouseLeft, longer_stays ? 1ms : 75ms);
        r.hub.disconnect(2, r.tick());
        CHECK(r.prompt().completions == (longer_stays ? 1 : 0));
        CHECK(r2(r, 6) == 1);
    }
    Hubbed r;  // and each of several counts
    r.game.prompts = {{1, Action::Fire, PadOutput::R2, 50ms, true}};
    r.prompts();
    for (const auto held : {75ms, 1ms, 75ms, 1ms}) r.tap(1, Key::MouseLeft, held);
    CHECK(r.prompt().completions == 2 && r.prompt().completions == 2);
}
TEST(regression_movement_that_still_waits_belongs_to_one_mouse) {
    {
        Hubbed r;
        r.input.controller_button(r.tick());
        r.frame();
        r.hub.mouse(1, {11, 0}, r.tick(300ms));
        r.hub.disconnect(1, r.tick());
        r.hub.mouse(2, {1, 0}, r.tick());
        CHECK(r.input.snapshot(r.tick()).device == Device::Controller);
        r.hub.mouse(2, {11, 0}, r.tick());
        const auto s = r.input.snapshot(r.tick());
        CHECK(s.device == Device::KeyboardMouse && s.motion.x == 12);
    }
    {
        Hubbed r;
        r.input.set_context(Context::Phone, r.tick());
        r.hub.mouse(1, {35, 0}, r.tick()); r.hub.mouse(2, {0, 1}, r.tick());
        r.hub.disconnect(1, r.tick());
        r.hub.mouse(2, {1, 0}, r.tick());
        CHECK(r.input.snapshot(r.tick()).presses[index(Action::NavRight)] == 0);
        r.hub.mouse(2, {35, 0}, r.tick());
        CHECK(r.input.snapshot(r.tick()).presses[index(Action::NavRight)] == 1);
    }
    Hubbed r;  // a menu that both mice point in
    r.input.open_radial(8, r.tick());
    r.hub.mouse(1, {150, 0}, r.tick()); r.hub.mouse(2, {0, 1}, r.tick());
    r.hub.disconnect(1, r.tick());
    CHECK(r.input.snapshot(r.tick()).radial.direction == Vec2{});
}

// ---- Second round of both reviews ----------------------------------------------
TEST(regression_a_hold_seen_halfway_counts_when_another_press_follows) {
    for (const auto second : {1ms, 75ms}) {
        Hubbed r;
        r.game.prompts = {{1, Action::Fire, PadOutput::R2, 50ms, true}};
        r.prompts();
        r.press(1, Key::MouseLeft);
        CHECK(r.prompt().state == PromptState::Holding);
        r.tick(75ms);
        r.let_go(1, Key::MouseLeft);
        r.tap(1, Key::MouseLeft, second);
        CHECK(r.prompt().completions == (second > 50ms ? 2 : 1));
        CHECK(r.prompt().completions == (second > 50ms ? 2 : 1));
    }
}
TEST(regression_nothing_is_left_when_both_mice_of_a_minigame_go) {
    for (const bool frame_between : {false, true}) {
        Hubbed r;
        r.game.context = Context::Minigame;
        r.game.minigame = "lockpicking";
        r.input.set_context(Context::Minigame, r.tick());
        r.frame(); r.frame();
        r.hub.mouse(1, {100, 0}, r.tick()); r.hub.mouse(2, {100, 0}, r.tick());
        r.hub.disconnect(1, r.tick());
        if (frame_between) { r.frame(); CHECK(r.pad.sent.back().right.x > 0); }
        r.hub.disconnect(2, r.tick());
        r.frame();
        CHECK(r.pad.sent.back().right == Vec2{});
    }
}
TEST(regression_scrolling_before_fishing_is_no_part_of_the_reel) {
    Hubbed r;
    r.hub.wheel(1, -1, r.tick());
    r.frame();
    r.game.context = Context::Minigame;
    r.game.minigame = "fishing";
    r.input.set_context(Context::Minigame, r.tick());
    r.frame(); r.frame();
    r.hub.wheel(2, -1, r.tick());
    r.frame();
    r.hub.disconnect(1, r.tick());
    r.frame();
    CHECK(r.pad.sent.back().left != Vec2{} || r.pad.sent.back().right != Vec2{});
}
TEST(regression_more_devices_than_places_are_never_mixed_up) {
    Rig r;
    DeviceHub hub(r.input);
    for (int id = 0; id < 40; ++id) hub.connect(id);  // silent ones take no place
    hub.key(39, Key::Space, true, r.tick());
    hub.disconnect(5, r.tick());
    CHECK(r.input.snapshot(r.tick()).held[index(Action::Jump)]);
    for (int id = 10; id < 23; ++id) hub.mouse(id, {1, 0}, r.tick());  // now all 14 are in use
    const auto before = r.input.snapshot(r.tick()).motion.x;
    hub.mouse(30, {1, 0}, r.tick());
    CHECK(r.input.snapshot(r.tick()).motion.x == before);
    hub.disconnect(30, r.tick());
    CHECK(r.input.snapshot(r.tick()).held[index(Action::Jump)]);
    hub.disconnect(10, r.tick());  // its place is free again
    hub.mouse(31, {1, 0}, r.tick());
    CHECK(r.input.snapshot(r.tick()).motion.x == before + 1);
}
TEST(regression_a_radial_choice_does_not_outlive_settings_or_key_capture) {
    for (const bool capture : {false, true}) {
        Rig r;
        r.input.open_radial(8, r.tick());
        r.input.mouse({150, 0}, r.tick());
        if (capture) { r.input.start_capture(r.tick()); r.frame(); r.input.cancel_capture(r.tick()); }
        else r.input.set_config(r.input.config(), r.tick());
        r.frame(); r.frame();
        CHECK(r.pad.sent.back().right == Vec2{} && r.input.snapshot(r.tick()).radial.open);
        r.input.close_radial(true, r.tick());
        CHECK(r.input.snapshot(r.tick()).radial.confirmed == 0);
    }
}
TEST(regression_a_stick_release_of_zero_still_lets_the_controller_back) {
    Input input;
    auto c = input.config();
    c.device.stick_release = 0;
    input.set_config(c, 1ms);
    input.key(Key::F12, true, 2ms);
    input.controller_stick(1, 1s);
    CHECK(input.snapshot(1s).device == Device::Controller);
    input.key(Key::F11, true, 2s);
    input.controller_stick(0, 3s);
    input.controller_stick(1, 4s);
    CHECK(input.snapshot(4s).device == Device::Controller);
}
TEST(regression_movement_of_one_minigame_is_no_part_of_the_next) {
    for (const bool wheel : {false, true})
        for (const bool settings : {false, true}) {
            Hubbed r;
            const auto move = [&](int id) { if (wheel) r.hub.wheel(id, -1, r.tick()); else r.hub.mouse(id, {100, 0}, r.tick()); };
            r.game.context = Context::Minigame;
            r.game.minigame = settings ? (wheel ? "fishing" : "lockpicking") : (wheel ? "pool" : "cable");
            r.input.set_context(Context::Minigame, r.tick());
            r.frame(); r.frame();
            move(1);
            r.frame();
            if (settings) { auto c = r.input.config(); c.mouse.sensitivity = 2; r.input.set_config(c, r.tick()); }
            r.game.minigame = wheel ? "fishing" : "lockpicking";
            r.frame(); r.frame();
            move(2);
            r.frame();
            const auto sent = r.pad.sent.back();
            CHECK(sent.left != Vec2{} || sent.right != Vec2{});
            r.hub.disconnect(1, r.tick());
            r.frame();
            CHECK(r.pad.sent.back().left != Vec2{} || r.pad.sent.back().right != Vec2{});
            r.hub.disconnect(2, r.tick());
            r.frame();
            CHECK(r.pad.sent.back().left == Vec2{} && r.pad.sent.back().right == Vec2{});
        }
}
TEST(regression_a_mouse_that_moved_back_to_the_centre_has_no_part_in_the_stick) {
    for (const bool pool : {false, true})
        for (const int gone : {1, 3}) {
            Hubbed r;
            const auto frame = [&](Time dt) { r.t += dt - 1ms; r.frame(); return r.pad.sent.back().left != Vec2{} || r.pad.sent.back().right != Vec2{}; };
            r.game.context = Context::Minigame;
            r.game.minigame = pool ? "pool" : "lockpicking";
            r.input.set_context(Context::Minigame, r.tick());
            r.frame(); r.frame();
            r.hub.mouse(1, {pool ? 20 : 100, 0}, r.tick());
            CHECK(frame(pool ? 49ms : 16ms));
            if (!pool) { r.hub.mouse(1, {-100, 0}, r.tick()); }
            for (int i = 0; i < 40; ++i) frame(16ms);
            r.hub.mouse(2, {100, 0}, r.tick());
            CHECK(frame(16ms));
            r.hub.disconnect(gone, r.tick());
            CHECK(frame(16ms));
        }
}
TEST(regression_a_spent_movement_does_not_slow_the_next_mouse) {
    for (const int gone : {1, 3}) {
        Hubbed r;
        r.game.context = Context::Minigame;
        r.game.minigame = "pool";
        r.input.set_context(Context::Minigame, r.tick());
        r.frame(); r.frame();
        r.hub.mouse(1, {20, 0}, r.tick());
        r.t += 48ms; r.frame();
        r.hub.disconnect(gone, r.tick());
        r.hub.mouse(2, {100, 0}, r.tick());
        r.t += 13ms; r.frame();
        CHECK(r.pad.sent.back().left != Vec2{} || r.pad.sent.back().right != Vec2{});
    }
}
TEST(regression_two_notches_at_once_act_like_two_in_a_row) {
    for (const bool together : {false, true}) {
        Rig r;
        auto c = r.input.config();
        c.edit(Context::Gameplay, Action::Inventory) = {{Key::WheelUp, Trigger::Toggle}};
        c.edit(Context::Gameplay, Action::PreviousWeapon) = {};
        c.edit(Layer::WeaponWheel, Action::WheelPreviousItem) = {Key::MouseRight};
        r.input.set_config(c, r.tick());
        r.frame();
        r.down(Key::MouseLeft); r.up(Key::MouseLeft);
        if (together) r.input.wheel(2, r.tick());
        else { r.input.wheel(1, r.tick()); r.input.wheel(1, r.tick()); }
        CHECK(!r.input.snapshot(r.tick()).layers[index(Layer::WeaponWheel)] && r2(r, 6) == 0);
    }
}

// ---- BUG-09: each mouse has its own time to take over from the controller --------
namespace {
// The controller is in use and its cooldown is over. Default: 12 counts within 100 ms.
struct Takeover {
    Input input;
    DeviceHub hub{input};
    Time t{1s};
    Takeover() {
        for (const int id : {1, 2, 3}) hub.connect(id);
        input.key(Key::F12, true, 1ms);
        input.controller_button(2ms);
    }
    Takeover& after(Time dt) { t += dt; return *this; }
    void move(int id, std::int32_t x, std::int32_t y = 0) { hub.mouse(id, {x, y}, t); }
    bool taken() { return input.snapshot(t).device == Device::KeyboardMouse; }
    std::int64_t x() { return input.snapshot(t).motion.x; }
};
}  // namespace
TEST(regression_a_mouse_that_left_does_not_shorten_the_time_of_another) {
    for (const bool other : {false, true})
        for (const bool unplug : {false, true}) {
            Takeover r;
            if (other) r.move(1, 1);
            r.after(1ms);
            if (unplug) r.hub.disconnect(1, r.t);
            r.after(90ms).move(2, 6);
            CHECK(!r.taken());
            r.after(20ms).move(2, 6);
            CHECK(r.taken() && r.x() == 12);  // and none of it is lost
        }
}
TEST(regression_every_mouse_has_its_own_takeover_window) {
    Takeover r;  // three overlapping windows; what one mouse moved never helps another
    r.move(1, 11);
    r.after(40ms).move(2, 11);
    r.after(40ms).move(3, 11);
    r.after(21ms).move(1, 1);  // 101 ms: the first window is over, so this starts a new one
    CHECK(!r.taken());
    r.after(38ms).move(2, 1);  // 99 ms after its own start
    CHECK(r.taken() && r.x() == 12);
}
TEST(regression_a_mouse_in_a_reused_place_starts_afresh) {
    for (const int next : {1, 9}) {  // the same mouse again, or another one in its place
        Takeover r;
        r.move(1, 11);
        r.after(10ms);
        r.hub.disconnect(1, r.t);
        r.hub.connect(next);
        r.after(10ms).move(next, 1);
        CHECK(!r.taken());
        r.after(95ms).move(next, 11);  // 105 ms after the old window began, 95 after its own
        CHECK(r.taken() && r.x() == 12);
    }
}
TEST(takeover_threshold_and_window_are_exact) {
    const auto two = [](std::int32_t first, Time gap, std::int32_t second) {
        Takeover r;
        r.move(2, first);
        r.after(gap).move(2, second);
        return r.taken();
    };
    CHECK(two(6, 100ms, 6) && !two(6, 100ms + 1us, 6));
    CHECK(two(6, 20ms, 6) && !two(6, 20ms, 5));
    CHECK(two(1, 101ms, 12));  // enough by itself in a new window
    Takeover r;  // the distance counts, not the sum of both directions
    r.move(2, 8, 8);
    CHECK(!r.taken());
    r.after(1ms).move(2, 1, 1);
    CHECK(r.taken());
}
TEST(opposing_movement_and_jitter_never_take_over) {
    Takeover r;
    for (int i = 0; i < 4000; ++i) r.after(1ms).move(1 + i % 3, i / 3 % 2 ? 5 : -5);
    CHECK(!r.taken() && r.x() == 0);
    r.after(101ms).move(1, 11);
    r.after(1ms).move(2, -11);  // two mice, each just too little
    r.after(1ms).move(1, -11);
    CHECK(!r.taken());
    r.after(1ms).move(2, -1);
    CHECK(r.taken() && r.x() == -12);
}
TEST(takeover_still_waits_for_the_controller_cooldown) {
    Takeover r;
    r.input.key(Key::F11, true, r.t);
    r.input.controller_button(r.t);  // switched just now
    const auto cooldown = std::chrono::milliseconds(r.input.config().device.cooldown_ms);
    r.after(cooldown - 1ms).move(1, 50);
    CHECK(!r.taken());
    r.after(1ms).move(1, 1);  // what came before does not count
    CHECK(!r.taken());
    r.after(1ms).move(1, 11);
    CHECK(r.taken() && r.x() == 12);
}
