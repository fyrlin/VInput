// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Keyboard reports in, controller reports out. The expected directions come
// from the wire formats, independently of the bindings and the pad layout.
#include "hid_pad.hpp"
#include "kbm/layouts.hpp"
#include "kbm/usb.hpp"
#include "test.hpp"
#include <array>

using namespace kbm;
using namespace std::chrono_literals;

namespace {
using Byte = std::uint8_t;
struct Direction { Byte usage; Key key; unsigned bit; int dx, dy; };
constexpr Direction arrows[]{
    {0x52, Key::Up, 0x10, 0, -1}, {0x51, Key::Down, 0x40, 0, 1},
    {0x50, Key::Left, 0x80, -1, 0}, {0x4f, Key::Right, 0x20, 1, 0}
};
struct Source : GameStateSource {
    GameState state;
    std::optional<GameState> poll(Time t) override { state.time = t; return state; }
};
struct Pad : PadSink {
    console::HidReport report;
    bool send(const PadState& p, Time) override { report = console::hid_report(p); return true; }
};

struct Trace {
    Input input;
    DeviceHub hub{input};
    usb::HidDevice keyboard{hub, 1};
    Source source;
    Pad pad;
    GameLink link{input, source, pad, candidate_layout()};
    Time t{1s};

    explicit Trace(Context c, Layer layer = Layer::Count) {
        keyboard.add(0, usb::ReportFormat::boot_keyboard());
        hub.connect(2);
        source.state.context = c;
        if (c == Context::Minigame) source.state.minigame = "hotwire";
        if (layer == Layer::Aim) source.state.ads = true;
        if (layer == Layer::NoGun) source.state.facts.gun_in_hand = false;
        if (layer == Layer::Radio || layer == Layer::RadioCategories) source.state.facts.radio_open = true;
        if (layer == Layer::WeaponWheel) source.state.facts.wheel_open = true;
        send(0x45);  // F12 takes over from the controller before the first frame.
        send();
        tick();
        tick();
        if (layer == Layer::Talk) hub.key(2, Key::E, true, t);
        if (layer == Layer::RadioCategories) hub.key(2, Key::MouseRight, true, t);
        tick();
        if (layer != Layer::Count) CHECK(input.snapshot(t).layers[index(layer)]);
    }
    void send(Byte a = 0, Byte b = 0, Byte modifiers = 0) {
        CHECK(keyboard.report(0, std::array<Byte, 8>{modifiers, 0, a, b}, t));
    }
    void tick(int frames = 1) {
        for (int i = 0; i < frames; ++i) link.update(t += 8ms);
    }
    void expect(const Direction* arrow, unsigned buttons) const {
        console::HidReport report;
        report.buttons = buttons;
        expect(arrow, report);
    }
    void expect(const Direction* arrow = nullptr, const console::HidReport& other = {}) const {
        const auto& r = pad.report;
        const bool stick = source.state.context == Context::Minigame;
        const auto bits = other.buttons | (arrow && !stick ? arrow->bit : 0u);
        const auto axis = [](int v) { return v < 0 ? 0 : v > 0 ? 255 : 128; };
        if (r.buttons != bits || r.left_x != (arrow && stick ? axis(arrow->dx) : other.left_x) ||
            r.left_y != (arrow && stick ? axis(arrow->dy) : other.left_y) || r.right_x != other.right_x ||
            r.right_y != other.right_y || r.l2 != other.l2 || r.r2 != other.r2) {
            fail_check(__FILE__, __LINE__, std::string(context_id(*source.state.context)) + " " +
                (arrow ? std::string(key_name(arrow->key)) : "release") + " expected bits " + std::to_string(bits) +
                ", got " + std::to_string(r.buttons) + " left " + std::to_string(r.left_x) + "," + std::to_string(r.left_y));
        }
    }
};
}  // namespace

TEST(arrows_hold_repeat_and_release_in_every_context) {
    for (std::size_t ci = 0; ci < context_count; ++ci) {
        Trace r(static_cast<Context>(ci));
        for (const auto& a : arrows) {
            for (int i = 0; i < 40; ++i) {
                r.send(a.usage);
                CHECK(r.keyboard.keys()[index(a.key)] && r.hub.held()[index(a.key)]);
                r.tick();
                r.expect(&a);
            }
            r.send();
            r.tick();
            r.expect();
            r.tick(6);
        }
    }
}

TEST(arrows_short_taps_between_pad_frames_are_visible_at_30hz) {
    for (std::size_t ci = 0; ci < context_count; ++ci) {
        Trace r(static_cast<Context>(ci));
        for (const auto& a : arrows) {
            r.send(a.usage);
            r.t += 1ms;
            r.send();
            r.t += 7ms;
            r.link.update(r.t);
            // Five consecutive reports at 8 ms cover every possible 30 Hz phase.
            for (int i = 0; i < 5; ++i) {
                r.expect(&a);
                r.tick();
            }
            r.tick(2);
            r.expect();
            r.tick(6);
        }
    }
}

