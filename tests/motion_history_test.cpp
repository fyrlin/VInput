// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Hotwire right stick, including bursts caused by a delayed controller update.
#include "kbm/devices.hpp"
#include "kbm/layouts.hpp"
#include "kbm/output.hpp"
#include "test.hpp"
#include <cmath>
#include <random>

using namespace kbm;
using namespace std::chrono_literals;

namespace {
struct Pad : PadSink {
    Vec2 right;
    bool send(const PadState& state, Time) override { right = state.right; return true; }
};

struct Hotwire {
    Input input;
    DeviceHub hub{input};
    GameState game;
    PadLayout layout = candidate_layout();
    Pad pad;
    PadDriver driver{pad};
    Time now{1s};

    Hotwire() {
        game.context = Context::Minigame;
        game.minigame = "hotwire";
        hub.connect(1);
        hub.connect(2);
        input.key(Key::F12, true, now);
        input.key(Key::F12, false, now);
        frame();
        frame();
    }
    void move(int mouse, int x, int y = 0) { hub.mouse(mouse, {x, y}, now += 125us); }
    void centre(bool held) { hub.key(1, Key::MouseMiddle, held, now += 125us); }
    void frame() {
        game.time = now += 1us;
        apply_game_state(input, game, now);
        CHECK(driver.update(input.snapshot(now), layout, game, now));
    }
    void expect(double x, double y = 0) {
        frame();
        CHECK_NEAR(pad.right.x, x);
        CHECK_NEAR(pad.right.y, y);
        const auto held = driver.held_stick();
        CHECK(held && *held == pad.right);
    }
};
}  // namespace

TEST(motion_history_preserves_clamping_at_eight_khz) {
    CHECK(recent_steps >= 800);  // 100 ms of motion at 8 kHz
    Hotwire r;
    std::mt19937 random(712);
    double x = 0, y = 0;
    for (int burst = 0; burst < 64; ++burst) {
        const auto count = burst % 2 ? 800u : 1u + random() % 800;
        for (unsigned i = 0; i < count; ++i) {
            const int dx = static_cast<int>(random() % 601) - 300;
            const int dy = static_cast<int>(random() % 601) - 300;
            r.move(1 + static_cast<int>(random() % 2), dx, dy);
            // Integrate in counts, clipping at the rim after every movement.
            x += dx;
            y -= dy;
            if (const auto radius = std::hypot(x, y); radius > 400) {
                x *= 400 / radius;
                y *= 400 / radius;
            }
        }
        r.expect(x / 400, y / 400);
    }
}

TEST(motion_history_overflow_keeps_only_the_ordered_tail) {
    for (const auto extra : {0u, 1u, 7u}) {
        Hotwire r;
        r.move(1, 200);
        r.expect(0.5);
        for (unsigned i = 0; i < extra; ++i) r.move(1, 80);
        // The entire retained list belongs to mouse 2. A discarded prefix
        // changes neither the position nor whose unplug cancels the result.
        for (std::size_t i = 0; i < recent_steps; ++i) r.move(2, i % 2 ? -1 : 1);
        const auto tail = recent_steps % 2 ? 1. / 400 : 0.;
        r.expect((extra ? 0. : 0.5) + tail);
        r.hub.disconnect(1, r.now);
        r.expect(extra ? tail : 0.);
    }
}

TEST(motion_history_overflow_forgets_the_old_mouse_but_remembers_a_reversal) {
    Hotwire r;
    r.move(1, -200);
    r.expect(-0.5);
    r.move(1, -800);  // this step falls off the list
    r.move(2, 800);
    r.move(2, -800);  // zero net motion, ending at the left rim
    for (std::size_t i = 2; i < recent_steps; ++i) r.move(2, i % 2 ? -1 : 1);
    const auto x = recent_steps % 2 ? -1. + 1. / 400 : -1.;
    r.expect(x);
    r.hub.disconnect(1, r.now);
    r.expect(x);
    r.hub.disconnect(2, r.now);
    r.expect(0);
}

TEST(motion_history_recentres_even_as_the_list_rolls_over) {
    for (const auto tail : {recent_steps - 1, recent_steps, recent_steps + 1}) {
        Hotwire r;
        r.move(1, 400);
        r.expect(1);
        r.centre(true);
        r.move(2, -220);
        r.centre(false);
        for (std::size_t i = 1; i < tail; ++i) r.move(2, i % 2 ? 1 : -1);
        r.move(2, 120);
        const auto x = 0.3 + (tail % 2 ? 0. : 1. / 400) - (tail > recent_steps ? 1. / 400 : 0.);
        r.expect(x);
        r.hub.disconnect(1, r.now);
        r.expect(x);
        r.hub.disconnect(2, r.now);
        r.expect(0);
    }
}

TEST(motion_history_unplug_before_read_keeps_the_other_mouse_only) {
    for (const auto count : {recent_steps, recent_steps + 1}) {
        Hotwire r;
        for (std::size_t i = 1; i < count; ++i) r.move(1, 10);
        r.move(2, -120, 160);
        r.hub.disconnect(1, r.now);
        r.expect(-0.3, -0.4);
        r.hub.connect(1);
        r.hub.disconnect(1, r.now);
        r.expect(-0.3, -0.4);
        r.hub.disconnect(2, r.now);
        r.expect(0);
    }
}
