// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up game with one screen, a list in it and rows. Nothing here comes from the game.
#include "kbm/gfx/menu_rows.hpp"
#include "test.hpp"
#include <cstring>
#include <map>
using namespace kbm;
using namespace kbm::gfx;

namespace {
using u64 = std::uint64_t;
constexpr u64 image = 0x10000000, heap = 0x1000000000;
struct Screens : Memory {
    std::map<u64, std::uint8_t> bytes;
    u64 next = heap, entry = 0;
    bool read(u64 at, std::span<std::uint8_t> into) const override {
        for (auto& b : into) {
            const auto it = bytes.find(at++);
            if (it == bytes.end()) return false;
            b = it->second;
        }
        return true;
    }
    bool code(u64) const override { return false; }
    template <class T> void put(u64 at, T v) {
        std::array<std::uint8_t, sizeof v> raw;
        std::memcpy(raw.data(), &v, sizeof v);
        for (const auto b : raw) bytes[at++] = b;
    }
    u64 block(std::size_t n) { const auto at = next; for (std::size_t i = 0; i < n; ++i) bytes[at + i] = 0; next += (n + 63) & ~u64{63}; return at; }
    void object(u64 at, u64 parent, float x, float y, float w, float h) {
        put(at, image + 0xA3C9380);
        put(at + 0x70, parent);
        put(at + 0xE0, at);
        put(at + 0x118, w); put(at + 0x11C, h); put(at + 0x120, x); put(at + 0x124, y);
        put(at + 0x134, static_cast<std::uint32_t>(at >> 4));
    }
    u64 make(u64 parent, float x, float y, float w, float h) { const auto at = block(0x200); object(at, parent, x, y, w, h); return at; }
    void inside(u64 at, const std::vector<u64>& all) {
        const auto to = block(all.size() * 8);
        for (std::size_t i = 0; i < all.size(); ++i) put(to + i * 8, all[i]);
        put(at + 0x168, static_cast<std::uint32_t>(all.size()));
        put(at + 0x170, to);
    }
    u64 mark(u64 of) {  // among other parts
        const auto other = block(0x50), m = block(0x50), both = block(16), link = block(0x18);
        put(other, image + 0xA317698);
        put(m, image + 0xA3BDCF8);
        put(m + 0x30, link);
        put(both, other); put(both + 8, m);
        put(link, both); put(link + 8, std::uint32_t{0x20002}); put(link + 0x10, of);
        put(of + 0x78, link);
        return m;
    }
    void choose(u64 m, bool on, std::uint32_t when) { put(m + 0x3E, static_cast<std::uint8_t>(on)); put(m + 0x40, when); }
    std::vector<u64> rows, marks;
    u64 list = 0;
    Screens() {
        entry = block(0x1400);
        const auto screen = entry + 0x18;
        object(screen, 0, 0, 0, 3840, 2160);
        put(screen, image + 0xA3CEFA0);
        const auto window = make(screen, 0, 0, 0, 0), panel = make(window, 64, 348, 1874, 600);
        list = make(panel, 64, 348, 1874, 1400);
        inside(screen, {window});
        inside(window, {panel});
        inside(panel, {list});
        for (int i = 0; i < 10; ++i) {
            rows.push_back(make(list, 64, static_cast<float>(348 + 140 * i), 1874, 136));
            marks.push_back(mark(rows.back()));
        }
        inside(list, rows);
        choose(marks[0], true, 100);
    }
    MenuList menus() const { MenuList l; l.state = MenuList::State::Ok; Menu m; m.entry = entry; l.menus = {m}; return l; }
};
const auto always = [] { return true; };
}  // namespace

