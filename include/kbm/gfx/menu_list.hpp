// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The list of menus (Scaleform movies) GTA VI has loaded, for PPSA38500 01.002.001. Reads only.
// The addresses and field offsets are facts from gta6-phone-menu 66f2e92 (src/gta6_offsets.h,
// src/ps5_injector.c), which credits OpenLeonidaLoader. No code is copied.
#include "kbm/gfx/movie_search.hpp"
#include <optional>

namespace kbm::gfx {
class Memory {
public:
    virtual ~Memory() = default;
    [[nodiscard]] virtual bool read(std::uint64_t address, std::span<std::uint8_t> into) const = 0;
    [[nodiscard]] virtual bool code(std::uint64_t address) const = 0;  // can be run
    [[nodiscard]] std::optional<std::uint64_t> pointer(std::uint64_t address) const;
};
// A program's memory by its own addresses. Only ordinary memory of its own half can be reached.
class ProgramMemory : public Memory {
public:
    ProgramMemory(std::uint64_t top_table, ReadPhysical read) : top_(top_table), read_(std::move(read)) {}
    struct Place { std::uint64_t physical = 0, left = 0; bool code = false; };  // `left`: bytes to the end of the page
    [[nodiscard]] std::optional<Place> find(std::uint64_t address) const;
    [[nodiscard]] bool read(std::uint64_t address, std::span<std::uint8_t> into) const override;
    [[nodiscard]] bool code(std::uint64_t address) const override { const auto p = find(address); return p && p->code; }
    // Through `put`, which writes to a physical address. In small pieces: the console's way of writing goes through a pipe
    // nobody reads, and the system lets a single write of 8192 bytes or more wait there for ever.
    static constexpr std::size_t most_at_once = 4096;
    using WritePhysical = std::function<bool(std::uint64_t physical, std::span<const std::uint8_t> from)>;
    [[nodiscard]] bool write(std::uint64_t address, std::span<const std::uint8_t> from, const WritePhysical& put) const;
private:
    std::uint64_t top_;
    ReadPhysical read_;
};

struct AddressCheck {
    bool slot = false;       // the stored function pointer is the one we expect: the right version, and unchanged
    std::uint64_t other = 0; // or that of another mod: code that is not the game's own
    unsigned functions = 0;  // how many of the functions for drawing lie in code
    static constexpr unsigned all_functions = 5;
};
AddressCheck check_addresses(const Memory& memory, std::uint64_t image);

struct Menu {
    std::uint64_t object = 0, movie = 0;
    std::uint64_t object_kind = 0, movie_kind = 0;  // their first pointer, from the start of the image; 0: outside it
    std::string name;
    std::uint64_t entry = 0;  // what the list itself holds: its screen (menu_rows.hpp)
    bool operator==(const Menu&) const = default;
};
struct MenuList {
    enum class State { Ok, Unreadable, NoList, Implausible } state = State::Unreadable;
    std::uint32_t count = 0;   // as the game says
    unsigned empty = 0;        // places without a loaded menu
    unsigned broken = 0;       // could not be followed; the game may have been changing them
    std::vector<Menu> menus;
    static constexpr std::uint32_t most = 256;
};
const char* state_id(MenuList::State);
MenuList list_menus(const Memory& memory, std::uint64_t image);

// Looks again and again, and sends a line for each change. tools/list_menus.py reads them.
class MenuWatch {
public:
    using Write = std::function<void(const std::string&)>;
    MenuWatch(ProgramMemory memory, std::uint64_t image, Write write) : memory_(std::move(memory)), image_(image), write_(std::move(write)) {}
    void start();
    void look(std::uint64_t ms);
    void end(bool complete);
private:
    ProgramMemory memory_;
    std::uint64_t image_;
    Write write_;
    std::vector<Menu> open_;
    std::string last_;
    std::uint64_t looks_ = 0, told_ = 0;
};
}  // namespace kbm::gfx
