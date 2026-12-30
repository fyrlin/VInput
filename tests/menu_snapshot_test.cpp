// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Sparse, made-up memory. No game or saved copy is needed.
#include "kbm/gfx/menu_snapshot.hpp"
#include "test.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <map>

using namespace kbm::gfx;

namespace {
using u64 = std::uint64_t;
constexpr u64 page = MenuSnapshot::page, image = 0x10000000, heap = 0x1000000000;
constexpr u64 variables = image + 0x0A800000, image_end = image + 0x0E7C8000;

struct Game : Memory {
    std::map<u64, MenuSnapshot::Page> data;
    mutable std::map<u64, unsigned> reads;  // including failed reads
    bool code(u64 at) const override { return at >= image && at < variables; }
    bool read(u64 at, std::span<std::uint8_t> into) const override {
        const auto offset = at % page;
        CHECK(offset + into.size() <= page);
        ++reads[at - offset];
        const auto it = data.find(at - offset);
        if (it == data.end()) return false;
        std::memcpy(into.data(), it->second.data() + offset, into.size());
        return true;
    }
    template <class T> void put(u64 at, T value) {
        const auto offset = at % page;
        CHECK(offset + sizeof value <= page);
        std::memcpy(data[at - offset].data() + offset, &value, sizeof value);
    }
    void pointer_at(u64 at, u64 value) { put(at, value); }
    void number_at(u64 at, std::uint32_t value) { put(at, value); }
    void list(u64 object, std::uint32_t depth = 2, std::uint32_t count = 3) {
        pointer_at(object, image + 0x400);
        number_at(object + 0x5C, depth);
        pointer_at(object + 0x60, object + 0x100);
        for (u64 i = 0; i < depth; ++i) {
            const auto entry = object + 0x200 + i * 0x40;
            pointer_at(object + 0x100 + i * 8, entry);
            number_at(entry + 0x2C, count);
            pointer_at(entry + 0x30, object + 0x800);
        }
    }
};

void check_pages(const MenuSnapshot& copy, const Game& game, std::initializer_list<u64> expected) {
    const auto pages = copy.pages();
    CHECK(pages.size() == expected.size());
    std::size_t i = 0;
    for (const auto at : expected) {
        const auto& p = pages.at(i++);
        CHECK(p.at == at && p.bytes && *p.bytes == game.data.at(at));
        CHECK(game.reads.at(at) == 1);
    }
}
}  // namespace

TEST(menu_snapshot_follows_cycles_and_separate_parts_of_one_page_only_once) {
    Game g;
    constexpr u64 root = heap + 8 * page, branch = heap + 4 * page, child = heap + 2 * page;
    g.pointer_at(root, branch + 0x20);
    g.pointer_at(root + 8, branch + 0x28);
    g.pointer_at(root + MenuSnapshot::reach, heap + 10 * page);  // outside the first search
    g.pointer_at(branch + 0x28, child);
    g.pointer_at(child, branch + 0x900);  // a new range on a page already copied
    g.pointer_at(branch + 0x900, heap);
    g.pointer_at(heap, root);
    g.data[heap].back() = 0xab;
    g.data[heap + 10 * page].fill(0xff);
    const auto before = g.data;
    MenuSnapshot copy(g, image);
    copy.take(std::array{root, root});
    copy.take(std::array{child});
    CHECK(!copy.full() && g.reads.size() == 4);
    check_pages(copy, g, {heap, child, branch, root});
    CHECK(g.data == before);
}

TEST(menu_snapshot_follows_the_last_pointer_and_the_next_page) {
    Game g;
    constexpr u64 last = heap + page - 8, a = heap + 4 * page, b = heap + 6 * page;
    g.pointer_at(last, a);
    g.pointer_at(heap + page, b);
    g.pointer_at(a, last);
    g.pointer_at(b, a);
    MenuSnapshot copy(g, image);
    copy.take(std::array{last});
    check_pages(copy, g, {heap, heap + page, a, b});
    CHECK(!copy.full());
}

