// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-only
// PC simulation only. The game samples the last controller state once per
// frame. Neither clock below measures elapsed time on the host or a console.
#include "kbm/mnk/look_stick.hpp"
#include "kbm/output.hpp"
#include "kbm/layouts.hpp"
#include "kbm/usb.hpp"
#include "usb_fixtures.hpp"
#include "../stick_model.hpp"
#include "../test.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string_view>
#include <vector>

namespace {
using namespace kbm;
using namespace std::chrono_literals;
using stick_model::Game;
using stick_model::read_pad;
using stick_model::radians;
constexpr double per_count = 0.022;  // default mouse, degrees
constexpr int phases = 120;

StickAimSettings settings(int fps, bool unpatched, bool exact) {
    StickAimSettings s;
    s.smoothing_ms = exact ? 1000.0 / fps : std::ceil(10000.0 / fps) / 10;
    s.undo_snapping = unpatched;
    s.speed_ramp = unpatched ? 8.4 : 0;
    return s;
}

// Integer division only at the final sampling step, so 30 and 60 Hz
// read times do not drift. A simultaneous controller write arrives first.
Time read_at(int frame, int phase, int fps) {
    return 1000000us * (frame * phases + phase) / (fps * phases);
}

struct Sweep {
    const char* name;
    int x, y, every_ms;
    bool aiming;
};

bool turn(int tick, int fps, bool unpatched, bool exact, Sweep motion) {
    constexpr int duration = 6000;
    const auto s = settings(fps, unpatched, exact);
    mnk::LookStick stick;
    std::vector<Vec2> trace;
    trace.push_back(stick.update({}, motion.aiming, s, 0us));
    for (int ms = tick; ms <= duration + 200; ms += tick) {
        const auto reports = ms <= duration ? ms / motion.every_ms - (ms - tick) / motion.every_ms : 0;
        const double delta = reports * per_count * radians;
        const auto v = stick.update({delta * motion.x, delta * motion.y}, motion.aiming, s, ms * 1ms);
        CHECK(std::hypot(v.x, v.y) <= 1.01);
        trace.push_back(v);
    }
    CHECK(stick.empty() && trace.back() == Vec2{});
    const double unit = duration / motion.every_ms * per_count;
    const Vec2 target{unit * motion.x, unit * motion.y};
    const double distance = std::hypot(target.x, target.y);
    Vec2 average;
    double worst = 0;
    for (int p = 0; p < phases; ++p) {
        Game game{unpatched};
        Vec2 actual;
        for (int frame = 0; ; ++frame) {
            const auto i = static_cast<std::size_t>(read_at(frame, p, fps) / (tick * 1ms));
            if (i >= trace.size()) break;
            const auto angle = game.step(trace[i], motion.aiming, 1. / fps);
            actual.x += angle.x;
            actual.y += angle.y;
        }
        worst = std::max(worst, std::hypot(actual.x - target.x, actual.y - target.y) / distance);
        average.x += actual.x / phases;
        average.y += actual.y / phases;
    }
    const double error = std::hypot(average.x - target.x, average.y - target.y) / distance;
    const double direction = std::atan2(average.y * target.x - average.x * target.y,
                                       average.x * target.x + average.y * target.y) / radians;
    std::cout << (unpatched ? "unpatched" : "ideal") << ',' << tick << ',' << fps << ',' << motion.name
              << ',' << target.x << ',' << target.y << ',' << average.x << ',' << average.y
              << ',' << error * 100 << ',' << worst * 100 << ',' << direction << '\n';
    // A six-second mean can hide phase-locked error. Track both. At the
    // target 4 ms tick even the worst single phase must be within 2%.
    return error <= 0.02 && (tick != 4 || worst <= 0.02);
}

// Repeated saturated flicks change sign while the previous turn still
// has work left. Every sampled frame must already turn in the new direction.
void reverse(int tick, int fps, bool unpatched, bool exact) {
    mnk::LookStick stick;
    const auto s = settings(fps, unpatched, exact);
    stick.update({}, false, s, 0us);
    std::vector<Vec2> trace;
    for (int ms = 0; ms < 800; ms += tick) {
        const double yaw = ms % 80 ? 0 : (ms % 160 ? -90 : 90) * radians;
        trace.push_back(stick.update({yaw, 0}, false, s, (ms + tick) * 1ms));
    }
    for (int p = 0; p < phases; ++p) {
        Game game{unpatched};
        for (int frame = 0; ; ++frame) {
            const auto time = read_at(frame, p, fps);
            const auto i = static_cast<std::size_t>(time / (tick * 1ms));
            if (i >= trace.size()) break;
            const auto angle = game.step(trace[i], false, 1. / fps);
            CHECK(time / 80ms % 2 ? angle.x < 0 : angle.x > 0);
        }
    }
}

struct Source final : GameStateSource {
    std::optional<GameState> poll(Time now) override {
        GameState g;
        g.context = Context::Gameplay;
        g.time = now;
        return g;
    }
};
struct Pad final : PadSink {
    Vec2 right;
    bool send(const PadState& next, Time) override {
        right = next.right;
        return true;
    }
};

// A mouse report can arrive anywhere between two stick updates. Hold the
// last output between ticks. Test sustained motion and one isolated count.
void delay(int tick, int fps, bool isolated, bool exact) {
    constexpr int arrivals = 21;
    const auto period = tick * 1ms;
    const auto start = 100ms;
    std::vector<Time> to_stick, to_read;
    for (int a = 0; a < arrivals; ++a) {
        const auto wait = (Time(period) - 1us) * a / (arrivals - 1);
        auto cfg = default_config();
        cfg.stick_aim = settings(fps, true, exact);
        Input input(cfg);
        DeviceHub hub(input);
        usb::HidDevice mouse(hub, 1);
        mouse.add(0, usb::ReportFormat::parse(fixture::wide).value());
        constexpr std::uint8_t one_count[]{7, 0, 1, 0, 0, 0, 0, 0};
        Source source;
        Pad pad;
        GameLink link(input, source, pad, candidate_layout());
        input.key(Key::F12, true, 0us);
        input.key(Key::F12, false, 1us);
        link.update(start - 2 * period);
        link.update(start - period);
        CHECK(pad.right == Vec2{});
        std::vector<Vec2> trace;
        for (Time t = start; t < start + 80ms; t += period) {
            if (!isolated || t == start) CHECK(mouse.report(0, one_count, t - wait));
            link.update(t);
            trace.push_back(pad.right);
        }
        const auto first = std::find_if(trace.begin(), trace.end(), [](Vec2 stick) { return read_pad(stick).x > 0; });
        CHECK(first != trace.end());
        to_stick.push_back(wait + period * (first - trace.begin()));
        for (int p = 0; p < phases; ++p) {
            Game game{true};
            for (int frame = 0; ; ++frame) {
                const auto t = read_at(frame, p, fps);
                const auto i = static_cast<std::size_t>(t / period);
                if (i >= trace.size()) break;
                if (game.step(trace[i], false, 1. / fps).x > 0) {
                    to_read.push_back(wait + t);
                    break;
                }
            }
        }
    }
    const auto missed = arrivals * phases - to_read.size();
    std::cout << (isolated ? "isolated" : "continuous") << ',' << tick << ',' << fps;
    for (auto* values : {&to_stick, &to_read}) {
        CHECK(!values->empty());
        std::sort(values->begin(), values->end());
        const auto n = values->size();
        std::cout << ',' << (*values)[(n - 1) / 2].count() << ',' << (*values)[n - 1 - n / 20].count()
                  << ',' << values->back().count();
    }
    std::cout << ',' << missed << ',' << arrivals * phases << '\n';
    CHECK(to_stick.back() < period);
    CHECK(to_read.back() < period + 1000000us / fps);
    CHECK(missed == 0);
}
}  // namespace

