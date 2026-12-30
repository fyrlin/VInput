// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../platform/linux/evdev_decoder.hpp"
#include "../platform/linux/evdev_reader.hpp"
#include "test.hpp"
#include <filesystem>
#include <set>
#include <thread>
#include <unistd.h>
using namespace kbm;
using namespace std::chrono_literals;

namespace {
struct Rig {
    Input input;
    DeviceHub hub{input};
    evdev::Decoder decoder;
    FrameReader reader{input.snapshot(0us)};
    long ms = 0;
    explicit Rig(bool hires = true) : decoder(1, hires) { hub.connect(1); send(EV_KEY, KEY_F12, 1); report(); }
    evdev::Decoder::Result send(int type, int code, int value) {
        input_event e{};
        e.input_event_sec = ms / 1000;
        e.input_event_usec = ms % 1000 * 1000;
        e.type = static_cast<__u16>(type);
        e.code = static_cast<__u16>(code);
        e.value = value;
        return decoder.feed(e, hub);
    }
    evdev::Decoder::Result report() { const auto r = send(EV_SYN, SYN_REPORT, 0); ++ms; return r; }
    Frame frame() { return reader.read(input.snapshot(Time{ms * 1000})); }
};
}  // namespace

TEST(evdev_report_is_applied_as_a_whole) {
    Rig r;
    r.send(EV_REL, REL_X, 7); r.send(EV_REL, REL_Y, -3); r.send(EV_KEY, BTN_LEFT, 1);
    CHECK(r.frame().motion == MouseCounts{});
    const auto result = r.report();
    CHECK(result.report && result.motion && !result.resync);
    const auto f = r.frame();
    CHECK(f.motion == MouseCounts{7, -3} && f.holding(Action::Fire));
    CHECK(!r.report().report);
}
TEST(evdev_uses_kernel_timestamps) {
    Rig r;
    r.ms = 12345;
    r.send(EV_REL, REL_X, 1); r.report();
    CHECK(r.input.snapshot(0us).time == 12345ms);
}
TEST(evdev_ignores_auto_repeat) {
    Rig r;
    r.send(EV_KEY, KEY_SPACE, 1); r.report();
    for (int i = 0; i < 5; ++i) { r.send(EV_KEY, KEY_SPACE, 2); CHECK(!r.report().report); }
    CHECK(r.frame().presses[index(Action::Jump)] == 1);
}
TEST(evdev_side_buttons) {
    Rig r;
    r.input.start_capture(1ms);
    r.send(EV_KEY, BTN_SIDE, 1); r.report();
    CHECK(r.input.snapshot(0us).capture.key == Key::Mouse4);
    r.input.start_capture(1ms);
    r.send(EV_KEY, BTN_EXTRA, 1); r.report();
    CHECK(r.input.snapshot(0us).capture.key == Key::Mouse5);
}
TEST(evdev_wheel_is_not_counted_twice) {
    Rig hires(true), plain(false);
    for (auto* r : {&hires, &plain}) {
        r->send(EV_REL, REL_WHEEL, -1); r->send(EV_REL, REL_WHEEL_HI_RES, -120); r->report();
        CHECK(r->frame().wheel == -1);
    }
    for (int i = 0; i < 8; ++i) { hires.send(EV_REL, REL_WHEEL_HI_RES, 15); hires.report(); }
    CHECK(hires.frame().wheel == 1);
}
TEST(evdev_dropped_events_ask_for_a_resync) {
    Rig r;
    r.send(EV_KEY, KEY_W, 1); r.report();
    r.send(EV_REL, REL_X, 500);
    r.send(EV_SYN, SYN_DROPPED, 0);
    r.send(EV_KEY, KEY_SPACE, 1); r.send(EV_REL, REL_X, 500);
    const auto result = r.report();
    CHECK(result.resync && !result.report);
    r.hub.sync(1, {}, 1s);  // what the reader does: nothing is held any more
    auto f = r.frame();
    CHECK(!f.holding(Action::MoveForward) && !f.pressed(Action::Jump) && f.motion == MouseCounts{});
    r.send(EV_REL, REL_X, 5); r.report();
    CHECK(r.frame().motion.x == 5);
}
TEST(evdev_reaches_every_key_the_core_knows) {
    std::set<Key> seen;
    for (unsigned code = 0; code < KEY_CNT; ++code) if (const auto k = evdev::key_from_code(code)) seen.insert(*k);
    CHECK(seen.size() == key_count - 2);  // the wheel is an axis
}
TEST(regression_a_quick_loss_of_focus_does_not_leave_input_dead) {
    Input input;
    const auto empty = std::filesystem::temp_directory_path() / ("kbm-no-devices-" + std::to_string(::getpid()));
    std::filesystem::create_directory(empty);
    evdev::Reader reader(input, "none", empty);
    std::filesystem::remove(empty);
    const auto listening = [&] {
        for (int i = 0; i < 2000; ++i) {
            if (input.snapshot(Time{0}).focused) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    input.focus_lost(Time{0});
    reader.set_active(true);
    CHECK(listening());
    for (int i = 0; i < 50; ++i) {
        input.focus_lost(Time{0});  // as the desktop app does
        reader.set_active(false);
        reader.set_active(true);
        CHECK(listening());
    }
}
