// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-only
// Simulated clocks throughout. The mouse reports counts, GameLink publishes radians
// or a controller state, and the game sees the last published state at its next read.
#include "kbm/layouts.hpp"
#include "kbm/output.hpp"
#include "stick_model.hpp"
#include "test.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <iterator>
#include <vector>

using namespace kbm;
using namespace std::chrono_literals;

namespace {
using stick_model::radians;
constexpr double per_count = 0.022;  // degrees with the baseline profile

struct Pad : PadSink {
    PadState last;
    Time at{};
    bool send(const PadState& state, Time now) override {
        last = state;
        at = now;
        return true;
    }
};

struct Camera : AimSink {
    AimStatus available = AimStatus::Available;
    AimStatus status() const override { return available; }
    bool accepts = true;
    Angles turned, last;
    std::optional<std::uint32_t> epoch;
    bool publish(Angles total, std::uint32_t next) override {
        if (!accepts) return false;
        if (epoch == next) {
            turned.yaw += total.yaw - last.yaw;
            turned.pitch += total.pitch - last.pitch;
        } else {
            CHECK(total == Angles{});
        }
        last = total;
        epoch = next;
        return true;
    }
    bool release() override { epoch.reset(); return true; }
};

struct Rig {
    Input input;
    AssumableSource game;
    Pad pad;
    Camera camera;
    GameLink link;
    Time now{0};

    Rig(bool native, const Config& config, Context context = Context::Gameplay)
        : input(config), link(native ? GameLink(input, game, pad, camera, candidate_layout())
                                     : GameLink(input, game, pad, candidate_layout())) {
        game.assume(context);
        input.key(Key::F12, true, now);
        input.key(Key::F12, false, now);
        frame();
        frame();
    }
    void frame(Time dt = 8ms) {
        now += dt;
        link.update(now);
        CHECK(pad.at == now);
    }
};
constexpr Time intervals[]{8ms, 6ms, 9ms, 10ms, 7ms};  // 8 ms mean
}  // namespace

// Captured on playtested 7.1.2 (db7f953). Right stick bytes, X then Y down,
// for the same recording with both original version 2 profiles.
TEST(aim_stick_bytes_match_playtested_712) {
    constexpr MouseCounts recording[]{
        {1, 0}, {0, 1}, {3, -4}, {12, 0}, {11, 33}, {-12, 8}, {-1, 0}, {0, -22},
        {0, -18}, {-50, -6}, {18, 30}, {250, 12}, {100, 4}, {-82, -31}, {-6, 9}, {2, -1},
        {0, 0}, {0, 0}, {1600, 0}, {0, 0}, {-6, 0}, {0, 0}, {0, 0}, {0, 0},
        {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}
    };
    constexpr std::uint16_t baseline[]{
        0x9280, 0x8c93, 0x9666, 0xac72, 0xa0ba, 0x95c4, 0x91be, 0x89ad,
        0x6e4a, 0x5447, 0x5762, 0xea8e, 0xfd95, 0x3f5a, 0x3463, 0x3560,
        0x3561, 0x4777, 0xff7c, 0xff7d, 0x5f80, 0x5f80, 0x5f7f, 0x5e7f,
        0x6d7f, 0x8080, 0x8080, 0x8080, 0x8080, 0x8080, 0x8080, 0x8080
    };
    constexpr std::uint16_t faster[]{
        0x9380, 0x8d94, 0x9764, 0xae71, 0xa2be, 0x97c8, 0x93c3, 0x8ab1,
        0x6d46, 0x5042, 0x5360, 0xf38f, 0xfd95, 0x3a57, 0x3061, 0x315f,
        0x315f, 0x4377, 0xff7c, 0xff7d, 0x5d80, 0x5d80, 0x5d7f, 0x5c7f,
        0x6b7f, 0x8080, 0x8080, 0x8080, 0x8080, 0x8080, 0x8080, 0x8080
    };
    static_assert(std::size(recording) == std::size(baseline) && std::size(recording) == std::size(faster));
    const auto run = [&](const char* name, const auto& expected) {
        const auto profile = load_config_file(std::string(KBM_SOURCE_DIR "/profiles/") + name);
        CHECK(profile.ok());
        Rig r(false, profile.config);
        for (std::size_t i = 0; i < std::size(recording); ++i) {
            if (i == 6 || i == 14) r.input.key(Key::MouseRight, i == 6, r.now + 1ms);
            r.input.mouse(recording[i], r.now + 2ms);
            r.frame(intervals[i % std::size(intervals)]);
            const auto v = r.pad.last.right;
            const auto xy = (stick_byte(v.x) << 8) | stick_byte(-v.y);
            if (xy != expected[i]) fail_check(__FILE__, __LINE__, std::string(name) + " at frame " + std::to_string(i));
        }
    };
    run("baseline.cfg", baseline);
    run("general-plus20.cfg", faster);
}

