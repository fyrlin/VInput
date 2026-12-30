// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// One open USB device: from finished transfers to DeviceHub. Finding and opening devices, and
// fetching their descriptors, is platform/console/ugen.cpp. docs/USB.md
#include "kbm/usb.hpp"
#include "usbfs.hpp"

namespace kbm::usb {
struct Source {
    HidInterface interface;
    ReportFormat format;
    bool described = true;  // false: the boot format, as its own description could not be read
};

class Reader {
public:
    ~Reader() { device_.disconnect(now_); }  // releases what it held
    // Interfaces without keys or mouse are skipped.
    Reader(DeviceHub& hub, DeviceHub::Id id, UsbFs::Ioctl call, const std::vector<Source>& sources);
    [[nodiscard]] int endpoints() const { return count_; }  // 0: nothing to read
    [[nodiscard]] int refused() const { return refused_; }     // interfaces the system would not open
    [[nodiscard]] std::uint64_t not_understood() const { return not_understood_; }  // reports
    // Call often, for instance whenever the file is readable. All reports of one call get the
    // time `t`. False: the device is gone and everything it held is released.
    bool service(Time t);
    [[nodiscard]] HidDevice& device() { return device_; }
    [[nodiscard]] const HidDevice& device() const { return device_; }
    [[nodiscard]] const UsbFs::Counters& counters() const { return usb_.counters(); }
private:
    HidDevice device_;
    std::array<std::uint8_t, UsbFs::max_endpoints> interfaces_{};
    int count_ = 0, refused_ = 0;
    std::uint64_t not_understood_ = 0;
    Time now_{0};
    bool gone_ = false;
    UsbFs usb_;
};
}  // namespace kbm::usb
