// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Assertions use the frames received by the simulated controller.
// The candidate layout is a hypothesis, never a hardware observation.
#include "kbm/layouts.hpp"
#include "kbm/devices.hpp"
#include "kbm/output.hpp"
#include "kbm/usb.hpp"
#include "stress/usb_fixtures.hpp"
#include "test.hpp"
#include <algorithm>
#include <random>

using namespace kbm;
using namespace std::chrono_literals;

namespace {
using C = Context;
using A = Action;
using P = PadOutput;
using K = Key;

struct Source final : GameStateSource {
    GameState state;
    Time age{};
    bool silent = false;
    std::optional<GameState> poll(Time now) override {
        if (silent) return {};
        state.time = now - age;
        return state;
    }
};
static_assert(pad_silence == 100ms);
struct Controller final : PadSink {
    PadState frame;
    Time delivered{};
    int attempts = 0;
    bool available = true;
    bool send(const PadState& next, Time t) override {
        ++attempts;
        if (!available) return false;
        frame = next;
        delivered = t;
        return true;
    }
    PadState output(Time t) const { return t - delivered >= pad_silence ? PadState{} : frame; }
};
struct Camera final : AimSink {
    bool active = false, release_works = true;
    Angles total;
    bool publish(Angles next, std::uint32_t) override { active = true; total = next; return true; }
    bool release() override { if (release_works) active = false; return release_works; }
};

PadState pressed(std::initializer_list<P> buttons, Vec2 left = {}, Vec2 right = {}) {
    PadState state;
    state.left = left;
    state.right = right;
    for (const auto p : buttons) {
        state.buttons.set(index(p));
        if (p == P::L2) state.l2 = 1;
        if (p == P::R2) state.r2 = 1;
    }
    return state;
}

struct Scenario {
    Input input;
    DeviceHub hub{input};
    Source source;
    Controller pad;
    Camera camera;
    GameLink link;
    Time t{1s};
    std::vector<PromptView> prompts;

    explicit Scenario(PadLayout layout = candidate_layout()) : link(input, source, pad, camera, std::move(layout)) {
        hub.connect(1);
        hub.connect(2);
        source.state.context = C::Gameplay;
        source.state.facts.gun_in_hand = true;
        key(K::F12, true);
        key(K::F12, false);
        CHECK(step() == PadState{});
        CHECK(step() == PadState{});
    }
    void key(K k, bool down) { hub.key(is_mouse_button(k) ? 2 : 1, k, down, t += 1us); }
    PadState step(Time dt = 4ms) {
        const auto before = pad.attempts;
        prompts = link.update(t += dt);
        CHECK(pad.attempts == before + 1);
        return pad.output(t);
    }
    void scene(C c) {
        source.state.context = c;
        CHECK(step() == PadState{});
        CHECK(step() == PadState{});
    }
    void tap(K keycode, P button) {
        key(keycode, true);
        CHECK(step() == pressed({button}));
        key(keycode, false);
        CHECK(step(34ms) == PadState{});
    }
};
}  // namespace

TEST(scenario_vehicle_entry_needs_a_new_press_of_w) {
    for (bool hold_f : {false, true}) {
        Scenario s;
        s.key(K::W, true);
        CHECK(s.step() == pressed({}, {0, 1}));
        s.key(K::F, true);
        CHECK(s.step() == pressed({P::Triangle}, {0, 1}));
        if (!hold_f) s.key(K::F, false);
        s.source.state.context = C::Vehicle;
        CHECK(s.step() == PadState{});
        for (int i = 0; i < 80; ++i) CHECK(s.step() == PadState{});
        if (hold_f) s.key(K::F, false);
        CHECK(s.step() == PadState{});
        s.key(K::W, false);
        s.key(K::W, true);
        CHECK(s.step() == pressed({P::R2}));
        s.key(K::A, true);
        CHECK(s.step() == pressed({P::R2}, {-1, 0}));
        s.key(K::A, false);
        s.key(K::W, false);
        CHECK(s.step(34ms) == PadState{});
        s.tap(K::S, P::L2);
        s.key(K::F, true);
        CHECK(s.step() == pressed({P::Triangle}));
        s.scene(C::Gameplay);
        s.key(K::F, false);
        CHECK(s.step() == PadState{});
    }
}

TEST(scenario_car_radio_needs_a_hold_and_respects_the_minimum_press) {
    Scenario s;
    s.scene(C::Vehicle);
    s.key(K::Q, true);
    CHECK(s.step(50ms) == PadState{});
    s.key(K::Q, false);
    CHECK(s.step() == pressed({P::R1}));  // a tap eats or drinks
    CHECK(s.step(130ms) == PadState{});
    s.key(K::Q, true);
    CHECK(s.step(230ms) == pressed({P::Left}));
    s.key(K::Q, false);
    CHECK(s.step(33ms) == pressed({P::Left}));
    CHECK(s.step(1ms) == PadState{});
}

