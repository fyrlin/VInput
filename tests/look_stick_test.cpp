// SPDX-License-Identifier: GPL-3.0-only
// The cases follow test_look_sender.py of gta6-mnk-mod, by PhialsBasement; the unpatched game
// follows its notes/input_pipeline.md. C++ version Copyright (C) 2026 fyrlin, 2026-12-25.
#include "kbm/mnk/look_stick.hpp"
#include "kbm/output.hpp"
#include "test.hpp"
#include <cmath>
#include <functional>
#include <numbers>
#include <vector>

using namespace kbm;
using namespace std::chrono_literals;

namespace {
constexpr double degrees = 180 / std::numbers::pi;

// Written from their description, not from our code: what the game does with two bytes.
struct TheGame {
    double deadzone = 0.01;
    Vec2 fastest{170 * 1.65, 108 * 1.65};
    bool aiming = false, unpatched = true;
    double speed = 0;
    Vec2 before;
    Vec2 turn(std::uint8_t bx, std::uint8_t by, double dt) {  // degrees, y up
        double x = std::clamp((bx - 127.5) / 127, -1., 1.), y = -std::clamp((by - 127.5) / 127, -1., 1.);
        const auto r = std::hypot(x, y);
        const auto t = r <= deadzone ? 0 : std::min(1., (r - deadzone) / (1 - deadzone));
        x *= t / r; y *= t / r;
        if (unpatched && t > 0) {
            const auto wx = std::abs(x) / t, wy = std::abs(y) / t;
            const auto c20 = std::cos(20 / degrees), c10 = std::cos(10 / degrees);
            if (wy > c20) x *= 1 - (wy - c20) / (1 - c20);
            if (wx > c10) y *= 1 - (wx - c10) / (1 - c10);
        }
        const auto m = std::min(1., std::hypot(x, y));
        auto curve = aiming ? 0.6 * std::pow(m, 1.25) : m <= 0.9 ? 0.7 * std::pow(m / 0.9, 2) : 0.7 + 0.05 * std::sqrt((m - 0.9) * 10);
        curve = std::min(curve, m);
        double sx = 1, sy = 1;
        if (!unpatched) speed = curve;
        else {
            const auto old = std::hypot(before.x, before.y);
            if (std::hypot(x - before.x, y - before.y) > 0.45 && m > 0 && old > 0 && (x * before.x + y * before.y) / (m * old) < -0.1) {
                sx = 1 - std::abs(x) / m; sy = 1 - std::abs(y) / m;
                speed *= std::min(sx, sy);
            }
            speed = speed < curve ? std::min(curve, speed + 8.4 * dt) : std::max(curve, speed - 9.0 * dt);
        }
        before = {x, y};
        return {speed * fastest.x * x * dt, speed * fastest.y * y * dt};
    }
};

struct Result {
    Vec2 mouse, camera;
    std::vector<double> each;  // heading per frame of the game
    double after = 0;          // seconds the camera went on after the mouse
    double worst = 0;          // most degrees the camera went the wrong way after a reversal
};
struct Run {
    StickAimSettings settings{};
    bool aiming = false, unpatched = true;
    double frame = 1. / 30;
    Time tick = 1ms;
    double offset = 0.4;  // of a frame, when the game first looks
};
// `speed`: degrees per second of mouse at a time, y up.
Result play(const Run& run, double length, const std::function<Vec2(double)>& speed) {
    mnk::LookStick stick;
    TheGame game;
    game.aiming = run.aiming;
    game.unpatched = run.unpatched;
    game.deadzone = run.settings.deadzone;
    if (run.aiming) game.fastest = {216 * 1.65, 138 * 1.65};
    Result out;
    const auto dt = static_cast<double>(run.tick.count()) / 1e6;
    double next = run.offset * run.frame;
    std::uint8_t x = 128, y = 128;
    stick.update({}, run.aiming, run.settings, 0us);
    const auto steps = std::lround((length + 0.6) / dt);
    for (long i = 1; i <= steps; ++i) {
        const auto t = static_cast<double>(i) * dt;
        for (; next < t; next += run.frame) {
            const auto v = game.turn(x, y, run.frame);
            out.camera.x += v.x; out.camera.y += v.y;
            out.each.push_back(v.x);
            if (v != Vec2{} && next > length) out.after = next - length;
        }
        const auto v = t <= length ? speed(t) : Vec2{};
        out.mouse.x += v.x * dt; out.mouse.y += v.y * dt;
        const auto s = stick.update({v.x * dt / degrees, v.y * dt / degrees}, run.aiming, run.settings, run.tick * i);
        x = stick_byte(s.x); y = stick_byte(-s.y);
        CHECK(std::abs(127.5 + 127.5 * s.x - x) < 1e-6 || s.x == 0);  // no second rounding
    }
    CHECK(stick.empty() && x == 128 && y == 128);
    return out;
}
double off(const Result& r) { return std::hypot(r.camera.x - r.mouse.x, r.camera.y - r.mouse.y) / std::hypot(r.mouse.x, r.mouse.y); }
StickAimSettings ideal() { StickAimSettings s; s.undo_snapping = false; s.speed_ramp = 0; return s; }
}  // namespace

