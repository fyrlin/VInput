// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Trigger pressure and sticks, from input to the controller. The tests of the ported parts are in
// truekeys_test.cpp.
#include "kbm/output.hpp"
#include "kbm/layouts.hpp"
#include "test.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
using namespace kbm;
using namespace std::chrono_literals;

namespace {
struct FakePad : PadSink {
    PadState last;
    bool send(const PadState& state, Time) override { last = state; return true; }
};
struct Rig {
    Input input;
    Time t{0};
    PadLayout layout;
    GameState game;
    FakePad pad;
    PadDriver pads{pad};
    explicit Rig(Context c, std::string minigame = {}, Config config = default_config()) : input(std::move(config)) {
        layout.at(Context::Vehicle, Action::Accelerate) = PadOutput::R2;
        layout.at(Context::Vehicle, Action::Brake) = PadOutput::L2;
        layout.at(Context::Vehicle, Action::Fire) = PadOutput::R2;
        layout.at(Context::Vehicle, Action::SteerRight) = PadOutput::LeftStickRight;
        layout.at(Context::Minigame, Action::MinigamePrimary) = PadOutput::R2;
        layout.at(Context::Minigame, Action::MinigameSecondary) = PadOutput::L2;
        layout.at(Context::Minigame, Action::MinigameRight) = PadOutput::RightStickRight;
        game.context = c;
        if (!minigame.empty()) game.minigame = minigame;
        input.key(Key::F12, true, tick()); input.key(Key::F12, false, tick());
        frame(); frame();
    }
    Time tick(Time by = 1ms) { return t += by; }
    void down(Key k) { input.key(k, true, tick()); }
    void up(Key k) { input.key(k, false, tick()); }
    void tap(Key k) { down(k); up(k); }
    PadState frame(Time by = 1ms) {
        tick(by);
        game.time = t;
        if (const auto m = layout.motion(*game.context, game.minigame.value_or("")); m.split_triggers) game.facts.split_triggers = true;
        apply_game_state(input, game, t);
        pads.update(input.snapshot(t), layout, game, t);
        return pad.last;
    }
};
}  // namespace