TEST(scenario_walk_sprint_jump_cover_aim_shoot_reload_and_pickup) {
    Scenario s;
    s.key(K::W, true);
    CHECK(s.step() == pressed({}, {0, 1}));
    s.key(K::LShift, true);
    CHECK(s.step() == pressed({P::L3}, {0, 1}));
    s.key(K::Space, true);
    CHECK(s.step() == pressed({P::L3, P::Cross}, {0, 1}));
    s.key(K::Space, false);
    s.key(K::LShift, false);
    CHECK(s.step(34ms) == pressed({}, {0, 1}));
    s.key(K::W, false);
    s.tap(K::Q, P::R1);
    s.key(K::MouseRight, true);
    CHECK(s.step() == pressed({P::L2}));
    s.hub.mouse(2, {240, 0}, s.t += 1us);
    s.key(K::MouseLeft, true);
    CHECK(s.step() == pressed({P::L2, P::R2}));
    CHECK(s.camera.active && s.camera.total.yaw > 0);
    s.key(K::MouseLeft, false);
    CHECK(s.step(34ms) == pressed({P::L2}));
    s.key(K::MouseRight, false);
    s.tap(K::R, P::Square);
    s.key(K::Tab, true);
    CHECK(s.step(50ms) == PadState{});
    s.key(K::Tab, false);
    CHECK(s.step() == pressed({P::L1}));
    CHECK(s.step(130ms) == PadState{});
}

TEST(scenario_wheel_menu_map_and_phone_have_independent_outputs) {
    Scenario s;
    s.key(K::Tab, true);
    CHECK(s.step(230ms) == pressed({P::L1}));
    CHECK(s.input.open_radial(8, s.t += 1us));
    s.hub.mouse(2, {250, 0}, s.t += 1us);
    CHECK(s.step() == pressed({P::L1}, {}, {1, 0}));
    s.input.close_radial(true, s.t += 1us);
    s.key(K::Tab, false);
    CHECK(s.step(34ms) == PadState{});
    s.tap(K::Escape, P::Options);
    s.scene(C::Menu);
    CHECK(!s.camera.active);
    s.tap(K::Down, P::Down);
    s.tap(K::Enter, P::Cross);
    s.tap(K::Escape, P::Circle);
    s.scene(C::Gameplay);
    s.tap(K::M, P::Touchpad);
    s.scene(C::Map);
    s.key(K::MouseLeft, true);
    CHECK(s.step() == PadState{});
    s.hub.mouse(2, {300, 0}, s.t += 1us);
    const auto dragged = s.step();
    CHECK(dragged.left.x < 0 && dragged.left.y == 0 && dragged.buttons.none());
    s.key(K::MouseLeft, false);
    for (int i = 0; i < 10; ++i) s.step(16ms);
    CHECK(s.step() == PadState{});
    s.tap(K::Escape, P::Circle);
    s.scene(C::Gameplay);
    s.tap(K::N, P::Up);
    s.scene(C::Phone);
    s.tap(K::Down, P::Down);
    s.tap(K::Enter, P::Cross);
    s.tap(K::Escape, P::Circle);
}

TEST(scenario_controller_focus_unplug_and_send_failure_release_every_output) {
    enum class Interrupt { ControllerButton, ControllerStick, Focus, Disconnect, Refused };
    for (auto reason : {Interrupt::ControllerButton, Interrupt::ControllerStick, Interrupt::Focus,
                        Interrupt::Disconnect, Interrupt::Refused}) {
        Scenario s;
        s.step(300ms);
        for (auto k : {K::W, K::Space, K::MouseLeft, K::MouseRight}) s.key(k, true);
        CHECK(s.step() == pressed({P::Cross, P::L2, P::R2}, {0, 1}));
        CHECK(s.input.open_radial(8, s.t += 1us));
        s.hub.mouse(2, {0, -250}, s.t += 1us);
        const auto active = s.step();
        CHECK(active.right == Vec2{0, 1} && active.left == Vec2{0, 1});
        switch (reason) {
            case Interrupt::ControllerButton: s.input.controller_button(s.t += 1us); break;
            case Interrupt::ControllerStick: s.input.controller_stick(0.9, s.t += 1us); break;
            case Interrupt::Focus: s.hub.focus_lost(s.t += 1us); break;
            case Interrupt::Disconnect:
                s.hub.disconnect(2, s.t += 1us);
                CHECK(s.step() == pressed({P::Cross}, {0, 1}));
                s.hub.disconnect(1, s.t += 1us);
                break;
            case Interrupt::Refused:
                s.pad.available = false;
                for (auto k : {K::W, K::Space, K::MouseLeft, K::MouseRight}) s.key(k, false);
                s.input.close_radial(false, s.t += 1us);
                CHECK(s.step() == active);
                CHECK(s.pad.output(s.pad.delivered + 99999us) == active);
                CHECK(s.step(96ms) == PadState{});  // the fake sink enforces the 100 ms contract
                s.pad.available = true;
                break;
        }
        CHECK(s.step() == PadState{});
        CHECK(s.step(50ms) == PadState{});
        if (reason == Interrupt::Focus || reason == Interrupt::ControllerButton ||
            reason == Interrupt::ControllerStick) CHECK(!s.camera.active);
    }
}