namespace {
struct Sweep {
    MouseCounts every_8ms;
    Time duration;
    bool reverse = false;
    bool zoom = false;
};
struct Sample { Time at; Vec2 stick; bool aiming; };
struct Trace {
    std::vector<Sample> samples;
    Vec2 target;  // degrees from integer counts
};

// Divide each 8 ms displacement among the reports, rounding the running
// position only. The same movement reaches all three simulated mice.
Trace run(Sweep sweep, Time report, bool jitter) {
    auto cfg = default_config();
    cfg.mouse.ads_sensitivity = 0.5;
    Rig direct(true, cfg), stick(false, cfg);
    const auto start = direct.now;
    Trace trace{{{0us, {}, false}}, {}};
    FrameReader unfiltered(direct.input.snapshot(start));
    Angles total;
    MouseCounts twice;  // whole counts at half sensitivity
    Time next = report;
    bool ads = false;
    for (std::size_t i = 0; direct.now - start < sweep.duration + 320ms; ++i) {
        const auto dt = jitter ? intervals[i % std::size(intervals)] : 8ms;
        for (; next <= direct.now - start + dt && next <= sweep.duration; next += report) {
            const bool aiming = sweep.zoom && next > 312ms && next <= 632ms;
            if (aiming != ads) {
                ads = aiming;
                for (auto* r : {&direct, &stick}) r->input.key(Key::MouseRight, ads, start + next);
            }
            const auto part = [&](std::int64_t n) {
                const auto delta = next * n / 8ms - (next - report) * n / 8ms;
                return sweep.reverse && next > sweep.duration / 2 ? -delta : delta;
            };
            const MouseCounts moved{part(sweep.every_8ms.x), part(sweep.every_8ms.y)};
            for (auto* r : {&direct, &stick}) r->input.mouse(moved, start + next);
            twice.x += moved.x * (ads ? 1 : 2);
            twice.y -= moved.y * (ads ? 1 : 2);
        }
        direct.frame(dt);
        stick.frame(dt);
        const auto elapsed = direct.now - start;
        trace.samples.push_back({elapsed, stick.pad.last.right, stick.pad.last.l2 > 0});
        trace.target = {static_cast<double>(twice.x) * per_count / 2, static_cast<double>(twice.y) * per_count / 2};
        CHECK(direct.pad.last.right == Vec2{});
        CHECK_NEAR(direct.camera.turned.yaw, trace.target.x * radians);
        CHECK_NEAR(direct.camera.turned.pitch, trace.target.y * radians);
        // Exact bypass of the filters, including cancellation on direction changes.
        const auto look = unfiltered.read(direct.input.snapshot(direct.now)).look;
        total.yaw += look.yaw;
        total.pitch += look.pitch;
        const auto bits = [](double x) { return std::bit_cast<std::uint64_t>(x); };
        CHECK(bits(direct.camera.last.yaw) == bits(total.yaw));
        CHECK(bits(direct.camera.last.pitch) == bits(total.pitch));
    }
    CHECK(stick.pad.last.right == Vec2{});
    return trace;
}

struct Reading {
    Vec2 degrees;
    double forward = 0, back = 0;
    std::optional<Time> first_move;
    Time last_move{}, last_forward{};
};

// An independent game clock samples the latest controller frame at 30 Hz.
// A report at the same instant is available to the game.
Reading play(const Trace& trace, int phase) {
    stick_model::Game game{true};
    Reading out;
    auto sample = trace.samples.begin();
    for (int n = phase; ; n += 8) {
        const auto t = 1000000us * n / (30 * 8);
        if (t >= trace.samples.back().at) break;
        while (std::next(sample)->at <= t) ++sample;
        const auto d = game.step(sample->stick, sample->aiming, 1. / 30);
        out.degrees.x += d.x;
        out.degrees.y += d.y;
        if (d.x > 0) { out.forward += d.x; out.last_forward = t; }
        else out.back -= d.x;
        if (d != Vec2{}) {
            if (!out.first_move) out.first_move = t;
            out.last_move = t;
        }
    }
    return out;
}
}  // namespace

