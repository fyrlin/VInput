// Copyright (C) 2026 fyrlin
// Copyright (C) 2026 soldsawn and contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The memory of the running game, to look at only. Finding the game and its page tables is from
// ps5-gta6-rawaim (third_party/rawaim), as in platform/console/game/, but without anything that writes.
#include "kbm/gfx/movie_search.hpp"
#include <optional>
#include <sys/types.h>

namespace kbm::console {
class GameMemory {
public:
    static std::optional<GameMemory> find();
    [[nodiscard]] bool alive() const;  // still the same run of the game
    [[nodiscard]] bool read(std::uint64_t physical, std::span<std::uint8_t> into) const;
    [[nodiscard]] std::uint64_t top_table() const { return top_; }
    [[nodiscard]] std::uint64_t image() const;  // where the game's program starts; 0: not known
    [[nodiscard]] std::uint64_t function(const char* name) const;  // of a system library, in the game; 0: not found
    [[nodiscard]] std::uint64_t kernel_address(std::uint64_t physical) const { return map_ + physical; }
private:
    pid_t pid_ = 0;
    intptr_t process_ = 0;
    std::uint64_t space_ = 0, map_ = 0, top_ = 0;
};
}  // namespace kbm::console
