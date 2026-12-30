// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/devices.hpp"
#include "kbm/output.hpp"
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <iostream>
#include <latch>
#include <stdexcept>
#include <thread>
#include <vector>

std::size_t allocations();

namespace {
using namespace kbm;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

struct Pad final : PadSink {
    PadState last;
    bool send(const PadState& p, Time) override { last = p; return true; }
};
struct Aim final : AimSink {
    Angles last;
    bool publish(Angles total, std::uint32_t) override { last = total; return true; }
    bool release() override { return true; }
};
struct Source final : GameStateSource {
    GameState state;
    std::optional<GameState> poll(Time now) override { state.time = now; return state; }
};

template<class F> void measure(std::string_view label, std::size_t n, F call) {
    std::vector<std::int64_t> samples(n);
    for (int i = 0; i < 1000; ++i) call();
    const auto before = allocations();
    for (auto& sample : samples) {
        const auto start = Clock::now();
        call();
        const auto stop = Clock::now();
        sample = std::chrono::duration_cast<std::chrono::nanoseconds>(stop - start).count();
    }
    const auto total = allocations() - before;
    std::sort(samples.begin(), samples.end());
    std::cout << label << ',' << n << ',' << samples[(n - 1) / 2] << ',' << samples[n - 1 - n / 100]
              << ',' << samples.back() << ',' << total << '\n';
}

void single(std::size_t n) {
    Time t{};
    Input input;
    DeviceHub hub(input);
    hub.connect(1);
    hub.connect(2);
    hub.key(1, Key::W, true, t);
    bool down = false;
    measure("clock pair", n, [] {});
    measure("hub.mouse", n, [&] { hub.mouse(2, {2, -1}, t += 125us); });
    measure("hub.key", n, [&] { hub.key(1, Key::Space, down = !down, t += 1ms); });
    measure("hub.wheel", n, [&] { hub.wheel(2, 1, t += 1ms); });
    measure("input.view", n, [&] { (void)input.view(t += 1ms); });
    measure("input.ui_state", n, [&] { (void)input.ui_state(t += 16ms); });

    Pad pad;
    Aim aim;
    Source game;
    game.state.context = Context::Gameplay;
    game.state.prompts = std::vector<GamePrompt>{{1, Action::Interact, PadOutput::Triangle},
        {2, Action::WheelEquip, PadOutput::Square}, {3, Action::RadioPower, PadOutput::R1},
        {4, Action::AimDownSight, PadOutput::L3}};
    PadLayout layout;
    for (auto p : *game.state.prompts) layout.at(Context::Gameplay, *p.action) = p.button;
    layout.at(Context::Gameplay, Action::MoveForward) = PadOutput::LeftStickUp;
    PadDriver driver(pad);
    auto s = input.snapshot(t);
    auto known = game.poll(t);
    measure("pad.update", n, [&] {
        known->time = s.time = t += 16ms;
        driver.update(s, layout, known, t);
    });
    GameLink link(input, game, pad, aim, layout);
    measure("link.update 4 prompts", n, [&] { (void)link.update(t += 16ms); });
    if (pad.last.left.y != 1 || link.update(t += 16ms).size() != 4) throw std::runtime_error("inactive benchmark");
}

void contention(std::size_t n, bool loaded) {
    Input input;
    input.key(Key::W, true, 0us);
    std::atomic<bool> stop{false};
    std::latch ready(loaded ? 2 : 0);
    std::vector<std::thread> writers;
    const auto origin = Clock::now();
    const auto now = [&] { return std::chrono::duration_cast<Time>(Clock::now() - origin); };
    std::uint64_t keys = 0, motions = 0;
    if (loaded) {
        writers.emplace_back([&] {
            ready.count_down();
            while (!stop.load(std::memory_order_relaxed)) input.key(Key::J, ++keys % 2 != 0, now());
        });
        writers.emplace_back([&] {
            ready.count_down();
            while (!stop.load(std::memory_order_relaxed)) {
                input.mouse({1, 0}, now());
                ++motions;
            }
        });
    }
    ready.wait();
    bool down = false;
    measure(loaded ? "input.mouse +2" : "input.mouse", n, [&] { input.mouse({1, 1}, now()); });
    measure(loaded ? "input.key +2" : "input.key", n, [&] { input.key(Key::Space, down = !down, now()); });
    measure(loaded ? "input.snapshot +2" : "input.snapshot", n, [&] { (void)input.snapshot(now()); });
    stop.store(true, std::memory_order_relaxed);
    for (auto& w : writers) w.join();
    if (loaded) std::cerr << "Background calls " << keys << " keys, " << motions << " motions\n";
    if (input.snapshot(now()).motion.x != static_cast<std::int64_t>(motions + n + 1000))
        throw std::runtime_error("lost motion");
}
}  // namespace

int main(int argc, char** argv) {
    std::size_t n = 100'000;
    if (argc > 1) {
        const std::string_view text = argv[1];
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, n);
        if (argc != 2 || result.ec != std::errc{} || result.ptr != end || n < 100 || n > 1'000'000) {
            std::cerr << "kbm_bench [samples per row, 100..1000000]\n";
            return 2;
        }
    }
#ifndef NDEBUG
    std::cerr << "Debug build, use Release for measurements\n";
#endif
    std::cout << "operation,samples,p50_ns,p99_ns,max_ns,new_calls\n";
    single(n);
    contention(n, false);
    contention(n, true);
}
