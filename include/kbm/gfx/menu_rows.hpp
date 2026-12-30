// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Where the rows of GTA VI's open menus are on the screen, and which one is chosen, for PPSA38500 01.002.001. Only reads.
// Found by comparing copies of the game's memory (docs/MENU-POINTER.md). An entry of the list of menus is a screen: an object
// with children, those with children of their own, and so on. Each knows its place on a screen of 3840 by 2160. What can
// be chosen has a part of its own that says whether it is.
#include "kbm/gfx/menu_list.hpp"
#include <functional>
#include <map>
#include <unordered_set>

namespace kbm::gfx {
// A click on what is at x and y (1920 by 1080). `step` counts how often the player's side has asked, so that it can tell
// an answer from after its last press from one from before.
struct ClickAt { std::uint32_t id = 0, step = 0; double x = 0, y = 0; bool operator==(const ClickAt&) const = default; };
enum class ClickWay : std::uint8_t { Wait, Up, Down, Left, Right, Here, None };
const char* click_way_id(ClickWay);
struct ClickAnswer { std::uint32_t id = 0, step = 0; ClickWay way = ClickWay::Wait; std::uint32_t chosen = 0; };  // chosen: another number for another row

class MenuRows {
public:
    struct Box {
        float left = 0, top = 0, right = 0, bottom = 0;
        [[nodiscard]] bool has(double x, double y) const { return x >= left && x < right && y >= top && y < bottom; }
        [[nodiscard]] bool empty() const { return !(right > left && bottom > top); }
        [[nodiscard]] Box within(const Box& o) const;
    };
    struct Row {
        std::uint64_t object = 0, link = 0, mark = 0, parent = 0, screen = 0;
        Box box, window;  // all of it, and the window its list moves behind
        std::uint32_t name = 0, since = 0;
        bool chosen = false;
    };
    // For the log: something with parts of its own that says nothing about being chosen.
    struct Part { std::uint32_t kind = 0; std::uint64_t at = 0; };
    struct Other { std::uint64_t object = 0; Box seen; std::vector<Part> parts; };
    struct Count { std::size_t screens = 0, objects = 0, others = 0; bool full = false; };
    MenuRows(const Memory& memory, std::uint64_t image) : memory_(memory), image_(image) {}
    // One look at all screens may take many calls; `go_on` ends one. True: it is complete, and counts from now on.
    void begin(const MenuList& menus);
    [[nodiscard]] bool looking() const { return looking_; }
    bool look(const std::function<bool()>& go_on);
    void forget();
    // Asks the game again about each row it knows, so it is right also when the last look was a while ago.
    ClickAnswer answer(const ClickAt& click);
    [[nodiscard]] const std::vector<Row>& rows() const { return rows_; }
    [[nodiscard]] const std::vector<Other>& others() const { return others_; }
    [[nodiscard]] const Count& count() const { return count_; }
    [[nodiscard]] std::uint64_t looks() const { return looks_; }
    // Of the last answer, for the log
    struct Said { std::string why; std::optional<Row> chosen, wanted; };
    [[nodiscard]] const Said& said() const { return said_; }
private:
    struct Next { std::uint64_t object = 0, parent = 0, screen = 0; Box clip, around; };
    void visit(const Next& next);
    bool fresh(Row& row) const;
    [[nodiscard]] ClickAnswer say(const ClickAt& click, ClickWay way, const char* why, const Row* chosen, const Row* wanted);
    const Memory& memory_;
    std::uint64_t image_;
    bool looking_ = false;
    std::vector<Next> next_, later_;  // later_: the screens of the HUD, only if nothing is chosen in the others
    std::unordered_set<std::uint64_t> met_;
    std::vector<Row> rows_, new_rows_;
    std::vector<Other> others_, new_others_;
    Count count_, new_count_;
    std::uint64_t looks_ = 0;
    // The click at work: the row it is for stays the same, wherever the list moves it.
    struct { std::uint32_t id = 0; std::uint64_t looks = 0, object = 0; std::uint32_t name = 0; } click_;
    Said said_;
};
}  // namespace kbm::gfx
