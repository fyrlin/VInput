// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Simulated reports only. A sensor can consistently misidentify the game.
// These checks concern the transition and the keys actually pressed in a mode.
#include "kbm/context_rules.hpp"
#include "kbm/layouts.hpp"
#include "kbm/output.hpp"
#include "test.hpp"
#include <array>
#include <random>

using namespace kbm;
using namespace std::chrono_literals;

namespace {
GameFacts report(bool car) {
    GameFacts f;
    f.in_vehicle = car;
    return f;
}
struct Sensor : FactSource {
    std::optional<GameFacts> sample;
    Time skew{};
    bool frozen = false;
    std::optional<GameFacts> read(Time now) override {
        if (sample && !frozen) sample->time = now + skew;
        return sample;
    }
};
struct Pad : PadSink {
    PadState last;
    bool send(const PadState& s, Time) override { last = s; return true; }
    bool car_fire() const { return last.buttons[index(PadOutput::R1)]; }
};

// Track fresh key downs independently of Input, including changes seen
// between two pad reports. A short tap can still have a queued pulse.
struct Session : GameStateSource {
    Sensor sensor;
    AutomaticContext automatic{sensor, AutomaticContext::default_settle, ContextRules::Partial};
    AssumableSource source{&automatic, AssumableSource::Lasts::UntilCleared};
    Input input;
    Pad pad;
    GameLink link{input, *this, pad, candidate_layout()};
    Time t{};
    std::optional<Context> observed;
    static constexpr std::array keys{Key::W, Key::S, Key::MouseLeft};
    std::array<bool, keys.size()> down{}, pressed{};

    explicit Session(bool car) {
        sensor.sample = report(car);
        input.key(Key::F12, true, t);
        input.key(Key::F12, false, t);
        for (int i = 0; i < 12; ++i) tick();
        CHECK(observed == (car ? Context::Vehicle : Context::Gameplay));
        CHECK(automatic.assumed());
    }
    std::optional<GameState> poll(Time now) override {
        auto state = source.poll(now);
        const auto next = is_fresh(state, now) ? state->context : std::nullopt;
        if (!next || next != observed) pressed = {};
        observed = next;
        return state;
    }
    void toggle(std::size_t i) {
        down[i] = !down[i];
        if (down[i] && observed) pressed[i] = true;
        input.key(keys[i], down[i], t += 1ms);
    }
    void tick(Time dt = 8ms) {
        link.update(t += dt);
        if (!observed) CHECK(pad.last == PadState{});
        const bool car = observed == Context::Vehicle;
        const bool foot = observed == Context::Gameplay;
        if (!source.assumed()) {
            CHECK(observed == automatic.answer().context);
            CHECK(automatic.assumed() == automatic.answer().assumed);
        }
        CHECK(!pad.car_fire() || (car && pressed[2]));
        CHECK(pad.last.l2 == 0 || (car && pressed[1]));
        CHECK(pad.last.r2 == 0 || (car && pressed[0]) || (foot && pressed[2]));
    }
};
}  // namespace

TEST(partial_context_flicker_drops_held_keys_and_queued_shots) {
    for (bool car : {true, false}) {
        Session s(car);
        s.toggle(0);
        s.toggle(2);
        s.tick();
        CHECK(s.pad.last.r2 == 1);
        for (int i = 0; i < 32; ++i) {
            // The opposite answer arrives 49 ms later, just before settling.
            s.sensor.sample = report(i % 2 == 0 ? !car : car);
            s.tick(1ms);
            CHECK(!s.observed);
            s.toggle(2);
            s.toggle(2);
            s.tick(47ms);
            CHECK(!s.observed);
        }
        // W and the mouse button are both still down. Walking may resume,
        // but R1 and R2 must wait for another press.
        s.sensor.sample = report(!car);
        for (int i = 0; i < 48; ++i) s.tick();
        CHECK(s.observed == (car ? Context::Gameplay : Context::Vehicle));
        CHECK(s.pad.last.r2 == 0 && !s.pad.car_fire());
    }
}

