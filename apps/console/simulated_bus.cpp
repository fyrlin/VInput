// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "simulated_bus.hpp"
#include <fstream>
#include <sstream>

namespace kbm::diag {
SimulatedDevice device_from_fixture(const std::string& path, Port::Identity identity) {
    SimulatedDevice d;
    d.identity = identity;
    std::ifstream file(path);
    std::vector<std::uint8_t>* into = nullptr;
    for (std::string line; std::getline(file, line);) {
        if (line.empty() || line[0] == '#') continue;
        if (line == "[configuration]") { into = &d.configuration; continue; }
        if (line.starts_with("[report ")) { into = &d.descriptions[static_cast<std::uint8_t>(std::stoi(line.substr(8)))]; continue; }
        std::istringstream bytes(line);
        for (unsigned b = 0; into && bytes >> std::hex >> b;) into->push_back(static_cast<std::uint8_t>(b));
    }
    for (const auto& i : usb::find_interfaces(d.configuration)) {
        d.drivers[i.index] = true;
        // Not in the file: made up, without keys or movement.
        if (!d.descriptions.contains(i.number)) d.descriptions[i.number] = {6, 0, 0xff, 9, 1, 0xa1, 1, 9, 2, 0x15, 0, 0x25, 1, 0x75, 8, 0x95, 8, 0x81, 2, 0xc0};
    }
    return d;
}
SimulatedDevice simulated_keyboard() {
    SimulatedDevice d;
    d.identity = {0x1209, 0x0001};  // pid.codes, for tests
    d.configuration = {9, 2, 34, 0, 1, 1, 0, 0xa0, 50, 9, 4, 0, 0, 1, 3, 1, 1, 0, 9, 0x21, 0x11, 1, 0, 1, 0x22, 45, 0, 7, 5, 0x81, 3, 8, 0, 1};
    d.descriptions[0] = {5, 1, 9, 6, 0xa1, 1, 5, 7, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0, 0x25, 1, 0x75, 1, 0x95, 8, 0x81, 2, 0x95, 1, 0x75, 8, 0x81, 1,
                         0x95, 6, 0x75, 8, 0x15, 0, 0x25, 0x65, 0x19, 0, 0x29, 0x65, 0x81, 0, 0xc0};
    d.configuration[25] = static_cast<std::uint8_t>(d.descriptions[0].size());
    d.drivers[0] = true;
    return d;
}
}  // namespace kbm::diag
