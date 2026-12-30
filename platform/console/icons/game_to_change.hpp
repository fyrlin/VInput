// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The memory of the running game, to look at and to change. For the programs that say so in their first lines.
#include "game_memory.hpp"
#include "output.hpp"
#include "kbm/gfx/prompt_keys.hpp"
#include <algorithm>
#include <chrono>
#include <functional>
#include <ps5/kernel.h>

namespace kbm::console {
class GameToChange : public kbm::gfx::ChangeableMemory {
public:
    explicit GameToChange(const GameMemory& game)
        : game_(game), memory_(game.top_table(), [&game](std::uint64_t at, std::span<std::uint8_t> into) { return game.read(at, into); }) {}
    // Called now and then in between, as one round of the program takes several pictures of the game.
    std::function<void()> between;
    void now_and_then() const {
        if (busy_ || !between) return;
        const auto now = kbm::diag::now();
        if (now - last_ < std::chrono::milliseconds(2)) return;
        busy_ = true;
        between();
        busy_ = false;
        last_ = now;
    }
    bool read(std::uint64_t address, std::span<std::uint8_t> into) const override { now_and_then(); return memory_.read(address, into); }
    bool code(std::uint64_t address) const override { return memory_.code(address); }
    bool write(std::uint64_t address, std::span<const std::uint8_t> from) override {
        now_and_then();
        return memory_.write(address, from, [this](std::uint64_t physical, std::span<const std::uint8_t> piece) {
            return kernel_copyin(piece.data(), static_cast<intptr_t>(game_.kernel_address(physical)), piece.size()) == 0;
        });
    }
private:
    const GameMemory& game_;
    mutable bool busy_ = false;
    mutable kbm::Time last_{0};
    kbm::gfx::ProgramMemory memory_;
};
}  // namespace kbm::console