TEST(the_pressure_key_turns_the_mouse_into_a_trigger) {
    Rig r(Context::Vehicle);
    r.down(Key::W);
    CHECK(r.frame().r2 == 1);
    const auto aim = r.input.snapshot(r.tick()).aim;
    r.tap(Key::LAlt);  // a tap leaves it open
    CHECK(r.input.snapshot(r.tick()).pressure.open);
    r.input.mouse({7, 125}, r.tick());
    auto p = r.frame();
    CHECK_NEAR(p.r2, 0.75);
    CHECK(p.buttons[index(PadOutput::R2)] && r.input.snapshot(r.tick()).aim == aim);
    r.input.mouse({0, 5000}, r.tick());
    p = r.frame();
    CHECK(p.r2 == 0 && !p.buttons[index(PadOutput::R2)]);
    r.input.mouse({0, -250}, r.tick());
    r.tap(Key::LAlt);
    CHECK_NEAR(r.frame().r2, 0.5);  // closed: the level stays
    r.input.mouse({10, 0}, r.tick());
    CHECK(r.input.snapshot(r.tick()).aim.yaw > aim.yaw);
}
TEST(a_shot_and_the_brake_always_use_the_whole_trigger) {
    Rig r(Context::Vehicle);
    r.tap(Key::LAlt);
    r.input.mouse({0, 400}, r.tick());
    r.down(Key::W); r.down(Key::S);
    auto p = r.frame();
    CHECK(p.r2 < 0.3 && p.l2 == 1);
    r.down(Key::MouseLeft);
    CHECK(r.frame().r2 == 1);
}
TEST(pressure_returns_to_full_with_the_context_and_the_controller_but_not_with_focus) {
    const auto left = [](auto change) {
        Rig r(Context::Vehicle);
        r.tap(Key::LAlt);
        r.input.mouse({0, 250}, r.tick());
        change(r);
        const auto p = r.input.snapshot(r.tick()).pressure;
        CHECK(!p.open);
        return p.left;
    };
    CHECK(left([](Rig& r) { r.input.set_context(Context::Gameplay, r.tick()); r.input.set_context(Context::Vehicle, r.tick()); }) == 1);
    CHECK(left([](Rig& r) { r.input.controller_button(r.tick()); }) == 1);
    CHECK(left([](Rig& r) { r.input.focus_lost(r.tick()); r.input.focus_gained(r.tick()); }) == 0.5);
}
TEST(a_drill_reads_each_trigger_on_its_own) {
    Rig r(Context::Minigame, "safe_drill");
    r.down(Key::MouseLeft); r.down(Key::MouseRight);
    r.tap(Key::LAlt);
    CHECK(r.input.snapshot(r.tick()).pressure.split);
    for (int i = 0; i < 50; ++i) { r.input.mouse({0, -5}, r.tick(16ms)); r.frame(); }
    const auto p = r.frame();
    CHECK(std::abs(p.l2 - 0.5) < 0.02 && p.r2 == 0);
}
TEST(lifting_weights_lets_go_at_the_bottom_of_each_repetition) {
    Rig r(Context::Minigame, "gym");
    r.down(Key::MouseLeft); r.tap(Key::LAlt);
    int pauses = 0;
    bool was = true;
    for (int rep = 0; rep < 3; ++rep)
        for (const int dy : {20, -20})
            for (int i = 0; i < 20; ++i) {
                r.input.mouse({0, dy}, r.tick(16ms));
                const bool now = r.frame().r2 > 0;
                pauses += was && !now;
                was = now;
            }
    CHECK(pauses == 3);
}
TEST(slow_movement_pushes_the_stick_part_of_the_way) {
    Rig r(Context::Vehicle);
    r.down(Key::D);
    CHECK(r.frame().left.x == 1);
    r.down(Key::Grave);
    CHECK_NEAR(r.frame().left.x, 0.35);
    CHECK_NEAR(r.input.snapshot(r.tick()).steer, 0.35);
}
TEST(a_lockpick_stays_where_the_mouse_put_it) {
    Rig r(Context::Minigame, "lockpicking");
    r.input.mouse({100, 0}, r.tick());
    CHECK_NEAR(r.frame().right.x, 0.25);
    CHECK_NEAR(r.frame(1s > game_state_lifetime ? 100ms : 1ms).right.x, 0.25);
    r.input.mouse({0, -4000}, r.tick());
    const auto v = r.frame().right;
    CHECK(std::hypot(v.x, v.y) < 1 + 1e-12 && v.y > 0.99);
    r.game.minigame = "hotwire";
    r.frame();
    CHECK(r.frame().right == Vec2{});  // the next one starts in the middle
    r.down(Key::D);
    CHECK(r.frame().right.x == 1);  // keys go first
}
TEST(mouse_speed_pushes_the_stick_equally_at_any_frame_rate) {
    std::vector<double> totals;
    for (const int fps : {30, 60, 120, 240}) {
        StickSpeed stick;
        double total = 0;
        const double dt = 1. / fps;
        std::int64_t sent = 0;
        for (int i = 1; i <= fps * 2; ++i) {  // 300 counts in the first half second, then rest
            const auto due = std::min<std::int64_t>(300, std::llround(600 * i * dt));
            total += stick.update({due - sent, 0}, 400, Time{std::llround(1e6 * i * dt)}).x * dt;
            sent = due;
        }
        totals.push_back(total);
        CHECK(std::abs(total - 300. / 400 * 0.25) < 0.01);
    }
}
TEST(small_mouse_movement_is_saved_up) {
    StickSpeed stick;
    Time t{0};
    double total = 0;
    for (int i = 0; i < 60; ++i) {  // one count at a time, too little for a stick to notice
        const auto v = stick.update({1, 0}, 400, t += 16667us);
        CHECK(v.x == 0 || v.x >= StickSpeed::least);
        total += v.x / 60;
    }
    CHECK(std::abs(total - 60. / 400 * 0.25) <= StickSpeed::saved + 1e-4);
    StickSpeed still;
    still.update({1, 0}, 400, t += 1ms);
    for (int i = 0; i < 20; ++i) CHECK(still.update({}, 400, t += 16ms) == Vec2{});
    CHECK(still.update({}, 400, t) == Vec2{});  // no time passed
}
TEST(slow_mouse_movement_gives_the_same_at_any_frame_rate) {
    for (const std::int64_t counts : {1, 3, 7, 20, 60})
        for (const int every : {5, 40, 130, 160, 200, 700})
            for (const int fps : {20, 30, 60, 120, 250}) {
                StickSpeed stick;
                stick.update({}, 400, 0ms);
                double total = 0;
                std::int64_t made = 0;
                for (int i = 1; i <= 3 * fps; ++i) {
                    const Time t{1'000'000LL * i / fps};
                    const auto reports = std::min<std::int64_t>(t / 1ms, 2500) / every;
                    total += stick.update({(reports - made) * counts, 0}, 400, t).x / fps;
                    made = reports;
                }
                const auto wanted = static_cast<double>(made * counts) / 400 * 0.25;
                if (static_cast<double>(counts) / every < 1.6)  // faster than the stick can follow is cut on purpose
                    CHECK(std::abs(total - wanted) <= StickSpeed::saved + 1e-9);
            }
}
TEST(an_interruption_between_two_frames_stops_the_reel) {
    Rig r(Context::Minigame, "fishing");
    r.input.wheel(-1, r.tick());
    CHECK(r.frame(16ms).right != Vec2{});
    r.input.focus_lost(r.tick());
    r.input.focus_gained(r.tick());
    for (int i = 0; i < 8; ++i) CHECK(r.frame(16ms).right == Vec2{});
    r.input.wheel(-1, r.tick());  // a new notch counts
    CHECK(r.frame(16ms).right != Vec2{});
}
TEST(the_phone_never_steps_without_movement) {
    auto c = default_config();
    c.mouse.cursor_speed = 100;
    Input input(c);
    input.key(Key::F12, true, 0us); input.key(Key::F12, false, 1ms);
    input.set_context(Context::Phone, 2ms);
    input.mouse({0, -10}, 3ms);
    input.mouse({0, 1}, 4ms);
    const auto s = input.snapshot(200ms);
    CHECK(s.presses[index(Action::NavUp)] == 1 && s.presses[index(Action::NavDown)] == 1);
    CHECK(s.presses[index(Action::NavRight)] == 0 && s.presses[index(Action::NavLeft)] == 0);
}
TEST(the_wheel_reels_in_only_where_it_should) {
    Rig r(Context::Minigame, "fishing");
    r.input.wheel(-1, r.tick());
    Vec2 v;
    for (int i = 0; i < 8; ++i) v = r.frame(16ms).right;
    CHECK(std::abs(std::hypot(v.x, v.y) - 1) < 1e-9 && std::abs(v.y + 0.5) < 1e-3);
    for (int i = 0; i < 12; ++i) v = r.frame(16ms).right;
    CHECK(v == Vec2{});
    Rig other(Context::Minigame, "something_else");
    other.input.wheel(-1, other.tick());
    CHECK(other.frame(16ms).right == Vec2{});
}
TEST(dragging_the_map_moves_the_view_the_other_way) {
    Rig r(Context::Map);
    r.down(Key::MouseLeft);
    r.input.mouse({60, 0}, r.tick()); r.frame(16ms);
    r.input.mouse({60, 0}, r.tick());
    CHECK(r.frame(16ms).left.x < 0);
}
TEST(the_phone_moves_in_steps_and_leaves_the_camera_alone) {
    Input input;
    input.key(Key::F12, true, 0us); input.key(Key::F12, false, 1ms);
    input.set_context(Context::Phone, 2ms);
    input.mouse({0, 40}, 3ms);
    auto s = input.snapshot(4ms);
    CHECK(s.held[index(Action::NavDown)] && s.presses[index(Action::NavDown)] == 1 && s.aim == Angles{} && s.game_motion == MouseCounts{});
    input.mouse({0, 40}, 60ms);   // too soon: it waits for its turn, without anyone asking
    s = input.snapshot(200ms);
    CHECK(s.presses[index(Action::NavDown)] == 2 && s.pressed_at[index(Action::NavDown)] == 123ms && !s.held[index(Action::NavDown)]);
    input.key(Key::MouseLeft, true, 300ms);
    input.mouse({200, 0}, 301ms);
    CHECK(input.snapshot(302ms).presses[index(Action::NavRight)] == 0);  // choosing keeps the choice
}
TEST(an_open_weapon_wheel_gets_the_mouse_before_the_meter) {
    Rig r(Context::Vehicle);
    r.tap(Key::LAlt);
    r.input.open_radial(8, r.tick());
    r.input.mouse({0, 300}, r.tick());
    auto s = r.input.snapshot(r.tick());
    CHECK(s.radial.selected == 4 && s.pressure.left == 1 && s.pressure.open);
    r.input.close_radial(true, r.tick());
    r.input.mouse({0, 50}, r.tick());
    CHECK_NEAR(r.input.snapshot(r.tick()).pressure.left, 0.9);
}