TEST(scenario_custom_prompts_match_the_delivered_frame_after_rebinding) {
    struct Case { C context; A action; P button; K key; };
    for (const auto& test : {Case{C::Gameplay, A::Jump, P::Cross, K::F6},
                             Case{C::Gameplay, A::Fire, P::R2, K::F7},
                             Case{C::Vehicle, A::ExitVehicle, P::Triangle, K::F8},
                             Case{C::Menu, A::NavDown, P::Down, K::F9}}) {
        Scenario s;
        s.scene(test.context);
        s.source.state.prompts = {{15, test.action, test.button, 0ms, true}};
        CHECK(s.step() == PadState{});
        const auto edit = rebind(s.input.config(), test.context, test.action, 0, test.key);
        CHECK(edit.ok());
        s.input.set_config(edit.config, s.t += 1us);
        CHECK(s.step() == PadState{});
        CHECK(s.prompts.size() == 1 && s.prompts[0].key == test.key);
        s.tap(*s.prompts[0].key, test.button);
        s.source.state.prompts->front().button = P::Create;
        CHECK(s.step() == PadState{});
        CHECK(s.prompts.size() == 1 && s.prompts[0].path.empty());
    }
}

TEST(scenario_random_transitions_never_turn_a_held_button_into_another_action) {
    // One non-resuming command in every context. Crossing to another scene
    // must not turn its held key into a new command, even for the same key.
    struct Case { K key; A action; P button; };
    constexpr Case cases[]{
        {K::F,A::EnterVehicle,P::Triangle}, {K::F,A::ExitVehicle,P::Circle},
        {K::Enter,A::Select,P::Cross}, {K::Enter,A::Select,P::Square},
        {K::MouseLeft,A::MinigamePrimary,P::R2}, {K::F,A::ExitVehicle,P::Right},
        {K::F,A::ExitVehicle,P::Up}, {K::F,A::ExitVehicle,P::Down},
        {K::F,A::ExitVehicle,P::L1}, {K::F,A::ExitVehicle,P::R1},
        {K::F,A::ExitVehicle,P::L2}, {K::F,A::ChuteDetach,P::Left},
        {K::Enter,A::Select,P::Options}
    };
    static_assert(std::size(cases) == context_count);
    PadLayout layout;
    for (std::size_t n = 0; n < context_count; ++n)
        layout.at(static_cast<C>(n), cases[n].action) = cases[n].button;
    Scenario s(std::move(layout));
    std::mt19937 rng(62501);
    std::size_t from = 0;
    std::array<std::bitset<context_count>, context_count> visits{};
    for (int i = 0; i < 2048; ++i) {
        const auto to = (from + 1 + rng() % (context_count - 1)) % context_count;
        visits[from].set(to);
        const auto period = Time{1 + static_cast<Time::rep>(rng() % 16000)};
        s.key(cases[from].key, true);
        CHECK(s.step(period) == pressed({cases[from].button}));
        const auto interruption = rng() % 5;
        switch (interruption) {
            case 0: break;
            case 1:
                s.source.state.context.reset();
                CHECK(s.step(period) == PadState{});
                break;
            case 2:
                s.source.age = game_state_lifetime + 1us;
                CHECK(s.step(period) == PadState{});
                s.source.age = 0us;
                break;
            case 3:
                s.source.silent = true;
                CHECK(s.step(game_state_lifetime + 1us) == PadState{});
                s.source.silent = false;
                break;
            default:
                s.source.age = -1us;
                CHECK(s.step(period) == PadState{});
                s.source.age = 0us;
        }
        s.source.state.context = static_cast<C>(to);
        CHECK(s.step(period) == PadState{});
        // A direct transition can keep the exact same action on the
        // exact same key. Losing game state breaks even that continuity.
        const bool same = !interruption && cases[from].key == cases[to].key && cases[from].action == cases[to].action;
        CHECK(s.step(period) == (same ? pressed({cases[to].button}) : PadState{}));
        s.key(cases[from].key, false);
        CHECK(s.step(period) == PadState{});
        from = to;
    }
    for (const auto& row : visits) CHECK(row.count() == context_count - 1);
}

