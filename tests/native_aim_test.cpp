// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Aiming without the stick, against a simulated adapter. No game is known to accept this yet:
// docs/NATIVE-AIM.md.
#include "kbm/layouts.hpp"
#include "kbm/output.hpp"
#include "test.hpp"
#include <cmath>
#include <numbers>
using namespace kbm;
using namespace std::chrono_literals;

namespace {
struct Pad : PadSink {
    PadState last;
    bool send(const PadState& s, Time) override { last = s; return true; }
};
// Turns like a camera: by the difference of the totals within an epoch.
struct Camera : AimSink {
    AimStatus now = AimStatus::Available;
    bool works = true;
    Angles at, last;
    std::uint32_t epoch = 0;
    int releases = 0, published = 0;
    [[nodiscard]] AimStatus status() const override { return now; }
    bool publish(Angles total, std::uint32_t e) override {
        if (!works) return false;
        ++published;
        if (e == epoch) at = {at.yaw + total.yaw - last.yaw, at.pitch + total.pitch - last.pitch};
        epoch = e;
        last = total;
        return true;
    }
    bool release() override { ++releases; return true; }
};
struct Says : GameStateSource {
    GameState state;
    std::optional<GameState> poll(Time t) override { state.time = t; return state; }
};
struct Rig {
    Config config = default_config();
    Input input;
    Says game;
    Pad pad;
    Camera camera;
    GameLink link{input, game, pad, camera, candidate_layout()};
    Time t{0};
    explicit Rig(Context c = Context::Gameplay, Config wanted = default_config()) : config(std::move(wanted)), input(config) {
        game.state.context = c;
        input.key(Key::F12, true, t += 1ms); input.key(Key::F12, false, t += 1ms);
        run(5);
    }
    void run(int frames) { for (int i = 0; i < frames; ++i) link.update(t += 8ms); }
    void sweep(int frames, MouseCounts each) { for (int i = 0; i < frames; ++i) { input.mouse(each, t += 1ms); link.update(t += 7ms); } }
    void key(Key k, bool down) { input.key(k, down, t += 1ms); }
    [[nodiscard]] double per_count() const { return config.mouse.degrees_per_count * config.mouse.sensitivity * std::numbers::pi / 180; }
    [[nodiscard]] bool stick_at_rest() const { return pad.last.right == Vec2{}; }
};
}  // namespace