TEST(review711_recentred_motion_remains_ignored_past_128_reports) {
    for (const int pairs : {63, 64}) {
        Rig r(Context::Minigame, "hotwire");
        r.layout = candidate_layout();
        r.frame(); r.frame();
        r.input.key(Key::MouseMiddle, true, r.tick(125us));
        r.input.mouse({220, 0}, r.tick(125us));
        r.input.key(Key::MouseMiddle, false, r.tick(125us));
        for (int i = 0; i < 2 * pairs; ++i) r.input.mouse({i % 2 ? -1 : 1, 0}, r.tick(125us));
        CHECK_NEAR(r.frame(1us).right.x, 0.0);
    }
}

TEST(review711_rim_reversal_survives_more_than_128_reports) {
    for (const int reports : {128, 130}) {
        Rig r(Context::Minigame, "hotwire");
        r.layout = candidate_layout();
        r.frame(); r.frame();
        r.input.mouse({400, 0}, r.tick());
        CHECK_NEAR(r.frame().right.x, 1.0);
        r.input.mouse({400, 0}, r.tick(125us));
        r.input.mouse({-200, 0}, r.tick(125us));
        for (int i = 2; i < reports; ++i) r.input.mouse({i % 2 ? -1 : 1, 0}, r.tick(125us));
        CHECK_NEAR(r.frame(1us).right.x, 0.5);
    }
}