TEST(menu_rows_are_found_and_the_way_leads_to_the_one_under_the_pointer) {
    Screens g;
    MenuRows rows(g, image);
    rows.begin(g.menus());
    int calls = 0;
    while (!rows.look([&, left = 3]() mutable { return left-- > 0; })) ++calls;
    CHECK(calls > 3 && rows.rows().size() == 10 && rows.count().screens == 1);
    ClickAt at{1, 0, 500, (348 + 140 * 3 + 60) / 2.};
    auto a = rows.answer(at);
    CHECK(a.way == ClickWay::Down && a.id == 1 && a.step == 0);
    g.choose(g.marks[0], false, 200);
    g.choose(g.marks[3], true, 200);
    ++at.step;
    const auto b = rows.answer(at);
    CHECK(b.way == ClickWay::Here && b.step == 1 && b.chosen != a.chosen);
    g.choose(g.marks[3], false, 300);
    g.choose(g.marks[4], true, 300);
    CHECK(rows.answer(at).way == ClickWay::Up);
    // The list moves, and the row stays the one that was clicked on
    for (std::size_t i = 0; i < 10; ++i) g.put(g.rows[i] + 0x124, static_cast<float>(348 + 140 * i) - 280.f);
    CHECK(rows.answer(at).way == ClickWay::Up);
}
TEST(menu_rows_behind_the_window_of_their_list_and_empty_places_are_no_target) {
    Screens g;
    MenuRows rows(g, image);
    rows.begin(g.menus());
    CHECK(rows.look(always));
    const ClickAt below{1, 0, 500, (348 + 140 * 8 + 60) / 2.};  // a row is there, but the panel ends above it
    CHECK(rows.answer(below).way == ClickWay::Wait);            // it may have come up since
    rows.begin(g.menus());
    CHECK(rows.look(always));
    CHECK(rows.answer(below).way == ClickWay::None && rows.said().why == "nothing_there");
    g.choose(g.marks[0], false, 200);
    CHECK(rows.answer({2, 0, 500, 200}).way == ClickWay::Wait);
    rows.begin(g.menus());
    CHECK(rows.look(always) && rows.answer({2, 0, 500, 200}).way == ClickWay::None && rows.said().why == "nothing_chosen");
}
TEST(menu_rows_that_are_used_for_something_else_do_not_count) {
    Screens g;
    MenuRows rows(g, image);
    rows.begin(g.menus());
    CHECK(rows.look(always));
    ClickAt at{1, 0, 500, (348 + 140 + 60) / 2.};
    CHECK(rows.answer(at).way == ClickWay::Down);
    g.put(g.rows[1] + 0x134, std::uint32_t{7});
    CHECK(rows.answer(at).way == ClickWay::None && rows.said().why == "gone");
    g.put(g.marks[2] + 0x30, u64{0});  // taken off its row
    at = {2, 0, 500, (348 + 280 + 60) / 2.};
    CHECK(rows.answer(at).way == ClickWay::Wait);
}
TEST(menu_rows_side_by_side_need_the_same_list_as_left_and_right_change_settings) {
    Screens g;
    g.object(g.rows[1], g.list, 1000, 348, 900, 136);
    g.object(g.rows[0], g.list, 64, 348, 900, 136);
    const auto link = *g.pointer(g.marks[0] + 0x30), beside = *g.pointer(g.marks[1] + 0x30);
    g.put(g.rows[0] + 0x78, link);
    g.put(g.rows[1] + 0x78, beside);
    MenuRows rows(g, image);
    rows.begin(g.menus());
    CHECK(rows.look(always));
    CHECK(rows.answer({1, 0, 700, 200}).way == ClickWay::Right);
    // The same place, but in the row itself: a slider
    const auto slider = g.make(g.rows[0], 700, 360, 200, 60);
    g.mark(slider);
    g.inside(g.rows[0], {slider});
    g.object(g.rows[1], g.list, 64, 488, 1800, 136);
    g.choose(g.marks[0], false, 200);
    g.choose(g.marks[1], true, 200);
    rows.begin(g.menus());
    CHECK(rows.look(always));
    CHECK(rows.answer({2, 0, 400, 200}).way == ClickWay::Up);  // to the row, not to what is in it
}

TEST(menu_rows_follow_a_skipped_target_and_a_wrapping_choice_without_guessing_here) {
    Screens g;
    MenuRows rows(g, image);
    rows.begin(g.menus());
    CHECK(rows.look(always));
    ClickAt at{44, 0, 500, 344};  // row 2
    std::size_t old = 0;
    for (const auto& [index, way] : std::array<std::pair<std::size_t, ClickWay>, 6>{{
             {0, ClickWay::Down}, {3, ClickWay::Up}, {1, ClickWay::Down},
             {9, ClickWay::Up}, {0, ClickWay::Down}, {2, ClickWay::Here}}}) {
        g.choose(g.marks[old], false, 200 + at.step);
        g.choose(g.marks[index], true, 200 + at.step);
        const auto answer = rows.answer(at);
        CHECK(answer.id == at.id && answer.step == at.step && answer.way == way);
        CHECK(rows.said().wanted && rows.said().wanted->object == g.rows[2]);
        CHECK(rows.said().chosen && rows.said().chosen->object == g.rows[index]);
        CHECK(rows.answer(at).way == way);  // repeated request
        old = index;
        ++at.step;
    }
    CHECK(rows.answer({45, 0, 500, 200}).way == ClickWay::Up);  // another click has its own target
}