TEST(aim_counts_and_stick_model_at_125_1000_and_8000_hz) {
    constexpr Sweep sweeps[]{
        {{20, 0}, 1200ms}, {{0, 12}, 1200ms}, {{-18, -11}, 1200ms}, {{1, 0}, 1200ms},
        {{12, 6}, 1200ms, false, true}  // ADS begins and ends during the sweep
    };
    for (auto s : sweeps) for (Time report : {8000us, 1000us, 125us}) for (bool jitter : {false, true}) {
        const auto trace = run(s, report, jitter);
        const auto want = trace.target;
        for (int phase = 0; phase < 8; ++phase) {
            const auto view = play(trace, phase);
            const auto got = view.degrees;
            // Each sampling phase separately, even at 2.75 degrees per second.
            CHECK(std::hypot(got.x - want.x, got.y - want.y) < 0.03 * std::hypot(want.x, want.y));
            CHECK(view.last_move <= s.duration + 50ms);
        }
    }
}

TEST(aim_fast_flick_turn_limit_and_reversal) {
    // 880 degrees/s, well above the stick's 210. A reversal cancels the carry.
    for (Time report : {8000us, 1000us, 125us}) for (bool jitter : {false, true}) {
        const auto flick = run({{320, 0}, 160ms}, report, jitter);
        const auto back = run({{320, 0}, 320ms, true}, report, jitter);
        CHECK_NEAR(flick.target.x, 140.8);
        CHECK(back.target == Vec2{});
        for (int phase = 0; phase < 8; ++phase) {
            const auto a = play(flick, phase);
            CHECK(a.degrees.x > 40 && a.degrees.x < 55 && a.back == 0);
            CHECK(a.last_move > 160ms && a.last_move < 300ms);
            const auto b = play(back, phase);
            CHECK(b.forward > 20 && b.back > 40);
            CHECK(b.last_forward <= 170ms && b.last_move < 460ms);
        }
    }
}

TEST(aim_one_count_reaches_both_outputs_on_the_first_update) {
    // Latency from the mouse report to the adapter, then to the first game read.
    // Includes no USB transport, game processing time or display latency.
    for (Time dt : intervals) for (Time after : {1us, dt / 2, dt}) {
        Rig direct(true, default_config()), stick(false, default_config());
        const auto start = direct.now;
        for (auto* r : {&direct, &stick}) {
            r->input.mouse({1, 0}, start + after);
            r->frame(dt);
        }
        CHECK_NEAR(direct.camera.turned.yaw, per_count * radians);
        CHECK(stick_model::read_pad(stick.pad.last.right).x > 0);
        const auto latency = stick.pad.at - (start + after);
        CHECK(latency >= 0us && latency < dt);
        Trace trace{{{0us, {}, false}, {dt, stick.pad.last.right, false}}, {}};
        for (int i = 0; i < 10; ++i) {
            direct.frame();
            stick.frame();
            trace.samples.push_back({stick.pad.at - start, stick.pad.last.right, false});
            CHECK_NEAR(direct.camera.turned.yaw, per_count * radians);
        }
        for (int phase = 0; phase < 8; ++phase) {
            const auto first = play(trace, phase).first_move;
            CHECK(first && *first >= dt && *first - after < latency + 33334us);
        }
    }
}

TEST(aim_ads_changes_between_updates_use_each_reports_own_scale) {
    auto cfg = default_config();
    cfg.mouse.sensitivity = 1.2;
    cfg.mouse.vertical_scale = 0.75;
    cfg.mouse.ads_sensitivity = 0.5;
    cfg.mouse.invert_y = true;
    Rig r(true, cfg);
    r.input.mouse({12, 4}, r.now + 1ms);
    r.input.key(Key::MouseRight, true, r.now + 2ms);
    r.input.mouse({6, -8}, r.now + 3ms);
    r.input.key(Key::MouseRight, false, r.now + 4ms);
    r.input.mouse({-1, 5}, r.now + 5ms);
    r.frame();
    CHECK_NEAR(r.camera.turned.yaw, 14 * per_count * 1.2 * radians);
    CHECK_NEAR(r.camera.turned.pitch, 5 * per_count * 1.2 * 0.75 * radians);
    const auto at_stop = r.camera.turned;
    CHECK(r.link.stop(r.now));
    CHECK(!r.camera.epoch && r.pad.last == PadState{});
    r.input.mouse({600, -500}, r.now + 1ms);
    r.frame();
    r.frame();
    CHECK(r.camera.epoch && r.camera.turned == at_stop);
}

