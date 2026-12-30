// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic USB and evdev reports only. No device captures or device I/O.
#include "evdev_decoder.hpp"
#include "kbm/usb.hpp"
#include "../tests/stress/usb_fixtures.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <vector>

std::size_t allocations();

namespace {
using namespace kbm;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
constexpr std::size_t warmup = 1024, samples = 100'096;  // whole 256-report cycles

// Prepare both representations before timing. Each packet moves (+3,-2).
// The mixed stream also alternates the side button every 16 reports, and
// sends opposite wheel steps 128 reports apart.
struct Packet {
    std::array<std::uint8_t, 8> bytes{7,0,3,0,0xfe,0xff,0,0};
    std::array<input_event, 5> events{};
    std::size_t count = 0;
    Time t{};

    void add(unsigned short type, unsigned short code, int value) {
        auto& e = events.at(count++);
        e.input_event_sec = t.count() / 1000000;
        e.input_event_usec = t.count() % 1000000;
        e.type = type;
        e.code = code;
        e.value = value;
    }
    Packet(std::size_t i, Time interval, bool mixed) : t(interval * static_cast<Time::rep>(i + 1)) {
        if (mixed) {
            const bool down = (i / 16) % 2 == 0;
            bytes[1] = down ? 8 : 0;
            if (i % 16 == 0) add(EV_KEY, BTN_SIDE, down ? 1 : 0);
        }
        add(EV_REL, REL_X, 3);
        add(EV_REL, REL_Y, -2);
        if (mixed && i % 128 == 0) {
            const int wheel = i % 256 == 0 ? 1 : -1;
            bytes[6] = static_cast<std::uint8_t>(wheel);
            add(EV_REL, REL_WHEEL, wheel);
        }
        add(EV_SYN, SYN_REPORT, 0);
    }
};

struct Usb {
    Input input;
    DeviceHub hub{input};
    usb::HidDevice device{hub, 7};
    Usb() {
        const auto format = usb::ReportFormat::parse(fixture::wide);
        if (!format) throw std::runtime_error("USB descriptor rejected");
        device.add(0, *format);
    }
    bool send(const Packet& p) { return device.report(0, p.bytes, p.t); }
};
struct Evdev {
    Input input;
    DeviceHub hub{input};
    evdev::Decoder decoder{7, false};
    Evdev() { hub.connect(7); }
    bool send(const Packet& p) {
        evdev::Decoder::Result result{};
        for (std::size_t i = 0; i < p.count; ++i) result = decoder.feed(p.events[i], hub);
        return result.report && result.motion;
    }
};

template<class Adapter>
Snapshot measure(const char* name, int hz, bool mixed, const std::vector<Packet>& packets) {
    Adapter adapter;
    adapter.input.key(Key::F12, true, 0us);
    adapter.input.key(Key::F12, false, 0us);
    std::vector<std::int64_t> durations(samples);
    for (std::size_t i = 0; i < warmup; ++i)
        if (!adapter.send(packets[i])) throw std::runtime_error("warmup report lost");
    const auto start = allocations();
    for (std::size_t i = 0; i < samples; ++i) {
        const auto& p = packets[warmup + i];
        const auto begin = Clock::now();
        const auto ok = adapter.send(p);
        const auto end = Clock::now();
        if (!ok) throw std::runtime_error("report lost");
        durations[i] = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
    }
    const auto calls = allocations() - start;
    std::sort(durations.begin(), durations.end());
    std::cout << name << ',' << hz << ',' << (mixed ? "mixed" : "motion") << ',' << samples << ','
              << durations[(samples - 1) / 2] << ',' << durations[samples - 1 - samples / 100] << ','
              << durations.back() << ',' << calls << '\n';
    const auto result = adapter.input.snapshot(packets.back().t);
    constexpr auto n = static_cast<std::int64_t>(warmup + samples);
    if (result.motion != MouseCounts{3*n, -2*n} || result.wheel || adapter.hub.held().any())
        throw std::runtime_error("incorrect totals");
    return result;
}
}  // namespace

int main() {
    std::cout << "path,hz,stream,reports,p50_ns,p99_ns,max_ns,new_calls\n";
    for (const int hz : {1000,8000}) for (bool mixed : {false,true}) {
        std::vector<Packet> packets;
        packets.reserve(warmup + samples);
        for (std::size_t i = 0; i < warmup + samples; ++i)
            packets.emplace_back(i, Time{1000000 / hz}, mixed);
        const auto usb_state = measure<Usb>("usb", hz, mixed, packets);
        const auto linux_state = measure<Evdev>("evdev", hz, mixed, packets);
        if (usb_state.presses != linux_state.presses || usb_state.releases != linux_state.releases ||
            usb_state.held != linux_state.held) throw std::runtime_error("different button paths");
    }
}