TEST(more_movement_than_the_list_holds_starts_from_the_centre) {
    Rig r(Context::Minigame, "hotwire");
    r.layout = candidate_layout();
    r.frame(); r.frame();
    r.input.mouse({400, 0}, r.tick());
    CHECK_NEAR(r.frame().right.x, 1.0);
    for (std::size_t i = 0; i < recent_steps; ++i) r.input.mouse({i % 2 ? -1 : 1, 0}, r.tick(10us));
    CHECK_NEAR(r.frame(1us).right.x, 0.9975);  // all of it is known: 400 at the edge, one back
    r.input.mouse({4000, 0}, r.tick(10us));
    for (std::size_t i = 0; i < recent_steps; ++i) r.input.mouse({i % 2 ? -1 : 1, 0}, r.tick(10us));
    CHECK_NEAR(r.frame(1us).right.x, 0.0);     // the 4000 are not, so nothing is made up
    r.input.mouse({200, 0}, r.tick());
    CHECK_NEAR(r.frame().right.x, 0.5);
}

namespace {
struct ZoomRig : Rig {
    explicit ZoomRig(Config config = default_config()) : Rig(Context::Map, {}, std::move(config)) {
        layout = candidate_layout();
        frame();
    }
    void turn(double notches) { input.wheel(notches, tick()); }
};

double zoom_level(const PadState& p) {
    CHECK(p.l2 >= 0 && p.l2 <= 1 && p.r2 >= 0 && p.r2 <= 1);
    CHECK((p.l2 > 0) == p.buttons[index(PadOutput::L2)]);
    CHECK((p.r2 > 0) == p.buttons[index(PadOutput::R2)]);
    CHECK(p.l2 == 0 || p.r2 == 0);
    return p.r2 - p.l2;
}

Config zoom_keys() {
    auto c = default_config();
    c.edit(Context::Map, Action::ZoomIn) = {Key::WheelUp, Key::J};
    c.edit(Context::Map, Action::ZoomOut) = {Key::WheelDown, Key::K};
    return c;
}

void two_presses(Rig& r, PadOutput button) {
    bool down = false;
    int presses = 0;
    const int direction = button == PadOutput::R2 ? 1 : button == PadOutput::L2 ? -1 : 0;
    for (int i = 0; i < 32; ++i) {
        const auto p = r.frame(8ms);
        const bool now = p.buttons[index(button)];
        CHECK(zoom_level(p) == (now ? direction : 0));
        presses += now && !down;
        down = now;
    }
    CHECK(presses == 2 && !down);
}
}  // namespace

