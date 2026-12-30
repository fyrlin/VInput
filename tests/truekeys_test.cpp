// SPDX-License-Identifier: GPL-3.0-only
// Ported to C++ from the tests of TrueKeys v0.6.2 (https://github.com/FiveNine/truekeys, commit
// 4393c80), crates/controls/src/meter.rs, fishing.rs and phone_navigation.rs, by FiveNine,
// MaximusStalsky and contributors. C++ version Copyright (C) 2026 fyrlin, 2026-12-23. The last
// tests are ours.
#include "kbm/truekeys/fishing_wheel.hpp"
#include "kbm/truekeys/phone_navigation.hpp"
#include "kbm/truekeys/pressure.hpp"
#include "test.hpp"
#include <numbers>
using namespace kbm;
using namespace kbm::truekeys;
using namespace std::chrono_literals;

namespace {
void drag(Split& s, double shared, int ticks, MouseCounts mouse) {
    for (int i = 0; i < ticks; ++i) s.step({true, false, {true, true}, mouse, shared, 500, 16ms});
}
}  // namespace

TEST(tk_sideways_splits_and_each_way_sets_its_trigger) {
    Split s;
    drag(s, 0.3, 20, {10, 1});
    CHECK(s.levels() && (*s.levels())[0] == 0.3);
    const auto right = (*s.levels())[1];
    CHECK(std::abs(right - (0.3 + 120. / 500)) < 0.03);
    drag(s, 0.3, 10, {0, 0});
    for (int i = 0; i < 100; ++i) drag(s, 0.3, 1, {i % 10 == 5 ? 1 : 0, -1});
    CHECK(std::abs((*s.levels())[0] - 0.5) < 0.01 && std::abs((*s.levels())[1] - right) < 0.005);
    drag(s, 0.3, 10, {0, 0}); drag(s, 0.3, 100, {0, -20}); drag(s, 0.3, 10, {0, 0}); drag(s, 0.3, 100, {-20, 0});
    CHECK((*s.levels())[0] == 1 && (*s.levels())[1] == 0);
}
TEST(tk_gym_reps_stay_joined) {
    Split s;
    for (const auto m : {MouseCounts{3, 12}, {-4, -14}, {1, 3}, {-1, -3}, {8, 25}, {-9, -22}, {0, 1}, {0, -1}}) {
        drag(s, 1, 40, m); drag(s, 1, 5, {1, 0});
        CHECK(!s.levels());
    }
    for (int i = 0; i < 60; ++i) drag(s, 1, 3, {i % 2 ? -8 : 8, 0});
    CHECK(!s.levels());
    for (const auto held : {std::array{true, false}, {false, true}, {false, false}})
        for (int i = 0; i < 50; ++i) { s.step({true, false, held, {30, 0}, 1, 500, 16ms}); CHECK(!s.levels()); }
}
TEST(tk_split_ends_closed_and_let_go) {
    Split s;
    drag(s, 0.5, 20, {10, 0});
    const auto levels = s.levels();
    CHECK(levels);
    s.step({false, false, {true, true}, {50, 50}, 0.5, 500, 16ms});
    s.step({true, false, {false, false}, {0, 0}, 0.5, 500, 16ms});
    s.step({false, false, {false, true}, {0, 0}, 0.5, 500, 16ms});
    CHECK(s.levels() == levels);
    s.step({false, false, {false, false}, {0, 0}, 0.5, 500, 16ms});
    CHECK(!s.levels());
}
TEST(tk_the_drill_splits_the_open_meter) {
    Split s;
    s.step({false, true, {true, true}, {}, 1, 500, 16ms});
    CHECK(!s.levels());
    s.step({true, true, {false, false}, {}, 1, 500, 16ms});
    CHECK((s.levels() == std::array{0., 0.}));
    for (int i = 0; i < 50; ++i) s.step({true, true, {true, true}, {0, -5}, 1, 500, 16ms});
    CHECK(std::abs((*s.levels())[0] - 0.5) < 0.01 && (*s.levels())[1] == 0);
    s.step({false, true, {true, true}, {9, 9}, 1, 500, 16ms});
    s.step({true, true, {false, false}, {}, 1, 500, 16ms});
    s.step({true, false, {true, false}, {}, 1, 500, 16ms});
    CHECK(s.levels());
    s.step({true, false, {false, false}, {}, 1, 500, 16ms});
    CHECK(!s.levels());
    s.step({true, true, {false, false}, {}, 0.3, 500, 16ms});
    CHECK((s.levels() == std::array{0., 0.}));
}
TEST(tk_tap_latches_hold_does_not) {
    Toggle t;
    CHECK(t.step(true, true, 0ms, 0) && t.step(false, true, 100ms, 0) && t.step(false, true, 5000ms, 0));
    CHECK(t.step(true, true, 6000ms, 0) && !t.step(false, true, 6100ms, 0));
    CHECK(t.step(true, true, 7000ms, 0) && t.step(true, true, 7600ms, 0) && !t.step(false, true, 7700ms, 0));
    CHECK(t.step(true, true, 8000ms, 0) && t.step(true, true, 8100ms, 200) && !t.step(false, true, 8200ms, 0));
    t.step(true, true, 9000ms, 0);
    CHECK(t.step(false, true, 9100ms, 0));
    t.step(true, true, 9500ms, 0);
    CHECK(!t.step(false, true, 10500ms, 0));
    t.step(true, true, 11000ms, 0); t.step(false, true, 11100ms, 0);
    CHECK(!t.step(false, false, 11200ms, 0) && !t.step(false, true, 11300ms, 0));
}
TEST(tk_a_rep_turn_lets_go_briefly) {
    Time t{0};
    const auto step = [&](Repress& r, double level) { return r.step(level, t += 16ms); };
    Repress r;
    for (int i = 0; i <= 47; ++i) CHECK(!step(r, 1 - i * 0.02));
    CHECK(!step(r, 0.08) && step(r, 0.11) && step(r, 0.14));
    for (int i = 0; i < 10; ++i) step(r, 0.2);
    CHECK(!step(r, 0.3));
    Repress wobble;
    for (const double l : {0.95, 0.9, 0.92, 0.88, 0.93, 0.9}) CHECK(!step(wobble, l));
}
TEST(tk_one_notch_uses_the_selected_angle_and_direction) {
    for (const bool faster : {false, true})
        for (const int notch : {1, -1}) {
            FishingWheel wheel;
            auto v = *wheel.update(0ms, notch, faster);
            CHECK(v.x > 0.8 && v.y * notch > 0);  // our y points up
            for (auto t = 16ms; t <= 128ms; t += 16ms) {
                v = *wheel.update(t, 0, faster);
                CHECK(std::abs(v.x * v.x + v.y * v.y - 1) < 1e-9);
            }
            CHECK(std::abs(v.x - (faster ? 0 : std::sqrt(0.75))) < 1e-9 && std::abs(v.y - (faster ? 1 : 0.5) * notch) < 1e-9);
        }
}
TEST(tk_the_axes_return_to_neutral_and_the_angle_is_retained) {
    FishingWheel wheel;
    CHECK(!wheel.update(0ms, 0, true));
    wheel.update(16ms, 1, true);
    for (auto t = 32ms; t <= 144ms; t += 16ms) wheel.update(t, 0, true);
    CHECK(!wheel.update(400ms, 0, true));
    const auto v = *wheel.update(416ms, 1, true);
    CHECK(v.x < 0 && v.y > 0);
}
TEST(tk_fast_scrolling_does_not_queue_more_than_half_a_turn) {
    FishingWheel wheel;
    wheel.update(0ms, 1000000, true);
    Vec2 v;
    for (auto t = 16ms; t <= 224ms; t += 16ms) v = *wheel.update(t, 0, true);
    CHECK(std::abs(v.x + 1) < 1e-9 && wheel.update(240ms, 0, true)->x == v.x);
}
TEST(tk_phone_motion_accumulates_and_gives_one_step) {
    using Step = PhoneNavigation::Step;
    PhoneNavigation nav;
    CHECK(!nav.update(0ms, {10, 0}, 1) && nav.update(16ms, {26, 0}, 1) == Step::Right);
    CHECK(!nav.update(70ms, {}, 1) && !nav.update(150ms, {}, 1) && nav.update(151ms, {-10, -70}, 1) == Step::Up);
    PhoneNavigation slow;
    for (const auto t : {0ms, 16ms, 32ms}) CHECK(!slow.update(t, {36, 0}, 0.33));
    CHECK(slow.update(48ms, {1, 0}, 0.33) == Step::Right);
}
TEST(tk_choosing_keeps_the_current_phone_selection) {
    PhoneNavigation nav;
    CHECK(nav.update(100ms, {0, 36}, 1) == PhoneNavigation::Step::Down);
    nav.update(115ms, {500, -500}, 1);
    nav.clear();
    CHECK(!nav.due(1) && !nav.update(250ms, {}, 1) && !nav.update(260ms, {20, 0}, 1) && !nav.update(500ms, {20, 0}, 1));
}