TEST(arrows_opposites_cancel_and_the_remaining_key_resumes) {
    for (std::size_t ci = 0; ci < context_count; ++ci) {
        Trace r(static_cast<Context>(ci));
        for (std::size_t i = 0; i < std::size(arrows); ++i) {
            const auto& a = arrows[i];
            const auto& b = arrows[i ^ 1u];
            r.send(a.usage);
            r.tick(6);
            r.expect(&a);
            r.send(a.usage, b.usage);
            r.tick(6);
            r.expect();
            r.send(b.usage);
            r.tick();
            r.expect(&b);
            r.send();
            r.tick(6);
            r.expect();
        }
    }
}

TEST(arrows_preserve_modifiers_and_clear_on_disconnect) {
    for (std::size_t ci = 0; ci < context_count; ++ci) {
        for (const auto modifier : {Byte{2}, Byte{1}, Byte{4}, Byte{0x20}, Byte{0x10}, Byte{0x40}}) {
            Trace r(static_cast<Context>(ci));
            r.send(0, 0, modifier);
            r.tick(6);
            const auto other = r.pad.report;  // a modifier may lean a bike or change throttle
            CHECK((other.buttons & 0xf0u) == 0);
            for (const auto& a : arrows) {
                r.send(a.usage, 0, modifier);
                r.tick(6);
                r.expect(&a, other);
                r.send(0, 0, modifier);
                r.tick(6);
                r.expect(nullptr, other);
            }
            r.send(arrows[0].usage, 0, modifier);
            r.tick();
            r.expect(&arrows[0], other);
            r.keyboard.disconnect(r.t);
            r.tick();
            r.expect();
        }
    }
}

TEST(arrows_with_each_available_layer_open) {
    for (std::size_t ci = 0; ci < context_count; ++ci) {
        const auto c = static_cast<Context>(ci);
        for (std::size_t li = 0; li < layer_count; ++li) {
            const auto layer = static_cast<Layer>(li);
            if (!(layer_contexts(layer) & in(c))) continue;
            Trace r(c, layer);
            for (const auto& a : arrows) {
                r.send(a.usage);
                r.tick(6);
                r.expect(&a);
                r.send();
                r.tick(6);
                r.expect();
            }
        }
    }
}

TEST(arrows_right_opposes_the_radio_button_while_q_is_held) {
    Trace r(Context::Vehicle);
    constexpr Byte q = 0x14;
    r.send(q);
    r.tick(40);
    r.expect(&arrows[2]);
    r.send(q, arrows[3].usage);
    r.tick(6);
    r.expect();
    r.send(q);
    r.tick();
    r.expect(&arrows[2]);
    r.send();
    r.tick(6);
    r.expect();
}

TEST(arrows_separate_opposite_taps_reach_the_pad_in_order_at_every_offset) {
    for (auto context : {Context::Gameplay, Context::Vehicle, Context::Menu}) {
        for (std::size_t i = 0; i < std::size(arrows); ++i) {
            const auto& first = arrows[i];
            const auto& second = arrows[i ^ 1u];
            for (int offset = 1; offset <= 8; ++offset) {
                Trace r(context);
                // Two distinct one-ms taps. The first, second or neither
                // can cross an 8 ms boundary. Check the actual rising edges.
                unsigned previous = 0;
                std::vector<unsigned> edges;
                int first_frames = 0, second_frames = 0;
                for (int ms = 1; ms <= 160; ++ms) {
                    r.t += 1ms;
                    if (ms == offset) r.send(first.usage);
                    if (ms == offset + 1 || ms == offset + 3) r.send();
                    if (ms == offset + 2) r.send(second.usage);
                    if (ms % 8) continue;
                    r.link.update(r.t);
                    const auto bits = r.pad.report.buttons;
                    if (bits && bits != previous) edges.push_back(bits);
                    if (bits == first.bit) ++first_frames;
                    if (bits == second.bit) ++second_frames;
                    previous = bits;
                }
                CHECK(edges == std::vector<unsigned>{first.bit, second.bit});
                CHECK(first_frames >= 5 && second_frames >= 5);
                r.expect();
            }
        }
    }
}

