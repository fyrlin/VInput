// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// USB keyboards and mice, from their raw descriptors and reports. The format of a report is
// read from the device's own description, so movement has its full width and side buttons,
// several report IDs and long keyboard bitmaps work. No operating system calls. docs/USB.md
#include "kbm/devices.hpp"
#include <array>
#include <cstdint>
#include <span>

namespace kbm::usb {
using Bytes = std::span<const std::uint8_t>;

struct HidInterface {
    std::uint8_t number = 0, endpoint = 0;  // endpoint address, with the input bit
    std::uint8_t interval = 0;
    std::uint16_t max_packet = 0, report_descriptor = 0;  // bytes
    bool boot_keyboard = false, boot_mouse = false;       // offers the simple format as well
    // Its place among the interfaces, from 0. Not always its number: a Basilisk V3 Pro has them
    // in the order 0, 1, 2, 4, 3. FreeBSD's calls about drivers want this one.
    std::uint8_t index = 0;
    bool operator==(const HidInterface&) const = default;
};
// The interfaces in a configuration descriptor that send HID reports, in alternate setting 0.
// Nothing if the descriptor is damaged.
std::vector<HidInterface> find_interfaces(Bytes configuration);

// Where keys, buttons and movement are in the reports of one interface.
class ReportFormat {
public:
    // Nothing if the report descriptor is damaged. One without keys or mouse is valid.
    static std::optional<ReportFormat> parse(Bytes descriptor);
    static ReportFormat boot_keyboard();
    static ReportFormat boot_mouse();  // three buttons and movement; the standard has no wheel
    [[nodiscard]] bool keyboard() const { return keyboard_; }
    [[nodiscard]] bool mouse() const { return mouse_; }
    // Part of it says it is a joystick, gamepad or the like, whatever else is in there.
    [[nodiscard]] bool controller() const { return controller_; }
    [[nodiscard]] std::size_t longest() const;  // bytes of the longest report, with its ID
private:
    friend class HidDevice;
    enum class Axis : std::uint8_t { X, Y, Wheel };
    struct Bits { std::uint32_t at = 0; std::uint8_t size = 0; bool is_signed = false; };
    struct Button { Bits bits; Key key; };
    struct Movement { Bits bits; Axis axis; };
    struct Range { std::uint32_t first, last; };  // usage page in the upper half
    struct List { Bits bits; std::uint32_t count; std::int32_t lowest; std::vector<Range> usages; };  // the keys that are down
    struct Report {
        std::uint8_t id = 0;
        std::uint32_t bits = 0;  // with the ID
        std::vector<Button> buttons;
        std::vector<List> lists;
        std::vector<Movement> movements;
    };
    std::vector<Report> reports_;
    bool ids_ = false, keyboard_ = false, mouse_ = false, controller_ = false;
    friend struct Parser;
};

// One plugged-in device, which may have several interfaces. Everything it does belongs to one
// DeviceHub id, so unplugging it ends exactly what it had started. Reports change nothing
// but the difference to the last one. Never allocates while reading reports.
class HidDevice {
public:
    HidDevice(DeviceHub& hub, DeviceHub::Id id) : hub_(hub), id_(id) { connect(); }
    HidDevice(const HidDevice&) = delete;
    HidDevice& operator=(const HidDevice&) = delete;

    void add(std::uint8_t interface, const ReportFormat& format);
    // False if the report was not understood, and so ignored.
    bool report(std::uint8_t interface, Bytes data, Time t);
    // Reports may be missing: ends everything, as unplugging does. Keys still down need a fresh press.
    void lost(Time t);
    // For a device that comes while others are in use: what its first reports hold was perhaps
    // not pressed now, and needs to be let go first. keys() has it all the same.
    void doubt();
    void disconnect(Time t);  // unplugged; later reports are ignored
    // After DeviceHub::focus_lost, before focus_gained. Keep passing reports in between.
    void connect();
    [[nodiscard]] KeySet keys() const;  // as the device last said
    // All movement it has reported, before anything is done with it, and how many reports had some.
    [[nodiscard]] MouseCounts moved() const { return moved_; }
    [[nodiscard]] std::uint64_t movements() const { return movements_; }
private:
    struct Part { std::uint8_t interface = 0; ReportFormat::Report format; KeySet buttons, listed; bool unsure_buttons = false, unsure_list = false; };
    DeviceHub& hub_;
    DeviceHub::Id id_;
    std::vector<Part> parts_;
    std::vector<std::uint8_t> with_ids_;  // interfaces whose reports start with an ID
    MouseCounts moved_;
    std::uint64_t movements_ = 0;
    bool gone_ = false;
};
}  // namespace kbm::usb