TEST(aim_hotwire_and_map_drag_never_turn_the_camera) {
    for (auto context : {Context::Minigame, Context::Map}) {
        Rig r(true, default_config());
        r.input.mouse({9, -4}, r.now + 1ms);
        r.frame();
        const auto before = r.camera.turned;
        CHECK(before.yaw > 0 && before.pitch > 0);
        const bool hotwire = context == Context::Minigame;
        r.game.assume(context, hotwire ? "hotwire" : "");  // F4 or a map reported by the game
        r.frame();
        r.frame();
        if (!hotwire) r.input.key(Key::MouseLeft, true, r.now + 1ms);
        r.input.mouse({200, -100}, r.now + 2ms);
        r.frame();
        if (hotwire) {
            CHECK(r.pad.last.right == Vec2{0.5, 0.25});
            CHECK(r.link.held_stick() == r.pad.last.right);
        } else {
            CHECK(r.pad.last.left.x < 0 && r.pad.last.left.y < 0);
            CHECK(r.pad.last.right == Vec2{});
            r.input.key(Key::MouseLeft, false, r.now + 1ms);
        }
        CHECK(!r.camera.epoch && r.camera.turned == before);
        r.game.assume(Context::Gameplay);
        r.frame();
        r.frame();
        CHECK(r.pad.last.right == Vec2{} && r.camera.turned == before);
        r.input.mouse({-9, 4}, r.now + 1ms);
        r.frame();
        CHECK_NEAR(r.camera.turned.yaw, 0);
        CHECK_NEAR(r.camera.turned.pitch, 0);
    }
}

TEST(aim_wheels_cancel_native_smoothing_and_leave_no_stick_turn_afterwards) {
    for (bool radio : {false, true}) {
        auto cfg = default_config();
        cfg.native_aim.smoothing_ms = 100;
        Rig r(true, cfg, radio ? Context::Vehicle : Context::Gameplay);
        const auto key = radio ? Key::Q : Key::Tab;
        const auto layer = radio ? Layer::Radio : Layer::WeaponWheel;
        const auto button = radio ? PadOutput::Left : PadOutput::L1;
        r.input.key(key, true, r.now + 1ms);
        for (int i = 0; i < 26; ++i) r.frame();
        r.input.mouse({-200, 0}, r.now + 1ms);
        r.frame();
        const auto before = r.camera.turned;
        CHECK(before.yaw < 0 && before.yaw > -200 * per_count * radians);
        r.frame();  // the hold opens the wheel
        CHECK(r.input.snapshot(r.now).layers[index(layer)]);
        CHECK(r.pad.last.buttons[index(button)] && r.link.aim_in_use() == AimRoute::Stick);
        for (int i = 0; i < 6; ++i) {
            r.input.mouse({600, -100}, r.now + 1ms);
            r.frame();
            CHECK(r.camera.turned == before);
            CHECK(r.pad.last.right.x > 0 && r.pad.last.right.y > 0);
        }
        // A final movement just before release still belongs to the wheel.
        r.input.mouse({1000, 0}, r.now + 1ms);
        r.input.key(key, false, r.now + 2ms);
        for (int i = 0; i < 32; ++i) {
            r.frame();
            CHECK(r.camera.turned == before && r.pad.last.right == Vec2{});
        }
        CHECK(r.link.aim_in_use() == AimRoute::Native);
        r.input.mouse({2, 0}, r.now + 1ms);
        r.frame();
        CHECK(r.camera.turned.yaw > before.yaw && r.pad.last.right == Vec2{});
    }
}

