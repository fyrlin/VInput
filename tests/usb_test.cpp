// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic descriptors and reports throughout. No hardware captures.
#include "test.hpp"
#include "kbm/usb.hpp"
#include "stress/usb_fixtures.hpp"
#include <algorithm>
#include <array>

using namespace kbm;
using namespace kbm::usb;
using namespace std::chrono_literals;

namespace {
using A = Action;
using K = Key;
using Byte = std::uint8_t;
ReportFormat parse(Bytes descriptor) {
    auto f = ReportFormat::parse(descriptor);
    CHECK(f);
    return std::move(*f);
}
KeySet keys(std::initializer_list<K> names) {
    KeySet out;
    for (auto k : names) out.set(index(k));
    return out;
}
struct Rig {
    Input input;
    DeviceHub hub{input};
    HidDevice device{hub, 7};
    Time t{1s};

    Rig() { input.key(K::F12, true, t); input.key(K::F12, false, t); }
    bool send(Bytes report, Byte interface = 0) { return device.report(interface, report, t += 1ms); }
    Snapshot state() { return input.snapshot(t); }
};
}  // namespace

TEST(usb_loss_cancels_pending_taps_and_requires_a_fresh_press) {
    Rig r;
    r.device.add(0, ReportFormat::boot_keyboard());
    constexpr Byte tab[]{0, 0, 0x2b, 0, 0, 0, 0, 0}, up[8]{};
    CHECK(r.send(tab));
    r.device.lost(r.t += 10ms);
    CHECK(r.hub.held().none() && r.device.keys().none());
    CHECK(!r.state().presses[index(A::PickUp)]);
    CHECK(r.send(tab) && r.send(up));
    CHECK(!r.state().presses[index(A::PickUp)]);
    CHECK(r.send(tab) && r.send(up));
    CHECK(r.state().presses[index(A::PickUp)] == 1);
}

TEST(usb_mouse_with_only_variable_buttons_is_a_mouse) {
    constexpr Byte buttons[]{0x05,1, 0x09,2, 0xa1,1, 0x05,9, 0x19,1, 0x29,5,
                             0x15,0, 0x25,1, 0x75,1, 0x95,5, 0x81,2, 0x95,3, 0x81,1, 0xc0};
    const auto format = ReportFormat::parse(buttons);
    CHECK(format && format->mouse() && !format->keyboard());
}

TEST(usb_keyboard_output_padding_and_rollover_match_boot_mode) {
    for (const auto& f : {parse(fixture::keyboard), ReportFormat::boot_keyboard()}) {
        CHECK(f.keyboard() && !f.mouse() && f.longest() == 8);
        Rig r;
        r.device.add(0, f);
        CHECK(r.send(fixture::shift_wa));
        CHECK(r.device.keys() == keys({K::LShift, K::W, K::A}));
        CHECK(r.send(fixture::rollover));
        CHECK(r.device.keys() == keys({K::LCtrl, K::W, K::A}));
        for (std::size_t n = 0; n < 8; ++n) {
            CHECK(!r.send(Bytes{fixture::up}.first(n)));
            CHECK(r.hub.held() == keys({K::LCtrl, K::W, K::A}));
        }
        constexpr Byte duplicate[]{0,0xff,4,4,4,4,4,4};
        CHECK(r.send(duplicate));
        CHECK(r.hub.held() == keys({K::A}));
        CHECK(r.send(fixture::up));
        CHECK(r.hub.held().none() && r.state().held.none());
    }
}

TEST(usb_releases_chord_before_modifier_and_presses_modifier_first) {
    Rig r;
    auto c = r.input.config();
    c.edit(Context::Gameplay, A::PickUp) = {{K::E, Trigger::Short, K::LCtrl}};
    CHECK(!has_errors(r.input.set_config(c, r.t)));
    r.device.add(0, parse(fixture::keyboard));
    constexpr Byte chord[]{1,0,8,0,0,0,0,0};
    CHECK(r.send(chord) && r.send(fixture::up));
    const auto s = r.state();
    CHECK(s.presses[index(A::PickUp)] == 1 && !s.presses[index(A::Interact)]);
}

TEST(usb_boot_mouse_padding_does_not_add_buttons_or_a_wheel) {
    for (const auto& f : {parse(fixture::mouse), ReportFormat::boot_mouse()}) {
        CHECK(f.mouse() && !f.keyboard() && f.longest() == 3);
        Rig r;
        r.device.add(0, f);
        constexpr Byte move[]{0xfd,0x81,0x7f,0xff};
        CHECK(r.send(move));
        CHECK(r.hub.held() == keys({K::MouseLeft, K::MouseMiddle}));
        CHECK(r.state().motion == MouseCounts{-127,127} && r.state().wheel == 0);
    }
}