// ---- Ours -----------------------------------------------------------------------

TEST(reeling_takes_as_long_at_any_frame_rate) {
    for (const auto frame : {50ms, 33ms, 16ms, 8ms, 4ms}) {
        FishingWheel wheel;
        wheel.update(0ms, 0, true);
        double turned = 0, last = 0;
        Time done{0};
        for (Time t = frame; t <= 400ms; t += frame) {
            const auto v = wheel.update(t, t == Time(frame) ? -2 : 0, true);
            if (!v) break;
            auto angle = std::atan2(-v->y, v->x);
            const auto step = std::remainder(angle - last, 2 * std::numbers::pi);
            turned += step;
            if (step > 1e-9) done = t;
            last = angle;
        }
        CHECK(std::abs(turned - std::numbers::pi) < 1e-9 && done <= 200ms + Time(frame));  // two notches, half a turn
    }
}
TEST(ported_parts_survive_time_running_backwards) {
    FishingWheel wheel;
    wheel.update(100ms, 1, false);
    CHECK(wheel.update(50ms, 1, false));
    PhoneNavigation nav;
    nav.update(100ms, {40, 0}, 1);
    CHECK(!nav.update(50ms, {40, 0}, 1));
    Toggle t;
    t.step(true, true, 100ms, 0);
    CHECK(t.step(false, true, 50ms, 0));
    Split s;
    s.step({true, true, {}, {}, 1, 500, -5ms});
    CHECK(s.levels());
}