TEST(partial_context_frozen_reports_require_fresh_facts_and_a_fresh_press) {
    for (bool car : {true, false}) {
        Session s(car);
        const std::size_t key = car ? 0 : 2;
        s.toggle(key);
        s.tick();
        CHECK(s.pad.last.r2 == 1);
        s.sensor.frozen = true;
        for (int i = 0; i < 32; ++i) s.tick();
        CHECK(!s.observed && s.automatic.why() == NoContext::NoFacts);

        s.sensor.frozen = false;
        s.tick();
        s.sensor.frozen = true;
        for (int i = 0; i < 10; ++i) {
            s.tick();
            CHECK(!s.observed && s.automatic.why() == NoContext::Settling);
        }
        s.sensor.frozen = false;
        for (int i = 0; i < 12; ++i) s.tick();
        CHECK(s.observed == (car ? Context::Vehicle : Context::Gameplay));
        CHECK(s.pad.last.r2 == 0);
        s.toggle(key);
        s.tick();
        s.toggle(key);
        s.tick();
        CHECK(s.pad.last.r2 == 1);
    }
}

TEST(partial_context_noise_never_reuses_a_shot_or_pedal_from_an_earlier_mode) {
    int driving = 0, shooting = 0, on_foot = 0, neutral = 0, manual = 0;
    for (unsigned seed = 0; seed < 8; ++seed) {
        std::mt19937 random(seed);
        Session s(seed % 2 == 0);
        const auto change = [&] {
            auto f = report(random() % 2 == 0);
            s.sensor.skew = 0us;
            s.sensor.frozen = false;
            switch (random() % 16) {
                case 0: s.sensor.sample.reset(); return;
                case 1: s.sensor.frozen = true; return;
                case 2: s.sensor.skew = 1us; break;
                case 3: s.sensor.skew = -game_state_lifetime - 1us; break;
                case 4: f.paused = true; break;
                case 5: f.map_open = true; break;
                case 6: f.minigame = "hotwire"; break;
                case 7: f.alive = false; break;
                case 8: f.seat = Seat::GettingIn; break;
                case 9: f = {}; break;
                case 10: f.gameplay_camera = false; break;
                case 11: f.gameplay_camera = true; break;
                case 12: f.seat = Seat::None; break;
                case 13: f.in_control = false; break;
                default: break;
            }
            s.sensor.sample = f;
        };
        for (int i = 0; i < 4096; ++i) {
            if (random() % 16 == 0) change();
            if (random() % 64 == 0) {
                switch (random() % 7) {
                    case 0: s.source.assume(Context::Menu); break;
                    case 1: s.source.assume(Context::Gameplay); break;
                    case 2: s.source.assume(Context::Vehicle); break;
                    case 3: s.source.assume(Context::Minigame, "hotwire"); break;
                    default: s.source.assume(std::nullopt); break;
                }
                s.link.refresh(s.t += 1ms);
            }
            if (random() % 5 == 0) s.toggle(random() % s.keys.size());
            if (random() % 7 == 0) s.link.refresh(s.t += 1ms);
            if (random() % 8 == 0) s.toggle(random() % s.keys.size());
            try {
                s.tick(Time{3000 + static_cast<int>(random() % 10001)});
            } catch (const std::exception& e) {
                fail_check(__FILE__, __LINE__, "seed " + std::to_string(seed) + " step " + std::to_string(i) + " " + e.what());
            }
            if (s.source.assumed()) {
                CHECK(s.observed == s.source.assumed());
                ++manual;
                continue;
            }
            neutral += !s.observed;
            driving += s.observed == Context::Vehicle && s.pad.last.r2 > 0;
            shooting += s.pad.car_fire();
            on_foot += s.observed == Context::Gameplay && s.pad.last.r2 > 0;
        }
    }
    CHECK(driving > 100 && shooting > 100 && on_foot > 100 && neutral > 100 && manual > 100);
}
