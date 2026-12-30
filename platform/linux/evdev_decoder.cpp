// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "evdev_decoder.hpp"

namespace kbm::evdev {
Time event_time(const input_event& e) {
    return std::chrono::seconds(e.input_event_sec) + Time(e.input_event_usec);
}

std::optional<Key> key_from_code(unsigned code) {
    switch (code) {
#define K(c, k) case c: return Key::k;
        K(KEY_A, A) K(KEY_B, B) K(KEY_C, C) K(KEY_D, D) K(KEY_E, E) K(KEY_F, F) K(KEY_G, G) K(KEY_H, H) K(KEY_I, I)
        K(KEY_J, J) K(KEY_K, K) K(KEY_L, L) K(KEY_M, M) K(KEY_N, N) K(KEY_O, O) K(KEY_P, P) K(KEY_Q, Q) K(KEY_R, R)
        K(KEY_S, S) K(KEY_T, T) K(KEY_U, U) K(KEY_V, V) K(KEY_W, W) K(KEY_X, X_) K(KEY_Y, Y) K(KEY_Z, Z)
        K(KEY_0, Num0) K(KEY_1, Num1) K(KEY_2, Num2) K(KEY_3, Num3) K(KEY_4, Num4)
        K(KEY_5, Num5) K(KEY_6, Num6) K(KEY_7, Num7) K(KEY_8, Num8) K(KEY_9, Num9)
        K(KEY_F1, F1) K(KEY_F2, F2) K(KEY_F3, F3) K(KEY_F4, F4) K(KEY_F5, F5) K(KEY_F6, F6)
        K(KEY_F7, F7) K(KEY_F8, F8) K(KEY_F9, F9) K(KEY_F10, F10) K(KEY_F11, F11) K(KEY_F12, F12)
        K(KEY_UP, Up) K(KEY_DOWN, Down) K(KEY_LEFT, Left) K(KEY_RIGHT, Right)
        K(KEY_LEFTSHIFT, LShift) K(KEY_RIGHTSHIFT, RShift) K(KEY_LEFTCTRL, LCtrl) K(KEY_RIGHTCTRL, RCtrl)
        K(KEY_LEFTALT, LAlt) K(KEY_RIGHTALT, RAlt) K(KEY_SPACE, Space) K(KEY_ENTER, Enter) K(KEY_TAB, Tab)
        K(KEY_ESC, Escape) K(KEY_BACKSPACE, Backspace) K(KEY_CAPSLOCK, CapsLock) K(KEY_INSERT, Insert)
        K(KEY_DELETE, Delete) K(KEY_HOME, Home) K(KEY_END, End) K(KEY_PAGEUP, PageUp) K(KEY_PAGEDOWN, PageDown)
        K(KEY_MINUS, Minus) K(KEY_EQUAL, Equals) K(KEY_GRAVE, Grave) K(KEY_LEFTBRACE, LeftBracket)
        K(KEY_RIGHTBRACE, RightBracket) K(KEY_BACKSLASH, Backslash) K(KEY_SEMICOLON, Semicolon)
        K(KEY_APOSTROPHE, Apostrophe) K(KEY_COMMA, Comma) K(KEY_DOT, Period) K(KEY_SLASH, Slash)
        K(KEY_KP0, Kp0) K(KEY_KP1, Kp1) K(KEY_KP2, Kp2) K(KEY_KP3, Kp3) K(KEY_KP4, Kp4) K(KEY_KP5, Kp5) K(KEY_KP6, Kp6)
        K(KEY_KP7, Kp7) K(KEY_KP8, Kp8) K(KEY_KP9, Kp9) K(KEY_KPPLUS, KpPlus) K(KEY_KPMINUS, KpMinus)
        K(KEY_KPASTERISK, KpMultiply) K(KEY_KPSLASH, KpDivide) K(KEY_KPDOT, KpPeriod) K(KEY_KPENTER, KpEnter)
        K(BTN_LEFT, MouseLeft) K(BTN_RIGHT, MouseRight) K(BTN_MIDDLE, MouseMiddle)
        // Mice report their thumb buttons as SIDE/EXTRA; a few use BACK/FORWARD.
        K(BTN_SIDE, Mouse4) K(BTN_EXTRA, Mouse5) K(BTN_BACK, Mouse4) K(BTN_FORWARD, Mouse5)
#undef K
        default: return std::nullopt;
    }
}

Decoder::Result Decoder::feed(const input_event& e, DeviceHub& hub) {
    if (e.type == EV_SYN && e.code == SYN_DROPPED) {
        dropped_ = true;
        clear();
        return {};
    }
    if (e.type == EV_SYN && e.code == SYN_REPORT) {
        if (dropped_) {  // everything since the drop is incomplete: discard it
            dropped_ = false;
            clear();
            return {false, false, true};
        }
        const auto t = event_time(e);
        const Result result{!keys_.empty() || motion_ != MouseCounts{} || wheel_ != 0, motion_ != MouseCounts{}, false};
        for (const auto& change : keys_) hub.key(id_, change.key, change.down, t);
        if (result.motion) hub.mouse(id_, motion_, t);
        if (wheel_ != 0) hub.wheel(id_, wheel_, t);
        clear();
        return result;
    }
    if (e.type == EV_KEY && e.value != 2) {  // 2 is auto-repeat
        if (const auto key = key_from_code(e.code)) keys_.push_back({*key, e.value != 0});
    } else if (e.type == EV_REL) {
        switch (e.code) {
            case REL_X: motion_.x += e.value; break;
            case REL_Y: motion_.y += e.value; break;
            // Devices with the high-resolution axis send both; use exactly one.
            case REL_WHEEL: if (!hires_) wheel_ += e.value; break;
            case REL_WHEEL_HI_RES: if (hires_) wheel_ += e.value / 120.; break;
            default: break;
        }
    }
    return {};
}
}  // namespace kbm::evdev