TEST(map_zoom_reverses_without_releasing_or_driving_both_triggers) {
    ZoomRig r;
    for (const int n : {1, 1, 1, -1, 1, -1, -1, 1}) {
        r.turn(n);
        CHECK(zoom_level(r.frame(8ms)) * n > 0);
    }
    for (int i = 0; i < 80; ++i) CHECK(zoom_level(r.frame(8ms)) >= 0);
    CHECK(zoom_level(r.pad.last) == 0);
}

TEST(map_zoom_key_tapped_across_one_frame_is_a_short_button_press) {
    for (const int sign : {1, -1}) {
        for (const bool during_pull : {false, true}) {
            ZoomRig r(zoom_keys());
            const auto key = sign > 0 ? Key::J : Key::K;
            if (during_pull) {
                r.turn(-3 * sign);
                CHECK(zoom_level(r.frame()) == -sign);
            }
            r.down(key);
            CHECK(zoom_level(r.frame()) == sign);
            const auto release = r.t + r.layout.shortest_press;
            r.up(key);
            CHECK(zoom_level(r.frame(release - r.t - 1ms)) == sign);
            CHECK(zoom_level(r.frame(1ms)) == 0);
            CHECK(zoom_level(r.frame(40ms)) == 0);
        }
    }
}

TEST(map_zoom_holding_a_key_takes_over_the_wheel_until_release) {
    for (const int sign : {1, -1}) {
        ZoomRig r(zoom_keys());
        const auto key = sign > 0 ? Key::J : Key::K;
        r.turn(-3 * sign);
        CHECK(zoom_level(r.frame()) * sign < 0);
        r.down(key);
        for (int i = 0; i < 90; ++i) {
            if (i % 7 == 0) r.turn(i % 2 ? sign : -sign);
            CHECK(zoom_level(r.frame(8ms)) == sign);
        }
        r.up(key);
        for (int i = 0; i < 12; ++i) CHECK(zoom_level(r.frame(8ms)) == 0);
        r.turn(-sign);
        CHECK(zoom_level(r.frame()) * sign < 0);
    }
}

TEST(map_zoom_clicks_the_two_sticks_individually_and_ignores_focus_mode) {
    ZoomRig r;
    for (const auto key : {Key::C, Key::V, Key::CapsLock}) {
        r.tap(key);
        const auto p = r.frame();
        CHECK(p.buttons[index(PadOutput::L3)] == (key == Key::C));
        CHECK(p.buttons[index(PadOutput::R3)] == (key == Key::V));
        CHECK(zoom_level(p) == 0);
        CHECK(r.frame(50ms).buttons.none());
    }
}

namespace {
// The previous frame's pressure lasts until the next report. Integrate the actual pad output,
// including the last nonzero frame, in equivalent seconds at full pressure.
double zoom_total(Time dt, int sign, int count, Time spacing) {
    ZoomRig r;
    int sent = 0;
    double total = 0, previous = 1;
    const auto last = (count - 1) * spacing;
    for (Time t{}; t <= last + 500ms; t += dt) {
        const auto due = spacing == 0ms ? count : std::min(count, 1 + static_cast<int>(t / spacing));
        if (due > sent) r.input.wheel(sign * (due - sent), r.t + dt);
        const auto level = sign * zoom_level(r.frame(dt));
        if (!level) {
            CHECK(sent == count);
            CHECK(zoom_level(r.frame(dt)) == 0);
            return total;
        }
        CHECK(level >= WheelPull::least && level <= 1);
        if (due == sent) CHECK(level <= previous);
        previous = level;
        total += level * std::chrono::duration<double>(dt).count();
        sent = due;
    }
    CHECK(false);  // still down half a second after the last notch
    return total;
}
}  // namespace

