// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "reader.hpp"

namespace kbm::usb {
Reader::Reader(DeviceHub& hub, DeviceHub::Id id, UsbFs::Ioctl call, const std::vector<Source>& sources)
    : device_(hub, id),
      usb_(std::move(call),
           [this](int i, Bytes data) { if (!device_.report(interfaces_[static_cast<std::size_t>(i)], data, now_)) ++not_understood_; },
           [this](int) { device_.lost(now_); }) {
    for (const auto& s : sources) {
        if (!s.format.keyboard() && !s.format.mouse()) continue;
        const int i = usb_.open(s.interface.endpoint, s.format.longest());
        if (i < 0) { ++refused_; continue; }
        interfaces_[static_cast<std::size_t>(i)] = s.interface.number;
        device_.add(s.interface.number, s.format);
        ++count_;
    }
}
bool Reader::service(Time t) {
    if (gone_) return false;
    now_ = t;
    if (usb_.service()) return true;
    gone_ = true;
    device_.disconnect(t);
    return false;
}
}  // namespace kbm::usb
