// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Looks for the button pictures of GTA VI in the memory of the running game and says what it
// found. It reads only: this program contains nothing that writes to the game. docs/INGAME-PROMPTS.md
#include "icons/game_memory.hpp"
#include "kbm/gfx/search_report.hpp"
#include <chrono>
#include <unistd.h>

int main() {
    bool reader = true;
    const auto write_line = [&](const std::string& line) {
        for (std::size_t at = 0; reader && at < line.size();) {
            const auto n = ::write(STDOUT_FILENO, line.data() + at, line.size() - at);
            if (n <= 0) reader = false;
            else at += static_cast<std::size_t>(n);
        }
    };
    write_line("{\"icons\":1,\"type\":\"hello\",\"version\":\"" KBM_VERSION "\"}\n");
    const auto game = kbm::console::GameMemory::find();
    if (!game) {
        write_line("{\"icons\":1,\"type\":\"error\",\"text\":\"no_game\"}\n");
        return 1;
    }
    const auto until = std::chrono::steady_clock::now() + std::chrono::minutes(5);
    kbm::gfx::search_and_report(
        game->top_table(), [&](std::uint64_t at, std::span<std::uint8_t> into) { return game->read(at, into); },
        [&] {
            usleep(500);  // leave the game some room
            return reader && game->alive() && std::chrono::steady_clock::now() < until;
        },
        write_line);
    return 0;
}