TEST(scenario_raw_reports_cannot_leave_queued_actions_after_unplug_or_loss) {
    for (bool lost : {false, true}) {
        Scenario s;
        usb::HidDevice keyboard(s.hub, 3), mouse(s.hub, 4);
        keyboard.add(0, usb::ReportFormat::boot_keyboard());
        mouse.add(0, usb::ReportFormat::parse(fixture::wide).value());
        constexpr std::uint8_t forward_jump[]{0,0,0x1a,0x2c,0,0,0,0};
        constexpr std::uint8_t aim_fire[]{7,3,10,0,0,0,0,0};
        constexpr std::uint8_t idle[]{7,0,0,0,0,0,0,0};
        CHECK(keyboard.report(0, forward_jump, s.t += 1us));
        CHECK(mouse.report(0, aim_fire, s.t += 1us));
        CHECK(s.step() == pressed({P::L2, P::R2, P::Cross}, {0, 1}));
        // Another press fits between frames. Dropping that device must
        // discard even the unread edge without dropping the other device.
        CHECK(mouse.report(0, idle, s.t += 1us));
        CHECK(mouse.report(0, aim_fire, s.t += 1us));
        if (lost) mouse.lost(s.t += 1us);
        else mouse.disconnect(s.t += 1us);
        CHECK(s.step() == pressed({P::Cross}, {0, 1}));
        if (lost) keyboard.lost(s.t += 1us);
        else keyboard.disconnect(s.t += 1us);
        for (int n = 0; n < 8; ++n) CHECK(s.step(20ms) == PadState{});
        if (!lost) {
            CHECK(!keyboard.report(0, forward_jump, s.t += 1us));
            CHECK(!mouse.report(0, aim_fire, s.t += 1us));
            CHECK(s.step() == PadState{});
        }
    }
}

TEST(scenario_failed_send_discards_a_short_press_and_requires_neutral_recovery) {
    Scenario s;
    s.key(K::MouseLeft, true);
    CHECK(s.step() == pressed({P::R2}));
    s.pad.available = false;
    s.key(K::MouseLeft, false);
    s.key(K::Space, true);
    s.key(K::Space, false);
    for (int i = 0; i < 3; ++i) CHECK(s.step(10ms) == pressed({P::R2}));
    s.pad.available = true;
    CHECK(s.step() == PadState{} && s.pad.delivered == s.t);
    for (int i = 0; i < 10; ++i) CHECK(s.step() == PadState{});
    s.tap(K::Space, P::Cross);
}

TEST(scenario_vehicle_tab_tap_and_hold_are_exclusive) {
    // Both map to L1 on the candidate. Give the tap its own output so
    // confusing a tap and a hold will be visible at the sink.
    auto layout = candidate_layout();
    layout.at(C::Vehicle, A::DrawWeapon) = P::Square;
    Scenario s(std::move(layout));
    s.scene(C::Vehicle);
    s.key(K::Tab, true);
    CHECK(s.step(50ms) == PadState{});
    s.key(K::Tab, false);
    CHECK(s.step() == pressed({P::Square}));
    CHECK(s.step(130ms) == PadState{});
    s.key(K::Tab, true);
    CHECK(s.step(230ms) == pressed({P::L1}));
    s.key(K::Tab, false);
    CHECK(s.step(34ms) == PadState{});
    CHECK(s.step(130ms) == PadState{});
}

TEST(scenario_assumed_movement_does_not_replace_an_observed_prompt) {
    Scenario s;
    s.source.state.prompts = {{15, A::Jump, P::Cross, 0ms, true}};
    CHECK(s.step() == PadState{});
    CHECK(s.prompts.at(0).key == K::Space);
    s.source.state.origin = Origin::Assumed;
    s.key(K::W, true);
    CHECK(s.step() == pressed({}, {0, 1}));
    const auto& prompt = s.prompts.at(0);
    CHECK(!prompt.key && prompt.path.empty() && prompt.reason == OriginalReason::StateAssumed);
    s.source.state.origin = Origin::Observed;
    s.key(K::W, false);
    CHECK(s.step(34ms) == PadState{});
    CHECK(s.prompts.at(0).key == K::Space);
}

TEST(scenario_stopping_retries_both_outputs_and_drops_old_game_state) {
    Scenario s;
    s.key(K::MouseLeft, true);
    s.key(K::W, true);
    CHECK(s.step() == pressed({P::R2}, {0, 1}) && s.camera.active);
    s.pad.available = false;
    CHECK(!s.link.stop(s.t += 1ms));
    CHECK(!s.camera.active);
    s.pad.available = true;
    CHECK(s.link.stop(s.t += 1ms));
    CHECK(s.pad.frame == PadState{} && s.pad.delivered == s.t);
    s.source.silent = true;
    CHECK(s.step() == PadState{} && !s.camera.active);
    s.source.silent = false;
    CHECK(s.step() == PadState{});
    // A held movement may resume. Firing requires a fresh press.
    CHECK(s.step() == pressed({}, {0, 1}));
    s.key(K::MouseLeft, false);
    s.key(K::W, false);
    CHECK(s.step() == PadState{});
    s.key(K::MouseRight, true);
    CHECK(s.step() == pressed({P::L2}));
    s.camera.release_works = false;
    CHECK(!s.link.stop(s.t += 1ms));
    CHECK(s.pad.frame == PadState{} && s.camera.active);
    s.camera.release_works = true;
    CHECK(s.link.stop(s.t += 1ms) && !s.camera.active);
}

