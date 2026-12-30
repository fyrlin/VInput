// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// PC processing time. One prebuilt simulated HID report and one GameLink
// update per sample. No wait for a bus, a game tick, a display or a network.
#include "kbm/output.hpp"
#include "kbm/usb.hpp"
#include "../tests/stress/usb_fixtures.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
using namespace kbm;
using Clock = std::chrono::steady_clock;
constexpr std::size_t warmup = 2048, samples = 65536;

struct Source final : GameStateSource {
    std::optional<GameState> poll(Time now) override {
        GameState game;
        game.time = now;
        game.context = Context::Gameplay;
        game.facts.gun_in_hand = true;
        return game;
    }
};
struct Pad final : PadSink {
    Clock::time_point arrived;
    PadState frame;
    unsigned calls = 0;
    bool send(const PadState& next, Time) override {
        arrived = Clock::now();
        ++calls;
        frame = next;
        return true;
    }
};
struct Camera final : AimSink {
    bool publish(Angles, std::uint32_t) override { return true; }
    bool release() override { return true; }
};
struct Packet {
    std::uint8_t interface;
    std::array<std::uint8_t, 8> bytes;
    Time t;
    PadState expected;
};

void run(int hz, bool mixed) {
    Input input;
    DeviceHub hub(input);
    usb::HidDevice device(hub, 1);
    device.add(0, usb::ReportFormat::parse(fixture::keyboard).value());
    device.add(1, usb::ReportFormat::parse(fixture::wide).value());
    Source source;
    Pad pad;
    Camera camera;
    PadLayout layout;
    layout.at(Context::Gameplay, Action::MoveForward) = PadOutput::LeftStickUp;
    layout.at(Context::Gameplay, Action::Fire) = PadOutput::R2;
    GameLink link(input, source, pad, camera, std::move(layout));
    input.key(Key::F12, true, Time{0});
    input.key(Key::F12, false, Time{0});
    link.update(Time{0});
    link.update(Time{0});

    std::vector<Packet> stream(warmup + samples);
    bool walking = false, shooting = false;
    for (std::size_t i = 0; i < stream.size(); ++i) {
        auto& p = stream[i];
        p.t = Time{1000000 / hz} * static_cast<Time::rep>(i + 1);
        if (mixed && i % 2 == 0) {
            walking = i % 16 < 8;
            p.interface = 0;
            p.bytes = {0, 0, static_cast<std::uint8_t>(walking ? 0x1a : 0), 0, 0, 0, 0, 0};
        } else {
            shooting = mixed && i % 8 < 4;
            p.interface = 1;
            p.bytes = {7, static_cast<std::uint8_t>(shooting), 3, 0, 0xfe, 0xff, 0, 0};
        }
        p.expected.left.y = walking ? 1 : 0;
        p.expected.r2 = shooting ? 1 : 0;
        p.expected.buttons.set(index(PadOutput::R2), shooting);
    }
    std::vector<std::int64_t> durations(samples);
    for (std::size_t i = 0; i < stream.size(); ++i) {
        const auto& p = stream[i];
        pad.calls = 0;
        const auto before = Clock::now();
        const auto decoded = device.report(p.interface, p.bytes, p.t);
        link.update(p.t);
        if (!decoded || pad.calls != 1 || pad.frame != p.expected)
            throw std::runtime_error("incorrect frame at packet " + std::to_string(i));
        if (i >= warmup)
            durations[i - warmup] = std::chrono::duration_cast<std::chrono::nanoseconds>(pad.arrived - before).count();
    }
    std::sort(durations.begin(), durations.end());
    std::cout << hz << ',' << (mixed ? "mixed" : "motion") << ',' << samples << ','
              << durations[(samples - 1) / 2] << ',' << durations[samples - 1 - samples / 100] << ',' << durations.back() << '\n';
}
}  // namespace

int main() {
    std::cout << "hz,stream,reports,p50_ns,p99_ns,max_ns\n";
    for (const int hz : {1000, 8000}) for (bool mixed : {false, true}) run(hz, mixed);
}
