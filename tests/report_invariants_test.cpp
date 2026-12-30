// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Check the accepted reports, including the ones between samples of the live view.
#include "pad_test.hpp"
#include "simulated_bus.hpp"
#include "simulated_hid.hpp"
#include "test.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <initializer_list>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace kbm;
using namespace kbm::diag;
using namespace std::chrono_literals;

namespace {
using Hid = console::SimulatedHid;
using Byte = std::uint8_t;
constexpr Byte menu = 0x3a, walk = 0x3b, car = 0x3c, f7 = 0x40, f8 = 0x41;
constexpr Byte tab = 0x2b, q = 0x14, g = 0x0a, w = 0x1a, s = 0x16;
constexpr Byte right = 0x4f, left = 0x50, down = 0x51, up = 0x52;
constexpr unsigned d_up = 0x10, d_right = 0x20, d_down = 0x40, d_left = 0x80;
constexpr unsigned l2 = 0x100, r2 = 0x200, l1 = 0x400, r1 = 0x800, cross = 0x4000;

// A step can make several writes. The guard can write outside step() altogether.
// Keep them all, in order, and exclude rejected attempts.
std::vector<console::HidReport> accepted;
int record(unsigned long op, void* arg) {
    const int result = Hid::call(op, arg);
    if (!result && op == console::hid_insert) accepted.push_back(Hid::report);
    return result;
}

struct Play {
    SimulatedBus bus;
    SimulatedDevice& keyboard = bus.devices["keyboard"];
    SimulatedDevice& mouse = bus.devices["mouse"];
    console::HidPad pad{record, Hid::clock};
    std::unique_ptr<PadTest> test;
    // A permitted press can be stretched or queued after release. Clear its permission on interruption.
    unsigned allowed = 0, seen = 0;
    unsigned dependent = 0, opener = 0;
    bool wheel_has_r1 = false;
    bool shoots = true;  // false: nothing in the trace fires, so R2 may only come with L1, in the wheel
    int checked = 0;
    std::string where;