TEST(scenario_candidate_uses_the_right_stick_unless_disabled_and_clears_on_unplug) {
    for (bool enabled : {false, true}) {
        Input input;
        DeviceHub hub(input);
        hub.connect(1);
        Source source;
        source.state.context = C::Gameplay;
        Controller pad;
        auto layout = candidate_layout();
        if (!enabled) layout.camera.reset();
        GameLink link(input, source, pad, std::move(layout));
        hub.key(1, K::F12, true, 1ms);
        hub.key(1, K::F12, false, 2ms);
        link.update(3ms);
        link.update(4ms);
        hub.mouse(1, {250, 0}, 6ms);
        link.update(8ms);
        CHECK((pad.frame.right.x > 0) == enabled);
        CHECK(std::abs(pad.frame.right.y) <= 1. / 255 && pad.frame.left == Vec2{} && pad.frame.buttons.none());
        hub.disconnect(1, 9ms);
        link.update(10ms);
        CHECK(pad.frame == PadState{});
        CHECK(link.stop(11ms) && pad.frame == PadState{});
    }
}

TEST(scenario_radio_station_and_quick_throw_cannot_fire_after_layer_close) {
    Scenario s;
    s.key(K::G, true);
    CHECK(s.step() == PadState{});
    s.key(K::MouseRight, true);
    CHECK(s.step() == pressed({P::L2}));
    CHECK(s.step(34ms) == pressed({P::L2}));
    s.key(K::G, false);
    CHECK(s.step(34ms) == pressed({P::L2}));
    s.key(K::G, true);
    CHECK(s.step(34ms) == pressed({P::L2, P::R1}));
    s.key(K::MouseRight, false);
    CHECK(s.step() == PadState{});
    s.key(K::G, false);
    s.scene(C::Vehicle);
    s.key(K::Period, true);
    CHECK(s.step() == PadState{});
    s.key(K::Period, false);
    s.key(K::Q, true);
    CHECK(s.step(230ms) == pressed({P::Left}));
    s.hub.wheel(2, -1, s.t += 1us);
    CHECK(s.step(34ms) == pressed({P::Left, P::R1}));
    s.key(K::Q, false);
    for (int i = 0; i < 10; ++i) CHECK(s.step(20ms) == PadState{});
}

TEST(scenario_cancelling_a_manual_context_stops_control_without_an_observer) {
    Input input;
    Source game;
    game.silent = true;
    AssumableSource source(&game);
    Controller pad;
    Camera camera;
    GameLink link(input, source, pad, camera, candidate_layout());
    source.assume(C::Gameplay);
    input.key(K::W, true, 1ms);
    link.update(2ms);
    link.update(3ms);
    input.key(K::MouseLeft, true, 4ms);
    link.update(5ms);
    CHECK(pad.frame == pressed({P::R2}, {0, 1}));
    source.assume(std::nullopt);
    link.update(6ms);
    CHECK(pad.frame == PadState{} && !camera.active);
    link.update(200ms);
    CHECK(pad.frame == PadState{});
}

TEST(scenario_quick_throw_pressed_before_aim_between_frames_stays_ignored) {
    for (const bool still_down : {true, false}) {
        Scenario s;
        s.key(K::G, true);
        if (!still_down) s.key(K::G, false);
        s.key(K::MouseRight, true);
        for (int i = 0; i < 6; ++i) CHECK(s.step() == pressed({P::L2}));
        if (still_down) s.key(K::G, false);
        CHECK(s.step(34ms) == pressed({P::L2}));
        s.key(K::G, true);
        CHECK(s.step() == pressed({P::L2, P::R1}));
    }
}

TEST(scenario_a_held_fire_button_cannot_change_stations_when_the_radio_opens) {
    Scenario s;
    s.scene(C::Vehicle);
    s.key(K::MouseLeft, true);
    CHECK(s.step() == pressed({P::R1}));
    s.key(K::Q, true);
    CHECK(s.step(230ms) == pressed({P::Left}));
    CHECK(s.step(34ms) == pressed({P::Left}));
    s.key(K::Q, false);
    CHECK(s.step() == PadState{});
    s.key(K::MouseLeft, false);
    CHECK(s.step(34ms) == PadState{});
    CHECK(s.step(34ms) == PadState{});  // the outgoing Fire must have had its release interval
    s.tap(K::MouseLeft, P::R1);
}