TEST(aim_native_acceleration_uses_counts_per_second_and_caps_gain) {
    auto cfg = default_config();
    cfg.native_aim.acceleration = 0.5;
    cfg.mouse.sensitivity = 1.2;
    cfg.mouse.vertical_scale = 0.5;
    for (int n : {1, 2, 4}) {
        Rig r(true, cfg);
        // A 3-4-5 triangle every 5 ms, independent of the update period.
        for (int i = 0; i < 4; i += n) {
            r.input.mouse({3 * n, 4 * n}, r.now + 1ms);
            r.frame(n * 5ms);
        }
        const auto scale = per_count * radians * 1.2;
        CHECK_NEAR(r.camera.turned.yaw, 12 * scale * 1.5);
        CHECK_NEAR(r.camera.turned.pitch, -16 * scale * 0.5 * 1.5);
        r.input.mouse({-200, 0}, r.now + 1ms);
        r.frame();
        CHECK_NEAR(r.camera.turned.yaw, (12 * 1.5 - 200 * 4) * scale);
    }
}

TEST(aim_native_smoothing_finishes_the_whole_turn_with_and_without_acceleration) {
    for (double ms : {8., 33.4, 100.}) for (double gain : {0., 0.25}) {
        auto cfg = default_config();
        cfg.native_aim.smoothing_ms = ms;
        cfg.native_aim.acceleration = gain;
        Rig r(true, cfg);
        // At 5000 counts/s for 8 ms the filter owes both axes the same fraction.
        const auto unit = per_count * radians * (1 + 5 * gain);
        const Angles want{32 * unit, -24 * unit};
        r.input.mouse({32, 24}, r.now + 1ms);
        r.frame();
        CHECK_NEAR(r.camera.turned.yaw, want.yaw * -std::expm1(-8. / ms));
        for (std::size_t i = 0; i < 320; ++i) {
            const auto before = r.camera.turned;
            r.frame(intervals[i % std::size(intervals)]);
            CHECK(r.camera.turned.yaw >= before.yaw && r.camera.turned.yaw <= want.yaw + 1e-12);
            CHECK_NEAR(r.camera.turned.pitch, -0.75 * r.camera.turned.yaw);
            CHECK(r.pad.last.right == Vec2{});
        }
        CHECK_NEAR(r.camera.turned.yaw, want.yaw);
        CHECK_NEAR(r.camera.turned.pitch, want.pitch);
    }
}

TEST(aim_missing_or_failed_native_backend_keeps_stick_aim_unless_only_native_is_wanted) {
    for (auto mode : {AimBackend::Auto, AimBackend::Native, AimBackend::Stick}) {
        auto cfg = default_config();
        cfg.aim.backend = mode;
        for (const auto status : {AimStatus::Available, AimStatus::Unavailable, AimStatus::Failed}) {
            Rig r(true, cfg);
            r.camera.available = status;
            r.frame();
            r.frame();
            const bool native = mode != AimBackend::Stick && status == AimStatus::Available;
            const bool missing = mode == AimBackend::Native && !native;  // asked for native only: no silent stick
            CHECK(r.link.aim_in_use() == (native ? AimRoute::Native : missing ? AimRoute::None : AimRoute::Stick));
            r.input.mouse({20, -8}, r.now + 1ms);
            r.frame();
            CHECK((r.pad.last.right == Vec2{}) == (native || missing));
            CHECK_NEAR(r.camera.turned.yaw, native ? 20 * per_count * radians : 0);
        }
    }
}

TEST(aim_native_stall_boundary_and_focus_loss) {
    auto cfg = default_config();
    cfg.native_aim.smoothing_ms = 100;
    for (auto gap : {pad_silence, pad_silence + 1us}) {
        Rig r(true, cfg);
        r.input.mouse({1000, 0}, r.now + 1ms);
        r.frame();
        const auto first = r.camera.turned;
        const auto epoch = r.camera.epoch;
        r.input.mouse({500, 0}, r.now + 1ms);
        r.frame(gap);
        CHECK((r.camera.epoch == epoch) == (gap == pad_silence));
        if (gap > pad_silence) CHECK(r.camera.turned == first);
        else CHECK(r.camera.turned.yaw > first.yaw);

        r.input.mouse({0, 120}, r.now + 1ms);
        r.frame();
        const auto at_loss = r.camera.turned;
        CHECK(at_loss.pitch < 0);
        r.input.focus_lost(r.now + 1ms);
        r.frame();
        CHECK(!r.camera.epoch && r.link.aim_in_use() == AimRoute::None);
        r.input.focus_gained(r.now + 1ms);
        r.input.key(Key::F12, true, r.now + 2ms);
        for (int i = 0; i < 40; ++i) r.frame();
        CHECK(r.camera.epoch && r.camera.turned == at_loss);
    }
}

