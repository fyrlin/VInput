// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Hotwiring through the play loop. Feed real report formats and inspect the
// bytes sent to the simulated controller as well as the separate live view.
#include "../src/json.hpp"
#include "pad_test.hpp"
#include "simulated_bus.hpp"
#include "simulated_hid.hpp"
#include "test.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

using namespace kbm;
using namespace kbm::diag;
using namespace std::chrono_literals;

namespace {
using Hid = console::SimulatedHid;
using Byte = std::uint8_t;
constexpr Byte f1 = 0x3a, f2 = 0x3b, f3 = 0x3c, f4 = 0x3d, f10 = 0x43;
constexpr Byte w = 0x1a, a = 0x04, s = 0x16, d = 0x07, middle = 4;
constexpr Time tick = 8ms;

struct Rig {
    SimulatedBus bus;
    SimulatedDevice& keyboard = bus.devices["keyboard"];
    SimulatedDevice& mouse = bus.devices["mouse"];
    console::HidPad pad{Hid::call, Hid::clock};
    Json live, context, end;
    std::unique_ptr<PadTest> test;

    explicit Rig(Config config = default_config(), Time limit = 600s) {
        Hid::reset();
        Hid::now = 1s;
        keyboard = simulated_keyboard();
        mouse = device_from_fixture(KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
        PadTestOptions opt;
        opt.mode = PadTestOptions::Mode::Play;
        opt.limit = limit;
        opt.config = std::move(config);
        const auto record = [this](const std::string& line) {
            auto obj = parse_json(line);
            CHECK(obj && obj->find("type"));
            const auto& type = obj->find("type")->text;
            if (type == "pad_context") context = std::move(*obj);
            else if (type == "pad_live") live = std::move(*obj);
            else if (type == "pad_end") end = std::move(*obj);
            return true;
        };
        opt.live = record;
        test = std::make_unique<PadTest>(pad, bus, opt, record, [](Time dt) { return Hid::now += dt; });
        test->start(Hid::now);
        run(8);
        CHECK(Hid::neutral() && keyboard.initialised && mouse.initialised);
    }
    ~Rig() { test->stop("done", Hid::now); }
    void keys(Byte first = 0, Byte second = 0, Byte third = 0) {
        keyboard.waiting[0x81].push_back({0, 0, first, second, third, 0, 0, 0});
    }
    void move(int x, int y, Byte buttons = 0) {
        const auto high = [](int v) { return static_cast<Byte>(static_cast<std::uint16_t>(v) >> 8); };
        mouse.waiting[0x81].push_back({buttons, 0, 0, 0, Byte(x), high(x), Byte(y), high(y)});
    }
    void run(int frames = 1) {
        for (int i = 0; i < frames; ++i) CHECK(test->step(Hid::now += tick));
    }
    void choose(Byte mode = f4) {
        keys(mode);
        run();
        keys();
        run(8);
        CHECK(Hid::neutral());
    }
    void neutral(int frames) {
        for (int i = 0; i < frames; ++i) {
            run();
            CHECK(Hid::neutral());
        }
    }
};

void sticks(int lx, int ly, int rx, int ry) {
    const auto& p = Hid::report;
    CHECK(!p.buttons && !p.l2 && !p.r2);
    CHECK(p.left_x == lx && p.left_y == ly);
    CHECK(p.right_x == rx && p.right_y == ry);
}

void pair_is(const Json& obj, const char* field, double x, double y) {
    const auto* v = obj.find(field);
    CHECK(v && v->is(Json::Type::Array) && v->items.size() == 2);
    CHECK(v->items[0].is(Json::Type::Number) && v->items[1].is(Json::Type::Number));
    CHECK_NEAR(v->items[0].number, x);
    CHECK_NEAR(v->items[1].number, y);
}
}  // namespace

TEST(minigame_manual_switch_stays_blocked_across_a_failed_report) {
    for (int delay : {0, 1, 5}) {
        Rig r;
        r.choose(f2);
        r.keys(w);
        r.move(0, 0, 1);
        r.run(8);
        CHECK(Hid::report.left_y == 0 && Hid::report.r2 == 255);
        r.keys(w, f3);
        r.neutral(delay);
        Hid::refuse_insert = EIO;
        r.run();
        Hid::refuse_insert = 0;
        r.keys(w);
        r.neutral(12);
        r.keys();
        r.move(0, 0);
        r.neutral(8);
        r.keys(w);
        r.run();
        CHECK(Hid::report.r2 == 255 && Hid::report.buttons == 0x200);
    }
}

TEST(minigame_both_sticks_persist_without_camera_turns) {
    Rig r;
    r.choose();
    for (const auto* record : {&r.context, &r.live}) {
        CHECK(record->find("context") && record->find("context")->text == "minigame");
        CHECK(record->find("minigame") && record->find("minigame")->text == "hotwire");
    }
    pair_is(r.live, "aim_held", 0, 0);
    r.keys(w, d);
    r.move(120, -160);
    for (int i = 0; i < 250; ++i) {
        r.run();
        sticks(218, 37, 166, 77);
    }
    pair_is(r.live, "aim_held", .3, .4);
    pair_is(r.live, "turned", 0, 0);
    r.keys();
    r.run();
    sticks(128, 128, 166, 77);
    r.keys(a, s);
    r.run(8);
    sticks(37, 218, 166, 77);
    r.keys();
    r.run();
    r.choose(f2);
    CHECK(r.live.find("minigame") && r.live.find("minigame")->is(Json::Type::String) && r.live.find("minigame")->text.empty());
    CHECK(!r.live.find("aim_held"));
    r.choose();
    pair_is(r.live, "aim_held", 0, 0);
}

TEST(minigame_circle_clamps_without_windup_and_recentres_until_released) {
    Rig r;
    r.choose();
    for (int i = 0; i < 16; ++i) {
        r.move(3000, 4000);
        r.run();
        sticks(128, 128, 204, 230);
    }
    pair_is(r.live, "aim_held", .6, -.8);
    r.move(-120, -160);
    r.run();
    sticks(128, 128, 166, 179);
    r.move(20, 40, middle);
    r.neutral(1);
    for (int i = 0; i < 12; ++i) {
        r.move(-100, 200, middle);
        r.neutral(1);
    }
    pair_is(r.live, "aim_held", 0, 0);
    r.move(0, 0);
    r.neutral(1);
    r.move(-400, 0);
    r.run();
    sticks(128, 128, 0, 128);
    // Even if pressed and released between two controller reports.
    r.move(0, 0, middle);
    CHECK(r.test->step(Hid::now += 1ms));
    r.move(0, 0);
    CHECK(r.test->step(Hid::now += 7ms));
    CHECK(Hid::neutral());
}

TEST(minigame_every_order_of_f1_to_f4_requires_fresh_presses) {
    std::array<Byte, 4> order{f1, f2, f3, f4};
    constexpr std::array names{"menu", "gameplay", "vehicle", "minigame"};
    struct Held { Byte first, second, buttons; };
    constexpr Held combinations[]{{w, d, 3}, {a, s, 2}, {w, 0x14, 1}, {0x2b, 0x52, middle}};  // Q, Tab, Up
    do {
        for (auto [first, second, buttons] : combinations) {
            Rig r;
            r.choose(order.front());
            for (std::size_t i = 1; i < order.size(); ++i) {
                r.keys(first, second);
                r.move(120, -160, buttons);
                r.run(40);  // include long-press actions
                r.keys(first, second, order[i]);
                r.move(-80, 120, buttons);  // motion in the outgoing context must not leak
                r.neutral(1);
                r.keys(first, second);
                r.neutral(40);
                CHECK(r.live.find("context") && r.live.find("context")->text == names[order[i] - f1]);
                if (order[i] == f4) pair_is(r.live, "aim_held", 0, 0);
                else CHECK(!r.live.find("aim_held"));
                r.keys();
                r.move(0, 0);
                r.neutral(8);
            }
        }
    } while (std::next_permutation(order.begin(), order.end()));
}

TEST(minigame_unplugging_one_device_releases_only_its_stick) {
    for (bool unplug_mouse : {false, true}) {
        Rig r;
        r.choose();
        r.keys(w);
        r.move(0, 400);
        r.run();
        sticks(128, 0, 128, 255);
        auto& gone = unplug_mouse ? r.mouse : r.keyboard;
        gone.plugged = false;
        r.run();
        CHECK(!gone.initialised);
        sticks(128, unplug_mouse ? 0 : 128, 128, unplug_mouse ? 128 : 255);
        gone.plugged = true;
        for (auto& driver : gone.drivers) driver.second = true;
        for (int i = 0; i < 140; ++i) {
            r.run();
            sticks(128, unplug_mouse ? 0 : 128, 128, unplug_mouse ? 128 : 255);
        }
        CHECK(gone.initialised);
        pair_is(r.live, "aim_held", 0, unplug_mouse ? 0 : -1);
        if (unplug_mouse) r.move(0, 400);
        else {
            r.keys(w);  // in the first report: perhaps held since before
            r.run();
            sticks(128, 128, 128, 255);
            r.keys();
            r.run();
            r.keys(w);
        }
        r.run();
        sticks(128, 0, 128, 255);
    }
}

TEST(minigame_f10_and_end_release_both_sticks_before_removal) {
    for (bool stop : {true, false}) {
        Rig r(default_config(), 1s);
        r.choose();
        r.keys(w);
        r.move(400, 0);
        r.run(8);
        sticks(128, 0, 255, 128);
        if (stop) {
            r.keys(w, f10);
            CHECK(!r.test->step(Hid::now += 1ms));
        } else {
            while (Hid::now < 2s && r.test->step(Hid::now += tick)) sticks(128, 0, 255, 128);
        }
        CHECK(Hid::removed == 1 && Hid::handle < 0 && Hid::removed_neutral);
        CHECK(r.keyboard.given_back == 1 && r.mouse.given_back == 1);
        CHECK(r.end.find("reason") && r.end.find("reason")->text == (stop ? "f10" : "usb_ended"));
    }
}

TEST(minigame_stick_counts_and_sensitivity_limits) {
    auto config = default_config();
    auto& analog = config.analog;
    for (int counts : {49, 10001}) {
        analog.stick_counts = counts;
        CHECK(has_errors(validate(config)));
    }
    analog.stick_counts = 50;
    for (double sensitivity : {.049, 20.001}) {
        analog.stick_sensitivity = sensitivity;
        CHECK(has_errors(validate(config)));
    }
    analog.stick_sensitivity = 20;
    CHECK(!has_errors(validate(config)));
    {
        Rig r(config);
        r.choose();
        r.move(2, 0);  // 2.5 counts to the edge
        r.run();
        sticks(128, 128, 230, 128);
        r.move(1, 0);
        r.run();
        sticks(128, 128, 255, 128);
        r.move(-1, 0);
        r.run();
        sticks(128, 128, 204, 128);
    }
    analog.stick_counts = 10000;
    analog.stick_sensitivity = .05;
    CHECK(!has_errors(validate(config)));
    Rig r(config);
    r.choose();
    for (int i = 1; i <= 8; ++i) {
        r.move(0, -25000);  // 200000 counts to the edge
        r.run();
        sticks(128, 128, 128, static_cast<int>(std::lround(127.5 * (1 - i / 8.0))));
    }
}

TEST(minigame_game_reads_the_last_eight_ms_report_at_30_40_and_60_hz) {
    Rig r;
    r.choose();
    std::array<console::HidReport, 125> reports;
    const auto sent = Hid::inserted;
    for (std::size_t i = 0; i < reports.size(); ++i) {
        if (i == 0) { r.keys(a); r.move(100, 0); }
        if (i == 50) { r.keys(); r.move(0, -200); }
        if (i == 100) r.move(0, 0, middle);
        r.run();
        reports[i] = Hid::report;
    }
    CHECK(Hid::inserted - sent == 125);
    // One second, starting with the first report. Vary the phase of the
    // simulated game's first read against the controller's clock.
    for (int hz : {30, 40, 60}) {
        for (int offset = 0; offset < 1'000'000 / hz; offset += 1000) {
            for (int i = 0; i < hz; ++i) {
                const auto us = offset + i * 1'000'000 / hz;
                const auto& p = reports.at(static_cast<std::size_t>(us / 8000));
                CHECK(!p.buttons && !p.l2 && !p.r2);
                CHECK(p.left_x == (us < 400000 ? 0 : 128) && p.left_y == 128);
                CHECK(p.right_x == (us < 800000 ? 159 : 128));
                CHECK(p.right_y == (us >= 400000 && us < 800000 ? 64 : 128));
            }
        }
    }
}

TEST(minigame_first_input_can_be_a_manual_switch_with_w_already_down) {
    for (Byte mode : {f2, f3, f4}) {
        Rig r;
        r.keys(w, mode);
        r.neutral(1);
        r.keys(w);
        r.neutral(12);
        r.keys();
        r.neutral(1);
        r.keys(w);
        r.run();
        if (mode == f3) CHECK(Hid::report.r2 == 255);
        else sticks(128, 0, 128, 128);
    }
}

TEST(minigame_slow_movement_also_needs_a_fresh_press) {
    constexpr Byte grave = 0x35;
    Rig r;
    r.choose(f2);
    r.keys(grave);
    r.run(8);
    r.keys(grave, f4);
    r.neutral(8);
    r.keys(grave, w);
    r.run(8);
    sticks(128, 0, 128, 128);
    r.keys(w);
    r.run();
    r.keys(grave, w);
    r.run();
    CHECK(Hid::report.left_y > 0 && Hid::report.left_y < 128);
}

TEST(minigame_held_pressure_does_not_consume_motion_after_a_switch) {
    for (Byte mode : {f3, f4}) {
        Rig r;
        r.choose(mode == f4 ? f3 : f4);
        const auto alt = [&](Byte key) { r.keyboard.waiting[0x81].push_back({4, 0, key, 0, 0, 0, 0, 0}); };
        alt(0);
        r.run(40);
        alt(mode);
        r.neutral(8);
        alt(w);
        r.move(0, 400);
        r.run(8);
        if (mode == f4) sticks(128, 0, 128, 255);
        else CHECK(Hid::report.r2 == 255);
    }
}

TEST(minigame_manual_switch_closes_layers_even_with_custom_press_bindings) {
    auto config = default_config();
    for (auto context : {Context::Gameplay, Context::Vehicle}) {
        auto& row = config.bindings[index(context)];
        row[index(Action::Inventory)] = {Key::F7};
        row[index(Action::RadioMenu)] = {Key::F8};
        row[index(Action::Aim)] = {Key::MouseRight};
    }
    CHECK(!has_errors(validate(config)));
    for (Byte mode : {f2, f3}) {
        for (Byte key : {Byte{0x40}, Byte{0x41}, Byte{0}}) {
            Rig r(config);
            r.choose(mode == f3 ? f2 : f3);
            r.keys(key);
            if (!key) r.move(0, 0, 2);
            r.run(40);
            r.keys(mode, key);
            r.neutral(1);
            r.keys(key);
            r.neutral(40);
            const auto* layers = r.live.find("layers");
            CHECK(layers && layers->is(Json::Type::Array) && layers->items.empty());
            const auto* actions = r.live.find("actions");
            CHECK(actions && actions->is(Json::Type::Array) && actions->items.empty());
        }
    }
}

namespace {
void reattach_with_control_held(bool fire) {
    Rig r;
    r.choose(fire ? f2 : f3);
    const auto report = [&](bool held) {
        if (fire) r.move(0, 0, held ? 1 : 0);
        else r.keys(held ? w : 0);
    };
    report(true);
    r.run(8);
    CHECK(Hid::report.r2 == 255);
    auto& gone = fire ? r.mouse : r.keyboard;
    gone.plugged = false;
    r.neutral(1);
    gone.plugged = true;
    for (auto& driver : gone.drivers) driver.second = true;
    report(true); // The first input report still says down. No release intervened.
    r.neutral(140);
    CHECK(gone.initialised);
    report(false);
    r.neutral(8);
    report(true);
    r.run(8);
    CHECK(Hid::report.r2 == 255);
}
}  // namespace

TEST(review_replug_held_fire_requires_release) {
    reattach_with_control_held(true);
}

TEST(review_replug_held_throttle_requires_release) {
    reattach_with_control_held(false);
}

TEST(minigame_motion_while_recentred_never_leaks_after_release) {
    Rig r;
    r.choose();
    r.move(400, 0);
    r.run();
    r.move(0, 0, middle);
    r.neutral(1);
    r.move(200, 0, middle);
    CHECK(r.test->step(Hid::now += 2ms));
    r.move(0, 0);
    CHECK(r.test->step(Hid::now += 6ms));
    r.neutral(8);
}

TEST(minigame_fresh_motion_after_recentering_counts_in_same_frame) {
    Rig r;
    r.choose();
    r.move(0, 0, middle);
    CHECK(r.test->step(Hid::now += 1ms));
    r.move(0, 0);
    CHECK(r.test->step(Hid::now += 1ms));
    r.move(200, 0);
    CHECK(r.test->step(Hid::now += 6ms));
    r.run(8);
    CHECK(Hid::report.right_x > 128 && Hid::report.right_x < 255);
}

TEST(minigame_fresh_key_after_switch_before_pad_tick) {
    Rig r;
    r.choose(f2);
    r.keys(f4);
    CHECK(r.test->step(Hid::now += 1ms));
    r.keys(w);
    CHECK(r.test->step(Hid::now += 2ms));
    CHECK(r.test->step(Hid::now += 5ms));
    r.run(12);
    sticks(128, 0, 128, 128);
}

TEST(minigame_two_switches_within_one_tick_block_held_control) {
    Rig r;
    r.choose(f3);
    r.keys(w);
    r.run(8);
    CHECK(Hid::report.r2 == 255);
    r.keys(w, f4);
    CHECK(r.test->step(Hid::now += 1ms));
    r.keys(w, f3);
    CHECK(r.test->step(Hid::now += 2ms));
    r.keys(w);
    CHECK(r.test->step(Hid::now += 5ms));
    r.neutral(8);
}

TEST(review_hotwire_reverses_immediately_after_outward_motion_at_rim) {
    Rig r;
    r.choose(f4);
    r.move(400, 0);
    r.run();
    sticks(128, 128, 255, 128);
    r.move(400, 0);
    CHECK(r.test->step(Hid::now += 2ms));
    r.move(-200, 0);
    CHECK(r.test->step(Hid::now += 6ms));
    r.run(8);
    CHECK(Hid::report.right_x > 128 && Hid::report.right_x < 255);
}

TEST(review_hotwire_left_alt_cannot_silence_right_stick) {
    Rig r;
    r.choose();
    r.keyboard.waiting[0x81].push_back({4, 0, 0, 0, 0, 0, 0, 0});
    r.run(4);
    r.keys();
    r.run(4);
    r.move(400, 0);
    r.run(8);
    sticks(128, 128, 255, 128);
}

TEST(minigame_the_live_view_shows_neutral_after_a_stall) {
    Rig r;
    r.choose();
    r.move(400, 0);
    r.run(8);
    CHECK(r.live.find("aim_held"));
    CHECK(r.test->step(Hid::now += 150ms));
    CHECK(Hid::neutral() && !r.live.find("aim_held"));
    const auto* right = r.live.find("right");
    CHECK(right && right->items.size() == 2 && right->items[0].number == 128);
}
