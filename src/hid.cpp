// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Values from the USB HID Usage Tables, keyboard/keypad page.
#include "kbm/hid.hpp"

namespace kbm {
std::optional<Key> key_from_hid_usage(unsigned usage) {
    const auto offset = [usage](Key first, unsigned from) {
        return static_cast<Key>(index(first) + (usage - from));
    };
    if (usage >= 0x04 && usage <= 0x1D) return offset(Key::A, 0x04);
    if (usage >= 0x1E && usage <= 0x26) return offset(Key::Num1, 0x1E);
    if (usage >= 0x3A && usage <= 0x45) return offset(Key::F1, 0x3A);
    if (usage >= 0x59 && usage <= 0x61) return offset(Key::Kp1, 0x59);
    switch (usage) {
        case 0x27: return Key::Num0;
        case 0x28: return Key::Enter;
        case 0x29: return Key::Escape;
        case 0x2A: return Key::Backspace;
        case 0x2B: return Key::Tab;
        case 0x2C: return Key::Space;
        case 0x2D: return Key::Minus;
        case 0x2E: return Key::Equals;
        case 0x2F: return Key::LeftBracket;
        case 0x30: return Key::RightBracket;
        case 0x31: case 0x32: return Key::Backslash;
        case 0x33: return Key::Semicolon;
        case 0x34: return Key::Apostrophe;
        case 0x35: return Key::Grave;
        case 0x36: return Key::Comma;
        case 0x37: return Key::Period;
        case 0x38: return Key::Slash;
        case 0x39: return Key::CapsLock;
        case 0x49: return Key::Insert;
        case 0x4A: return Key::Home;
        case 0x4B: return Key::PageUp;
        case 0x4C: return Key::Delete;
        case 0x4D: return Key::End;
        case 0x4E: return Key::PageDown;
        case 0x4F: return Key::Right;
        case 0x50: return Key::Left;
        case 0x51: return Key::Down;
        case 0x52: return Key::Up;
        case 0x54: return Key::KpDivide;
        case 0x55: return Key::KpMultiply;
        case 0x56: return Key::KpMinus;
        case 0x57: return Key::KpPlus;
        case 0x58: return Key::KpEnter;
        case 0x62: return Key::Kp0;
        case 0x63: return Key::KpPeriod;
        case 0xE0: return Key::LCtrl;
        case 0xE1: return Key::LShift;
        case 0xE2: return Key::LAlt;
        case 0xE4: return Key::RCtrl;
        case 0xE5: return Key::RShift;
        case 0xE6: return Key::RAlt;
        default: return std::nullopt;
    }
}
}  // namespace kbm
