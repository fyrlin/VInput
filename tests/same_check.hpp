// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The code of the game may not be in this repository. Any other bytes with the same CRC-32 do.
#include "kbm/gfx/settings_tab.hpp"
#include "test.hpp"
#include <cstdint>
#include <cstring>

inline void fill_with_check(std::uint8_t* p, std::size_t size, std::uint32_t check) {
    std::memset(p, 0x90, size);
    // The four last bytes are found from behind: each value of the check comes from exactly one other.
    std::uint32_t table[256];
    for (std::uint32_t i = 0; i < 256; ++i) { std::uint32_t v = i; for (int k = 0; k < 8; ++k) v = v >> 1 ^ (v & 1 ? 0xEDB88320u : 0u); table[i] = v; }
    std::uint32_t want = ~check;
    for (int k = 0; k < 4; ++k) for (std::uint32_t i = 0; i < 256; ++i) if (table[i] >> 24 == want >> 24) { want = (want ^ table[i]) << 8 | i; break; }
    want ^= ~kbm::gfx::SettingsTab::checksum({p, size - 4});
    std::memcpy(p + size - 4, &want, 4);
    CHECK(kbm::gfx::SettingsTab::checksum({p, size}) == check);
}