TEST(menu_rows_gap_and_right_and_bottom_edges_are_not_part_of_the_chosen_item) {
    Screens g;
    MenuRows rows(g, image);
    rows.begin(g.menus());
    CHECK(rows.look(always));
    CHECK(rows.answer({1, 0, 32, 174}).way == ClickWay::Here);
    CHECK(rows.answer({2, 0, 968, 241}).way == ClickWay::Here);
    CHECK(rows.answer({3, 0, 969, 200}).way == ClickWay::Wait);
    CHECK(rows.answer({4, 0, 500, 242}).way == ClickWay::Wait);
    CHECK(rows.answer({5, 0, 500, 244}).way == ClickWay::Down);
    CHECK(rows.answer({6, 0, 500, 474}).way == ClickWay::Wait);  // edge of the clipping panel
}

TEST(menu_rows_partial_look_cannot_report_a_missing_target_too_early) {
    Screens g;
    MenuRows rows(g, image);
    rows.begin(g.menus());
    CHECK(!rows.look([n = 2]() mutable { return --n >= 0; }));
    const ClickAt missing{9, 0, 10, 10};
    CHECK(rows.answer(missing).way == ClickWay::Wait);
    CHECK(rows.look(always));
    CHECK(rows.answer(missing).way == ClickWay::Wait);
    rows.begin(g.menus());
    CHECK(rows.look(always));
    CHECK(rows.answer(missing).way == ClickWay::None);
    rows.forget();
    CHECK(!rows.looking() && rows.rows().empty() && rows.others().empty());
    CHECK(rows.answer({10, 0, 500, 200}).way == ClickWay::Wait);
}

TEST(menu_rows_never_confirm_an_unreadable_or_detached_target_between_steps) {
    for (int field = 0; field < 6; ++field) {
        Screens g;
        MenuRows rows(g, image);
        rows.begin(g.menus());
        CHECK(rows.look(always));
        ClickAt at{12, 0, 500, 270};
        CHECK(rows.answer(at).way == ClickWay::Down);
        g.choose(g.marks[0], false, 101);
        g.choose(g.marks[1], true, 101);
        ++at.step;
        const auto target = g.rows[1];
        switch (field) {
            case 0: g.bytes.erase(target + 5); break;
            case 1: g.put(target + 0xE0, g.rows[2]); break;
            case 2: g.put(target + 0x70, g.rows[0]); break;
            case 3: g.put(target + 0x78, u64{0}); break;
            case 4: g.put(g.marks[1] + 0x30, u64{0}); break;
            case 5: g.put(target + 0x118, -1.f); break;
        }
        const auto way = rows.answer(at).way;
        CHECK(way == ClickWay::Wait || way == ClickWay::None);
    }
}

TEST(menu_rows_newer_selection_wins_even_when_the_clock_wraps) {
    Screens g;
    g.choose(g.marks[0], true, 0xfffffff0);
    g.choose(g.marks[2], true, 3);
    MenuRows rows(g, image);
    rows.begin(g.menus());
    CHECK(rows.look(always));
    CHECK(rows.answer({7, 0, 500, 200}).way == ClickWay::Up);
    CHECK(rows.said().chosen && rows.said().chosen->object == g.rows[2]);
    CHECK(rows.answer({8, 0, 500, 344}).way == ClickWay::Here);
}

TEST(menu_rows_an_overlay_taking_the_choice_cannot_steer_to_a_target_behind_it) {
    Screens g;
    auto menus = g.menus();
    const auto overlay = g.block(0x1400);
    const auto screen = overlay + 0x18;
    g.object(screen, 0, 0, 0, 3840, 2160);
    g.put(screen, image + 0xA3CEFA0);
    const auto item = g.make(screen, 64, 348, 1874, 136);
    g.inside(screen, {item});
    const auto top = g.mark(item);
    Menu menu;
    menu.entry = overlay;
    menus.menus.push_back(menu);
    MenuRows rows(g, image);
    rows.begin(menus);
    CHECK(rows.look(always));
    ClickAt at{3, 0, 500, 344};
    CHECK(rows.answer(at).way == ClickWay::Down);
    g.choose(top, true, 300);
    ++at.step;
    const auto answer = rows.answer(at);
    CHECK(rows.said().chosen && rows.said().chosen->object == item);
    CHECK(answer.way == ClickWay::Wait || answer.way == ClickWay::None);
}
