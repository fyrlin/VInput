// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "scenarios.hpp"
#include "kbm/devices.hpp"
#include "kbm/output.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <sstream>
#include <utility>

namespace stress {
using namespace kbm;
using namespace std::chrono_literals;
using A = Action;
using K = Key;
using C = Context;
using P = PadOutput;

std::string describe(Event e) {
    constexpr std::string_view names[]{"key", "tap", "combo", "replug", "wheel", "move", "frame", "drain",
        "controller", "stick", "focus", "capture", "context", "facts", "radial", "rebind", "invalid", "reports", "eviction", "threshold", "recovery", "equip", "capacity", "handoff", "hold"};
    std::ostringstream s;
    s << '+' << e.delay.count() << "us " << names[index(e.op)] << " id=" << e.id << " value=" << e.value;
    if (e.key != K::Count) s << ' ' << key_name(e.key);
    return s.str();
}

namespace {
int draw(std::mt19937& rng, int range) {
    return static_cast<int>(rng() % static_cast<unsigned>(range));
}
template<class T, std::size_t N> T pick(std::mt19937& rng, const T (&choices)[N]) {
    return choices[rng() % N];
}
Time interval(std::mt19937& rng) {
    constexpr Time times[]{0us, 125us, 4ms, 8333us, 16667us, 33333us, 100ms, 219999us, 220ms, 220001us, 501ms};
    return pick(rng, times);
}

void check(bool ok, std::string_view what, std::string detail = {}) {
    if (!ok) throw Failure{std::string(what), std::move(detail)};
}
template<class F> void replay(std::span<const Event> trace, F apply) {
    for (std::size_t i = 0; i < trace.size(); ++i) {
        try {
            apply(trace[i]);
        } catch (Failure& f) {
            f.step = i;
            throw;
        }
    }
}

Config bindings() {
    auto c = default_config();
    c.edit(C::Gameplay, A::Interact) = {{K::J, Trigger::Short}};
    c.edit(C::Gameplay, A::Reload) = {{K::J, Trigger::Hold}};
    c.edit(C::Gameplay, A::Melee) = {{K::K, Trigger::Toggle, K::LCtrl}};
    c.edit(C::Gameplay, A::Ping) = {K::K};
    c.edit(C::Gameplay, A::PickUp) = {{K::E, Trigger::Press, K::LCtrl}};
    c.edit(C::Gameplay, A::Inventory) = {K::Tab};  // the model opens it at once
    c.edit(Layer::WeaponWheel, A::WheelEquip) = {};  // the model has Space for jumping only
    return c;
}

struct Sink final : PadSink {
    PadState last;
    bool accept = true;
    unsigned calls = 0;
    bool send(const PadState& state, Time) override {
        ++calls;
        last = state;
        return accept;
    }
};

struct Rig {
    Input input;
    DeviceHub hub{input};
    PadLayout layout;
    Sink sink;
    PadDriver driver{sink};
    GameState game;
    Time now{};
    bool retry = false;

