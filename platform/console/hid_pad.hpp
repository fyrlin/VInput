// Copyright (C) 2026 rbalage, mkb-global
// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A virtual controller through the PS5's /dev/hid.
// From src/vpad/vpad.h/.c of https://github.com/rbalage/mkb-global, commit ea933e6.
// Changed on 2026-12-25: C++; one controller; the calls are passed in, so tests can simulate
// the system; the handle is visible to a signal handler from the first moment; goes neutral by
// itself; always goes neutral before it is removed, and removing is tried again.
//
// The author ran it on firmware 11.20. Nobody we know of has on 14.40.
#include "kbm/output.hpp"
#include <array>
#include <cstddef>

namespace kbm::console {

struct HidReport {  // what the system copies; sticks 0..255, centre 128, y down
    std::uint8_t reserved0[0x0c]{};
    std::uint32_t buttons = 0;
    std::uint8_t left_x = 128, left_y = 128, right_x = 128, right_y = 128, l2 = 0, r2 = 0;
    std::uint8_t reserved1 = 0, active = 1;
    std::uint8_t reserved2[0x60]{};
    float orientation[4]{0, 0, 0, 1};
    std::uint8_t reserved3[0x18]{};
};
static_assert(sizeof(HidReport) == 0xa0 && offsetof(HidReport, buttons) == 0x0c && offsetof(HidReport, left_x) == 0x10 &&
              offsetof(HidReport, active) == 0x17 && offsetof(HidReport, orientation) == 0x78);
HidReport hid_report(const PadState& state);

struct HidRequest { std::uint32_t command = 0, reserved = 0; const void* data = nullptr; volatile void* out = nullptr; };
struct HidRemove { std::uint8_t command = 5, reserved[7]{}; std::uint32_t handle = 0, reserved2 = 0; };
static_assert(sizeof(HidRequest) == 0x18 && sizeof(HidRemove) == 0x10);
inline constexpr unsigned long hid_add = 0xc018482aUL, hid_insert = 0x8018482cUL, hid_remove = 0x80104850UL;
inline constexpr std::size_t hid_description_size = 168;

class HidPad : public PadSink {
public:
    // Like ioctl on the open file: sets errno. A plain function, because signal handlers use it.
    using Call = int (*)(unsigned long request, void* argument);
    using Clock = Time (*)();
    HidPad(Call call, Clock clock) : call_(call), clock_(clock) {}
    ~HidPad() override { remove(); }
    HidPad(const HidPad&) = delete;
    HidPad& operator=(const HidPad&) = delete;

    bool add(std::uint32_t user);
    [[nodiscard]] bool present() const { return handle_ >= 0; }
    // After watch() has let go of everything, or could have, nothing goes on by itself: the first
    // frame is neutral and the answer is false, as if it had not arrived.
    bool send(const PadState& state, Time now) override;
    [[nodiscard]] bool held_back() const { return held_back_; }  // that was so for the last frame: no error
    // watch() has stepped in since then, so that frame is over.
    [[nodiscard]] bool overtaken() const { return let_go_; }
    // Neutral, then gone. False: the system still has it, and only a restart of the console helps.
    bool remove();
    // For a timer: neutral after pad_silence without a frame that arrived, gone after `give_up`. This and
    // remove() may be called from a signal handler that has interrupted any other function here.
    void watch();
    static constexpr Time give_up = std::chrono::seconds(3);

    struct Counters { std::uint64_t sent = 0, failed = 0; Time longest_gap{0}, longest_call{0}; int last_error = 0; };
    [[nodiscard]] const Counters& counters() const { return counters_; }
    void next_period() { counters_.longest_gap = counters_.longest_call = Time{0}; }
private:
    bool insert(const HidReport& report, bool unless_let_go = false);
    Call call_;
    Clock clock_;
    volatile std::int32_t handle_ = -1;  // the system writes it
    volatile std::int64_t last_ = 0;     // when a frame last arrived
    volatile bool let_go_ = false;       // by watch()
    bool held_back_ = false;
    bool sent_any_ = false;
    Counters counters_;
};
}  // namespace kbm::console
