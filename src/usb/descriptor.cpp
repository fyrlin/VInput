// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// USB 2.0, chapter 9.6, and Device Class Definition for HID 1.11, chapter 6.2.1.
#include "kbm/usb.hpp"

namespace kbm::usb {
std::vector<HidInterface> find_interfaces(Bytes d) {
    enum : std::uint8_t { configuration = 2, interface = 4, endpoint = 5, hid = 0x21, report = 0x22 };
    std::vector<HidInterface> out;
    if (d.size() < 9 || d[0] < 9 || d[1] != configuration) return {};
    // What follows the stated length is not part of it; less than that is damage.
    const auto total = static_cast<std::size_t>(d[2] | d[3] << 8);
    if (total < 9 || total > d.size()) return {};
    d = d.first(total);
    std::optional<HidInterface> current;
    int place = -1, last = -1;
    while (!d.empty()) {
        const std::size_t length = d[0];
        if (length < 2 || length > d.size()) return {};
        if (d[1] == interface) {
            current.reset();
            if (length < 9) return {};
            // Other settings of an interface follow it and are not counted, as in FreeBSD's usb_parse.c.
            if (d[2] != last) { last = d[2]; ++place; }
            if (d[3] == 0 && d[5] == 3) {
                current.emplace();
                current->number = d[2];
                current->index = static_cast<std::uint8_t>(place);
                current->boot_keyboard = d[6] == 1 && d[7] == 1;
                current->boot_mouse = d[6] == 1 && d[7] == 2;
            }
        } else if (d[1] == hid && current) {
            for (std::size_t i = 6; i + 3 <= length && i < 6 + 3u * d[5]; i += 3)
                if (d[i] == report && !current->report_descriptor) current->report_descriptor = static_cast<std::uint16_t>(d[i + 1] | d[i + 2] << 8);
        } else if (d[1] == endpoint && current) {
            if (length < 7) return {};
            if ((d[2] & 0x80) && (d[3] & 3) == 3) {  // interrupt, towards the host
                current->endpoint = d[2];
                current->max_packet = static_cast<std::uint16_t>((d[4] | d[5] << 8) & 0x7ff);
                current->interval = d[6];
                out.push_back(*current);
                current.reset();  // one is enough
            }
        }
        d = d.subspan(length);
    }
    return out;
}
}  // namespace kbm::usb