TEST(usb_signed_12_bit_coordinates_cross_bytes_and_ignore_padding) {
    Rig r;
    const auto f = parse(fixture::packed);
    CHECK(f.longest() == 4 && f.mouse());
    r.device.add(0, f);
    CHECK(r.send(fixture::negative_x));
    CHECK(r.hub.held() == keys({K::Mouse4, K::Mouse5}));
    CHECK(r.state().motion == MouseCounts{-2048,2047});
    CHECK(r.send(fixture::negative_y));
    CHECK(r.hub.held() == keys({K::MouseLeft, K::MouseRight, K::MouseMiddle}));
    CHECK(r.state().motion == MouseCounts{-1,-1});
}

TEST(usb_signed_16_bit_axes_wheel_feature_and_horizontal_pan) {
    Rig r;
    const auto f = parse(fixture::wide);
    CHECK(f.longest() == 8 && f.mouse() && !f.keyboard());
    r.device.add(0, f);
    CHECK(r.send(fixture::extremes));
    CHECK(r.hub.held() == keys({K::Mouse4, K::Mouse5}));
    CHECK(r.state().motion == MouseCounts{-32768,32767} && r.state().wheel == -2);
    CHECK(r.send(fixture::pan_only));
    CHECK(r.hub.held().none() && r.state().wheel == -2);
    CHECK(r.send(Bytes{fixture::extremes}.first(5)));  // Y is incomplete
    CHECK(r.state().motion == MouseCounts{-65536,32767} && r.state().wheel == -2);
    CHECK(!r.send(Bytes{fixture::pan_only}.first(1)));  // no buttons
    CHECK(r.hub.held() == keys({K::Mouse4, K::Mouse5}));
}

TEST(usb_nkro_and_array_reports_on_multiple_interfaces_share_one_device) {
    Rig r;
    const auto f = parse(fixture::composite);
    CHECK(f.longest() == 9 && f.mouse() && f.keyboard());
    r.device.add(0, f);
    r.device.add(2, ReportFormat::boot_keyboard());
    constexpr Byte w[]{11,0x1a}, release[]{11,0}, move[]{9,3,0xfe}, unknown[]{12,0};
    CHECK(r.send(fixture::many));
    CHECK(r.device.keys() == keys({K::A,K::B,K::C,K::D,K::E,K::F,K::G,K::H,K::W,K::F10}));
    CHECK(r.send(w) && r.send(fixture::shift_wa, 2));
    CHECK(!r.send(unknown) && !r.send(w, 1));
    CHECK(r.send(move) && r.state().motion == MouseCounts{3,-2});
    CHECK(r.send(fixture::empty));
    CHECK(r.hub.held() == keys({K::LShift,K::W,K::A}));
    CHECK(r.send(fixture::up, 2) && r.hub.held() == keys({K::W}));
    CHECK(r.state().presses[index(A::MoveForward)] == 1);
    CHECK(r.send(release) && r.hub.held().none());
    CHECK(r.state().releases[index(A::MoveForward)] == 1);
}

TEST(usb_absolute_axes_and_other_applications_cannot_drive_the_mouse) {
    for (Byte app : std::array<Byte,3>{2,4,5}) {
        Byte descriptor[]{0x05,1, 0x09,app, 0xa1,1, 0x09,0x30, 0x09,0x31, 0x15,0x81,
                          0x25,0x7f, 0x75,8, 0x95,2, 0x81,6, 0xc0};
        if (app == 2) descriptor[19] = 2;  // absolute mouse, otherwise relative joystick or gamepad
        const auto f = parse(descriptor);
        CHECK(!f.mouse() && !f.keyboard());
        Rig r;
        r.device.add(0, f);
        constexpr Byte data[]{12,34};
        CHECK(r.send(data));
        CHECK(r.state().motion == MouseCounts{} && r.hub.held().none());
    }
}

TEST(usb_configuration_filters_interfaces_and_honours_the_declared_length) {
    // One keyboard with interrupt OUT then IN, a mouse, and an alternate
    // setting. The final zero byte is outside wTotalLength.
    constexpr Byte config[]{
        9,2,82,0,2,1,0,0x80,50,
        9,4,0,0,2,3,1,1,0, 9,0x21,0x11,1,0,1,0x22,48,0,
        7,5,1,3,8,0,1, 7,5,0x81,3,8,0,1,
        9,4,1,0,1,3,1,2,0, 9,0x21,0x11,1,0,1,0x22,0x20,1, 7,5,0x82,3,64,0,4,
        9,4,1,1,1,3,1,2,0, 7,5,0x83,3,16,0,1, 0
    };
    static_assert(sizeof(config) == 83);
    CHECK(find_interfaces(config) == std::vector<HidInterface>{{0,0x81,1,8,48,true,false},
                                                              {1,0x82,4,64,288,false,true,1}});
    for (std::size_t n = 0; n < 82; ++n) CHECK(find_interfaces(Bytes{config}.first(n)).empty());
    auto damaged = std::to_array(config);
    damaged[66] = 0;
    CHECK(find_interfaces(damaged).empty());
}