TEST(arrows_cancelling_radio_discards_queued_commands_in_both_key_orders) {
    constexpr Byte q = 0x14, right = 0x4f;
    constexpr unsigned left_bit = 0x80, l1 = 0x400, r1 = 0x800, cross = 0x4000;
    for (bool right_first : {false, true}) {
        for (bool release_q : {false, true}) {
            for (int offset = 1; offset <= 8; ++offset) {
                Trace r(Context::Vehicle);
                r.send(right_first ? right : q);
                r.tick(40);
                r.expect(&arrows[right_first ? 3 : 2]);
                r.send(q, right);
                r.tick(40);
                r.expect();
                CHECK(r.input.snapshot(r.t).layers[index(Layer::Radio)]);
                // Three notches queue multiple presses. None can survive
                // the cancellation, even on reopening or while LMB stays down.
                r.t += offset * 1ms;
                r.hub.wheel(2, -3, r.t);
                r.hub.key(2, Key::MouseLeft, true, r.t);
                r.t += (8 - offset) * 1ms;
                r.link.update(r.t);
                r.expect();
                r.send(release_q ? right : q);
                for (int n = 0; n < 36; ++n) {
                    r.tick();
                    r.expect(&arrows[release_q ? 3 : 2]);
                }
                r.send();
                r.hub.key(2, Key::MouseLeft, false, r.t);
                r.tick(8);
                r.expect();
                r.send(q);
                for (int n = 0; n < 64; ++n) {
                    r.tick();
                    CHECK(!(r.pad.report.buttons & (l1 | r1 | cross)));
                }
                r.expect(&arrows[2]);
                r.hub.wheel(2, -1, r.t);
                r.tick();
                r.expect(nullptr, left_bit | r1);
                r.tick(10);
                r.expect(&arrows[2]);
                r.hub.key(2, Key::MouseLeft, true, r.t);
                r.tick();
                r.expect(nullptr, left_bit | cross);
                r.hub.key(2, Key::MouseLeft, false, r.t);
                r.tick(10);
                r.send();
                r.tick(8);
                r.expect();
                // The ordinary controls work again with a fresh press.
                r.hub.key(2, Key::MouseLeft, true, r.t);
                r.send(0x2c);  // Space
                r.tick();
                r.expect(nullptr, r1 | cross);
            }
        }
    }
}

TEST(arrows_cancelling_radio_cuts_an_active_command_and_its_backlog) {
    constexpr Byte q = 0x14, right = 0x4f;
    Trace r(Context::Vehicle);
    r.send(q);
    r.tick(40);
    r.hub.wheel(2, 4, r.t);
    r.tick();
    r.expect(nullptr, 0x80 | 0x400);  // Left and L1
    r.send(q, right);
    for (int i = 0; i < 8; ++i) {
        r.tick();
        r.expect();
    }
    r.send(q);
    for (int i = 0; i < 56; ++i) {
        r.tick();
        r.expect(&arrows[2]);
    }
    r.hub.wheel(2, 1, r.t);
    r.tick();
    r.expect(nullptr, 0x80 | 0x400);
}

TEST(reports_observed_driver_entry_requires_fresh_w_for_a_trigger) {
    for (auto from : {Context::Gameplay, Context::Menu, Context::Minigame, Context::Passenger}) {
        for (auto to : {Context::Vehicle, Context::Motorcycle, Context::Bicycle}) {
            for (bool interrupted : {false, true}) {
                Trace r(from);
                r.send(0x1a);  // W
                r.tick(10);
                if (interrupted) {
                    r.source.state.context.reset();
                    r.tick(10);
                    r.expect();
                }
                r.source.state.context = to;
                r.source.state.minigame.reset();
                for (int i = 0; i < 12; ++i) {
                    r.tick();
                    r.expect();
                }
                r.send();
                r.tick(6);
                r.expect();
                r.send(0x1a);
                r.tick(6);
                CHECK(r.pad.report.r2 == 255 && r.pad.report.buttons == 0x200);
                r.send();
                r.tick();
                r.expect();
            }
        }
    }
}

TEST(reports_hotwire_marker_ends_with_the_last_controller_report) {
    Trace r(Context::Minigame);
    r.hub.mouse(2, {200, 0}, r.t);
    r.tick();
    CHECK(r.link.held_stick() && r.pad.report.right_x == 191);
    r.source.state.minigame = "lockpicking";
    r.tick(2);
    r.expect();
    CHECK(r.link.held_stick() == Vec2{});
    r.hub.mouse(2, {0, 200}, r.t);
    r.tick();
    CHECK(r.link.held_stick() && r.pad.report.right_y == 191);
    CHECK(r.link.stop(r.t += 8ms));
    r.expect();
    CHECK(!r.link.held_stick());
}

TEST(arrows_cancel_a_station_change_before_the_radio_has_settled) {
    constexpr Byte q = 0x14, right = 0x4f;
    for (int frames : {1, 2, 3, 4}) {
        Trace r(Context::Vehicle);
        r.send(q);
        for (int i = 0; i < 40 && r.pad.report.buttons == 0; ++i) r.tick();
        r.expect(&arrows[2]);
        // Left has been sent for less than 34 ms. A command at this point
        // normally waits. Interrupt that wait and let Left come back.
        r.hub.wheel(2, -1, r.t);
        for (int i = 1; i < frames; ++i) {
            r.tick();
            r.expect(&arrows[2]);
        }
        r.send(q, right);
        for (int i = 0; i < 6; ++i) {
            r.tick();
            r.expect();
        }
        r.send(q);
        for (int i = 0; i < 24; ++i) {
            r.tick();
            r.expect(&arrows[2]);
        }
        r.hub.wheel(2, -1, r.t);
        r.tick();
        r.expect(nullptr, 0x80 | 0x800);
    }
}
