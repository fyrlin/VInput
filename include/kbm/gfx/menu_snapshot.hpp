// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A copy of the memory behind the menus that are open: from each menu it follows the pointers, nearest
// first, and keeps every page it comes to. It reads only. What the rows of a menu look like in memory is
// found on the PC, by comparing copies made before and after the selection moved.
#include "kbm/gfx/menu_list.hpp"
#include <array>
#include <functional>
#include <memory>
#include <unordered_map>

namespace kbm::gfx {
class MenuSnapshot {
public:
    static constexpr std::uint64_t page = 0x1000;
    static constexpr std::uint64_t reach = 0x400;           // followed from where a pointer leads
    static constexpr std::size_t most_pages = 8192;         // 32 MB
    static constexpr std::size_t most_missing = 65536;      // addresses that lead nowhere
    using Page = std::array<std::uint8_t, page>;
    // Where to begin; the game's own program is left out, it is known.
    MenuSnapshot(const Memory& memory, std::uint64_t image) : memory_(memory), image_(image) {}
    void take(std::span<const std::uint64_t> roots, std::size_t limit = most_pages);
    struct Taken { std::uint64_t at; const Page* bytes; };
    [[nodiscard]] std::vector<Taken> pages() const;  // by address
    [[nodiscard]] bool full() const { return full_; }
private:
    struct Kept { Page bytes; std::array<std::uint64_t, page / 8 / 64> followed{}; };
    Kept* at(std::uint64_t address, std::size_t limit);
    const Memory& memory_;
    std::uint64_t image_;
    std::unordered_map<std::uint64_t, std::unique_ptr<Kept>> kept_;  // null: cannot be read
    std::size_t count_ = 0;
    bool full_ = false;
};
// Everything on the screen of one menu, from the top down: its stage, and of each object the ones inside it.
// The places are from the first copies (docs/MENU-POINTER.md). Empty if the menu is not built like that.
std::vector<std::uint64_t> menu_tree(const Memory& memory, std::uint64_t image, std::uint64_t movie, std::size_t most = 20000);
// Objects that the game's own variables lead to and that are shaped like its list of open screens. The shape is
// from the notes of truekeys about the PC version; whether it is the same here is what the copies will show.
std::vector<std::uint64_t> screen_lists(const Memory& memory, std::uint64_t image, std::size_t most = 64, const std::function<bool()>& go_on = {});
}  // namespace kbm::gfx
