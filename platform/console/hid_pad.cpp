// Copyright (C) 2026 rbalage, mkb-global
// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// The header says where this comes from and what changed.
#include "hid_pad.hpp"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>

namespace kbm::console {
HidReport hid_report(const PadState& state) {
    // In the order of PadOutput, without the stick directions.
    constexpr std::array<std::uint32_t, index(PadOutput::LeftStickUp)> bits{
        0x4000, 0x2000, 0x8000, 0x1000, 0x400, 0x800, 0x100, 0x200, 0x2, 0x4, 0x10, 0x40, 0x80, 0x20, 0x8, 0x200000, 0x100000};
    HidReport out;
    for (std::size_t i = 0; i < bits.size(); ++i) if (state.buttons[i]) out.buttons |= bits[i];
    out.left_x = stick_byte(state.left.x);
    out.left_y = stick_byte(-state.left.y);
    out.right_x = stick_byte(state.right.x);
    out.right_y = stick_byte(-state.right.y);
    // A trigger that is pressed at all must not round to zero: its button is down.
    const auto trigger = [](double v) { return static_cast<std::uint8_t>(v > 0 ? std::clamp(std::lround(v * 255), 1L, 255L) : 0L); };
    out.l2 = trigger(state.l2);
    out.r2 = trigger(state.r2);
    return out;
}

bool HidPad::add(std::uint32_t user) {
    if (present()) return true;
    alignas(8) std::array<std::uint8_t, hid_description_size> description{};
    description[0] = 3;     // kind of connection
    std::memcpy(&description[0x1c], &user, sizeof user);
    description[0x20] = 1;  // a controller
    last_ = clock_().count();
    HidRequest request{.command = 3, .data = description.data(), .out = &handle_};
    if (call_(hid_add, &request) != 0) {
        counters_.last_error = errno;
        handle_ = -1;
        return false;
    }
    if (!present()) counters_.last_error = ENXIO;
    return present();
}
// `unless_let_go`: do not try, or try again, once watch() has made the controller neutral meanwhile.
bool HidPad::insert(const HidReport& report, bool unless_let_go) {
    const auto handle = handle_;
    if (handle < 0) { errno = ENODEV; return false; }
    HidRequest request{.command = static_cast<std::uint32_t>(handle), .data = &report};
    int result = -1;
    for (int i = 0; i < 3; ++i) {
        if (unless_let_go && let_go_) { errno = EINTR; break; }
        if ((result = call_(hid_insert, &request)) == 0 || errno != EINTR) break;
    }
    return result == 0;
}
bool HidPad::send(const PadState& state, Time) {
    const auto start = clock_();
    if (sent_any_) counters_.longest_gap = std::max(counters_.longest_gap, start - Time(last_));
    sent_any_ = true;
    const auto before = last_;
    last_ = start.count();  // first: if this call is held up, watch() still comes after it
    // Also if this frame is neutral anyway: presses may be waiting behind it.
    bool silent = let_go_ || start.count() - before >= pad_silence.count();
    if (silent) let_go_ = false;  // only then: watch() may have set it since it was read
    bool ok = insert(hid_report(silent ? PadState{} : state), true);
    int error = errno;
    counters_.longest_call = std::max(counters_.longest_call, clock_() - start);
    // Checked last. It came while this frame was on its way, which may have undone what it did. Neutral goes last.
    if (let_go_) {
        silent = true;
        let_go_ = false;
        ok = insert({});
        error = errno;
    }
    held_back_ = silent && ok;
    if (ok) ++counters_.sent;
    else {
        ++counters_.failed;
        counters_.last_error = error;
        last_ = before;  // the system still has the frame before, so watch() must not wait longer
    }
    return ok && !silent;
}
bool HidPad::remove() {
    const auto handle = handle_;
    if (handle < 0) return true;
    const HidReport neutral;
    insert(neutral);
    HidRemove request{.handle = static_cast<std::uint32_t>(handle)};
    for (int i = 0; i < 5; ++i) {
        if (call_(hid_remove, &request) == 0) { handle_ = -1; return true; }
        if (handle_ < 0) return true;  // a handler was faster
    }
    return false;
}
void HidPad::watch() {
    if (!present()) return;
    const auto silent = clock_() - Time(last_);
    if (silent < pad_silence) return;
    let_go_ = true;  // first, also if removing fails
    if (silent >= give_up) { remove(); return; }
    const HidReport neutral;
    insert(neutral);
}
}  // namespace kbm::console
