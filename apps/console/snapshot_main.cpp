// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Copies the memory behind the open menus of the running game to the PC of its owner, once, to find out
// there how the game keeps its rows and which one is selected. It reads only: this program contains nothing
// that writes to the game. The copy is the owner's and private. tools/menu_snapshot.py, docs/MENU-POINTER.md
#include "icons/game_memory.hpp"
#include "kbm/gfx/menu_snapshot.hpp"
#include <chrono>
#include <unistd.h>

namespace {
struct Head { char mark[4]{'K', 'B', 'M', 'S'}; std::uint32_t size = 0; std::uint64_t at = 0; };  // the last: size 0, and how many came
static_assert(sizeof(Head) == 16);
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
std::string quoted(const std::string& text) {  // from the game's memory
    std::string out = "\"";
    for (const char c : text) out += c >= 32 && c < 127 && c != '"' && c != '\\' ? c : '?';
    return out + "\"";
}
}  // namespace

int main() {
    using namespace std::chrono;
    using kbm::gfx::MenuSnapshot;
    if (!write_line("{\"snapshot\":1,\"type\":\"hello\",\"version\":\"" KBM_VERSION "\"}\n")) return 1;
    const auto game = kbm::console::GameMemory::find();
    const auto image = game ? game->image() : 0;
    if (!image) {
        write_line(game ? "{\"snapshot\":1,\"type\":\"error\",\"text\":\"no_image\"}\n" : "{\"snapshot\":1,\"type\":\"error\",\"text\":\"no_game\"}\n");
        return 1;
    }
    const kbm::gfx::ProgramMemory memory(game->top_table(), [&](std::uint64_t at, std::span<std::uint8_t> into) { return game->read(at, into); });
    const auto check = check_addresses(memory, image);
    const auto list = list_menus(memory, image);
    const auto begin = steady_clock::now();
    const auto ms = [&] { return std::to_string(duration_cast<milliseconds>(steady_clock::now() - begin).count()); };
    // First everything on the screens of the menus, then what that leads to, nearest first. The HUD and the radar are not menus.
    std::string menus;
    std::vector<std::uint64_t> on_screen, roots;
    for (const auto& m : list.menus) {
        std::size_t objects = 0;
        if (m.name.find(",824569,") == std::string::npos && m.name.find(",12107,") == std::string::npos) {
            const auto tree = menu_tree(memory, image, m.movie);
            objects = tree.size();
            on_screen.insert(on_screen.end(), tree.begin(), tree.end());
            roots.push_back(m.object);
            roots.push_back(m.movie);
        }
        menus += (menus.empty() ? "{" : ",{") + ("\"name\":" + quoted(m.name)) + ",\"object\":" + std::to_string(m.object) + ",\"movie\":" + std::to_string(m.movie) + ",\"objects\":" + std::to_string(objects) + "}";
    }
    MenuSnapshot open(memory, image);
    open.take(on_screen);
    open.take(roots);
    const auto a = open.pages();
    if (!write_line("{\"snapshot\":1,\"type\":\"begin\",\"image\":" + std::to_string(image) + ",\"slot\":" + (check.slot ? "true" : "false") + ",\"functions\":" + std::to_string(check.functions) +
                    ",\"state\":\"" + state_id(list.state) + "\",\"menus\":[" + menus + "],\"objects\":" + std::to_string(on_screen.size()) + ",\"pages\":" + std::to_string(a.size()) +
                    ",\"full\":" + (open.full() ? "true" : "false") + ",\"ms\":" + ms() + "}\n")) return 1;
    for (const auto& p : a) {
        Head head;
        head.size = MenuSnapshot::page;
        head.at = p.at;
        if (!write_all(&head, sizeof head) || !write_all(p.bytes->data(), p.bytes->size())) return 1;
    }
    Head end;
    end.at = a.size();
    return write_all(&end, sizeof end) ? 0 : 1;
}
