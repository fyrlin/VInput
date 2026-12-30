// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Random keys, mode keys, unplugging and timing through the play loop. Whatever happens, a
// trigger or a shooting button is only down in a mode if its key was pressed in that mode, on a
// device that has been there since.
#include "pad_test.hpp"
#include "simulated_bus.hpp"
#include "simulated_hid.hpp"
#include "test.hpp"
#include <array>
#include <memory>
#include <random>

using namespace kbm;
using namespace kbm::diag;
using namespace std::chrono_literals;

namespace {
void play_at_random(unsigned first_seed, unsigned last_seed) {
    using Hid = console::SimulatedHid;
    using Byte = std::uint8_t;
    constexpr Byte w = 0x1a, s = 0x16, q = 0x14, right = 0x4f;
    constexpr std::array<Byte, 4> keys{w, s, q, right}, modes{0x3a, 0x3b, 0x3c, 0x3d};
    int fired = 0, drove = 0;
    for (unsigned seed = first_seed; seed <= last_seed; ++seed) {
        std::mt19937 random(seed);
        const auto roll = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
        Hid::reset();
        Hid::now = 1s;
        SimulatedBus bus;
        auto& keyboard = bus.devices["keyboard"];
        auto& mouse = bus.devices["mouse"];
        keyboard = simulated_keyboard();
        mouse = device_from_fixture(KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
        console::HidPad pad{Hid::call, Hid::clock};
        PadTestOptions opt;
        opt.mode = PadTestOptions::Mode::Play;
        opt.limit = 600s;
        const auto write = [](const std::string&) { return true; };
        opt.live = write;
        PadTest test(pad, bus, opt, write, [](Time dt) { return Hid::now += dt; });
        test.start(Hid::now);

        std::array<bool, 4> down{}, fresh{};  // fresh: pressed in this mode, by a device in use
        bool lmb = false, lmb_fresh = false;
        int mode = 0;
        Byte mode_key = 0;
        const auto send_keys = [&] {
            std::vector<Byte> report(8);
            std::size_t at = 2;
            for (std::size_t i = 0; i < 4; ++i) if (down[i]) report[at++] = keys[i];
            if (mode_key) report[at] = mode_key;
            keyboard.waiting[0x81].push_back(report);
        };
        const auto send_mouse = [&](Byte x) { mouse.waiting[0x81].push_back({Byte(lmb), 0, 0, 0, x, 0, 0, 0}); };
        for (int i = 0; i < 1200; ++i) {
            switch (roll(12)) {
                case 0: case 1: case 2: case 3: {
                    if (!keyboard.plugged || !keyboard.initialised) break;
                    const auto k = static_cast<std::size_t>(roll(4));
                    down[k] = !down[k];
                    fresh[k] = down[k];
                    send_keys();
                    break;
                }
                case 4: case 5:
                    if (!mouse.plugged || !mouse.initialised) break;
                    lmb = !lmb;
                    lmb_fresh = lmb;
                    send_mouse(0);
                    break;
                case 6: if (mouse.plugged && mouse.initialised) send_mouse(Byte(roll(100))); break;
                case 7: {
                    if (!keyboard.plugged || !keyboard.initialised) break;
                    const int before = mode;
                    const bool back = roll(2);  // two changes, perhaps within one frame
                    for (const int next : {roll(4), back ? before : -1}) {
                        if (next < 0) break;
                        mode_key = modes[static_cast<std::size_t>(next)];
                        send_keys();
                        CHECK(test.step(Hid::now += Time(1 + roll(3000))));
                        mode_key = 0;
                        send_keys();
                        CHECK(test.step(Hid::now += Time(1 + roll(1000))));
                        if (next != mode) { fresh = {}; lmb_fresh = false; }
                        mode = next;
                    }
                    break;
                }
                case 8: {
                    if (roll(8)) break;
                    auto& device = roll(2) ? mouse : keyboard;
                    if (!device.initialised) break;
                    device.plugged = false;
                    CHECK(test.step(Hid::now += 8ms));
                    if (&device == &mouse) lmb_fresh = false; else fresh = {};
                    device.plugged = true;
                    for (auto& driver : device.drivers) driver.second = true;
                    while (!device.initialised) CHECK(test.step(Hid::now += 8ms));
                    if (roll(2)) {  // still held, or let go meanwhile
                        if (&device == &mouse) lmb = false; else down = {};
                    }
                    if (&device == &mouse) send_mouse(Byte(roll(2))); else send_keys();
                    break;
                }
                case 9:  // the program stalls, and the guard lets go
                    if (roll(8)) break;
                    Hid::now += Time(100'000 + roll(900'000));
                    pad.watch();
                    fresh = {};
                    lmb_fresh = false;
                    break;
                default: break;
            }
            CHECK(test.step(Hid::now += Time(1 + roll(9000))));
            // Up to three taps wait for each other, 68 ms each. Look when they are over.
            if (roll(4)) continue;
            for (int f = 0; f < 32; ++f) CHECK(test.step(Hid::now += 8ms));
            const auto& p = Hid::report;
            const bool r1 = p.buttons & 0x0800, cross = p.buttons & 0x4000, l2 = p.l2 > 0, r2 = p.r2 > 0;
            if (mode == 0) CHECK(!r2 && !l2);
            if (mode == 1) { CHECK(!r2 || lmb_fresh); CHECK(!l2); fired += r2; }
            if (mode == 2) {
                CHECK(!r2 || fresh[0]);
                CHECK(!l2 || fresh[1]);
                CHECK(!r1 || lmb_fresh);
                CHECK(!cross || (lmb_fresh && (p.buttons & 0x0080)));  // radio power, with the radio open in the same frame
                drove += r2;
            }
            if (mode == 3) CHECK(!r2 && !l2 && !r1);
        }
        test.stop("done", Hid::now);
    }
    CHECK(fired > 10 && drove > 10);  // it did not pass by doing nothing
}
}  // namespace

// In parts, so that they can run side by side.
TEST(unintended_no_trigger_without_a_press_in_this_mode_1) { play_at_random(1, 10); }
TEST(unintended_no_trigger_without_a_press_in_this_mode_2) { play_at_random(11, 20); }
TEST(unintended_no_trigger_without_a_press_in_this_mode_3) { play_at_random(21, 30); }
TEST(unintended_no_trigger_without_a_press_in_this_mode_4) { play_at_random(31, 40); }