TEST(scenario_a_real_answer_cancels_the_assumption_even_while_controls_are_down) {
    Input input;
    Source game;
    game.state.context = C::Vehicle;
    game.age = game_state_lifetime + 1us;
    game.state.prompts = {{10, A::ExitVehicle, P::Triangle, 0ms, true}};
    AssumableSource source(&game);
    Controller pad;
    GameLink link(input, source, pad, candidate_layout());
    source.assume(C::Gameplay);
    input.key(K::W, true, 1s);
    link.update(1001ms);
    CHECK(link.update(1002ms).empty());
    CHECK(pad.frame == pressed({}, {0, 1}));
    input.key(K::F, true, 1003ms);
    game.age = -1us;  // A future answer is no better than an old one.
    CHECK(link.update(1004ms).empty());
    CHECK(pad.frame == pressed({P::Triangle}, {0, 1}));
    game.age = 0us;
    link.update(1005ms);
    CHECK(pad.frame == PadState{});
    const auto prompts = link.update(1006ms);
    CHECK(prompts.at(0).key == K::F);
    CHECK(pad.frame == PadState{});  // W walked
    input.key(K::W, false, 1006ms);
    input.key(K::W, true, 1006ms);
    link.update(1007ms);
    CHECK(pad.frame == pressed({P::R2}));
    game.silent = true;
    link.update(1257ms);
    CHECK(pad.frame == pressed({P::R2}));
    link.update(1257ms + 1us);
    CHECK(pad.frame == PadState{});
    link.update(1650ms);
    CHECK(pad.frame == PadState{});  // the old manual gameplay context is gone
}

TEST(scenario_camera_flick_cannot_reappear_after_interruption) {
    enum class Break { Unknown, Stale, Send, Stop, Handoff, Menu };
    for (auto reason : {Break::Unknown, Break::Stale, Break::Send, Break::Stop, Break::Handoff, Break::Menu}) {
        Input input;
        Source game;
        game.state.context = C::Gameplay;
        Controller pad;
        auto layout = candidate_layout();
        GameLink link(input, game, pad, std::move(layout));
        input.key(K::F12, true, 0us);
        input.key(K::F12, false, 1us);
        link.update(1ms);
        link.update(2ms);
        input.mouse({5000, -5000}, 3ms);
        link.update(4ms);
        CHECK(pad.frame.right.x > 0 && pad.frame.right.y > 0);
        const double deflection = std::hypot(pad.frame.right.x, pad.frame.right.y);
        CHECK(deflection >= 0.99 && deflection <= 1.01);
        switch (reason) {
            case Break::Unknown: game.state.context.reset(); break;
            case Break::Stale: game.age = game_state_lifetime + 1us; break;
            case Break::Send: pad.available = false; break;
            case Break::Stop: CHECK(link.stop(5ms)); break;
            case Break::Handoff: input.controller_button(5ms); break;
            case Break::Menu: game.state.context = C::Menu; break;
        }
        link.update(6ms);
        if (pad.available) CHECK(pad.frame == PadState{});
        game.state.context = C::Gameplay;
        game.age = 0us;
        pad.available = true;
        input.key(K::F12, true, 7ms);
        input.key(K::F12, false, 8ms);
        for (Time t = 9ms; t < 140ms; t += 4ms) {
            link.update(t);
            CHECK(pad.frame == PadState{} && pad.delivered == t);
        }
        input.mouse({-5000, 0}, 150ms);
        link.update(151ms);
        CHECK(pad.frame.right.x < 0 && std::abs(pad.frame.right.y) <= 1. / 255);
    }
}

TEST(scenario_custom_aim_layer_prompt_sends_only_while_active) {
    Scenario s;
    const auto edit = rebind(s.input.config(), C::Gameplay, A::QuickThrow, 0, K::F8);
    CHECK(edit.ok());
    s.input.set_config(edit.config, s.t += 1us);
    s.source.state.prompts = {{11, A::QuickThrow, P::R1, 0ms, true}};
    CHECK(s.step() == PadState{});
    CHECK(s.prompts.at(0).path.empty());
    s.key(K::MouseRight, true);
    CHECK(s.step() == pressed({P::L2}));
    CHECK(s.prompts.at(0).key == K::F8);
    s.key(*s.prompts[0].key, true);
    CHECK(s.step(34ms) == pressed({P::L2, P::R1}));
    s.key(K::MouseRight, false);
    CHECK(s.step() == PadState{});
    CHECK(s.prompts.at(0).path.empty());
    s.key(K::MouseRight, true);
    CHECK(s.step(34ms) == pressed({P::L2}));
    s.key(K::F8, false);
    CHECK(s.step(34ms) == pressed({P::L2}));
    s.key(K::F8, true);
    CHECK(s.step(34ms) == pressed({P::L2, P::R1}));
}

