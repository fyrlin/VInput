// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// What the diagnostic needs from USB. The console's version is platform/console/ugen.cpp;
// tests use a simulated one.
#include "kbm/usb.hpp"
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kbm::diag {

inline constexpr std::uint16_t sony = 0x054c;  // controllers and what else belongs to the console

// One open device. Errors are left in `error`, as errno.
class Port {
public:
    virtual ~Port() = default;  // closes it, and changes nothing else
    struct Identity { std::uint16_t vendor = 0, product = 0; bool operator==(const Identity&) const = default; };
    virtual std::optional<Identity> identity() = 0;
    virtual std::vector<std::uint8_t> configuration() = 0;  // empty: not readable
    virtual std::vector<std::uint8_t> report_descriptor(const usb::HidInterface& interface) = 0;
    virtual std::optional<bool> system_driver(const usb::HidInterface& interface) = 0;  // empty: not known
    // These four need a port opened for taking.
    // Success does not mean it stays away: ask system_driver.
    virtual bool detach(const usb::HidInterface& interface) = 0;
    virtual bool set_protocol(const usb::HidInterface& interface, bool report) = 0;  // false: the boot format
    virtual bool give_back() = 0;  // the device starts afresh, and the system finds it again
    virtual int call(unsigned long request, void* argument) = 0;  // for UsbFs
    int error = 0;
};

class Bus {
public:
    virtual ~Bus() = default;
    virtual std::vector<std::string> paths() = 0;  // devices there are now
    // Without `take` only for reading descriptions, and of a Sony device only its identity and configuration.
    virtual std::unique_ptr<Port> open(const std::string& path, bool take) = 0;  // null: see error
    int error = 0;
};
}  // namespace kbm::diag