TEST(map_zoom_notches_add_up_to_the_cap_at_each_frame_rate) {
    for (const int sign : {1, -1}) {
        for (const auto dt : {4ms, 8ms, 16ms, 33ms}) {
            double previous = 0;
            for (const int count : {1, 2, 3, 10, 100}) {
                const auto total = zoom_total(dt, sign, count, 0ms);
                const auto target = std::min(count * WheelPull::notch, WheelPull::most);
                if (sign > 0 && count <= 3)
                    std::printf("frame %d ms, notches %d, equivalent full pull %.3f ms\n", int(dt.count()), count, total * 1000);
                // Only the very last frame, at the minimum level, can overshoot.
                CHECK(total >= target - 1e-9);
                CHECK(total - target <= WheelPull::least * std::chrono::duration<double>(dt).count() + 1e-9);
                if (count <= 3) CHECK(total > previous);
                else CHECK_NEAR(total, previous);
                previous = total;
            }
        }
    }
}

TEST(map_zoom_slow_and_fast_turns_make_one_continuous_pull) {
    for (const auto dt : {4ms, 8ms, 16ms, 33ms}) {
        for (const int sign : {1, -1}) {
            const auto slow = zoom_total(dt, sign, 12, 150ms);
            CHECK(std::abs(slow - 12 * WheelPull::notch) <= WheelPull::least * std::chrono::duration<double>(dt).count());
            const auto fast = zoom_total(dt, sign, 101, 8ms);
            // From the second notch until the last the trigger is full. The last report
            // may land one frame late, and the final minimum-pressure frame is rounded up.
            const auto frame = std::chrono::duration<double>(dt).count();
            CHECK(fast >= 0.8 + WheelPull::most - std::max(frame, 0.008));
            CHECK(fast <= 0.8 + WheelPull::most + (1 + WheelPull::least) * frame);
        }
    }
}

TEST(map_zoom_does_not_resume_after_a_half_second_frame_gap) {
    ZoomRig r;
    r.turn(8);
    CHECK(zoom_level(r.frame()) == 1);
    // The next state is fresh and still on the map, but the last wheel event is old.
    CHECK_NEAR(zoom_level(r.frame(501ms)), 0);
}

TEST(map_zoom_interruptions_end_the_pull_and_leave_no_remainder) {
    enum class Stop { Close, Focus, Unplug, Controller, Unknown, Stale, LostBetweenFrames };
    for (const auto stop : {Stop::Close, Stop::Focus, Stop::Unplug, Stop::Controller, Stop::Unknown, Stop::Stale, Stop::LostBetweenFrames}) {
        for (const int sign : {1, -1}) {
            ZoomRig r;
            r.turn(4 * sign);
            CHECK(zoom_level(r.frame()) == sign);
            switch (stop) {
                case Stop::Close: r.game.context = Context::Gameplay; break;
                case Stop::Focus: r.input.focus_lost(r.tick()); break;
                case Stop::Unplug: r.input.mouse_disconnected(r.tick()); break;
                case Stop::Controller: r.input.controller_button(r.tick()); break;
                case Stop::LostBetweenFrames: r.pads.game_lost(); break;
                case Stop::Unknown:
                case Stop::Stale: {
                    const auto t = r.tick(stop == Stop::Stale ? game_state_lifetime + 1ms : 1ms);
                    auto state = r.game;
                    if (stop == Stop::Unknown) state.context.reset();
                    apply_game_state(r.input, state, t);
                    CHECK(r.pads.update(r.input.snapshot(t), r.layout, state, t));
                    CHECK(zoom_level(r.pad.last) == 0);
                    break;
                }
            }
            CHECK(zoom_level(r.frame()) == 0);
            if (stop == Stop::Close) r.game.context = Context::Map;
            if (stop == Stop::Focus) r.input.focus_gained(r.tick());
            if (stop == Stop::Controller) r.tap(Key::F12);
            for (int i = 0; i < 10; ++i) CHECK(zoom_level(r.frame(8ms)) == 0);
            r.turn(sign);
            CHECK(zoom_level(r.frame()) * sign > 0);
        }
    }
}

