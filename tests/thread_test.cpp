// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Meaningful on its own; run under the tsan preset to detect data races as well.
#include "kbm/input.hpp"
#include "test.hpp"
#include <atomic>
#include <thread>
using namespace kbm;
using namespace std::chrono_literals;

TEST(concurrent_producers_and_consumers_agree) {
    constexpr int events = 20000;
    Input input;
    const auto start = input.snapshot(0us);
    input.key(Key::W, true, 0us);  // keyboard and mouse active from the start
    std::atomic<int> producers{3};
    std::atomic<bool> torn{false};
    const auto now = [](int i) { return Time{i}; };

    const auto consume = [&](Frame& sum) {
        FrameReader reader(start);
        for (bool last = false;;) {
            last = producers == 0;  // read once more after the producers stop
            const auto s = input.snapshot(0us);
            // Each event moves both axes equally, so unequal axes mean a torn read.
            if (s.motion.x != s.motion.y || std::abs(s.aim.yaw + s.aim.pitch) > 1e-9) torn = true;
            const auto f = reader.read(s);
            sum.motion.x += f.motion.x;
            sum.presses[index(Action::Jump)] += f.presses[index(Action::Jump)];
            sum.wheel += f.wheel;
            if (last) break;
        }
    };
    Frame a, b;
    {
        std::vector<std::jthread> threads;
        threads.emplace_back([&] { for (int i = 0; i < events; ++i) input.mouse({1, 1}, now(i)); --producers; });
        threads.emplace_back([&] { for (int i = 0; i < events; ++i) input.key(Key::Space, i % 2 == 0, now(i)); --producers; });
        threads.emplace_back([&] {
            for (int i = 0; i < events; ++i) {
                input.wheel(1, now(i));
                if (i % 100 == 0) { input.set_config(input.config(), now(i)); (void)input.ui_state(now(i)); }
            }
            --producers;
        });
        threads.emplace_back([&] { consume(a); });
        threads.emplace_back([&] { consume(b); });
    }
    CHECK(!torn);
    for (const auto& f : {a, b}) {
        CHECK(f.motion.x == events && f.wheel == events);
        CHECK(f.presses[index(Action::Jump)] == events / 2);
    }
}
