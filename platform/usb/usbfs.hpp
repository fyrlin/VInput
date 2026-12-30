// Copyright (C) 2026 coru182, PS5 Control Hub
// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Reads the interrupt inputs of one USB device through FreeBSD's USB_FS calls on its open file.
// From kbm_usbfs.h/.c of https://github.com/coru182/PS5-Control-Hub, commit ba8ac62 (v0.27).
// Changed on 2026-12-24: C++; 8 endpoints instead of 2; reports longer than one packet; an
// index instead of a device kind; a callback for lost reports; no statistics beyond counters.
//
// What they found out about FreeBSD (stable/11, sys/dev/usb/usb_generic.c): USB_FS_COMPLETE
// does not take an endpoint. Each open file has ONE queue of finished transfers. The call takes
// the oldest and WRITES the endpoint's index, so only that index says whose data it is.
#include <array>
#include <cstdint>
#include <functional>
#include <span>
#ifdef KBM_HOST_TEST
#include "fake_usb_ioctl.h"  // third_party/control-hub/tests
#else
#include <sys/types.h>
#include <sys/ioctl.h>
#include <dev/usb/usb.h>
#include <dev/usb/usb_ioctl.h>
#endif

namespace kbm::usb {
class UsbFs {
public:
    static constexpr int max_endpoints = 8;
    static constexpr std::uint32_t max_report = 1024;
    using Ioctl = std::function<int(unsigned long request, void* argument)>;  // like ioctl(), sets errno
    using OnReport = std::function<void(int endpoint, std::span<const std::uint8_t>)>;
    using OnLost = std::function<void(int endpoint)>;  // a transfer failed; reports may be missing
    struct Counters { std::uint64_t reports = 0, empty = 0, stalled = 0, failed = 0, not_started = 0, bad_index = 0; int last_error = 0; };

    UsbFs(Ioctl call, OnReport on_report, OnLost on_lost);
    ~UsbFs();  // stops and closes everything; reports nothing more
    UsbFs(const UsbFs&) = delete;
    UsbFs& operator=(const UsbFs&) = delete;

    // `report`: bytes of its longest report. Returns its index, or -1.
    int open(std::uint8_t address, std::size_t report);
    // Hands over every finished report and starts new transfers. False: the device is gone.
    bool service();
    [[nodiscard]] bool ok() const { return ready_; }
    [[nodiscard]] const Counters& counters() const { return counters_; }
private:
    struct Endpoint {
        std::array<std::uint8_t, max_report> buffer{};
        void* buffers[1]{};
        std::uint32_t lengths[1]{}, request = 0;
        bool open = false, pending = false, clear_stall = false;
        int refused = 0;
    };
    bool start(int index);
    bool take(bool deliver);
    void finished(int index, bool deliver);
    Ioctl call_;
    OnReport on_report_;
    OnLost on_lost_;
    std::array<usb_fs_endpoint, max_endpoints> kernel_{};
    std::array<Endpoint, max_endpoints> endpoints_{};
    int used_ = 0, unanswered_ = 0;
    bool ready_ = false;
    Counters counters_;
};
}  // namespace kbm::usb