TEST(menu_snapshot_skips_the_image_wild_addresses_and_repeated_missing_pages) {
    Game g;
    constexpr u64 missing = heap + 5 * page;
    g.pointer_at(heap, image);
    g.pointer_at(heap + 8, image_end - 8);
    g.pointer_at(heap + 16, image_end);
    g.pointer_at(heap + 24, 0x88);
    g.pointer_at(heap + 32, 0xffff800000001000);
    g.pointer_at(heap + 40, missing + 3);
    g.pointer_at(heap + 48, missing + 80);
    g.pointer_at(heap + 56, heap + 123);
    for (auto at : {image, image_end - page, image_end}) g.data[at].fill(0xff);
    MenuSnapshot copy(g, image);
    copy.take(std::array{heap});
    check_pages(copy, g, {image_end, heap});
    CHECK(!copy.full() && g.reads.size() == 3 && g.reads.at(missing) == 1);
}

TEST(menu_snapshot_excludes_image_pages_given_as_roots) {
    Game g;
    g.pointer_at(variables, heap);
    g.data[heap].fill(0);
    MenuSnapshot copy(g, image);
    copy.take(std::array{variables});
    CHECK(copy.pages().empty() && !copy.full());
}

TEST(menu_snapshot_does_not_cross_from_the_preceding_page_into_the_image) {
    Game g;
    g.pointer_at(heap, image - 8);
    g.pointer_at(image - 8, heap);
    g.pointer_at(image, heap + page);
    g.data[heap + page].fill(0);
    MenuSnapshot copy(g, image);
    copy.take(std::array{heap});
    check_pages(copy, g, {image - page, heap});
}

TEST(menu_snapshot_never_reads_a_device_page) {
    // Two adjacent virtual pages, only the first backed by ordinary memory.
    Game g;
    constexpr u64 root = 0x400000, normal = 0x5000, device = 0x6000;
    g.pointer_at(0x1000, 0x2000 | 7);
    g.pointer_at(0x2000, 0x3000 | 7);
    g.pointer_at(0x3000 + 2 * 8, 0x4000 | 7);
    g.pointer_at(0x4000, normal | 7);
    g.pointer_at(0x4008, device | 7 | 16);  // uncached
    g.pointer_at(normal, root + page);
    g.data[device].fill(0xaa);
    const auto before = g.data;
    ProgramMemory memory(0x1000, [&](u64 at, std::span<std::uint8_t> into) { return g.read(at, into); });
    MenuSnapshot copy(memory, image);
    copy.take(std::array{root});
    const auto pages = copy.pages();
    CHECK(pages.size() == 1 && pages[0].at == root && *pages[0].bytes == before.at(normal));
    CHECK(!g.reads.contains(device) && g.reads.at(normal) == 1 && g.data == before);
}

TEST(menu_snapshot_page_limit_keeps_the_nearest_pages_first) {
    Game g;
    constexpr u64 first = heap + page, second = heap + 2 * page, far = heap + 3 * page;
    g.pointer_at(heap, first);
    g.pointer_at(heap + 8, second);
    g.pointer_at(first, far);
    g.pointer_at(second, heap);
    g.pointer_at(far, heap);
    MenuSnapshot copy(g, image);
    copy.take(std::array{heap}, 3);
    CHECK(copy.full() && !g.reads.contains(far));
    check_pages(copy, g, {heap, first, second});
    MenuSnapshot none(g, image);
    none.take(std::array{heap}, 0);
    CHECK(none.full() && none.pages().empty());
}

TEST(menu_snapshot_missing_limit_counts_distinct_unreadable_pages) {
    Game g;
    g.pointer_at(heap, heap);
    std::vector<u64> roots{heap, heap + page};  // the first missing page is requested twice
    for (u64 i = 1; i <= MenuSnapshot::most_missing + 1; ++i) roots.push_back(heap + i * page);
    MenuSnapshot copy(g, image);
    copy.take(roots);
    CHECK(copy.full() && g.reads.size() == MenuSnapshot::most_missing + 1);
    CHECK(!g.reads.contains(roots.back()));
    CHECK(std::ranges::all_of(g.reads, [](const auto& r) { return r.second == 1; }));
    check_pages(copy, g, {heap});
}