TEST(aim_repeated_adapter_changes_cancel_turns_in_both_directions) {
    auto cfg = default_config();
    cfg.native_aim.smoothing_ms = 100;
    Rig r(true, cfg);
    for (const auto status : {AimStatus::Failed, AimStatus::Unavailable}) {
        r.camera.accepts = false;
        for (int i = 0; i < 25; ++i) {
            r.input.mouse({100, 0}, r.now + 1ms);
            r.frame();
            CHECK(r.pad.last.right == Vec2{});
        }
        r.camera.accepts = true;
        r.input.mouse({2000, 0}, r.now + 1ms);
        r.frame();
        CHECK(r.link.aim_in_use() == AimRoute::Stick && r.pad.last.right.x > 0);
        for (int i = 0; i < 4; ++i) {
            r.camera.available = status;
            r.frame();
            CHECK(r.link.aim_in_use() == AimRoute::Stick);
            if (i) CHECK(r.pad.last.right == Vec2{});
            r.camera.available = AimStatus::Available;
            r.input.mouse({-150, 0}, r.now + 1ms);
            r.frame();
            CHECK(r.link.aim_in_use() == AimRoute::Native && r.pad.last.right == Vec2{});
            r.frame();
            CHECK(r.camera.turned == Angles{});
        }
    }
}

TEST(aim_wheel_between_updates_excludes_only_its_own_counts_from_acceleration) {
    for (bool radio : {false, true}) {
        auto cfg = default_config();
        cfg.native_aim.acceleration = 1;
        Rig r(true, cfg, radio ? Context::Vehicle : Context::Gameplay);
        const auto key = radio ? Key::Q : Key::Tab;
        const auto layer = radio ? Layer::Radio : Layer::WeaponWheel;
        r.input.key(key, true, r.now + 1ms);
        for (int i = 0; i < 27; ++i) r.frame();
        // Hold starts 5 ms into the next frame. One horizontal count stream
        // straddles the wheel, and a large vertical movement belongs only to it.
        r.input.mouse({3, 0}, r.now + 1ms);
        r.input.mouse({0, 1000}, r.now + 6ms);
        CHECK(r.input.snapshot(r.now + 6ms).layers[index(layer)]);
        r.input.key(key, false, r.now + 7ms);
        r.input.mouse({5, 0}, r.now + 8ms);
        r.frame();
        CHECK_NEAR(r.camera.turned.yaw, 8 * 2 * per_count * radians);
        CHECK_NEAR(r.camera.turned.pitch, 0);
    }
}

TEST(aim_disconnect_only_cancels_the_contributing_mouse) {
    for (const DeviceSlot gone : {keyboard_slot, mouse_slot, DeviceSlot{2}}) {
        auto cfg = default_config();
        cfg.native_aim.smoothing_ms = 100;
        Rig r(true, cfg);
        r.input.mouse({1000, -250}, r.now + 1ms, 2);
        r.frame();
        const auto at_unplug = r.camera.turned;
        r.input.device_disconnected(gone, r.now + 1ms);
        for (int i = 0; i < 320; ++i) r.frame();
        if (gone == 2) CHECK(r.camera.turned == at_unplug);
        else {
            CHECK_NEAR(r.camera.turned.yaw, 1000 * per_count * radians);
            CHECK_NEAR(r.camera.turned.pitch, 250 * per_count * radians);
        }
    }
}

TEST(aim_pressure_and_radial_counts_do_not_boost_a_camera_turn) {
    for (bool radial : {false, true}) {
        auto cfg = default_config();
        cfg.native_aim.acceleration = 1;
        Rig r(true, cfg, Context::Vehicle);
        r.input.mouse({8, 0}, r.now + 1ms);
        if (radial) CHECK(r.input.open_radial(8, r.now + 2ms));
        else r.input.key(Key::LAlt, true, r.now + 2ms);
        r.input.mouse({0, 1000}, r.now + 4ms);
        if (radial) r.input.close_radial(false, r.now + 5ms);
        else r.input.key(Key::LAlt, false, r.now + 5ms);
        r.frame();
        CHECK_NEAR(r.camera.turned.yaw, 8 * 2 * per_count * radians);
        CHECK_NEAR(r.camera.turned.pitch, 0);
    }
}

