// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up game with page tables and a list of menus. Nothing here comes from the game.
#include "kbm/gfx/menu_list.hpp"
#include "../src/json.hpp"
#include "test.hpp"
#include <algorithm>
#include <cstring>
#include <map>
#include <set>
using namespace kbm;
using namespace kbm::gfx;

namespace {
constexpr std::uint64_t nx = std::uint64_t{1} << 63, image = 0x10000000, heap = 0x1000000000;
struct Game {
    std::map<std::uint64_t, std::array<std::uint8_t, 4096>> pages;
    std::uint64_t next = 0x1000, root = fresh();
    std::map<std::uint64_t, std::uint64_t> where;
    std::set<std::uint64_t> touched;
    std::uint64_t fresh() { const auto p = next; next += 0x1000; pages[p].fill(0); return p; }
    std::uint64_t& entry(std::uint64_t table, std::uint64_t i) { return *reinterpret_cast<std::uint64_t*>(pages[table].data() + i * 8); }
    std::uint64_t map(std::uint64_t address, std::uint64_t flags = 7 | nx) {
        address &= ~std::uint64_t{4095};
        if (where.contains(address)) return where[address];
        auto table = root;
        for (int shift = 39; shift > 12; shift -= 9) {
            auto& e = entry(table, address >> shift & 511);
            if (!e) { const auto p = fresh(); entry(table, address >> shift & 511) = p | 7; table = p; }
            else table = e & 0x000ffffffffff000;
        }
        const auto p = fresh();
        entry(table, address >> 12 & 511) = p | flags;
        return where[address] = p;
    }
    void put(std::uint64_t address, const void* data, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i) pages[map(address + i)][(address + i) & 4095] = static_cast<const std::uint8_t*>(data)[i];
    }
    void u64(std::uint64_t address, std::uint64_t v) { put(address, &v, 8); }
    ProgramMemory memory() {
        return {root, [this](std::uint64_t at, std::span<std::uint8_t> into) {
            const auto it = pages.find(at & ~std::uint64_t{4095});
            if (it == pages.end() || (at & 4095) + into.size() > 4096) return false;
            touched.insert(it->first);
            std::memcpy(into.data(), it->second.data() + (at & 4095), into.size());
            return true;
        }};
    }
    void count(std::uint32_t n) { put(heap + 0x1C, &n, 4); }
    void menu(unsigned i, const std::string& name, std::uint64_t at) {
        u64(heap + 0x2000 + i * 8, at);
        u64(at + 0x1348, at + 0x2000);
        u64(at + 0x2000, image + 0x1230);
        u64(at + 0x20C0, at + 0x3000);
        u64(at + 0x3018, at + 0x4000);
        u64(at + 0x4000, 5);
        u64(at + 0x3048, at + 0x5000);
        u64(at + 0x5068, at + 0x6FF8);  // the name runs into the next page
        put(at + 0x6FF8, name.c_str(), name.size() + 1);
    }
    Game() {
        for (const auto f : {0x01D49810, 0x01D4C170, 0x01D4F9B0, 0x01D516D0, 0x08DDF110}) map(image + std::uint64_t(f), 5);
        u64(image + 0x0A2CAFF0, image + 0x01753B30);
        u64(image + 0x0E76F4D0, heap);
        u64(heap + 0x20, heap + 0x2000);
        count(3);
        menu(0, "str:00048(1063843),824569,", heap + 0x100000);
        u64(heap + 0x2008, 0);
        menu(2, "str:1,1379793,", heap + 0x200000);
    }
};
std::vector<Json> parsed(const std::vector<std::string>& lines) {
    std::vector<Json> out;
    for (const auto& l : lines) {
        const auto j = parse_json(l);
        CHECK(j);
        if (j) out.push_back(*j);
    }
    return out;
}
}  // namespace

