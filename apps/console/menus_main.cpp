// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Lists the menus GTA VI has loaded, for a minute. It reads only: this program contains nothing
// that writes to the game. docs/INGAME-PROMPTS.md
#include "icons/game_memory.hpp"
#include "kbm/gfx/menu_list.hpp"
#include <chrono>
#include <unistd.h>

int main() {
    using namespace std::chrono;
    bool reader = true;
    const auto write_line = [&](const std::string& line) {
        for (std::size_t at = 0; reader && at < line.size();) {
            const auto n = ::write(STDOUT_FILENO, line.data() + at, line.size() - at);
            if (n <= 0) reader = false;
            else at += static_cast<std::size_t>(n);
        }
    };
    write_line("{\"menus\":1,\"type\":\"hello\",\"version\":\"" KBM_VERSION "\"}\n");
    const auto game = kbm::console::GameMemory::find();
    const auto image = game ? game->image() : 0;
    if (!image) {
        write_line(game ? "{\"menus\":1,\"type\":\"error\",\"text\":\"no_image\"}\n" : "{\"menus\":1,\"type\":\"error\",\"text\":\"no_game\"}\n");
        return 1;
    }
    kbm::gfx::MenuWatch watch({game->top_table(), [&](std::uint64_t at, std::span<std::uint8_t> into) { return game->read(at, into); }}, image, write_line);
    watch.start();
    const auto begin = steady_clock::now();
    std::uint64_t told = ~std::uint64_t{0}, ms = 0;
    while (reader && game->alive() && ms < 60000) {
        watch.look(ms);
        if (ms / 1000 != told) {
            told = ms / 1000;
            write_line("{\"menus\":1,\"type\":\"second\",\"at\":" + std::to_string(told) + "}\n");
        }
        usleep(200000);
        ms = static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now() - begin).count());
    }
    watch.end(ms >= 60000);
    return 0;
}