TEST(scenario_camera_stops_next_tick_on_mouse_loss_or_pad_takeover) {
    enum class End { Unplug, Button, Stick };
    for (const auto tick : {1ms, 4ms, 8ms}) {
        for (const auto end : {End::Unplug, End::Button, End::Stick}) {
            Input input;
            DeviceHub hub(input);
            hub.connect(1);
            hub.connect(2);
            Source source;
            source.state.context = C::Gameplay;
            Controller pad;
            GameLink link(input, source, pad, candidate_layout());
            Time t = 300ms;
            hub.key(1, K::F12, true, 0us);
            hub.key(1, K::F12, false, 1us);
            link.update(t);
            link.update(t += tick);
            hub.mouse(2, {10000, 0}, t + 1us);
            link.update(t += tick);
            CHECK(pad.frame.right.x > 0);
            hub.mouse(2, {100, 0}, t + 1us);  // a pending count as well as a carried flick
            switch (end) {
                case End::Unplug: hub.disconnect(2, t + 2us); break;
                case End::Button: input.controller_button(t + 2us); break;
                case End::Stick: input.controller_stick(0.95, t + 2us); break;
            }
            link.update(t += tick);
            CHECK(pad.frame == PadState{} && pad.delivered == t);
            if (end == End::Unplug) hub.connect(2);
            hub.key(1, K::F12, true, t + 1us);
            hub.key(1, K::F12, false, t + 2us);
            for (const auto until = t + 200ms; t < until;) {
                link.update(t += tick);
                CHECK(pad.frame == PadState{} && pad.delivered == t);
            }
            hub.mouse(2, {-1, 0}, t + 1us);
            link.update(t += tick);
            CHECK(pad.frame.right.x < -0.01);
        }
    }
}

TEST(scenario_fast_camera_reversals_drop_the_old_flick_and_finish_on_time) {
    for (const auto tick : {1ms, 4ms, 8ms}) {
        for (const auto window : {17ms, 25ms, 33ms}) {
            auto config = default_config();
            config.stick_aim.smoothing_ms = static_cast<double>(window.count());
            Input input(config);
            Source source;
            source.state.context = C::Gameplay;
            Controller pad;
            GameLink link(input, source, pad, candidate_layout());
            Time t = 1s;
            input.key(K::F12, true, 0us);
            input.key(K::F12, false, 1us);
            link.update(t);
            link.update(t += tick);
            for (int i = 0; i < 12; ++i) {
                const int sign = i % 2 == 0 ? 1 : -1;
                input.mouse({sign * 2000, -sign * 2000}, t + 1us);
                link.update(t += tick);
                CHECK(pad.frame.right.x * sign > 0 && pad.frame.right.y * sign > 0);
                CHECK(std::hypot(pad.frame.right.x, pad.frame.right.y) <= 1.01);
            }
            const auto deadline = t + 2 * window + 100ms;
            while (t < deadline + 50ms) {
                link.update(t += tick);
                CHECK(pad.frame.right.x <= 0 && pad.frame.right.y <= 0);
                if (t >= deadline) CHECK(pad.frame == PadState{});
            }
        }
    }
}

TEST(scenario_radio_hides_custom_actions_that_send_no_input) {
    Scenario s;
    s.scene(C::Vehicle);
    const auto edit = rebind(s.input.config(), C::Vehicle, A::Fire, 0, K::F8);
    CHECK(edit.ok());
    s.input.set_config(edit.config, s.t += 1us);
    s.source.state.prompts = {{1, A::Fire, P::R1, 0ms, true}, {2, A::Handbrake, P::Cross, 0ms, true}};
    CHECK(s.step() == PadState{});
    CHECK(s.prompts.at(0).key == K::F8 && s.prompts.at(1).key == K::Space);
    s.key(K::Q, true);
    CHECK(s.step(230ms) == pressed({P::Left}));
    for (auto k : {K::F8, K::Space}) {
        s.key(k, true);
        CHECK(s.step() == pressed({P::Left}));
        CHECK(s.prompts.size() == 2);
        for (const auto& prompt : s.prompts)
            CHECK(!prompt.key && prompt.path.empty() && prompt.reason == OriginalReason::ButtonMismatch);
        s.key(k, false);
    }
    s.key(K::Q, false);
    CHECK(s.step(34ms) == PadState{});
    CHECK(s.prompts.at(0).key == K::F8 && s.prompts.at(1).key == K::Space);
    s.tap(K::F8, P::R1);
    s.tap(K::Space, P::Cross);
}