TEST(the_menus_are_listed_by_name) {
    Game g;
    const auto check = check_addresses(g.memory(), image);
    CHECK(check.slot && check.functions == 5);
    const auto list = list_menus(g.memory(), image);
    CHECK(list.state == MenuList::State::Ok && list.count == 3 && list.empty == 1 && list.broken == 0 && list.menus.size() == 2);
    const auto& m = list.menus[0];
    CHECK(m.name == "str:00048(1063843),824569," && m.object == heap + 0x102000 && m.movie == heap + 0x104000 && m.object_kind == 0x1230 && m.movie_kind == 0);
}
TEST(another_version_of_the_game_is_noticed) {
    Game g;
    g.u64(image + 0x0A2CAFF0, image + 0x01753B40);
    CHECK(!check_addresses(g.memory(), image).slot);
    g.u64(image + 0x0E76F4D0, 0);
    CHECK(list_menus(g.memory(), image).state == MenuList::State::NoList);
    g.u64(image + 0x0E76F4D0, 0x1234);
    CHECK(list_menus(g.memory(), image).state == MenuList::State::Implausible);
    g.u64(image + 0x0E76F4D0, heap);
    g.count(5000);
    CHECK(list_menus(g.memory(), image).state == MenuList::State::Implausible);
    const auto nothing = check_addresses(g.memory(), 0x7000000000);
    CHECK(!nothing.slot && nothing.functions == 0);
    CHECK(list_menus(g.memory(), 0x7000000000).state == MenuList::State::Unreadable);
}
TEST(wild_pointers_and_device_memory_are_left_alone) {
    Game g;
    const std::uint64_t device = heap + 0x900000;
    const auto physical = g.map(device, 7 | 16 | nx);
    for (const auto wild : {device, std::uint64_t{0xffff800000001000}, std::uint64_t{0x5550000000}, std::uint64_t{0x77}}) {
        g.u64(heap + 0x201348, wild);
        const auto list = list_menus(g.memory(), image);
        CHECK(list.broken == 1 && list.menus.size() == 1);
    }
    CHECK(!g.touched.contains(physical));
}
TEST(large_pages_are_followed) {
    Game g;
    const auto table = g.entry(g.root, 0) & 0x000ffffffffff000;
    const auto third = g.fresh();
    g.entry(table, 300) = third | 7;
    g.entry(third, 3) = 0x40000000 | 7 | 0x80 | nx;
    const auto address = (std::uint64_t{300} << 30) + (std::uint64_t{3} << 21) + 0x12345;
    const auto place = g.memory().find(address);
    CHECK(place && place->physical == 0x40012345 && place->left == 0x200000 - 0x12345 && !place->code);
    g.entry(third, 3) |= 0x1000;  // another kind of caching
    CHECK(!g.memory().find(address));
}
namespace {
// Consecutive 2 MiB pages far apart in the pretend physical memory.
struct LargePages : Game {
    static constexpr std::size_t size = 0x200000;
    static constexpr std::uint64_t start = (std::uint64_t{300} << 30) + 3 * size;
    static constexpr std::uint64_t first = 0x40000000, second = 0x26000000;
    std::uint64_t directory = fresh();
    std::size_t sent = 0, calls = 0;
    LargePages() {
        const auto table = entry(root, 0) & 0x000ffffffffff000;
        entry(table, 300) = directory | 7;
        entry(directory, 3) = first | 7 | 0x80 | nx;
        entry(directory, 4) = second | 7 | 0x80 | nx;
    }

    bool send(std::size_t offset, std::size_t count, std::size_t fail_on = 0) {
        std::vector<std::uint8_t> data(count);
        for (std::size_t i = 0; i < count; ++i) data[i] = static_cast<std::uint8_t>(i ^ (i >> 8) ^ (i >> 16));
        return memory().write(start + offset, data, [&](std::uint64_t at, std::span<const std::uint8_t> piece) {
            CHECK(!piece.empty() && piece.size() <= 4096);
            const auto position = offset + sent;
            CHECK(at == (position < size ? first : second) + position % size);
            CHECK(piece.size() <= size - position % size && piece.size() <= count - sent);
            CHECK(std::equal(piece.begin(), piece.end(), data.data() + sent));
            if (++calls == fail_on) return false;
            sent += piece.size();
            return true;
        });
    }
};
}  // namespace

TEST(program_memory_writes_the_tab_and_a_whole_large_page_in_small_pieces) {
    LargePages tab;
    CHECK(tab.send(0x12345, 12264) && tab.sent == 12264);
    LargePages full;
    CHECK(full.send(0, LargePages::size) && full.sent == LargePages::size);
}

TEST(program_memory_write_switches_physical_pages_in_the_middle_of_a_piece) {
    LargePages g;
    CHECK(g.send(LargePages::size - 5003, 12264) && g.sent == 12264);
}

TEST(program_memory_write_stops_at_a_missing_page) {
    LargePages g;
    g.entry(g.directory, 4) = 0;
    CHECK(!g.send(LargePages::size - 5003, 12264) && g.sent == 5003);
    LargePages missing;
    missing.entry(missing.directory, 3) = 0;
    CHECK(!missing.send(0, 12264) && missing.calls == 0);
}

TEST(program_memory_write_stops_on_the_first_failed_piece) {
    LargePages g;
    CHECK(!g.send(0x12345, 12264, 2));
    CHECK(g.calls == 2 && g.sent > 0 && g.sent <= 4096);
}

TEST(only_changes_are_told) {
    Game g;
    std::vector<std::string> lines;
    MenuWatch watch(g.memory(), image, [&](const std::string& l) { lines.push_back(l); });
    watch.start();
    watch.look(0);
    CHECK(lines.size() == 4);  // addresses, list, two menus
    watch.look(200);
    CHECK(lines.size() == 4);
    g.menu(1, "a\"b\\c\n", heap + 0x300000);
    watch.look(400);
    CHECK(lines.size() == 6);
    g.u64(heap + 0x201348, 0x77);  // caught in the middle of a change: nothing closes
    watch.look(600);
    CHECK(lines.size() == 7);
    g.u64(heap + 0x201348, 0);
    watch.look(800);
    watch.end(true);
    const auto all = parsed(lines);
    CHECK(all.size() == 10 && all[5].find("name")->text == "a?b?c?");
    CHECK(all[8].find("type")->text == "closed" && all[8].find("name")->text == "str:1,1379793,");
    CHECK(all[9].find("complete")->boolean);
}
