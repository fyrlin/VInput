// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The diagnostic with simulated devices, to try its output and its viewer on a PC. Reads no
// real device.   usage: kbm_diag_simulated [list|watch] [SECONDS]
#include "../apps/console/output.hpp"
#include "diagnostic.hpp"
#include "simulated_bus.hpp"
#include <cmath>
#include <cstdlib>

using namespace std::chrono_literals;

int main(int argc, char** argv) {
    using namespace kbm::diag;
    catch_signals();
    if (!bound_output()) return 1;
    Options options;
    options.watch = argc < 2 || std::string(argv[1]) != "list";
    options.version = KBM_VERSION;
    options.system = "simulated";
    if (argc > 2) options.limit = std::chrono::seconds(std::max(1, std::atoi(argv[2])));

    SimulatedBus bus;
    auto& mouse = bus.devices["/dev/ugen0.2"] = device_from_fixture(KBM_SOURCE_DIR "/fixtures/usb/razer-basilisk-v3-pro.txt", {0x1532, 0x00ab});
    auto& keyboard = bus.devices["/dev/ugen0.3"] = simulated_keyboard();
    Diagnostic diagnostic(bus, options, write_line, wait);
    const auto begin = now();
    diagnostic.start(begin);
    long step = 0;
    for (kbm::Time t = begin;;) {
        t = wait(1ms);
        // A circle, a click of the wheel each second, and one key after another.
        for (; step < (t - begin) / 1ms; ++step) {
            const double a = static_cast<double>(step) / 500;
            const auto x = static_cast<std::uint16_t>(std::lround(8 * std::cos(a))), y = static_cast<std::uint16_t>(std::lround(8 * std::sin(a)));
            const auto low = [](std::uint16_t v) { return static_cast<std::uint8_t>(v & 0xff); };
            const auto high = [](std::uint16_t v) { return static_cast<std::uint8_t>(v >> 8); };
            mouse.waiting[0x81].push_back({static_cast<std::uint8_t>(step / 1000 % 4 == 1), 0, 0, static_cast<std::uint8_t>(step % 1000 == 0), low(x), high(x), low(y), high(y)});
            constexpr std::uint8_t w_a_s_d[] = {0x1a, 0x04, 0x16, 0x07};
            if (step % 500 == 0) keyboard.waiting[0x81].push_back({static_cast<std::uint8_t>(step / 2000 % 2 ? 2 : 0), 0, step % 1000 ? std::uint8_t{0} : w_a_s_d[step / 1000 % 4], 0, 0, 0, 0, 0});
        }
        if (stop_requested) diagnostic.stop("signal", t);
        if (!diagnostic.step(t)) return 0;
    }
}