TEST(look_stick_is_the_inverse_of_the_games_response) {
    for (const bool aiming : {false, true})
        for (const bool snapping : {false, true})
            for (const bool measured : {false, true})
                for (const double deadzone : {0., 0.01, 0.206}) {
                    StickAimSettings s;
                    s.deadzone = deadzone; s.undo_snapping = snapping; s.game_curve = measured;
                    const mnk::LookResponse r(s, aiming);
                    for (double size = 0.001; size <= 0.95; size += 0.037)
                        for (double angle = 0; angle < 6.28; angle += 0.0523) {
                            const Vec2 want{size * std::cos(angle), size * std::sin(angle)};
                            const auto stick = r.stick(want);
                            const auto got = r.turn(stick);
                            CHECK(std::hypot(stick.x, stick.y) <= 1 + 1e-9);
                            // Snapping makes a full turn impossible in a few directions.
                            if (size < 0.6 || !snapping) CHECK(std::hypot(got.x - want.x, got.y - want.y) < 1e-3 * size + 1e-6);
                        }
                    CHECK(r.stick({}) == Vec2{});
                }
}
TEST(camera_turns_as_far_as_the_mouse_at_30_40_and_60_frames) {
    for (const bool unpatched : {false, true})
        for (const bool aiming : {false, true})
            for (const double fps : {30., 40., 60.})
                for (const Time tick : {1ms, 4ms, 8ms})
                    for (const double speed : {3., 20., 90., 150.}) {
                        Run run{unpatched ? StickAimSettings{} : ideal(), aiming, unpatched, 1 / fps, tick};
                        run.settings.smoothing_ms = 1000 / fps;
                        const auto r = play(run, 1.5, [&](double) { return Vec2{speed, speed * 0.3}; });
                        // Slow movement rests on chance between two steps of the stick.
                        const auto limit = (speed < 10 ? 0.12 : 0.03) + (unpatched ? 0.03 : 0);
                        CHECK(off(r) < limit);
                    }
}
TEST(small_and_diagonal_movements_keep_their_direction) {
    for (const bool unpatched : {false, true})
        for (const double angle : {0., 3., 8., 15., 45., 70., 80., 87., 90., 135., 200., 330.}) {
            Run run{unpatched ? StickAimSettings{} : ideal(), false, unpatched};
            const auto r = play(run, 2, [&](double) { return Vec2{40 * std::cos(angle / degrees), 40 * std::sin(angle / degrees)}; });
            const auto turned = std::remainder(std::atan2(r.camera.y, r.camera.x) - std::atan2(r.mouse.y, r.mouse.x), 2 * std::numbers::pi);
            CHECK(std::abs(turned) * degrees < 2);
        }
}
TEST(steady_movement_gives_each_frame_the_same_turn) {
    const auto r = play({ideal(), false, false}, 1, [](double) { return Vec2{90, 0}; });
    for (std::size_t i = 3; i < 27; ++i) CHECK(std::abs(r.each[i] - 3) < 0.15);
}
TEST(flick_too_fast_for_the_stick_ends_soon_and_a_reversal_drops_it) {
    for (const double carry : {0., 100., 300.}) {
        Run run;
        run.settings.carry_ms = carry;
        const auto r = play(run, 0.1, [](double) { return Vec2{2000, 0}; });
        CHECK(r.camera.x > 0 && r.camera.x < r.mouse.x);
        CHECK(r.after < (carry + 2 * run.settings.smoothing_ms) / 1000 + 0.07);
    }
    Run run{ideal(), false, false};
    run.settings.carry_ms = 500;
    const auto r = play(run, 0.4, [](double t) { return Vec2{t < 0.2 ? 1500. : -100., 0}; });
    // One window after turning back no frame goes the old way any more.
    for (std::size_t i = 8; i < r.each.size(); ++i) CHECK(r.each[i] <= 0);
}
TEST(look_stick_starts_and_resumes_without_a_jump) {
    mnk::LookStick stick;
    const StickAimSettings s;
    CHECK(stick.update({}, false, s, 5s) == Vec2{} && stick.empty());
    // Movement after a break counts as one frame's, not as spread over the break.
    const auto v = stick.update({0.01, 0}, false, s, 10s);
    CHECK(v.x > 0.1 && std::abs(v.y) < 0.02);
    CHECK(stick.update({}, false, s, 20s) == Vec2{} && stick.empty());
}
TEST(old_profiles_get_the_stick_defaults_and_new_ones_round_trip) {
    const auto old = parse_config("version = 2\n");
    CHECK(old.ok() && old.config.stick_aim == StickAimSettings{});
    auto c = default_config();
    c.stick_aim.turn_speed = 300; c.stick_aim.game_curve = false; c.stick_aim.smoothing_ms = 16.7;
    const auto again = parse_config(serialize_config(c));
    CHECK(again.ok() && again.config.stick_aim == c.stick_aim);
    c.stick_aim.deadzone = 0.6;
    CHECK(!validate(c).empty());
}

TEST(camera_short_smoothing_preserves_steady_turn_at_8ms_pad_interval) {
    // All counts received since the last pad update represent 8 ms of motion,
    // even if the configured averaging window is shorter.
    for (const double window_ms : {33.4, 8.0, 4.0, 6.0}) {
        Run run;
        run.tick = 8ms;
        run.settings.smoothing_ms = window_ms;
        const auto result = play(run, 2.0, [](double) { return Vec2{60.0, 0.0}; });
        CHECK_NEAR(result.mouse.x, 120.0);
        // Allow for startup acceleration, sampling phase and 8-bit rounding.
        CHECK(off(result) < 0.05);
    }
}