int main(int argc, char** argv) {
    try {
        const bool exact = argc == 2 && std::string_view(argv[1]) == "--exact";
        CHECK(argc == 1 || exact);
        std::cout << "motion,tick_ms,fps,stick_p50_us,stick_p95_us,stick_max_us,read_p50_us,read_p95_us,read_max_us,missed,total\n";
        for (const int tick : {1, 4, 8})
            for (const int fps : {30, 40, 60})
                for (bool isolated : {false, true}) delay(tick, fps, isolated, exact);
        std::cout << "model,tick_ms,fps,profile,target_x_deg,target_y_deg,mean_x_deg,mean_y_deg,error_pct,worst_pct,direction_deg\n";
        bool ok = true;
        constexpr Sweep profiles[] = {{"slow", 1, 0, 8, false}, {"medium", -3, 0, 1, false},
            {"diagonal", 2, -2, 1, false}, {"shallow", 10, 1, 4, false}, {"aim", -1, 1, 8, true}};
        for (const bool unpatched : {false, true})
            for (const int tick : {1, 4, 8})
                for (const int fps : {30, 40, 60}) {
                    reverse(tick, fps, unpatched, exact);
                    for (auto profile : profiles)
                        if (!turn(tick, fps, unpatched, exact, profile)) ok = false;
                }
        return ok ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