    explicit Rig(Config config = bindings()) : input(std::move(config)) {
        for (auto c : {C::Gameplay, C::Vehicle}) {
            layout.at(c, A::Fire) = P::R2;
            layout.at(c, A::Aim) = P::L2;
            layout.at(c, A::Inventory) = P::L1;
            layout.at(c, A::WheelNextItem) = P::Options;
            layout.at(c, A::RadioPower) = P::Create;
            layout.at(c, A::PreviousWeapon) = P::Up;
            layout.at(c, A::NextWeapon) = P::Down;
        }
        layout.at(C::Gameplay, A::Jump) = P::Cross;
        layout.at(C::Gameplay, A::Interact) = P::Triangle;
        layout.at(C::Gameplay, A::Reload) = P::Square;
        layout.at(C::Gameplay, A::Melee) = P::R1;
        layout.at(C::Gameplay, A::Ping) = P::Circle;
        layout.at(C::Gameplay, A::PickUp) = P::Left;
        layout.at(C::Gameplay, A::Punch) = P::R3;
        layout.at(C::Gameplay, A::MoveForward) = P::LeftStickUp;
        layout.at(C::Vehicle, A::Accelerate) = P::LeftStickUp;
        layout.at(C::Vehicle, A::ReplyPositive) = P::Triangle;
        layout.at(C::Map, A::SetWaypoint) = P::Cross;
        layout.at(C::Phone, A::NavRight) = P::Right;
        layout.at(C::Minigame, A::MinigamePrimary) = P::R2;
        layout.at(C::Minigame, A::MinigameSecondary) = P::L2;
        game.context = C::Gameplay;
        connect();
        tap(0, K::F12);
        frame();
    }
    void connect() {
        for (int id = 0; id < 4; ++id) hub.connect(id);
    }
    void tap(int id, K key) {
        hub.key(id, key, true, now);
        hub.key(id, key, false, now);
    }
    void replug(int id) {
        hub.disconnect(id, now);
        hub.connect(id);
    }
    // A real driver writes exactly once even when the frame is rejected.
    PadState frame(int mode = 0) {
        auto g = game;
        g.time = now;
        if (mode == 1) g.context.reset();
        if (mode == 2) g.time -= 251ms;
        if (mode == 3) g.time += 1us;
        sink.accept = mode != 4;
        const auto calls = sink.calls;
        const auto s = input.snapshot(now);
        const bool sent = driver.update(s, layout, g, now);
        check(sink.calls == calls + 1 && sent == sink.accept, "send count or status");
        const auto& p = sink.last;
        if (retry || !s.focused || s.capture.waiting || s.device == Device::Controller || (mode >= 1 && mode <= 3))
            check(p == PadState{}, "non-neutral interrupted frame", p.buttons.to_string());
        retry = !sent;
        if (s.layers[index(Layer::WeaponWheel)])
            check((p.r2 == 0 || layout.at(s.context, A::WheelNextItem).has(P::R2)) &&
                  p.l2 == 0 && !p.buttons[index(P::R3)], "combat while wheel open");
        check(std::hypot(p.left.x, p.left.y) <= 1.000001 && std::hypot(p.right.x, p.right.y) <= 1.000001,
              "stick outside unit circle");
        check(p.l2 >= 0 && p.l2 <= 1 && p.r2 >= 0 && p.r2 <= 1 &&
              p.buttons[index(P::L2)] == (p.l2 > 0) && p.buttons[index(P::R2)] == (p.r2 > 0), "invalid trigger");
        return p;
    }
};

// A small keyboard with just six keys. Each rising edge is due at the first free frame.
// Releases need one visible frame between presses. The queue holds three.
struct Button {
    bool held = false, down = false;
    int due = 0;
    void press() { held = true; due = std::min(3, due + 1); }
    bool sample() {
        if (due == 0) return down = down && held;
        if (down) return down = false;
        --due;
        return down = true;
    }
};

Trace keys(std::mt19937& rng, int steps) {
    Trace trace;
    constexpr K choices[]{K::Space, K::J, K::Tab, K::MouseLeft, K::LCtrl, K::K};
    for (int i = 0; i < steps; ++i) {
        const int n = draw(rng, 14);
        for (int k = 0; k < n; ++k) {
            const auto key = pick(rng, choices);
            const int id = draw(rng, 2) + (is_mouse_button(key) ? 2 : 0);
            trace.push_back({Op::Key, id, draw(rng, 2), key, draw(rng, 5) ? 125us : interval(rng)});
        }
        trace.push_back({Op::Frame, 0, 0, K::Count, interval(rng)});
    }
    return trace;
}

void buttons(std::span<const Event> trace) {
    Rig r;
    r.layout.at(C::Gameplay, A::WheelNextItem) = {};
    std::array<unsigned, key_count> owners{};
    std::array<Button, pad_output_count> model{};
    auto& short_key = model[index(P::Triangle)];
    auto& long_key = model[index(P::Square)];
    auto& wheel = model[index(P::L1)];
    auto& fire = model[index(P::R2)];
    auto& toggle = model[index(P::R1)];
    auto& plain = model[index(P::Circle)];
    unsigned firing = 0;
    Time began{}, expires{};
    replay(trace, [&](Event e) {
        r.now += e.delay;
        if (owners[index(K::J)] && !long_key.held && r.now - began >= 220ms) long_key.press();
        if (r.now >= expires) short_key.held = false;
        if (e.op == Op::Frame) {
            PadState expected;
            for (std::size_t b = 0; b < model.size(); ++b) expected.buttons[b] = model[b].sample();
            expected.r2 = expected.buttons[index(P::R2)] ? 1 : 0;
            const auto actual = r.frame();
            if (actual != expected)
                throw Failure{"pad differs from keys", "expected " + expected.buttons.to_string() + " got " + actual.buttons.to_string()};
            return;
        }
        const bool down = e.value != 0;
        r.hub.key(e.id, e.key, down, r.now);
        auto& mask = owners[index(e.key)];
        const bool before = mask != 0;
        const auto bit = 1u << e.id;
        if (down == ((mask & bit) != 0)) return;
        mask = down ? mask | bit : mask & ~bit;
        if (e.key == K::MouseLeft) {
            // A new mouse may fire after the wheel closes even if another still holds a stale button.
            if (down && !wheel.held && !(firing & bit)) {
                if (!firing) fire.press();
                firing |= bit;
            }
            firing &= mask;
            fire.held = firing != 0;
            return;
        }
        if (before == (mask != 0)) return;
        if (e.key == K::J) {
            if (down) began = r.now;
            else if (long_key.held) long_key.held = false;
            else { short_key.press(); expires = r.now + 120ms; }
        } else if (e.key == K::K) {
            if (!down) plain.held = false;
            else if (!owners[index(K::LCtrl)]) plain.press();
            else if (toggle.held) toggle.held = false;
            else toggle.press();
        } else if (e.key == K::Tab) {
            if (down) { wheel.press(); firing = 0; fire.held = false; fire.due = 0; }
            else wheel.held = false;
        } else if (e.key == K::Space) {
            auto& jump = model[index(P::Cross)];
            if (down) jump.press();
            else jump.held = false;
        }
    });
}

// Keep a receipt for each completed tap, including both ends of a chord.
// Unplugging removes just those receipts. Reusing an id starts a new device.
Trace bursts(std::mt19937& rng, int steps) {
    Trace trace;
    for (int i = 0; i < steps; ++i) {
        const int n = 1 + draw(rng, 12);
        for (int k = 0; k < n; ++k) {
            const int id = draw(rng, 2);
            switch (draw(rng, 12)) {
                case 0: case 1: case 2: trace.push_back({Op::Replug, draw(rng, 4)}); break;
                case 3: trace.push_back({Op::Combo, id, 1 - id, K::K}); break;
                case 4: trace.push_back({Op::Combo, id, 1 - id, K::E}); break;
                case 5: trace.push_back({Op::Tap, id, 0, K::K}); break;
                case 6: trace.push_back({Op::Tap, id, 2 + id, K::Tab}); break;
                case 7: trace.push_back({Op::Tap, id + 2, 0, K::MouseLeft}); break;
                case 8: case 9: trace.push_back({Op::Wheel, id + 2, 1}); break;
                default: trace.push_back({Op::Tap, id, 0, K::Space}); break;
            }
        }
        trace.push_back({Op::Drain, 0, 0, K::Count, interval(rng)});
    }
    return trace;
}

void devices(std::span<const Event> trace) {
    Rig r;
    r.layout.at(C::Gameplay, A::WheelNextItem) = P::R2;
    struct Receipt { P button; int id, modifier = -1; };
    std::vector<Receipt> pending;
    bool toggled = false;
    replay(trace, [&](Event e) {
        r.now += 125us;
        if (e.op == Op::Replug) {
            r.replug(e.id);
            std::erase_if(pending, [&](auto p) { return p.id == e.id || p.modifier == e.id; });
            if (e.id < 2) toggled = false;  // the toggle always needs both keyboards
        } else if (e.op == Op::Combo) {
            r.hub.key(e.value, K::LCtrl, true, r.now);
            r.tap(e.id, e.key);
            r.hub.key(e.value, K::LCtrl, false, r.now);
            if (e.key == K::K) {
                toggled = !toggled;
                if (toggled) pending.push_back({P::R1, e.id, e.value});
            } else pending.push_back({P::Left, e.id, e.value});
        } else if (e.op == Op::Wheel) {
            r.hub.wheel(e.id, 1, r.now);
            pending.push_back({P::Up, e.id});
        } else if (e.op == Op::Tap && e.key == K::Tab) {
            r.hub.key(e.id, K::Tab, true, r.now);
            r.tap(e.value, K::MouseLeft);
            r.hub.key(e.id, K::Tab, false, r.now);
            std::erase_if(pending, [](auto p) { return p.button == P::R2 || p.button == P::Left; });  // shots and pickups
            pending.push_back({P::L1, e.id});
        } else if (e.op == Op::Tap) {
            r.tap(e.id, e.key);
            const auto button = e.key == K::MouseLeft ? P::R2 : e.key == K::K ? P::Circle : P::Cross;
            pending.push_back({button, e.id});
        } else {
            std::array<int, pad_output_count> rises{};
            PadState last = r.sink.last;
            for (int i = 0; i < 8; ++i) {
                r.now += e.delay;
                auto p = r.frame();
                for (std::size_t b = 0; b < rises.size(); ++b)
                    if (p.buttons[b] && !last.buttons[b]) ++rises[b];
                last = p;
            }
            for (auto button : {P::R2, P::R1, P::L1, P::Left, P::Circle, P::Cross, P::Up}) {
                int count = 0;
                for (auto p : pending) if (p.button == button) ++count;
                const int expected = std::min(count, 3);
                const auto actual = rises[index(button)];
                if (actual != expected)
                    throw Failure{"unplugged or missing press on output " + std::to_string(index(button)),
                                  "expected " + std::to_string(expected) + " got " + std::to_string(actual)};
            }
            PadState expected;
            expected.buttons[index(P::R1)] = toggled;
            check(last == expected, "stuck output or wrong toggle owner",
                  "expected " + expected.buttons.to_string() + " got " + last.buttons.to_string());
            pending.clear();
        }
    });
}

Trace changes(std::mt19937& rng, int steps) {
    Trace trace;
    constexpr K choices[]{K::J, K::K, K::Tab, K::W, K::MouseLeft, K::MouseRight, K::H,
                          K::LCtrl, K::E, K::LAlt, K::Q, K::MouseLeft, K::Tab, K::Space};
    constexpr C scenes[]{C::Gameplay, C::Vehicle, C::Gameplay, C::Phone, C::Map, C::Minigame};
    for (int i = 0; i < steps; ++i) {
        const auto key = pick(rng, choices);
        const int id = draw(rng, 2) + (is_mouse_button(key) ? 2 : 0);
        const int mouse = 2 + draw(rng, 2);
        Event e{Op::Key, id, draw(rng, 2), key};
        switch (draw(rng, 48)) {
            case 0: e = {Op::Rebind, 0, draw(rng, 2)}; break;
            case 1: e = {Op::Invalid, 0, draw(rng, 4)}; break;
            case 2: case 3: e = {Op::Focus, 0, draw(rng, 2)}; break;
            case 4: e = {Op::Capture, 0, draw(rng, 2)}; break;
            case 5: e = {Op::Controller}; break;
            case 6: e = {Op::Stick, 0, draw(rng, 2)}; break;
            case 7: case 8: e = {Op::Context, draw(rng, 4), static_cast<int>(pick(rng, scenes))}; break;
            case 9: case 10: case 11: e = {Op::Facts, 0, draw(rng, 6)}; break;
            case 12: case 13: e = {Op::Radial, 0, draw(rng, 2)}; break;
            case 14: case 15: case 16: e = {Op::Replug, draw(rng, 4)}; break;
            case 17: case 18: case 19: e = {Op::Wheel, mouse, draw(rng, 17) - 8}; break;
            case 20: case 21: case 22: case 23: e = {Op::Move, mouse, draw(rng, 801) - 400}; break;
            case 24: e = {Op::Frame, 0, 1 + draw(rng, 4)}; break;
            case 25: case 26: case 27: case 28: case 29: case 30: case 31: e = {Op::Frame}; break;
            default: break;
        }
        e.delay = interval(rng);
        trace.push_back(e);
    }
    trace.push_back({Op::Focus});
    trace.push_back({Op::Frame});
    return trace;
}

void invalid(Rig& r, int kind) {
    const auto before = r.input.view(r.now);
    auto c = *before.config;
    switch (kind) {
        case 0: c.mouse.sensitivity = std::numeric_limits<double>::quiet_NaN(); break;
        case 1: c.gestures.hold_ms = -1; break;
        case 2: c.edit(C::Gameplay, A::Fire) = {{K::WheelUp, Trigger::Hold}}; break;
        default: c.edit(C::Gameplay, A::Pause).clear(); break;
    }
    check(has_errors(r.input.set_config(std::move(c), r.now)), "accepted invalid config");
    const auto after = r.input.view(r.now);
    check(after.snapshot.config_revision == before.snapshot.config_revision && *after.config == *before.config &&
          after.snapshot.held == before.snapshot.held, "rejected config changed state");
}

void mixed(std::span<const Event> trace) {
    Rig r;
    bool focused = true;
    replay(trace, [&](Event e) {
        r.now += e.delay;
        switch (e.op) {
            case Op::Key: if (focused) r.hub.key(e.id, e.key, e.value != 0, r.now); break;
            case Op::Move: if (focused) r.hub.mouse(e.id, {e.value, -e.value / 2}, r.now); break;
            case Op::Wheel: if (focused) r.hub.wheel(e.id, e.value / 4., r.now); break;
            case Op::Controller: r.input.controller_button(r.now); break;
            case Op::Stick: r.input.controller_stick(e.value, r.now); break;
            case Op::Replug: if (focused) r.replug(e.id); break;
            case Op::Focus:
                if (!e.value) r.hub.focus_lost(r.now);
                else if (!focused) { r.connect(); r.hub.focus_gained(r.now); }
                focused = e.value != 0;
                break;
            case Op::Capture:
                if (e.value) r.input.start_capture(r.now, 500ms);
                else r.input.cancel_capture(r.now);
                break;
            case Op::Context: {
                constexpr const char* names[]{"fishing", "lockpicking", "pool", "gym"};
                r.game.context = static_cast<C>(e.value);
                if (r.game.context == C::Minigame) r.game.minigame.emplace(names[e.id]);
                else r.game.minigame.reset();
                r.input.set_context(*r.game.context, r.now);
                break;
            }
            case Op::Facts: {
                Facts facts;
                if (e.value == 1) facts.gun_in_hand = false;
                if (e.value == 2 || e.value == 3) facts.radio_open = e.value == 2;
                if (e.value == 4 || e.value == 5) facts.wheel_open = e.value == 4;
                r.input.set_facts(facts, r.now);
                break;
            }
            case Op::Radial:
                if (e.value) r.input.open_radial(8, r.now);
                else r.input.close_radial(true, r.now);
                break;
            case Op::Invalid: invalid(r, e.value); break;
            case Op::Rebind: {
                auto c = bindings();
                c.edit(C::Gameplay, A::Fire) = {e.value ? K::MouseLeft : K::H};
                check(!has_errors(r.input.set_config(c, r.now)) && r.input.config() == c, "valid rebind failed");
                break;
            }
            case Op::Frame: r.frame(e.value); break;
            default: throw Failure{"unexpected event", describe(e)};
        }
    });
}

// In this layout R2 can only be an equipment choice. The game must already
// have seen the opener and must still see it, including between two presses.
Trace shared_keys(std::mt19937& rng, int steps) {
    Trace trace{{Op::Equip}};
    for (int i = 0; i < steps; ++i) {
        const int n = draw(rng, 8);
        for (int k = 0; k < n; ++k) {
            const bool mouse = draw(rng, 2) != 0;
            trace.push_back({Op::Key, mouse ? 2 : 0, draw(rng, 2), mouse ? K::MouseLeft : K::Tab, 125us});
        }
        trace.push_back({Op::Frame, 0, 0, K::Count, interval(rng)});
    }
    return trace;
}

void shared(std::span<const Event> trace) {
    auto c = bindings();
    c.edit(C::Gameplay, A::Fire) = {K::H};
    Rig r(std::move(c));
    r.layout.at(C::Gameplay, A::WheelNextItem) = P::R2;
    bool tab = false, previous = false;
    replay(trace, [&](Event e) {
        r.now += e.delay;
        if (e.op == Op::Equip) {
            r.hub.key(0, K::Tab, true, r.now);
            for (int i = 0; i < 2; ++i) {
                r.now += 16ms;
                check(r.frame().buttons[index(P::L1)], "missing opener");
            }
            r.tap(2, K::MouseLeft);
            check(r.frame().r2 == 1 && r.frame().r2 == 0, "missing or repeated equip");
            r.hub.key(0, K::Tab, false, r.now);
            r.frame();
            return;
        }
        if (e.op == Op::Key) {
            r.hub.key(e.id, e.key, e.value != 0, r.now);
            if (e.key == K::Tab) tab = e.value != 0;
            return;
        }
        const auto p = r.frame();
        const bool current = p.buttons[index(P::L1)];
        check(p.r2 == 0 || (tab && previous && current), "equip reached R2 outside open wheel");
        previous = current;
    });
}

// These probes each start with a fresh rig. Vary load around the history
// boundary and displacement around the controller takeover threshold.
Trace boundaries(std::mt19937& rng, int steps) {
    Trace trace{{Op::Capacity}};
    for (int i = 0; i < steps; i += 100) {
        const int mouse = 2 + draw(rng, 2);
        trace.push_back({Op::Eviction, mouse, static_cast<int>(recent_presses) - 2 + draw(rng, 6)});
        trace.push_back({Op::Threshold, mouse, 1 + draw(rng, 11)});
        trace.push_back({Op::Recovery, mouse, draw(rng, 4)});
        trace.push_back({Op::Handoff, mouse, draw(rng, 2)});
        trace.push_back({Op::Hold, mouse, 1 + draw(rng, 99)});
    }
    return trace;
}

void limits(std::span<const Event> trace) {
    replay(trace, [](Event e) {
        Rig r;
        if (e.op == Op::Capacity) {
            for (int id = 4; id < 15; ++id) r.hub.connect(id);
            for (int id = 0; id < 13; ++id) r.hub.key(id, K::F12, true, ++r.now);
            r.hub.key(13, K::Space, true, ++r.now);
            r.hub.key(14, K::MouseLeft, true, ++r.now);
            const auto full = r.frame();
            check(full.buttons[index(P::Cross)] && full.r2 == 0, "extra device took an occupied slot");
            r.hub.disconnect(14, ++r.now);
            check(r.frame().buttons[index(P::Cross)], "extra device released another keyboard");
        } else if (e.op == Op::Eviction) {
            r.tap(e.id, K::MouseLeft);
            for (int i = 0; i < e.value; ++i) r.tap(0, K::Space);
            r.replug(e.id);
            for (int i = 0; i < 8; ++i) check(r.frame().r2 == 0, "unplugged shot escaped press history");
        } else if (e.op == Op::Threshold) {
            r.input.controller_button(r.now);
            r.now += 300ms;
            r.hub.mouse(e.id, {e.value, 0}, r.now);
            r.replug(e.id);
            r.hub.mouse(5 - e.id, {12 - e.value, 0}, ++r.now);
            check(r.input.snapshot(r.now).device == Device::Controller, "unplugged mouse claimed input");
            r.hub.mouse(5 - e.id, {e.value, 0}, ++r.now);
            check(r.input.snapshot(r.now).device == Device::KeyboardMouse, "surviving mouse cannot claim input");
        } else if (e.op == Op::Handoff) {
            r.input.open_radial(8, r.now);
            r.hub.mouse(e.id, {150, 0}, ++r.now);
            check(r.frame().right.x == 1, "radial did not move");
            if (e.value) r.input.start_capture(++r.now);
            else r.input.controller_button(++r.now);
            check(r.frame() == PadState{}, "radial moved during interruption");
            if (e.value) r.input.cancel_capture(++r.now);
            else r.tap(0, K::F12);
            check(r.frame().right == Vec2{}, "stale direction after handoff");
            r.input.close_radial(true, ++r.now);
            check(!r.input.snapshot(r.now).radial.confirmed, "stale confirmation after handoff");
        } else if (e.op == Op::Hold) {
            PromptResolver resolver;
            r.game.prompts = std::vector<GamePrompt>{{1, A::Fire, P::R2, 100ms}};
            const auto read = [&] {
                r.game.time = r.now;
                return resolver.update(r.input.view(r.now), r.layout, r.game, r.now).at(0);
            };
            check(read().completions == 0, "unexpected initial completion");
            r.hub.key(e.id, K::MouseLeft, true, r.now);
            r.now += std::chrono::milliseconds(e.value);
            check(read().state == PromptState::Holding, "missing hold progress");
            r.now = 150ms;
            r.hub.key(e.id, K::MouseLeft, false, r.now);
            r.tap(5 - e.id, K::MouseLeft);
            check(read().completions == 1, "hold lost before later tap");
        } else {
            // Held fire, a partial notch and a radial deflection straddle an invalid and a valid edit.
            r.hub.key(e.id, K::MouseLeft, true, r.now);
            r.hub.wheel(e.id, 0.5, r.now);
            r.input.open_radial(8, r.now);
            r.hub.mouse(e.id, {150, 0}, r.now);
            invalid(r, e.value);
            const auto sent = r.frame();
            check(sent.r2 == 1 && sent.right.x == 1, "invalid edit disturbed active input");
            auto c = bindings();
            c.edit(C::Gameplay, A::Fire) = {K::H, K::MouseLeft};
            check(!has_errors(r.input.set_config(std::move(c), ++r.now)), "recovery edit refused");
            check(r.frame() == PadState{}, "missing neutral after rebind");
            r.hub.wheel(e.id, 0.5, ++r.now);
            check(r.frame() == PadState{}, "stale input after rebind");
            r.input.close_radial(true, ++r.now);
            check(!r.input.snapshot(r.now).radial.confirmed, "stale confirmation after rebind");
            r.tap(0, K::H);
            check(r.frame().r2 == 1, "fresh shot lost after rebind");
        }
    });
}

// One event is a block of 125 us reports followed by a controller frame.
Trace reports(std::mt19937& rng, int steps) {
    constexpr int sizes[]{8, 32, 67, 133, 267, 400, 800};
    Trace trace;
    for (int i = 0; i < steps; ++i) {
        if (draw(rng, 8) == 0) trace.push_back({Op::Radial, 0, draw(rng, 2)});
        trace.push_back({Op::Reports, 2 + draw(rng, 2), pick(rng, sizes)});
    }
    return trace;
}

void rate(std::span<const Event> trace) {
    Rig r;
    r.now = std::chrono::hours(24);
    std::int64_t raw = 0, camera = 0, notches = 0;
    bool radial = false;
    double stick = 0;
    replay(trace, [&](Event e) {
        if (e.op == Op::Radial) {
            radial = e.value != 0;
            if (radial) check(r.input.open_radial(8, r.now), "radial refused");
            else r.input.close_radial(true, r.now);
            stick = 0;
            return;
        }
        const int sign = e.id == 2 ? 1 : -1;
        const auto before = notches;
        for (int i = 0; i < e.value; ++i) {
            r.now += 125us;
            r.hub.mouse(e.id, {sign, 0}, r.now);
            raw += sign;
            if (r.now.count() % 250'000 == 0) {
                r.hub.wheel(e.id, 1, r.now);
                ++notches;
            }
        }
        if (radial) stick = std::clamp(stick + sign * e.value / 150., -1., 1.);
        else camera += sign * e.value;
        const auto p = r.frame();
        const auto s = r.input.snapshot(r.now);
        check(s.motion == MouseCounts{raw, 0} && s.wheel == notches, "lost 8 kHz input");
        check(std::abs(s.aim.yaw - static_cast<double>(camera) * 0.022 * std::numbers::pi / 180.) < 1e-7 &&
              s.aim.pitch == 0, "motion routed to wrong consumer");
        check(std::abs(p.right.x - stick) < 1e-9 && p.right.y == 0, "wrong radial deflection");
        check(p.buttons[index(P::Up)] == (notches != before), "wheel delivery");
    });
}
}  // namespace

const Suite suites[6]{{"buttons", keys, buttons}, {"devices", bursts, devices},
                      {"mixed", changes, mixed}, {"rate", reports, rate},
                      {"shared", shared_keys, shared}, {"limits", boundaries, limits}};
}  // namespace stress