TEST(aim_unplugging_a_second_mouse_that_only_pointed_at_the_radio_keeps_the_turn) {
    auto cfg = default_config();
    cfg.native_aim.smoothing_ms = 100;
    Rig r(true, cfg, Context::Vehicle);
    r.input.key(Key::Q, true, r.now + 1ms);
    for (int i = 0; i < 26; ++i) r.frame();
    r.input.mouse({1000, 0}, r.now + 1ms, 2);
    r.frame();
    r.input.mouse({0, 100}, r.now + 6ms, 3);
    CHECK(r.input.snapshot(r.now + 6ms).layers[index(Layer::Radio)]);
    r.input.key(Key::Q, false, r.now + 7ms);
    r.frame();
    r.input.device_disconnected(3, r.now + 1ms);
    for (int i = 0; i < 320; ++i) r.frame();
    CHECK_NEAR(r.camera.turned.yaw, 1000 * per_count * radians);
    CHECK_NEAR(r.camera.turned.pitch, 0);
}

// Replay the same movement with independent mouse and game clocks. A game
// update on a report boundary sees that report. Check every prefix, since a
// lost count on the way out could otherwise cancel one on the way back.
TEST(aim_native_flick_ads_return_and_single_counts_at_six_update_rates) {
    auto cfg = default_config();
    cfg.mouse.ads_sensitivity = 0.5;
    cfg.mouse.vertical_scale = 0.75;
    for (const int hz : {30, 40, 60, 120, 125, 240}) for (const Time report : {8'000us, 1'000us, 125us}) {
        for (const int phase : {1, 4, 7}) {
            Rig r(true, cfg);
            const auto start = r.now;
            Time next = report;
            // Each flick takes 152 ms. The second runs backwards at half
            // sensitivity. Then one diagonal count every 40 ms for a second.
            const auto counts = [](Time t, std::int64_t n) { return t * n / 152ms; };
            for (int tick = 0; r.now < start + 1600ms; ++tick) {
                const auto t = 1'000'000us * (tick * 8 + phase) / (hz * 8);
                for (; next <= t; next += report) {
                    const bool returning = next > 304ms && next <= 456ms;
                    if (next == 304ms + report || next == 456ms + report)
                        r.input.key(Key::MouseRight, returning, start + next);
                    if (next <= 152ms || returning) {
                        const auto at = returning ? next - 304ms : next;
                        const auto step = [&](std::int64_t n) {
                            const auto delta = counts(at, n) - counts(at - report, n);
                            return returning ? -delta : delta;
                        };
                        r.input.mouse({step(4091), step(-777)}, start + next);
                    } else if (next > 496ms && next <= 1496ms && (next - 496ms) % 40ms == 0us) {
                        r.input.mouse({1, 1}, start + next);
                    }
                }
                r.frame(start + t - r.now);
                const auto seen = next - report;
                const auto expected = [&](std::int64_t n) {
                    const auto out = counts(std::min(seen, Time{152ms}), n);
                    const auto back = counts(std::clamp(seen - 304ms, Time{}, Time{152ms}), n);
                    const auto slow = std::clamp(seen - 496ms, Time{}, Time{1000ms}) / 40ms;
                    return static_cast<double>(2 * out - back + 2 * slow) * 0.5 * per_count * radians;
                };
                CHECK(r.link.aim_in_use() == AimRoute::Native && r.pad.last.right == Vec2{});
                CHECK_NEAR(r.camera.turned.yaw, expected(4091));
                CHECK_NEAR(r.camera.turned.pitch, -0.75 * expected(-777));
            }
            // 4,091 counts out, half back and 25 single counts after ADS.
            CHECK_NEAR(r.camera.turned.yaw, 45.551 * radians);
            CHECK_NEAR(r.camera.turned.pitch, 5.99775 * radians);
        }
    }
}

