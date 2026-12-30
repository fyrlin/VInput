// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// GTA VI running on this console. Only kbm_native.elf contains this. docs/NATIVE-AIM.md
#include "kbm/gta6/camera_hook.hpp"
#include <sys/types.h>

namespace kbm::console {

// From ps5-gta6-rawaim, kbm_gta6_rawaim.c (third_party/rawaim), rewritten in C++ on 2026-12-26.
// Memory is reached through the page tables of the game and the kernel's map of physical memory,
// which goes around the write protection of the code. Added: every access first checks that the
// process is still the same one, and the version comes from the system where it can be read.
class Ps5Game : public gta6::PatchableGame {
public:
    std::optional<gta6::Identity> identity() override;
    bool read(const gta6::Identity& run, std::uint64_t address, std::span<std::byte> into) override;
    bool write_data(const gta6::Identity& run, std::uint64_t address, std::span<const std::byte> from) override;
    bool write_code(const gta6::Identity& run, std::uint64_t address, std::span<const std::byte> from) override;
    // "system", "code" (the system did not say, but the code is that of 01.002.001) or "unknown".
    [[nodiscard]] const char* version_from() const { return version_from_; }
private:
    bool find();
    [[nodiscard]] bool alive() const;
    [[nodiscard]] std::optional<std::uint64_t> physical(std::uint64_t address, std::uint64_t& left) const;
    template <class Copy> bool each_page(const gta6::Identity& run, std::uint64_t address, std::size_t size, Copy copy);
    std::optional<gta6::Identity> run_;
    std::optional<Time> searched_;
    intptr_t process_ = 0;                             // of the kernel
    std::uint64_t space_ = 0, map_ = 0, tables_ = 0;  // its memory, physical memory, page tables
    const char* version_from_ = "unknown";
};

}  // namespace kbm::console