TEST(scenario_every_game_read_phase_sees_three_notches_or_five_ms_taps) {
    // All rising edges must be separated by a visible release. Any interval
    // of length >= one game frame contains a read for every possible phase.
    // Check this analytically, including phases between whole milliseconds.
    for (const Time tick : {1ms, 4ms, 8ms}) {
        for (Time offset{}; offset < tick; offset += 1ms) {
            for (const bool wheel : {true, false}) {
                Scenario s;
                s.scene(C::Menu);
                const auto edit = rebind(s.input.config(), C::Menu, A::NavDown, 0, K::WheelDown);
                CHECK(edit.ok());
                s.input.set_config(edit.config, s.t += 1us);
                CHECK(s.step(tick) == PadState{});
                CHECK(s.step(tick) == PadState{});
                Time event = s.t + offset + 1us;
                int next = 0;
                std::vector<Time> edges;
                for (const auto end = s.t + 350ms; s.t < end;) {
                    while (next < (wheel ? 1 : 6) && event <= s.t + tick) {
                        if (wheel) s.hub.wheel(2, -3, event);
                        else s.hub.key(1, K::S, next % 2 == 0, event);
                        ++next;
                        event += 5ms;
                    }
                    const auto frame = s.step(tick);
                    CHECK(frame == PadState{} || frame == pressed({P::Down}));
                    if (frame.buttons[index(P::Down)] != (edges.size() % 2 != 0)) edges.push_back(s.t);
                }
                CHECK(edges.size() == 6);
                for (const auto fps : {30, 40, 60})
                    for (std::size_t i = 1; i < edges.size(); ++i)
                        CHECK((edges[i] - edges[i - 1]) * fps >= 1s);
            }
        }
    }
}

TEST(scenario_wheel_queue_stops_on_source_loss_and_context_change) {
    for (const bool unplug : {false, true}) {
        Scenario s;
        s.scene(C::Menu);
        const auto edit = rebind(s.input.config(), C::Menu, A::NavDown, 0, K::WheelDown);
        CHECK(edit.ok());
        s.input.set_config(edit.config, s.t += 1us);
        CHECK(s.step() == PadState{});
        CHECK(s.step() == PadState{});
        s.hub.wheel(2, -3, s.t += 1us);
        CHECK(s.step(8ms) == pressed({P::Down}));
        if (unplug) s.hub.disconnect(2, s.t += 1us);
        else s.source.state.context = C::Phone;
        for (int i = 0; i < 40; ++i) CHECK(s.step(8ms) == PadState{});
    }
}

TEST(scenario_short_shot_cannot_turn_into_a_radio_station) {
    Scenario s;
    s.scene(C::Vehicle);
    s.key(K::Q, true);
    CHECK(s.step(208ms) == PadState{});
    s.key(K::MouseLeft, true);
    CHECK(s.step(4ms) == pressed({P::R1}));
    s.key(K::MouseLeft, false);
    CHECK(s.step(4ms) == pressed({P::R1}));
    // The source is already up. Only the longer outgoing pulse remains.
    for (int i = 0; i < 10; ++i) {
        const auto frame = s.step(4ms);
        CHECK(frame == pressed({P::Left}));
    }
}

TEST(scenario_no_old_pulse_when_the_weapon_wheel_or_radio_categories_open) {
    // These two layers have no confirmed layout. Give the layered action
    // the same button as a real action outside it to expose a stale pulse.
    for (const bool weapon : {true, false}) {
        for (const Time tick : {1ms, 4ms, 8ms}) {
            for (int early = 0; early <= 60; ++early) {
                auto layout = candidate_layout();
                layout.at(C::Gameplay, Layer::WeaponWheel, A::WheelNextItem) = P::R2;
                layout.at(C::Vehicle, Layer::Radio, A::RadioCategory) = P::L2;
                layout.at(C::Vehicle, Layer::RadioCategories, A::CategoryDown) = P::R1;
                Scenario s(std::move(layout));
                if (!weapon) s.scene(C::Vehicle);
                s.key(weapon ? K::Tab : K::Q, true);
                if (!weapon) {
                    CHECK(s.step(230ms) == pressed({P::Left}));
                    CHECK(s.step(40ms) == pressed({P::Left}));
                }
                const auto opens = s.t + (weapon ? 220ms : 80ms);
                const auto action = weapon ? K::MouseLeft : K::Period;
                const auto down = opens - early * 1ms - 1us;
                bool seen_before = false;
                while (s.t < opens + 80ms) {
                    const auto due = [&](Time at) { return s.t < at && at <= s.t + tick; };
                    if (due(down)) s.hub.key(weapon ? 2 : 1, action, true, down);
                    if (due(down + 5ms) && down + 5ms < opens)
                        s.hub.key(weapon ? 2 : 1, action, false, down + 5ms);
                    if (!weapon && due(opens)) s.hub.key(2, K::MouseRight, true, opens);
                    if (due(down + 5ms) && down + 5ms >= opens)
                        s.hub.key(weapon ? 2 : 1, action, false, down + 5ms);
                    const auto frame = s.step(tick);
                    const auto layer = weapon ? Layer::WeaponWheel : Layer::RadioCategories;
                    const bool open = s.input.snapshot(s.t).layers[index(layer)];
                    CHECK(open == (s.t >= opens));
                    const bool active = frame.buttons[index(weapon ? P::R2 : P::R1)];
                    if (open) CHECK(!active);
                    else seen_before |= active;
                }
                if (early >= 10) CHECK(seen_before);
            }
        }
    }
}