TEST(aim_native_first_ads_count_after_interrupted_flick) {
    enum class Break { Rejection, Loss, Menu, Stall };
    for (const double smoothing : {0., 100.}) for (const Time dt : {4ms, 8ms, 16ms, 33ms}) {
        for (const auto why : {Break::Rejection, Break::Loss, Break::Menu, Break::Stall}) {
            auto cfg = default_config();
            cfg.mouse.ads_sensitivity = 0.5;
            cfg.native_aim.smoothing_ms = smoothing;
            Rig r(true, cfg);
            r.input.mouse({4091, -777}, r.now + 1ms);
            r.frame(dt);
            const auto at = r.camera.turned;
            const auto epoch = r.camera.epoch;
            CHECK(at.yaw > 0 && at.pitch > 0 && epoch);
            if (why == Break::Loss) r.camera.available = AimStatus::Unavailable;
            if (why == Break::Rejection) r.camera.accepts = false;
            if (why == Break::Menu) r.game.assume(Context::Menu);
            r.input.mouse({-2000, 1000}, r.now + 1ms);
            r.frame(why == Break::Stall ? pad_silence + 1us : dt);
            CHECK(r.camera.turned == at);
            if (why != Break::Stall) {
                r.camera.available = AimStatus::Available;
                r.camera.accepts = true;
                r.game.assume(Context::Gameplay);
                r.input.mouse({1000, -500}, r.now + 1ms);
                r.frame(dt);
            }
            CHECK(r.camera.epoch && r.camera.epoch != epoch && r.camera.turned == at);
            CHECK(r.pad.last.right == Vec2{} && r.link.aim_in_use() == AimRoute::Native);
            r.input.key(Key::MouseRight, true, r.now + 1ms);
            r.input.mouse({-1, 1}, r.now + 2ms);
            r.frame(dt);
            CHECK(r.camera.turned.yaw < at.yaw && r.camera.turned.pitch < at.pitch);
            // Allow the new count to finish smoothing. No part of the old
            // turn or the interrupted movement may arrive along with it.
            for (Time elapsed{}; smoothing > 0 && elapsed < 1s; elapsed += dt) r.frame(dt);
            CHECK_NEAR(r.camera.turned.yaw - at.yaw, -0.5 * per_count * radians);
            CHECK_NEAR(r.camera.turned.pitch - at.pitch, -0.5 * per_count * radians);
        }
    }
}

// An in-process renderer sees whole AimSink publications. All camera
// evaluations in a frame start from the same sample, even if another
// update arrives while the two views are being blended.
TEST(aim_rendered_turn_is_independent_of_speed_and_camera_call_order) {
    for (const int hz : {30, 60}) for (const int reports : {1, 19, 256}) {
        for (int phase = 0; phase < 8; ++phase) for (bool write_first : {false, true}) {
            Rig r(true, default_config());
            const auto start = r.now;
            const auto epoch = r.camera.epoch;
            CHECK(epoch);
            int sent = 0;
            const auto publish = [&] {
                const auto part = [&](int n) {
                    return sent < reports ? n * (sent + 1) / reports - n * sent / reports : 0;
                };
                if (sent < reports) r.input.mouse({part(4091), part(-947)}, r.now + 1ms);
                r.frame();
                ++sent;
                CHECK(r.camera.epoch == epoch && r.pad.last.right == Vec2{});
            };
            Angles previous = r.camera.last, hip, zoom;
            for (int frame = 0; ; ++frame) {
                const auto at = 1'000'000us * (8 * frame + phase) / (8 * hz);
                const auto cutoff = at - (write_first ? 0us : 1us);
                while (r.now + 8ms <= start + cutoff) publish();

                // The two views and a repeated evaluation must each see
                // the one turn. Neither the blend nor a retry adds it twice.
                const auto sample = r.camera.last;
                const auto evaluate = [&](Angles initial) {
                    return Angles{initial.yaw + (sample.yaw - previous.yaw),
                                  initial.pitch + (sample.pitch - previous.pitch)};
                };
                const auto hip_before = hip, zoom_before = zoom;
                if (frame % 2) hip = evaluate(hip_before);
                else zoom = evaluate(zoom_before);
                publish();  // interleaved update, due in the following frame
                if (frame % 2) zoom = evaluate(zoom_before);
                else hip = evaluate(hip_before);
                CHECK(hip == evaluate(hip_before) && zoom == evaluate(zoom_before));
                previous = sample;

                const auto count = std::min<Time::rep>(reports, cutoff / 8ms);
                const double weight = (frame % 9) / 8.;
                const auto expected = [&](int n) {
                    return static_cast<double>(count * n / reports) * per_count * radians;
                };
                CHECK_NEAR(std::lerp(hip.yaw, zoom.yaw, weight), expected(4091));
                CHECK_NEAR(std::lerp(hip.pitch, zoom.pitch, weight), expected(947));
                if (at >= reports * 8ms + 80ms) break;
            }
            CHECK_NEAR(hip.yaw / radians, 90.002);
            CHECK_NEAR(zoom.pitch / radians, 20.834);
        }
    }
}
