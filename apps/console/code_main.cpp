// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Copies the program code of the running game to the PC of its owner, to find out there when the game
// shows a menu. It reads only: this program contains nothing that writes to the game. The copy is
// the owner's and private; it is never part of this project. tools/copy_code.py, docs/INGAME-PROMPTS.md
#include "icons/game_memory.hpp"
#include "kbm/gfx/menu_list.hpp"
#include <array>
#include <cstring>
#include <unistd.h>
#include <vector>

namespace {
constexpr std::uint64_t page = 0x4000, block = 64 * page, all = 0x0A800000;  // code and the tables behind it
struct Head { char mark[4]{'K', 'B', 'M', 'C'}; std::uint32_t size = 0; std::uint64_t at = 0, readable = 0; };  // a bit for each page
static_assert(sizeof(Head) == 24);
bool write_all(const void* data, std::size_t size) {
    const auto* const bytes = static_cast<const char*>(data);
    for (std::size_t at = 0; at < size;) {
        const auto n = ::write(STDOUT_FILENO, bytes + at, size - at);
        if (n <= 0) return false;
        at += static_cast<std::size_t>(n);
    }
    return true;
}
bool write_line(const std::string& line) { return write_all(line.data(), line.size()); }
}  // namespace

int main() {
    if (!write_line("{\"code\":1,\"type\":\"hello\",\"version\":\"" KBM_VERSION "\"}\n")) return 1;
    const auto game = kbm::console::GameMemory::find();
    const auto image = game ? game->image() : 0;
    if (!image) {
        write_line(game ? "{\"code\":1,\"type\":\"error\",\"text\":\"no_image\"}\n" : "{\"code\":1,\"type\":\"error\",\"text\":\"no_game\"}\n");
        return 1;
    }
    const kbm::gfx::ProgramMemory memory(game->top_table(), [&](std::uint64_t at, std::span<std::uint8_t> into) { return game->read(at, into); });
    const auto check = check_addresses(memory, image);
    const auto list = list_menus(memory, image);
    std::string menus;
    for (const auto& m : list.menus) menus += (menus.empty() ? "[" : ",[") + std::to_string(m.object_kind) + "," + std::to_string(m.movie_kind) + "]";
    if (!write_line("{\"code\":1,\"type\":\"begin\",\"slot\":" + std::string(check.slot ? "true" : "false") + ",\"functions\":" + std::to_string(check.functions) +
                    ",\"size\":" + std::to_string(all) + ",\"kinds\":[" + menus + "]}\n")) return 1;
    std::vector<std::uint8_t> bytes(block);
    for (std::uint64_t at = 0; at < all && game->alive(); at += block) {
        Head head;
        head.size = static_cast<std::uint32_t>(std::min(block, all - at));
        head.at = at;
        for (std::uint64_t i = 0; i * page < head.size; ++i) {
            const auto part = std::span(bytes).subspan(i * page, page);
            if (memory.read(image + at + i * page, part)) head.readable |= std::uint64_t{1} << i;
            else std::memset(part.data(), 0, part.size());
        }
        if (!write_all(&head, sizeof head) || !write_all(bytes.data(), head.size)) return 1;
    }
    Head end;
    end.at = all;
    return write_all(&end, sizeof end) ? 0 : 1;
}