TEST(menu_tree_goes_from_the_stage_to_everything_inside_and_stays_in_its_menu) {
    Game g;
    constexpr u64 movie = heap, holder = heap + page, stage = heap + 2 * page, row = heap + 3 * page, text = heap + 4 * page, other = heap + 5 * page;
    const auto object = [&](u64 at, u64 menu, std::initializer_list<u64> inside) {
        g.pointer_at(at, image + 0x400);
        g.pointer_at(at + 0x20, menu);
        g.pointer_at(at + 0xD8, inside.size() ? at + 0x200 : 0);
        g.pointer_at(at + 0xE0, inside.size());
        u64 k = 0;
        for (const auto one : inside) g.pointer_at(at + 0x200 + 8 * k++, one);
    };
    g.pointer_at(movie + 0x918, holder);
    g.pointer_at(holder + 0x108, stage);
    object(stage, movie, {row, other, 0, heap + 9 * page});  // one of another menu, an empty place, one that cannot be read
    object(row, movie, {text, stage, text});                 // a circle and a double
    object(text, movie, {});
    object(other, movie + 8, {text});
    const auto before = g.data;
    CHECK(menu_tree(g, image, movie) == std::vector<u64>{stage, row, text});
    CHECK(menu_tree(g, image, movie, 2) == std::vector<u64>{stage, row});
    g.pointer_at(row + 0xE0, 1025);  // not a count
    CHECK(menu_tree(g, image, movie) == std::vector<u64>{stage, row});
    g.pointer_at(row + 0xE0, 3);
    CHECK(g.data == before);
    g.pointer_at(stage, heap);  // not one of the game's kinds
    CHECK(menu_tree(g, image, movie).empty() && menu_tree(g, image, heap + 7 * page).empty());
}

TEST(screen_lists_find_distinct_objects_in_order_and_stop_at_most) {
    Game g;
    constexpr u64 a = heap + 2 * page, b = heap + page;
    g.list(a, 16, 64);
    g.list(b, 1, 1);
    g.list(heap);
    g.pointer_at(variables - 8, heap);  // before the variables
    g.pointer_at(variables, a);
    g.pointer_at(variables + 8, a);
    g.pointer_at(variables + page - 8, b);
    g.pointer_at(image_end - 8, heap);
    const auto before = g.data;
    CHECK(screen_lists(g, image, 0).empty() && g.reads.empty());
    CHECK(screen_lists(g, image, 2) == std::vector<u64>{a, b});
    CHECK(!g.reads.contains(image_end - page));
    CHECK(screen_lists(g, image) == std::vector<u64>{a, b, heap});
    CHECK(g.data == before);
}

TEST(screen_lists_reject_the_wrong_shape_even_in_the_last_entry) {
    Game g;
    const auto object = [&](u64 i) {
        const auto at = heap + i * page;
        g.pointer_at(variables + i * 8, at);
        g.list(at);
        return at;
    };
    g.pointer_at(object(0), heap);                       // kind outside the image
    g.number_at(object(1) + 0x5C, 0);
    g.list(object(2), 17);
    g.pointer_at(object(3) + 0x60, image);
    g.pointer_at(object(4) + 0x60, heap + 1);
    g.pointer_at(object(5) + 0x108, 0);                // no second entry
    g.number_at(object(6) + 0x240 + 0x2C, 0);
    g.number_at(object(7) + 0x240 + 0x2C, 65);
    g.pointer_at(object(8) + 0x240 + 0x30, image);
    g.pointer_at(object(9) + 0x240 + 0x30, heap + 3);
    g.pointer_at(object(10) + 0x60, heap + 100 * page);  // unreadable entries
    const auto good = object(11);
    CHECK(screen_lists(g, image) == std::vector<u64>{good});
}