TEST(usb_malformed_descriptors_are_rejected) {
    const auto rejects = [](std::initializer_list<Byte> d) { CHECK(!ReportFormat::parse(d)); };
    rejects({0x05});
    rejects({0x16,1});
    rejects({0x77,1,2,3});
    rejects({0xfe,3,0x10,1,2});
    rejects({0xb4});                             // POP without PUSH
    rejects({0xa4,0xb4,0xb4});
    rejects({0xa1,1,0xa1,0,0xc0});
    rejects({0xc0});
    rejects({0x85,0});
    rejects({0x19,5,0x29,3});
    rejects({0x75,1,0x97,0xff,0xff,0xff,0xff,0x81,2});
    rejects({0x77,0xff,0xff,0xff,0xff,0x95,8,0x81,2});
    rejects({0x75,8,0x96,1,4,0x81,1});          // 1025 bytes
    rejects({0x85,1,0x75,8,0x96,0,4,0x81,1});   // 1024 plus ID
    CHECK(!ReportFormat::parse(std::vector<Byte>(17,0xa4)));
    CHECK(!ReportFormat::parse(std::vector<Byte>(4097,0)));
    constexpr Byte full[]{0x75,8,0x96,0,4,0x81,1};
    CHECK(parse(full).longest() == 1024);
}

TEST(usb_disconnect_and_reuse_do_not_revive_a_stale_device) {
    Rig r;
    constexpr Byte held_e[]{0,0,8,0,0,0,0,0};
    r.device.add(0, ReportFormat::boot_keyboard());
    CHECK(r.send(held_e));
    CHECK(r.state().held[index(A::Interact)]);
    r.hub.focus_lost(++r.t);
    r.device.connect();
    r.hub.focus_gained(++r.t);
    CHECK(r.send(held_e));
    CHECK(!r.state().held[index(A::Interact)]);
    r.device.disconnect(++r.t);
    CHECK(r.hub.size() == 0);
    for (int i = 0; i < 64; ++i) {
        HidDevice next(r.hub, 7);
        next.add(0, ReportFormat::boot_keyboard());
        CHECK(next.report(0, fixture::shift_wa, ++r.t));
        CHECK(!r.send(fixture::up));
        r.device.lost(++r.t);
        r.device.disconnect(++r.t);
        CHECK(r.hub.size() == 1 && r.state().held[index(A::MoveForward)]);
        next.disconnect(++r.t);
        CHECK(r.hub.size() == 0 && r.state().held.none());
    }
}

TEST(usb_button_changes_precede_motion_and_wheel_follows_motion) {
    // At half sensitivity while aiming, equal deltas give distinguishable
    // turns. A button affects its own report, a wheel toggle the next one.
    for (bool wheel : {false,true}) {
        Rig r;
        auto c = r.input.config();
        c.mouse.ads_sensitivity = 0.5;
        if (wheel) {
            c.edit(Context::Gameplay, A::PreviousWeapon) = {};
            c.edit(Context::Gameplay, A::Aim) = {{K::WheelUp, Trigger::Toggle}};
        }
        CHECK(!has_errors(r.input.set_config(c, r.t)));
        r.device.add(0, parse(fixture::wide));
        constexpr Byte button[]{7,2,100,0,0,0,0,0}, toggle[]{7,0,100,0,0,0,1,0};
        constexpr Byte move[]{7,0,100,0,0,0,0,0};
        CHECK(r.send(move));
        const double turn = r.state().aim.yaw;
        CHECK(turn > 0);
        CHECK(r.send(wheel ? Bytes{toggle} : Bytes{button}));
        CHECK(r.state().ads);
        CHECK_NEAR(r.state().aim.yaw, turn * (wheel ? 2 : 1.5));
        CHECK(r.send(move));
        CHECK_NEAR(r.state().aim.yaw, turn * 2.5);
    }
}

TEST(usb_1000_and_8000_reports_preserve_motion_through_repeated_id_reuse) {
    // One simulated second per rate. Replace the mouse every 100 reports.
    for (int rate : {1000,8000}) {
        Rig r;
        const auto f = parse(fixture::wide);
        constexpr Byte step[]{7,8,3,0,0xfe,0xff,0,0};
        for (int i = 0; i < rate; i += 100) {
            HidDevice mouse(r.hub, 9);
            mouse.add(0, f);
            for (int n = 0; n < 100; ++n)
                CHECK(mouse.report(0, step, r.t += Time{1000000 / rate}));
            CHECK(r.hub.held() == keys({K::Mouse4}));
            CHECK(r.state().motion == MouseCounts{3*(i+100), -2*(i+100)});
            mouse.disconnect(r.t);
            CHECK(r.hub.held().none());
        }
        CHECK(r.t == 2s);
    }
}