TEST(map_zoom_unplugging_a_mouse_after_its_pull_does_not_stop_the_next_mouse) {
    constexpr DeviceSlot a = mouse_slot, b = 3;
    ZoomRig r;
    r.input.wheel(1, r.tick(), a);
    CHECK(zoom_level(r.frame()) > 0);
    for (int i = 0; i < 32; ++i) CHECK(zoom_level(r.frame(8ms)) >= 0);
    CHECK(zoom_level(r.pad.last) == 0);
    r.input.wheel(-3, r.tick(), b);
    CHECK(zoom_level(r.frame()) == -1);
    r.input.device_disconnected(a, r.tick());
    CHECK(zoom_level(r.frame(8ms)) == -1);
    r.input.device_disconnected(b, r.tick());
    CHECK(zoom_level(r.frame(8ms)) == 0);
}

TEST(map_zoom_rebinding_wheel_to_tabs_stops_zoom_and_keeps_each_press) {
    auto c = default_config();
    c.edit(Context::Map, Action::ZoomIn) = {Key::J};
    c.edit(Context::Map, Action::ZoomOut) = {Key::K};
    c.edit(Context::Map, Action::TabLeft) = {Key::WheelUp};
    c.edit(Context::Map, Action::TabRight) = {Key::WheelDown};
    ZoomRig r;
    r.turn(3);
    CHECK(zoom_level(r.frame()) == 1);
    r.input.set_config(c, r.tick());
    CHECK(zoom_level(r.frame()) == 0);
    for (const int sign : {1, -1}) {
        r.turn(2 * sign);
        two_presses(r, sign > 0 ? PadOutput::L1 : PadOutput::R1);
    }
}

TEST(map_zoom_leaves_scope_wheel_actions_alone) {
    for (const int sign : {1, -1}) {
        Rig r(Context::Gameplay);
        r.layout = candidate_layout();
        r.down(Key::MouseRight);
        const auto before = r.frame(40ms);
        CHECK(zoom_level(before) == -1);
        CHECK(r.input.snapshot(r.t).layers[index(Layer::Aim)]);
        r.input.wheel(2 * sign, r.tick());
        const auto s = r.input.snapshot(r.t);
        CHECK(s.presses[index(sign > 0 ? Action::ZoomIn : Action::ZoomOut)] == 2);
        // Scope zoom has no known button in this layout. Aiming alone still holds L2.
        for (int i = 0; i < 20; ++i) CHECK(r.frame(8ms) == before);
    }
}

TEST(map_zoom_leaves_weapon_wheel_and_radio_as_separate_button_presses) {
    for (const auto layer : {Layer::WeaponWheel, Layer::Radio}) {
        for (const int sign : {1, -1}) {
            Rig r(Context::Gameplay);
            r.layout = candidate_layout();
            const bool weapons = layer == Layer::WeaponWheel;
            if (weapons) r.game.facts.wheel_open = true;
            else r.game.facts.radio_open = true;
            r.frame();
            CHECK(r.input.snapshot(r.t).layers[index(layer)]);
            const auto button = weapons ? (sign > 0 ? PadOutput::L2 : PadOutput::R2)
                                        : (sign > 0 ? PadOutput::L1 : PadOutput::R1);
            r.input.wheel(2 * sign, r.tick());
            two_presses(r, button);
        }
    }
}

TEST(map_zoom_leaves_fishing_on_the_right_stick) {
    for (const int sign : {1, -1}) {
        ZoomRig r;
        r.turn(sign);
        CHECK(zoom_level(r.frame()) * sign > 0);
        r.game.context = Context::Minigame;
        r.game.minigame = "fishing";
        CHECK(r.frame() == PadState{});
        r.turn(sign);
        bool moved = false;
        for (int i = 0; i < 32; ++i) {
            const auto p = r.frame(16ms);
            CHECK(zoom_level(p) == 0);
            moved |= p.right != Vec2{};
        }
        CHECK(moved && r.pad.last.right == Vec2{});
    }
}

TEST(map_zoom_interruption_between_reports_cancels_the_remaining_pull) {
    for (const bool focus : {false, true}) {
        ZoomRig r;
        r.turn(3);
        CHECK(zoom_level(r.frame()) == 1);
        if (focus) {
            r.input.focus_lost(r.tick());
            r.input.focus_gained(r.tick());
        } else {
            r.input.controller_button(r.tick());
            r.tap(Key::F12);
        }
        CHECK(zoom_level(r.frame(8ms)) == 0);
        r.turn(-1);
        CHECK(zoom_level(r.frame()) < 0);
    }
}