TEST(native_aim_turns_exactly_with_the_mouse_and_leaves_the_stick_alone) {
    for (const auto each : {MouseCounts{1, 0}, MouseCounts{0, -1}, MouseCounts{7, 3}, MouseCounts{-2500, 900}}) {
        Rig r;
        r.sweep(100, each);
        CHECK(r.link.aim_in_use() == AimRoute::Native && r.stick_at_rest());
        CHECK_NEAR(r.camera.at.yaw / r.per_count(), 100. * static_cast<double>(each.x));
        CHECK_NEAR(r.camera.at.pitch / r.per_count(), -100. * static_cast<double>(each.y) * r.config.mouse.vertical_scale);
        const auto at = r.camera.at;
        r.run(50);  // it stops with the mouse
        CHECK(r.camera.at == at);
    }
}
TEST(without_an_able_adapter_the_stick_aims_as_before) {
    for (const auto wanted : {AimBackend::Auto, AimBackend::Stick}) {
        auto config = default_config();
        config.aim.backend = wanted;
        Rig r(Context::Gameplay, config), plain(Context::Gameplay, config);
        if (wanted != AimBackend::Stick) r.camera.now = AimStatus::Unavailable;
        GameLink stick(plain.input, plain.game, plain.pad, candidate_layout());
        stick.update(plain.t); stick.update(plain.t += 8ms);
        r.run(2); plain.t = r.t;
        r.camera.published = 0;  // the first frames were native
        for (int i = 0; i < 60; ++i) {
            for (auto* x : {&r, &plain}) x->input.mouse({30, 5}, x->t += 1ms);
            r.link.update(r.t += 7ms);
            stick.update(plain.t += 7ms);
            CHECK(r.link.aim_in_use() == AimRoute::Stick && r.camera.published == 0);
            CHECK((r.pad.last.right == Vec2{}) == (plain.pad.last.right == Vec2{}));
        }
        CHECK(!r.stick_at_rest());
        CHECK(r.link.aim_status() == (wanted == AimBackend::Stick ? AimStatus::Available : AimStatus::Unavailable));
    }
}
TEST(wheels_use_the_stick_while_native_aim_is_on) {
    struct Case { Context context; Key key; };
    for (const auto& c : {Case{Context::Gameplay, Key::Tab}, Case{Context::Vehicle, Key::Tab}, Case{Context::Vehicle, Key::Q}}) {
        Rig r(c.context);
        r.sweep(10, {20, 0});
        CHECK(r.link.aim_in_use() == AimRoute::Native);
        r.key(c.key, true);
        r.run(50);
        const auto before = r.camera.at;
        r.sweep(20, {60, 0});
        CHECK(r.link.aim_in_use() == AimRoute::Stick && !r.stick_at_rest() && r.camera.at == before && r.camera.releases > 0);
        r.key(c.key, false);
        r.run(1);
        CHECK(r.link.aim_in_use() == AimRoute::Native && r.stick_at_rest());  // nothing of the wheel turns the camera
        r.run(20);
        CHECK(r.camera.at == before && r.stick_at_rest());
        r.sweep(10, {20, 0});
        CHECK_NEAR((r.camera.at.yaw - before.yaw) / r.per_count() / (c.context == Context::Vehicle ? r.config.mouse.vehicle_sensitivity : 1), 200.);
    }
}
TEST(minigames_menus_and_the_map_never_reach_native_aim) {
    for (const auto context : {Context::Minigame, Context::Menu, Context::Map, Context::Phone}) {
        Rig r(context);
        if (context == Context::Minigame) r.game.state.minigame = "hotwire";
        r.run(3);
        r.sweep(20, {15, 0});
        CHECK(r.camera.published == 0 && r.link.aim_in_use() == AimRoute::None);
        if (context == Context::Minigame) CHECK(!r.stick_at_rest());  // it stays where the mouse put it
    }
}
TEST(losing_the_adapter_changes_to_the_stick_and_back_without_a_jump) {
    Rig r;
    r.sweep(10, {50, 0});
    const auto before = r.camera.at;
    r.camera.now = AimStatus::Unavailable;
    r.sweep(20, {50, 0});
    CHECK(r.link.aim_in_use() == AimRoute::Stick && !r.stick_at_rest() && r.camera.at == before);
    r.camera.now = AimStatus::Available;
    r.run(1);
    CHECK(r.link.aim_in_use() == AimRoute::Native && r.stick_at_rest() && r.camera.at == before);
    // Calls that fail: a few are ridden out, many give up until the adapter was away.
    r.camera.works = false;
    r.sweep(5, {50, 0});
    CHECK(r.link.aim_in_use() == AimRoute::Native);
    r.sweep(30, {50, 0});
    CHECK(r.link.aim_in_use() == AimRoute::Stick && r.link.aim_status() == AimStatus::Failed && !r.stick_at_rest());
    r.camera.works = true;
    r.sweep(10, {50, 0});
    CHECK(r.link.aim_in_use() == AimRoute::Stick && r.camera.at == before);
    r.camera.now = AimStatus::Unavailable; r.run(1);
    r.camera.now = AimStatus::Available; r.run(2);
    CHECK(r.link.aim_in_use() == AimRoute::Native && r.camera.at == before);
}
TEST(native_smoothing_loses_nothing_and_acceleration_has_a_limit) {
    for (const double ms : {5., 20., 100.}) {
        NativeAimFilter f;
        const NativeAimSettings smooth{.smoothing_ms = ms};
        Time t{0};
        double sum = 0;
        for (int i = 0; i < 40; ++i) sum += f.update({0.01, 0}, {10, 0}, t += 8ms, smooth).yaw;
        CHECK(sum > 0 && sum < 0.4);
        for (int i = 0; i < 400; ++i) sum += f.update({}, {}, t += 8ms, smooth).yaw;
        CHECK_NEAR(sum, 0.4);
        CHECK(f.update({}, {}, t += 8ms, smooth) == Angles{});
    }
    // The same speed gives the same turn at any frame rate.
    for (const auto every : {4ms, 8ms, 16ms}) {
        NativeAimFilter f;
        const NativeAimSettings faster{.acceleration = 1};
        const auto n = static_cast<std::int64_t>(every.count());  // 1000 counts per second
        f.update({}, {}, 0ms, faster);
        double sum = 0;
        for (Time t = every; t <= 960ms; t += every) sum += f.update({0.001 * static_cast<double>(n), 0}, {n, 0}, t, faster).yaw;
        CHECK_NEAR(sum, 0.96 * 2);
        CHECK_NEAR(f.update({1, 0}, {100000, 0}, 1000ms, faster).yaw, NativeAimFilter::most_gain);
    }
    NativeAimFilter f;
    CHECK(f.update({0.1, -0.3}, {5, 5}, 8ms, {}) == (Angles{0.1, -0.3}));
}
TEST(turning_off_native_smoothing_keeps_the_old_tail_and_passes_new_motion_immediately) {
    auto cfg = default_config();
    cfg.native_aim.smoothing_ms = 100;
    Rig r(Context::Gameplay, cfg);
    r.sweep(1, {1000, 0});
    const double full = 1000 * r.per_count();
    CHECK_NEAR(r.camera.at.yaw, full * (1 - std::exp(-0.08)));
    cfg.native_aim.smoothing_ms = 0;
    CHECK(r.input.set_config(cfg, r.t).empty());
    r.input.mouse({-10, -20}, r.t + 1ms, 3);
    r.run(1);
    CHECK_NEAR(r.camera.at.yaw, full * (1 - std::exp(-0.16)) - 10 * r.per_count());
    CHECK_NEAR(r.camera.at.pitch, 20 * r.per_count());
    r.input.device_disconnected(3, r.t + 1ms);  // only the first mouse has a turn pending
    r.run(300);
    CHECK_NEAR(r.camera.at.yaw, 990 * r.per_count());
    CHECK_NEAR(r.camera.at.pitch, 20 * r.per_count());
    CHECK(r.stick_at_rest());
}