    explicit Play(Byte mode, Config config = default_config()) {
        CHECK(!has_errors(validate(config)));
        Hid::reset();
        accepted.clear();
        Hid::now = 1s;
        keyboard = simulated_keyboard();
        mouse = device_from_fixture(KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
        PadTestOptions options;
        options.mode = PadTestOptions::Mode::Play;
        options.config = std::move(config);
        test = std::make_unique<PadTest>(pad, bus, std::move(options), [](const std::string&) { return true; },
                                         [](Time dt) { return Hid::now += dt; });
        test->start(Hid::now);
        frames(4);
        keys({mode}); frames(1);
        keys({}); frames(2);
        CHECK(keyboard.initialised && mouse.initialised && Hid::neutral());
    }

    void check() {
        for (const auto& report : accepted) {
            ++checked;
            const auto bits = report.buttons;
            // Q in the weapon wheel is R1 as well, there with L1.
            // So is a notch in the radio on foot, there with Left.
            const bool other_r1 = (wheel_has_r1 && (bits & l1)) || (!shoots && (bits & d_left));
            const auto needs_opener = dependent & ~(other_r1 ? r1 : 0u);
            if ((bits & ~allowed) || ((bits & needs_opener) && !(bits & opener)))
                fail_check(__FILE__, __LINE__, where + " report " + std::to_string(checked) +
                           " buttons " + std::to_string(bits) + " allowed " + std::to_string(allowed) +
                           " required opener " + std::to_string(opener));
            CHECK(shoots || !(bits & r2) || (bits & l1));
            CHECK(bool(report.l2) == bool(bits & l2) && bool(report.r2) == bool(bits & r2));
            CHECK(!(bits & d_left) || !(bits & d_right));
            CHECK(!(bits & d_up) || !(bits & d_down));
            seen |= bits;
        }
        accepted.clear();
        CHECK(checked == Hid::inserted);
    }
    void step(Time elapsed) {
        CHECK(test->step(Hid::now += elapsed));
        check();
    }
    void frames(int count) { for (int i = 0; i < count; ++i) step(8ms); }
    void keys(std::initializer_list<Byte> held) {
        Report packet(8);
        CHECK(held.size() <= 6);
        std::copy(held.begin(), held.end(), packet.begin() + 2);
        keyboard.waiting[0x81].push_back(packet);
    }
    void pointer(Byte buttons, int wheel = 0, Byte x = 0) {
        mouse.waiting[0x81].push_back({buttons, 0, 0, Byte(wheel), x, 0, 0, 0});
    }
    void interrupt(bool reject) {
        allowed = seen = 0;
        if (reject) {
            const int before = checked;
            Hid::refuse_insert = EIO;
            frames(1);
            Hid::refuse_insert = 0;
            CHECK(checked == before);
        } else {
            Hid::now += 110ms;
            pad.watch();
            check();
            CHECK(Hid::neutral());
        }
        frames(3);
    }
    void finish() {
        test->stop("done", Hid::now);
        check();
        CHECK(Hid::removed_neutral && Hid::handle < 0);
    }
};

// Reserve the dependent buttons for a single meaning in each trace. In particular
// F3 fire is on F8 (never sent), eating has no key, Space is absent, and no arrow can fake radio Left.
void layers(bool radio, bool with_tab) {
    auto config = default_config();
    config.edit(Context::Vehicle, Action::Fire) = {Key::F8};
    config.edit(Context::Vehicle, Action::Consume).clear();  // a tap of Q is R1 without the radio
    for (unsigned seed = 1; seed <= 6; ++seed) {
        Play p(radio ? car : walk, config);
        p.where = "seed " + std::to_string(seed);
        p.opener = radio ? d_left : l2;
        p.wheel_has_r1 = with_tab;
        p.shoots = radio;
        p.dependent = radio ? (r1 | cross | (with_tab ? 0u : l1)) : r1;
        p.allowed = d_left | d_right | d_up | d_down | l1 | p.dependent | p.opener;
        if (radio) {
            p.keys({q}); p.frames(36);
            p.pointer(1, -1); p.frames(6);
            p.pointer(0, 1); p.frames(6);
            CHECK((p.seen & (r1 | l1 | cross)) == (r1 | l1 | cross));
        } else {
            p.pointer(2); p.frames(8);
            p.keys({g}); p.frames(6);
            CHECK(p.seen & r1);
        }
        std::mt19937 random(seed);
        const std::array<Byte, 6> bindings{radio ? q : g, right, up, down, radio ? w : left, with_tab ? tab : s};
        unsigned held = 1;
        Byte buttons = radio ? 0 : 2;
        for (int i = 0; i < 500; ++i) {
            const auto event = random() % 12;
            if (event < bindings.size()) {
                held ^= 1u << event;
                Report packet(8);
                std::size_t next = 2;
                for (std::size_t j = 0; j < bindings.size(); ++j)
                    if (held & (1u << j)) packet[next++] = bindings[j];
                if (held & (1u << event)) {
                    if (bindings[event] == w) p.allowed |= r2;
                    if (bindings[event] == s) p.allowed |= l2;
                    if (bindings[event] == q) p.allowed |= d_left;
                    if (bindings[event] == g) p.allowed |= r1;
                    if (bindings[event] == tab) p.allowed |= l1;
                }
                p.keyboard.waiting[0x81].push_back(packet);
            } else if (event < 10) {
                if (event == 6) buttons ^= 2;
                if (event == 7 && radio) buttons ^= 1;
                if (event == 6 && !radio && (buttons & 2)) p.allowed |= l2;
                if (event == 7 && (buttons & 1)) p.allowed |= cross;
                if (event == 8 && radio) p.allowed |= l1;
                if (event == 9 && radio) p.allowed |= r1;
                if (event == 8 && !radio) p.allowed |= l2 | l1;  // other guns in the slot, or L1 with Left: the last station
                if (event == 9 && !radio) p.allowed |= r2 | r1;  // R1: the next station, with Left
                p.pointer(buttons, event == 8 ? 1 : event == 9 ? -1 : 0);
            } else if (event == 10 && random() % 5 == 0) {
                p.interrupt(random() % 2 == 0);
                // Only the directions with a physical arrow have another source.
                p.allowed = d_right | d_up | d_down | (radio ? 0u : d_left);
            } else {
                p.frames(static_cast<int>(random() % 33));
            }
            p.step(Time(1 + random() % 9000));
        }
        p.finish();
    }
}
}  // namespace

TEST(report_radio_controls_always_arrive_with_left) { layers(true, false); }
TEST(report_radio_controls_during_inventory_and_categories) { layers(true, true); }
TEST(report_quick_throw_during_repeated_aim) { layers(false, true); }

TEST(report_radio_and_inventory_opener_change_at_each_frame_offset) {
    auto config = default_config();
    config.edit(Context::Vehicle, Action::Fire) = {Key::F8};
    config.edit(Context::Vehicle, Action::Consume).clear();  // a tap of Q is R1 without the radio
    for (int offset = 1; offset <= 8; ++offset) {
        for (const int event : {-1, 0, 1}) {
            Play p(car, config);
            p.where = "Tab offset " + std::to_string(offset) + " wheel " + std::to_string(event);
            p.allowed = d_left | l1 | r1 | cross | d_up | d_down;
            p.dependent = r1 | cross;
            p.opener = d_left;
            p.keys({q}); p.frames(36);
            p.keys({q, tab}); p.frames(25);
            p.step(offset * 1ms);
            p.pointer(event == 0 ? 1 : 0, event);
            p.frames(12);
            p.finish();
        }
    }
}

TEST(report_wheel_scroll_needs_inventory_even_during_an_opener_gap) {
    for (int offset = 1; offset <= 8; ++offset) {
        auto config = default_config();
        config.edit(Context::Gameplay, Action::Inventory) = {Key::F8};
        Play p(walk, config);
        p.dependent = l2 | r2;
        p.opener = l1;
        p.allowed = p.dependent | l1;
        p.keys({f8}); p.frames(8);
        p.pointer(0, 1); p.frames(1);
        CHECK(p.seen & l2);
        p.keys({}); p.step(offset * 1ms);
        p.keys({f8}); p.step(1ms);
        p.pointer(0, -1); p.frames(12);
        p.finish();
    }
}

TEST(report_quick_throw_needs_aim_across_subframe_gaps) {
    for (int offset = 1; offset <= 8; ++offset) {
        Play p(walk);
        p.opener = l2;
        p.dependent = r1;
        p.allowed = r1 | l2;
        p.pointer(2); p.frames(8);
        p.keys({g}); p.frames(1);
        CHECK(p.seen & r1);
        p.keys({}); p.step(1ms);
        p.pointer(0); p.step(offset * 1ms);
        p.pointer(2); p.step(1ms);
        p.keys({g}); p.frames(14);
        CHECK((Hid::report.buttons & r1) && Hid::report.l2);
        p.finish();
    }
}

namespace {
void gesture(Trigger trigger, bool chord) {
    const bool click = trigger == Trigger::Click;
    auto config = default_config();
    const auto button = click ? cross : r2;
    if (click) config.edit(Context::Menu, Action::Select) = {{Key::MouseLeft, trigger}};
    else config.edit(Context::Gameplay, Action::Fire) = {{Key::F8, trigger, chord ? Key::F7 : Key::Count}};
    std::mt19937 random(711);
    for (bool reject : {true, false}) {
        Play p(click ? menu : walk, config);
        p.where = std::string(trigger_id(trigger)) + (reject ? " rejected" : " stalled");
        const auto press = [&] {
            if (click) p.pointer(1);
            else if (chord) { p.keys({f7}); p.frames(1); p.keys({f7, f8}); }
            else p.keys({f8});
        };
        const auto release = [&] {
            if (click) p.pointer(0);
            else p.keys({});
        };
        for (int trial = 0; trial < 8; ++trial) {
            if (trigger == Trigger::Toggle) p.allowed = button;
            press();
            p.frames(1 + static_cast<int>(random() % 10));
            p.interrupt(reject);
            if (trigger == Trigger::Hold) p.frames(32);
            release();
            p.frames(24);
            // A new press still works. Two taps can leave a delayed pulse behind the first.
            p.allowed = button;
            for (int tap = 0; tap < 2; ++tap) {
                press();
                p.frames(trigger == Trigger::Hold ? 30 : 1);
                release(); p.frames(1);
            }
            CHECK(p.seen & button);
            p.interrupt(reject);
            p.frames(32);
        }
        p.finish();
    }
}
}  // namespace

TEST(report_no_short_fire_after_interruption) { gesture(Trigger::Short, false); }
TEST(report_no_held_fire_after_interruption) { gesture(Trigger::Hold, false); }
TEST(report_no_combination_fire_after_interruption) { gesture(Trigger::Hold, true); }
TEST(report_no_menu_click_after_interruption) { gesture(Trigger::Click, false); }
TEST(report_no_toggle_fire_after_interruption) { gesture(Trigger::Toggle, false); }

TEST(report_walk_survives_interruption_but_fire_does_not) {
    for (bool reject : {true, false}) {
        Play p(walk);
        p.allowed = r2;
        p.keys({w}); p.pointer(1); p.frames(10);
        CHECK(p.seen & r2);
        p.interrupt(reject);
        p.frames(12);
        CHECK(Hid::report.left_y == 0);
        p.keys({}); p.pointer(0); p.frames(8);
        CHECK(Hid::neutral());
        p.finish();
    }
}

TEST(report_interrupted_click_and_drag_share_neither_distance_nor_release) {
    constexpr unsigned circle = 0x2000;
    auto config = default_config();
    config.edit(Context::Menu, Action::Select) = {{Key::MouseLeft, Trigger::Click}};
    config.edit(Context::Menu, Action::BackMenu) = {{Key::MouseLeft, Trigger::Drag}};
    for (bool reject : {false, true}) {
        Play p(menu, config);
        p.pointer(1, 0, 16); p.frames(2);
        p.interrupt(reject);
        p.pointer(1, 0, 16); p.frames(8);
        p.pointer(0); p.frames(8);
        // Crossing 30 counts on one fresh press activates only the drag.
        p.allowed = circle;
        p.pointer(1, 0, 16); p.frames(1);
        p.pointer(1, 0, 16); p.frames(1);
        p.pointer(0); p.frames(8);
        CHECK(p.seen & circle);
        p.allowed = cross;
        p.pointer(1, 0, 16); p.frames(1);
        p.pointer(0); p.frames(1);
        CHECK(p.seen & cross);
        p.finish();
    }
}

TEST(report_each_trigger_requires_a_press_since_the_last_mode_change_or_interruption) {
    for (unsigned seed = 1; seed <= 8; ++seed) {
        Play p(walk);
        p.where = "trigger seed " + std::to_string(seed);
        std::mt19937 random(seed);
        bool driving = false, forward = false, back = false;
        Byte buttons = 0;
        const auto keyboard = [&](Byte mode = 0) { p.keys({Byte(forward ? w : 0), Byte(back ? s : 0), mode}); };
        unsigned reached = 0;
        for (int i = 0; i < 600; ++i) {
            switch (random() % 9) {
                case 0:
                    forward = !forward;
                    if (driving && forward) p.allowed |= r2;
                    keyboard();
                    break;
                case 1:
                    back = !back;
                    if (driving && back) p.allowed |= l2;
                    keyboard();
                    break;
                case 2:
                    buttons ^= 1;
                    if (buttons & 1) p.allowed |= driving ? r1 : r2;
                    p.pointer(buttons);
                    break;
                case 3:
                    buttons ^= 2;
                    if (!driving && (buttons & 2)) p.allowed |= l2;
                    p.pointer(buttons);
                    break;
                case 4:
                    driving = !driving;
                    p.allowed = 0;
                    keyboard(driving ? car : walk);
                    p.step(1ms);
                    keyboard();
                    break;
                case 5: p.interrupt(random() % 2 == 0); break;
                default: p.frames(static_cast<int>(random() % 6)); break;
            }
            p.step(Time(1 + random() % 9000));
            reached |= p.seen;
        }
        CHECK((reached & (l2 | r2 | r1)) == (l2 | r2 | r1));
        p.finish();
    }
}