TEST(movement_from_before_an_epoch_never_turns_the_camera_later) {
    for (const double ms : {0., 100.}) {
        auto config = default_config();
        config.native_aim.smoothing_ms = ms;
        Rig failed(Context::Gameplay, config);
        failed.camera.works = false;
        failed.sweep(1, {1000, 0});
        failed.camera.works = true;
        failed.run(100);
        CHECK(failed.camera.at == Angles{});

        Rig found(Context::Gameplay, config);
        found.camera.now = AimStatus::Unavailable; found.run(3);
        found.camera.now = AimStatus::Available;
        found.sweep(1, {1000, 0});
        found.run(100);
        CHECK(found.camera.at == Angles{});

        Rig stalled(Context::Gameplay, config);
        stalled.sweep(1, {1000, 0});
        const auto before = stalled.camera.at;
        stalled.input.mouse({500, 0}, stalled.t += 1ms);
        stalled.t += 300ms;
        stalled.run(100);
        CHECK(stalled.camera.at == before && stalled.link.aim_in_use() == AimRoute::Native);
        stalled.sweep(5, {10, 0});
        stalled.run(400);
        CHECK_NEAR((stalled.camera.at.yaw - before.yaw) / stalled.per_count(), 50.);
    }
}
TEST(a_wheel_open_only_between_two_frames_keeps_its_movement) {
    for (const double ms : {0., 100.})
        for (const auto& [context, key] : {std::pair{Context::Gameplay, Key::Tab}, std::pair{Context::Vehicle, Key::Q}}) {
            auto config = default_config();
            config.native_aim = {.smoothing_ms = ms, .acceleration = 1};
            Rig r(context, config);
            const auto open = [&]() -> bool { return r.input.snapshot(r.t).layers[index(context == Context::Vehicle ? Layer::Radio : Layer::WeaponWheel)]; };
            r.key(key, true);
            r.run(27);  // held for 216 ms: a hold begins at 220
            CHECK(!open());
            r.t += 5ms;
            CHECK(open());
            r.input.mouse({1000, 0}, r.t);
            r.key(key, false);
            r.run(100);
            CHECK(r.camera.at == Angles{} && r.link.aim_in_use() == AimRoute::Native);
        }
}
TEST(unplugging_something_else_keeps_a_smoothed_turn) {
    for (const auto gone : {keyboard_slot, mouse_slot}) {
        auto config = default_config();
        config.native_aim.smoothing_ms = 100;
        Rig r(Context::Gameplay, config);
        r.input.mouse({1000, 0}, r.t += 1ms);
        r.input.key(Key::W, true, r.t);
        r.link.update(r.t += 7ms);
        const auto begun = r.camera.at.yaw;
        r.input.device_disconnected(gone, r.t += 1ms);
        r.run(400);
        if (gone == mouse_slot) CHECK(r.camera.at.yaw == begun);
        else CHECK_NEAR(r.camera.at.yaw / r.per_count(), 1000.);
    }
}
TEST(only_movement_that_turned_the_camera_counts_for_native_aim) {
    auto fast = default_config();
    fast.native_aim.acceleration = 1;
    Rig car(Context::Vehicle, fast);
    car.input.mouse({8, 0}, car.t += 1ms);
    car.key(Key::LAlt, true);
    car.input.mouse({0, 1000}, car.t += 2ms);  // trigger pressure
    car.key(Key::LAlt, false);
    car.link.update(car.t += 3ms);
    CHECK_NEAR(car.camera.at.yaw / car.per_count() / car.config.mouse.vehicle_sensitivity, 16.);  // 1000 counts/s: twice

    auto smooth = default_config();
    smooth.native_aim.smoothing_ms = 100;
    Rig r(Context::Gameplay, smooth);
    r.key(Key::Tab, true);
    r.run(26);
    r.input.mouse({1000, 0}, r.t += 1ms, 2);
    r.link.update(r.t += 7ms);
    r.input.mouse({0, 100}, r.t += 6ms, 3);  // the wheel is open now
    r.key(Key::Tab, false);
    r.link.update(r.t += 1ms);
    r.input.device_disconnected(3, r.t += 1ms);
    r.run(400);
    CHECK_NEAR(r.camera.at.yaw / r.per_count(), 1000.);
    CHECK_NEAR(r.camera.at.pitch, 0.);
}
TEST(native_only_without_an_adapter_never_turns_the_camera_with_the_stick) {
    auto config = default_config();
    config.aim.backend = AimBackend::Native;
    for (const auto context : {Context::Gameplay, Context::Vehicle}) {
        Rig r(context, config);
        GameLink none(r.input, r.game, r.pad, candidate_layout());  // no adapter at all, as on the console
        for (int i = 0; i < 60; ++i) {
            r.input.mouse({30, 5}, r.t += 1ms);
            none.update(r.t += 7ms);
            CHECK(r.stick_at_rest() && none.aim_in_use() == AimRoute::None && none.aim_delivery() == AimDelivery::NoInterface);
        }
        r.key(Key::Tab, true);  // the wheel is pointed at with the stick in any case
        for (int i = 0; i < 50; ++i) none.update(r.t += 8ms);
        bool out = false;
        for (int i = 0; i < 20; ++i) { r.input.mouse({60, 0}, r.t += 1ms); none.update(r.t += 7ms); out |= !r.stick_at_rest(); }
        CHECK(out);
    }
}
