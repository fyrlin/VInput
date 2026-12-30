// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// A pretend game with Settings: tabs, groups and rows as the real one keeps them. The code for the game runs here as it
// is, at its real place, and comes in by the real jumps. The few instructions around them are the only ones as in the game.
#include "kbm/gfx/settings_tab.hpp"
#include "kbm/hid.hpp"
#include "pad_test.hpp"
#include "prompt_listener.hpp"
#include "scheme_page.hpp"
#include "simulated_bus.hpp"
#include "simulated_hid.hpp"
#include "sensitivity_tab.hpp"
#include "tab_code.inc"
#include "same_check.hpp"
#include "test.hpp"
#include <algorithm>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <sys/mman.h>
#include <utility>
using namespace kbm::gfx;

namespace {
using u32 = std::uint32_t;
using u64 = std::uint64_t;
constexpr u64 image_size = 0x0E7C8000;
constexpr u64 list_at = 0x051D2500, rows_at = 0x052BF060, text_at = 0x01F6B340;
constexpr u64 scheme_at = 0x052B3FF2;
constexpr u32 audio_page = 0xB86613FF, game_text = 0x12345678;
struct Row { u64 table; std::uint8_t rest[0x88]; };
struct Group { u32 room, count; u64* rows; u32 title, order; u64 visible; };
struct Builder { std::uint8_t before[0x218]; u32 room, count; Group* all; };
static_assert(offsetof(Builder, all) == 0x220 && sizeof(Group) == 32);

// The list the game passes around is a member of its open Settings menu.
constexpr u64 menu_table = 0x0A0C5038, way_out_at = 0x08CFCAA0;
constexpr u64 first_screen = 0x1234567800000001, other_screen = 0x2345678900000001;
struct Screens {
    std::uint8_t before[0x10]{};
    const u64* all = nullptr;
    std::uint16_t count = 0;
    std::uint8_t unused[0x30 - 0x1A]{};
    u64 first = first_screen;
};
static_assert(offsetof(Screens, all) == 0x10 && offsetof(Screens, count) == 0x18 && offsetof(Screens, first) == 0x30);
struct Event { std::uint8_t before[0x18]{}; u32 number; };
struct GameMenu {
    u64 table = 0;
    std::uint8_t before_state[0x22 - 8]{}, state = 0, before_screens[0x58 - 0x23]{};
    Screens* screens = nullptr;
    std::uint8_t before_tabs[0xEA0 - 0x60]{};
    std::vector<u64> tabs;
    std::uint8_t before_page[0xFD0 - 0xEA0 - sizeof(tabs)]{};
    struct Page {
        std::uint8_t before[0x118]{};
        u32 loaded_first = 0, loaded_end = 0, unused_lines[2]{}, lines = 0;
        std::uint8_t before_number[0x22C - 0x12C]{};
        u32 number = 0;
        std::uint8_t anew = 0, unused[7]{};
        u32 first = 0;
    } page;
    std::uint8_t before_scheme[0x1518 - 0xFD0 - sizeof(Page)]{};
    struct SchemePlace {
        u32 size = 5, count = 0;
        struct Entry { u32 number, held; } text[5]{};
        u32 shown = 0, rest[2]{};
    } scheme[18];
    u32 scheme_number = 0, situation = 0;
    std::uint8_t before_selection[0x1B40 - 0x1518 - sizeof(scheme) - 8]{};
    std::int32_t selected = -1;
    std::uint8_t before_rows[0x1B5C - 0x1B44]{};
    std::uint8_t rows_anew = 0, rest[0x1C00 - 0x1B5D]{};

    using Handler = bool (*)(GameMenu*, const Event*);
    bool asks(const Event& e) { return reinterpret_cast<Handler*>(table)[6](this, &e); }
    bool does(const Event& e) { return reinterpret_cast<Handler*>(table)[8](this, &e); }
    void close() { reinterpret_cast<void (**)(GameMenu*)>(table)[13](this); }
    void picture() { reinterpret_cast<void (**)(GameMenu*)>(table)[20](this); }
};
static_assert(offsetof(GameMenu, state) == 0x22 && offsetof(GameMenu, screens) == 0x58);
static_assert(offsetof(GameMenu, scheme) == 0x1518 && sizeof(GameMenu::SchemePlace) == 0x3C);
static_assert(offsetof(GameMenu::Page, loaded_first) == 0x118 && offsetof(GameMenu::Page, loaded_end) == 0x11C && offsetof(GameMenu::Page, lines) == 0x128);
static_assert(sizeof(GameMenu) == 0x1C00 && offsetof(GameMenu, tabs) == 0xEA0 && offsetof(GameMenu, page) == 0xFD0 &&
              offsetof(GameMenu::Page, number) == 0x22C && offsetof(GameMenu::Page, anew) == 0x230 && offsetof(GameMenu::Page, first) == 0x238 &&
              offsetof(GameMenu, selected) == 0x1B40 && offsetof(GameMenu, rows_anew) == 0x1B5C && offsetof(Event, number) == 0x18);

enum class CallInPicture { Picture, Load, Select, Scroll };
struct Game;
Game* game = nullptr;
struct Game : ChangeableMemory {
    std::uint8_t* image;
    std::vector<std::unique_ptr<std::uint8_t[]>> memory;
    Screens screens;
    GameMenu menu;
    std::vector<u64>& tabs = menu.tabs;
    struct Call { GameMenu* object; const Event* event; bool asking; };
    std::vector<Call> passed;
    bool asks_result = false, does_result = false;
    std::vector<std::pair<GameMenu*, u32>> closed;  // which menu, and which view was left when the game got it
    std::vector<std::pair<u64, u64>> lookups;       // both arguments as the game received them
    bool way_result = false;
    bool unreadable_page = false, unreadable_selection = false, unreadable_place = false;
    bool unreadable_menu = false, unreadable_scheme = false;
    GameMenu* pictured = nullptr;
    std::optional<u32> ready_lines;  // the game finishes rebuilding the rows during the next picture
    std::vector<CallInPicture> calls;
    std::function<void()> during_load;  // the program outside can poll while the game is loading
    std::vector<std::int32_t> selections;
    std::vector<std::pair<u32, u32>> labels;  // row number and text number announced to the game
    Builder builder{};
    u64 sorted_first = 0, sorted_last = 0, sorted_count = 0;
    int made = 0, given_back = 0;
    u64 fails_at = 0;            // a write that covers this place does not work
    bool no_memory = false, no_rows = false, no_writes = false;
    std::vector<u64> writes;
    std::function<void()> during_access;  // the prompts program may receive a message here
    std::vector<float> told;     // numbers that were announced
    void* give(std::size_t size) { memory.push_back(std::make_unique<std::uint8_t[]>(size)); std::memset(memory.back().get(), 0xA5, size); return memory.back().get(); }
    void code_at(u64 at, std::initializer_list<int> bytes) { for (const int b : bytes) image[at++] = static_cast<std::uint8_t>(b); }
    void jump(u64 at, const void* to) { code_at(at, {0x48, 0xB8}); std::memcpy(image + at + 2, &to, 8); code_at(at + 10, {0xFF, 0xE0}); }  // movabs rax, to; jmp rax
    template <class T> T& at(u64 rva) { return *reinterpret_cast<T*>(image + rva); }
    u64 base() const { return reinterpret_cast<u64>(image); }
    TabBox& box() { return at<TabBox>(tab_at::box); }

    // As the game does it
    u64 open_list() { menu.state = 2; return reinterpret_cast<u64 (*)(void*)>(image + list_at)(&tabs); }
    bool way_out(u64 screen, u64 number) { return reinterpret_cast<bool (*)(u64, u64)>(image + way_out_at)(screen, number); }
    void open_page(u32 page) {
        if (page == TabBox::page && !box().place && !no_memory) { const auto before = tabs; open_list(); tabs = before; }  // no page without the list
        menu.page.number = page;
        builder.count = 0; reinterpret_cast<void (*)(void*, u32)>(image + rows_at)(&builder, page);
    }
    const GameText* text(u32 number) { u32 key[2]{7, 8}; return reinterpret_cast<const GameText* (*)(void*, u32, u32, void*)>(image + text_at)(this, number, 1, key); }
    std::string words(u32 number) { const auto* t = text(number); return t ? reinterpret_cast<const char*>(t->text) : ""; }
    static SettingsRow& row(const Group& g, u32 n) { return *reinterpret_cast<SettingsRow*>(g.rows[n]); }
    template <class T> static bool there(T& row) {
        using Present = bool (*)(void*);
        return reinterpret_cast<Present*>(row.main)[14](&row);
    }
    // The player moves a slider.
    static void slide(SettingsSlider& row, float value) {
        row.value = value;
        const u32 property = 0;
        using Said = void (*)(void*, const u32*, u32, void*);
        reinterpret_cast<Said*>(row.listener)[2](&row.listener, &property, 7, &row.value);
        reinterpret_cast<Said*>(row.main)[16](&row, &property, 7, &row.value);
    }

    // Of the rows allocated by this game only the slider fields can be updated in place.
    u64 allocated_rows = 0;
    u64 area_at() const { return allocated_rows + sizeof(TabRowInGame) * TabBox::most_rows; }
    SchemeArea& area() { CHECK(allocated_rows); return *reinterpret_cast<SchemeArea*>(area_at()); }
    bool scheme_write(u64 to, std::size_t size) {
        if (!allocated_rows || to < area_at() || to >= area_at() + sizeof(SchemeArea)) return false;
        const auto whole = [&](const auto& field) { return to == reinterpret_cast<u64>(&field) && size == sizeof field; };
        for (u32 half = 0; half < 2; ++half) {
            if (whole(area().words[half]) || whole(area().text[half]) || whole(area().use[half])) {
                CHECK(box().scheme != half + 1);  // the game can read its half during every write, including a retry
                return true;
            }
        }
        return false;
    }
    bool slider_field(u64 address, std::size_t size, bool writing) const {
        if (!allocated_rows || address < allocated_rows || size != sizeof(float)) return false;
        const auto offset = address - allocated_rows;
        if (offset >= sizeof(TabRowInGame) * TabBox::most_rows) return false;
        const auto member = offset % sizeof(TabRowInGame);
        if (writing) return member == offsetof(SettingsSlider, value) || member == offsetof(SettingsSlider, from_low);
        return member == offsetof(SettingsSlider, low) || member == offsetof(SettingsSlider, widget);
    }
    bool read(u64 from, std::span<std::uint8_t> into) const override {
        if (during_access) during_access();
        if (unreadable_place && from == base() + tab_at::box + offsetof(TabBox, place)) return false;
        if (unreadable_menu && from == base() + tab_at::box + offsetof(TabBox, menu)) return false;
        if (from == reinterpret_cast<u64>(&menu.state) && into.size() == 1) {
            into[0] = menu.state;
            return true;
        }
        if (from == reinterpret_cast<u64>(menu.scheme) && (into.size() == sizeof menu.scheme || into.size() == sizeof menu.scheme + 8)) {
            if (unreadable_scheme) return false;
            std::memcpy(into.data(), reinterpret_cast<const std::uint8_t*>(&menu) + offsetof(GameMenu, scheme), into.size());
            return true;
        }
        const auto page_at = reinterpret_cast<u64>(&menu.page);
        const bool page_read = !unreadable_page && from >= page_at && from + into.size() <= page_at + sizeof(menu.page);
        const auto selected_at = reinterpret_cast<u64>(&menu.selected);
        const bool selected_read = !unreadable_selection && from == selected_at && into.size() == sizeof menu.selected;
        const bool scheme_read = allocated_rows && from == area_at() + offsetof(SchemeArea, scheme) && into.size() == (3 + 2 * SchemeArea::places) * sizeof(u32);
        if (!page_read && !selected_read && !scheme_read && !slider_field(from, into.size(), false) && (from < base() || from + into.size() > base() + image_size)) return false;
        std::memcpy(into.data(), reinterpret_cast<const void*>(from), into.size());
        return true;
    }
    bool code(u64) const override { return true; }
    bool write(u64 to, std::span<const std::uint8_t> from) override {
        if (during_access) during_access();
        const auto rva = to - base();
        const bool jump = from.size() == 8 && (rva == 0x051D2510 || rva == 0x052BF088 || rva == 0x01F6B350 || rva == way_out_at || rva == (scheme_at & ~u64{7}));
        CHECK(jump || slider_field(to, from.size(), true) || scheme_write(to, from.size()) ||
              (rva >= tab_at::code && rva + from.size() <= tab_at::code_end) || (rva >= tab_at::box && rva + from.size() <= tab_at::box_end));
        if (no_writes || (fails_at >= rva && fails_at < rva + from.size())) return false;
        writes.push_back(rva);
        std::memcpy(reinterpret_cast<void*>(to), from.data(), from.size());
        return true;
    }
    Game();
    ~Game() override { munmap(image, image_size); game = nullptr; }
};
// The functions of the game. Each looks whether the stack is as the processor wants it.
#define STACK_IS_RIGHT CHECK((reinterpret_cast<u64>(__builtin_frame_address(0)) & 15) == 0)
void* new_(u64 size) {
    STACK_IS_RIGHT;
    CHECK(size == 0x40 || size == sizeof(TabRowInGame) * TabBox::most_rows + sizeof(SchemeArea));
    if (game->no_memory) return nullptr;
    auto* memory = game->give(size);
    if (size != 0x40) game->allocated_rows = reinterpret_cast<u64>(memory);
    return memory;
}
void make_tab(std::uint8_t* tab) { STACK_IS_RIGHT; for (int i = 0; i < 0x40; ++i) CHECK(tab[i] == 0); ++game->made; }
void add_tab(std::vector<u64>* list, u64 tab) { STACK_IS_RIGHT; CHECK(list == &game->tabs); list->push_back(tab); }
void more_groups(Builder* at, u32 room) {
    STACK_IS_RIGHT;
    auto& b = game->builder;
    CHECK(reinterpret_cast<u64>(at) == reinterpret_cast<u64>(&b.room) && room > b.count);
    auto* const all = static_cast<Group*>(game->give(room * sizeof(Group)));
    if (b.count) std::memcpy(all, b.all, b.count * sizeof(Group));
    b.all = all;
    b.room = room;
}
void more_rows(Group* g, u32 room) {
    STACK_IS_RIGHT;
    if (game->no_rows) return;
    CHECK(!g->rows && !g->count && !g->room && room >= 8);
    g->rows = static_cast<u64*>(game->give(room * 8));
    g->room = room;
}
void sort_groups(u64 first, u64 last, u64 count) { STACK_IS_RIGHT; game->sorted_first = first; game->sorted_last = last; game->sorted_count = count; }
bool game_asks(GameMenu* menu, const Event* event) {
    STACK_IS_RIGHT;
    game->passed.push_back({menu, event, true});
    return game->asks_result;
}
bool game_does(GameMenu* menu, const Event* event) {
    STACK_IS_RIGHT;
    game->passed.push_back({menu, event, false});
    return game->does_result;
}
void game_closes(GameMenu* menu) {
    STACK_IS_RIGHT;
    game->closed.emplace_back(menu, game->box().view);
    menu->state = 0;
}
void game_pictures(GameMenu* menu) {
    STACK_IS_RIGHT;
    game->pictured = menu;
    game->calls.push_back(CallInPicture::Picture);
    if (game->ready_lines) {
        // The game changes the total, but still has only the old window of lines loaded.
        menu->page.lines = *game->ready_lines;
        menu->page.anew = menu->rows_anew = 0;
        game->ready_lines.reset();
    }
}
void game_new_lines(GameMenu::Page* page, u32 lines) {
    STACK_IS_RIGHT;
    CHECK(page == &game->menu.page && lines == page->lines);
    game->calls.push_back(CallInPicture::Load);
    if (game->during_load) game->during_load();
    page->loaded_first = 0;
    page->loaded_end = std::min(lines, 17u);
}
void game_to_line(GameMenu::Page* page) {
    STACK_IS_RIGHT;
    CHECK(page == &game->menu.page && game->box().new_lines == 1);
    game->calls.push_back(CallInPicture::Scroll);
}
bool game_way_out(u64 screen, u64 number) {
    STACK_IS_RIGHT;
    game->lookups.emplace_back(screen, number);
    return game->way_result;
}
// The game gives a changed number to whoever shows it, and says it to the row as well.
void tell(u64 manager, const void* field, const u32* what, u32 more) {
    STACK_IS_RIGHT;
    CHECK(manager == 77 && *what == 0x18872D8F && more == 0);
    if (field == &game->menu.selected) {
        game->calls.push_back(CallInPicture::Select);
        game->selections.push_back(game->menu.selected);
        return;
    }
    const auto far = reinterpret_cast<u64>(field) - game->box().place;
    CHECK(far < sizeof(TabRowInGame) * TabBox::most_rows);
    if (far % sizeof(TabRowInGame) == offsetof(SettingsRow, label)) {
        game->labels.emplace_back(static_cast<u32>(far / sizeof(TabRowInGame)), *static_cast<const u32*>(field));
        return;
    }
    CHECK(far % sizeof(TabRowInGame) == offsetof(SettingsSlider, from_low));
    game->told.push_back(*static_cast<const float*>(field));
    auto* row = reinterpret_cast<SettingsSlider*>(reinterpret_cast<u64>(field) - offsetof(SettingsSlider, from_low));
    reinterpret_cast<void (**)(void*, const u32*, u32, const void*)>(row->listener)[2](&row->listener, what, 1, field);
}
void no_function() { CHECK(!"a function of the game's own row"); }
GameText game_entry{1, reinterpret_cast<u64>("the game's own")};
const GameText* other_text(void* self, u32 number, u32 flag, const u32* key) { CHECK(self == game && flag == 1 && key[0] == 7 && key[1] == 8); return number == game_text ? &game_entry : nullptr; }

Game::Game() {
    game = this;
    image = static_cast<std::uint8_t*>(mmap(nullptr, image_size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
    if (image == MAP_FAILED) SKIP("no executable memory");
    jump(0x0006B700, reinterpret_cast<void*>(&new_));
    jump(0x00AB31A0, reinterpret_cast<void*>(&make_tab));
    jump(0x021C6600, reinterpret_cast<void*>(&add_tab));
    jump(0x0301F040, reinterpret_cast<void*>(&more_groups));
    jump(0x05276980, reinterpret_cast<void*>(&more_rows));
    jump(0x052C2F70, reinterpret_cast<void*>(&sort_groups));
    jump(0x0241B340, reinterpret_cast<void*>(&tell));
    at<u64>(0x0E76F540) = 77;
    jump(0x7000, reinterpret_cast<void*>(&no_function));
    jump(0x7100, reinterpret_cast<void*>(&other_text));
    jump(0x7200, reinterpret_cast<void*>(&game_asks));
    jump(0x7300, reinterpret_cast<void*>(&game_does));
    jump(0x7400, reinterpret_cast<void*>(&game_closes));
    jump(0x7500, reinterpret_cast<void*>(&game_pictures));
    jump(0x08C2CD50, reinterpret_cast<void*>(&game_new_lines));
    jump(0x08C2CED0, reinterpret_cast<void*>(&game_to_line));
    code_at(0x12D0, {0xC3});
    code_at(0xDB310, {0xB8, 1, 0, 0, 0, 0xC3});
    for (const auto& [rva, n] : {std::pair<u64, int>{0x0A31EA48, 17}, {0x0A0DD990, 6}, {0x0A0DD9D0, 10}, 
                                 {0x0A0E0E30, 17}, {0x0A0E0ED0, 3}, {0x0A31EE68, 16}, {menu_table, 32}})
        for (int i = 0; i < n; ++i) at<u64>(rva + 8 * u64(i)) = base() + 0x7000;
    menu.table = base() + menu_table;
    menu.screens = &screens;
    at<u64>(menu_table + 6 * 8) = base() + 0x7200;
    at<u64>(menu_table + 8 * 8) = base() + 0x7300;
    at<u64>(menu_table + 13 * 8) = base() + 0x7400;
    at<u64>(menu_table + 20 * 8) = base() + 0x7500;
    // The game's first six bytes. At the continuation, pop r14 and rbp and let the pretend game see rdi and rsi.
    code_at(way_out_at, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x56, 0x41, 0x5E, 0x5D});
    jump(way_out_at + 9, reinterpret_cast<void*>(&game_way_out));
    at<u64>(0x0A0DD990 - 16) = ~u64{7};  // how far this part lies from the start of the row
    // The list: push r13; mov r13, rdi; jmp to the end of it. There: lea rax, [a function]; then pop r13; ret
    code_at(list_at, {0x41, 0x55, 0x49, 0x89, 0xFD, 0xEB, 0x0C});
    code_at(0x051D2513, {0x48, 0x8D, 0x05, 0x86, 0xBC, 0x0E, 0x00, 0x41, 0x5D, 0xC3});
    // The rows: push r12; push r15; push rax; mov r12, rdi; mov r15d, esi; jmp
    code_at(rows_at, {0x41, 0x54, 0x41, 0x57, 0x50, 0x49, 0x89, 0xFC, 0x41, 0x89, 0xF7, 0xEB, 0x08});
    code_at(0x052BF075, {0x41, 0x8B, 0x94, 0x24, 0x1C, 0x02, 0x00, 0x00, 0x49, 0x8B, 0xBC, 0x24, 0x20, 0x02, 0x00, 0x00, 0x48, 0x89, 0xD6, 0x48, 0xC1, 0xE6, 0x05, 0x48, 0x01, 0xFE,
                         0xE8, 0xDC, 0x3E, 0x00, 0x00, 0x58, 0x41, 0x5F, 0x41, 0x5C, 0xC3});  // sort; pop rax; pop r15; pop r12; ret
    // A text: as in the game up to the place behind the jump, then our search, and the game's way out
    code_at(text_at, {0x55, 0x48, 0x89, 0xE5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xEC, 0x48, 0x49, 0x89, 0xCF, 0x49, 0x89, 0xFE,
                      0x4C, 0x89, 0xF7, 0x4C, 0x89, 0xF9, 0xE8});  // mov rdi, r14; mov rcx, r15; call
    const auto far = static_cast<std::int32_t>(0x7100 - (0x01F6B35D + 5));
    std::memcpy(image + 0x01F6B35E, &far, 4);
    code_at(0x01F6B362, {0xEB, 0x7D});  // jmp to 0x1f6b3e1
    code_at(0x01F6B3E1, {0x48, 0x83, 0xC4, 0x48, 0x5B, 0x41, 0x5C, 0x41, 0x5D, 0x41, 0x5E, 0x41, 0x5F, 0x5D, 0xC3});
}
void with_the_games_check(Game& g) { fill_with_check(g.image + tab_at::code, tab_at::code_end - tab_at::code, tab_at::code_check); }
const TabPage page{"Our tab", {{"First group", {{"A button", "What it does"}, {"Another", "And that"}}}, {"Second", {{"Third", ""}}}}};
struct Ready {
    Game g;
    std::unique_ptr<SettingsTab> tab;
    Ready() { with_the_games_check(g); tab = again(); }
    std::unique_ptr<SettingsTab> again() { return std::make_unique<SettingsTab>(g, g.base(), tab_code); }
};
}  // namespace

namespace {
constexpr u64 selected_half = tab_at::box + offsetof(TabBox, scheme);
constexpr u64 for_scheme = tab_at::box + offsetof(TabBox, scheme_is);
constexpr u64 refresh_scheme = tab_at::box + offsetof(TabBox, scheme_anew);
struct SchemeReady : Ready {
    SchemeReady() { g.code_at(scheme_at, {0x48, 0x8D, 0x75, 0xA8, 0x48, 0xC1, 0xE2, 0x03}); }
    void open() {
        CHECK(tab->install(page).empty());
        g.open_list();
        CHECK(g.allocated_rows && g.box().place == g.allocated_rows);
        g.writes.clear();
    }
    std::string first(u32 place) {
        const auto on = g.box().scheme;
        CHECK(on == 1 || on == 2);
        const auto& use = g.area().use[on - 1][0][place];
        CHECK(use.count);
        return g.words(use.text[0].number);
    }
    std::array<u64, 3> writes_for(u32 half) {
        const auto at = [&](const auto& field) { return reinterpret_cast<u64>(&field) - g.base(); };
        return {at(g.area().words[half]), at(g.area().text[half]), at(g.area().use[half])};
    }
};
}  // namespace

TEST(settings_tab_scheme_waits_for_the_game_to_give_memory_and_reports_its_last_fill) {
    SchemeReady r;
    const std::vector<SettingsTab::Caption> one{{0, 11, false, "JUMP: J"}};
    CHECK(!r.tab->captions(one) && !r.tab->scheme());
    CHECK(r.tab->install(page).empty());
    r.g.writes.clear();
    CHECK(!r.tab->captions(one) && !r.tab->captions({}) && !r.tab->scheme() && r.g.writes.empty());
    r.g.open_list();
    CHECK(!r.tab->scheme() && r.tab->captions(one) && !r.tab->scheme());
    auto& area = r.g.area();
    SettingsTab::Scheme expected;
    expected.scheme = area.scheme = 4;
    expected.situation = area.situation = 7;
    expected.fills = area.fills = 51;
    for (u32 i = 0; i < 18; ++i) {
        expected.game[i][0] = area.game[i][0] = i % 6;
        expected.game[i][1] = area.game[i][1] = game_text + i;
    }
    CHECK(r.tab->scheme() == expected);
}

TEST(settings_tab_scheme_reports_only_the_numbers_there_and_caps_each_place_at_five) {
    SchemeReady r;
    r.open();
    r.g.area().fills = 18;
    SettingsTab::Scheme expected;
    expected.fills = 18;
    for (u32 i = 0; i < 18; ++i) {
        auto& row = r.g.menu.scheme[i];
        row.count = i % 6;
        for (u32 k = 0; k < 5; ++k) {
            const auto number = game_text + 10 * i + k;
            row.text[k] = {number, k % 2};
            if (k < row.count) expected.there[i].push_back(number);
        }
    }
    CHECK(r.tab->scheme() == expected);
    auto& too_many = r.g.menu.scheme[5];
    too_many.count = 6;
    too_many.shown = 123456;  // never a sixth text
    CHECK(r.tab->scheme() == expected);
    r.g.menu.scheme[17].count = 100;
    CHECK(r.tab->scheme() == expected && r.g.writes.empty());
}

TEST(settings_tab_scheme_missing_or_unreadable_menu_keeps_the_fill_but_no_previous_numbers) {
    SchemeReady r;
    r.open();
    auto& area = r.g.area();
    SettingsTab::Scheme expected;
    expected.scheme = area.scheme = 3;
    expected.situation = area.situation = 7;
    expected.fills = area.fills = 18;
    expected.game[11][0] = area.game[11][0] = 1;
    expected.game[11][1] = area.game[11][1] = game_text;
    r.g.menu.scheme[11].count = 1;
    r.g.menu.scheme[11].text[0] = {TabBox::first_caption, 0};
    auto visible = expected;
    visible.there[11] = {TabBox::first_caption};
    CHECK(r.tab->scheme() == visible);
    r.g.unreadable_scheme = true;
    CHECK(r.tab->scheme() == expected);
    r.g.unreadable_scheme = false;
    r.g.unreadable_menu = true;
    CHECK(r.tab->scheme() == expected);
    r.g.unreadable_menu = false;
    CHECK(r.tab->scheme() == visible);
    r.g.box().menu = 0;
    CHECK(r.tab->scheme() == expected && r.g.writes.empty());
}

TEST(settings_tab_scheme_switches_only_after_all_three_arrays_and_keeps_the_old_texts_readable) {
    SchemeReady r;
    r.open();
    auto& box = r.g.box();
    CHECK(!box.scheme && !box.scheme_is && !box.scheme_anew);
    for (u32 i = 0; i < 4; ++i) {
        const u32 half = i % 2;
        const auto text = "KEY " + std::to_string(i);
        box.scheme_anew = 0;
        r.g.writes.clear();
        CHECK(r.tab->captions({{0, 7, false, text}, {0, 7, true, "HOLD TAB"}, {7, 17, true, text}}));
        const auto [words, entries, uses] = r.writes_for(half);
        CHECK(r.g.writes == std::vector<u64>{words, entries, uses, selected_half, refresh_scheme});
        CHECK(box.scheme == half + 1 && box.scheme_anew == 1);
        const auto& use = r.g.area().use[half][0][7];
        CHECK(use.count == 2 && !use.text[0].held && use.text[1].held == 1);
        CHECK(r.first(7) == text && r.g.words(use.text[1].number) == "HOLD TAB");
        const auto& same = r.g.area().use[half][7][17];
        CHECK(same.count == 1 && same.text[0].held && same.text[0].number == use.text[0].number);
        CHECK(!r.g.area().use[half][0][17].count);
        if (i) CHECK(r.g.words(r.g.area().use[1 - half][0][7].text[0].number) == "KEY " + std::to_string(i - 1));
    }
}

TEST(settings_tab_scheme_keeps_the_previous_texts_if_staging_or_selecting_fails) {
    SchemeReady r;
    r.open();
    CHECK(r.tab->captions({{0, 11, false, "OLD"}}));
    r.g.box().scheme_anew = 0;
    const auto [words, entries, uses] = r.writes_for(1);
    for (const auto at : {words, entries, uses, selected_half}) {
        r.g.fails_at = at;
        CHECK(!r.tab->captions({{0, 11, false, "NEW"}}));
        CHECK(r.g.box().scheme == 1 && !r.g.box().scheme_anew && r.first(11) == "OLD");
    }
    // A failed refresh happens after the switch. The retry must use the other half.
    r.g.fails_at = refresh_scheme;
    CHECK(!r.tab->captions({{0, 11, false, "NEW"}}));
    CHECK(r.g.box().scheme == 2 && !r.g.box().scheme_anew && r.first(11) == "NEW");
    r.g.fails_at = 0;
    CHECK(r.tab->captions({{0, 11, false, "NEW"}}));
    CHECK(r.g.box().scheme == 1 && r.g.box().scheme_anew == 1 && r.first(11) == "NEW");
}

TEST(settings_tab_scheme_never_pairs_a_new_scheme_number_with_the_old_texts) {
    SchemeReady r;
    r.open();
    CHECK(r.tab->captions({{0, 11, false, "OLD"}}));
    const std::vector<SettingsTab::Caption> other{{0, 11, false, "OTHER"}};
    auto& box = r.g.box();
    r.g.fails_at = selected_half;
    CHECK(!r.tab->captions(other, 3) && !box.scheme_is && r.first(11) == "OLD");
    r.g.fails_at = for_scheme;
    CHECK(!r.tab->captions(other, 3) && !box.scheme && !box.scheme_is);
    r.g.fails_at = 0;
    r.g.writes.clear();
    CHECK(r.tab->captions(other, 3));
    const auto [words, entries, uses] = r.writes_for(1);
    CHECK(r.g.writes == std::vector<u64>{words, entries, uses, selected_half, for_scheme, selected_half, refresh_scheme});
    CHECK(box.scheme_is == 3 && r.first(11) == "OTHER");
    // Fail the second selector write, after the game has already accepted the new number.
    r.g.during_access = [&] { if (box.scheme_is == 4) r.g.fails_at = selected_half; };
    CHECK(!r.tab->captions(other, 4) && !box.scheme && box.scheme_is == 4);
    r.g.during_access = {};
    r.g.fails_at = 0;
    CHECK(r.tab->captions(other, 3) && box.scheme_is == 3 && r.first(11) == "OTHER");
}

TEST(settings_tab_scheme_rejects_bad_captions_before_any_write_and_accepts_the_limits) {
    SchemeReady r;
    r.open();
    std::vector<SettingsTab::Caption> many;
    for (u32 i = 0; i < 128; ++i) many.push_back({i / 18, i % 18, false, std::to_string(i)});
    for (u32 i = 1; i < 5; ++i) many.push_back({0, 0, true, "1"});  // repeated texts take just one slot
    many[0].words = std::string(31, 'X');
    CHECK(r.tab->captions(many) && r.g.area().use[0][0][0].count == 5 && r.first(0) == many[0].words);
    r.g.writes.clear();
    many.push_back({7, 17, false, "129"});
    CHECK(!r.tab->captions(many));
    many.back() = {0, 0, false, "1"};
    CHECK(!r.tab->captions(many));
    CHECK(!r.tab->captions({{0, 0, false, "GOOD"}, {0, 18, false, "BAD"}}));
    CHECK(!r.tab->captions({{8, 0, false, "BAD"}}));
    CHECK(!r.tab->captions({{0, 0, false, ""}}));
    CHECK(!r.tab->captions({{0, 0, false, std::string(32, 'X')}}));
    CHECK(r.g.writes.empty() && r.g.box().scheme == 1 && r.first(0) == many[0].words);
}

TEST(settings_tab_scheme_empty_list_and_uninstall_both_give_the_page_back) {
    SchemeReady r;
    r.open();
    auto& box = r.g.box();
    CHECK(r.tab->captions({{0, 11, false, "JUMP"}}, 3));
    box.scheme_anew = 0;
    CHECK(r.tab->captions({}) && !box.scheme && box.scheme_anew && box.on);
    CHECK(r.tab->captions({{0, 11, false, "JUMP"}}, 3));
    box.scheme_anew = 0;
    CHECK(r.tab->uninstall() && !box.scheme && box.scheme_anew && !box.on);
    CHECK(r.tab->install(page).empty() && !box.scheme && !box.scheme_is);
    CHECK(r.tab->captions({{0, 11, false, "NEW"}}, 3) && box.scheme == 1 && box.scheme_is == 3 && r.first(11) == "NEW");
    r.g.fails_at = selected_half;
    CHECK(!r.tab->uninstall() && !box.on && box.scheme == 1);
}

TEST(settings_tab_scheme_uninstall_cannot_claim_success_if_an_unreadable_place_leaves_our_texts_in_use) {
    SchemeReady r;
    r.open();
    CHECK(r.tab->captions({{0, 11, false, "JUMP"}}) && r.g.box().scheme);
    r.g.unreadable_place = true;
    const bool removed = r.tab->uninstall();
    CHECK(!r.g.box().on);
    CHECK(!removed || !r.g.box().scheme);
}

TEST(settings_tab_scheme_another_mod_at_the_fifth_place_only_disables_captions) {
    SchemeReady r;
    r.g.image[scheme_at] = 0xcc;
    r.open();
    r.g.open_page(TabBox::page);
    CHECK(r.g.builder.count == 2 && r.g.words(Game::row(r.g.builder.all[0], 0).label) == "A button");
    CHECK(!r.tab->captions({{0, 11, false, "JUMP"}}) && !r.tab->scheme() && r.g.writes.empty());
    CHECK(r.tab->uninstall() && r.g.image[scheme_at] == 0xcc);
}

TEST(scheme_page_retries_a_failed_write_skips_unchanged_texts_and_reports_only_new_fills) {
    using namespace std::chrono_literals;
    SchemeReady r;
    r.open();
    std::vector<std::pair<std::string, std::string>> log;
    kbm::diag::SchemePage watch(*r.tab, [&](const auto& type, const auto& fields) { log.emplace_back(type, fields); });
    const std::vector<kbm::diag::SchemeText> keys{{0, 11, false, "JUMP: J"}, {0, 4, true, "HOLD TAB"}};
    watch.tend({}, 0ms);
    CHECK(log.empty() && r.g.writes.empty());
    r.g.no_writes = true;
    watch.tend(keys, 100ms);
    r.g.no_writes = false;
    watch.tend(keys, 199ms);
    CHECK(log.empty() && r.g.writes.empty());
    watch.tend(keys, 200ms);
    CHECK(log.size() == 1 && log[0].first == "scheme" && log[0].second == ",\"texts\":2");
    CHECK(r.first(11) == "JUMP: J" && r.first(4) == "HOLD TAB" && r.g.area().use[0][0][4].text[0].held);
    r.g.writes.clear();
    auto& area = r.g.area();
    area.fills = 18;
    area.scheme = 3;
    area.situation = 7;
    area.game[17][0] = 2;
    area.game[17][1] = 123456;
    auto& row = r.g.menu.scheme[17];
    row.count = 6;
    for (u32 k = 0; k < 5; ++k) row.text[k] = {500 + k, k % 2};
    watch.tend(keys, 500ms);
    CHECK(log.size() == 1);
    watch.tend(keys, 600ms);
    CHECK(log.size() == 2 && log.back().first == "scheme_page");
    const auto report = [&](u32 scheme, u32 fills, bool readable) {
        const auto json = kbm::parse_json("{\"type\":\"scheme_page\"" + log.back().second + "}");
        CHECK(json);
        const auto number = [&](const char* name, u32 want) {
            const auto* value = json->find(name);
            CHECK(value && value->is(kbm::Json::Type::Number) && value->number == want);
        };
        number("scheme", scheme);
        number("situation", 7);
        number("fills", fills);
        const auto* original = json->find("game");
        const auto* there = json->find("there");
        CHECK(original && original->is(kbm::Json::Type::Array) && original->items.size() == 18);
        CHECK(there && there->is(kbm::Json::Type::Array) && there->items.size() == 18);
        for (std::size_t i = 0; i < 18; ++i) {
            CHECK(original->items[i] == kbm::parse_json(i == 17 ? "[2,123456]" : "[0,0]"));
            CHECK(there->items[i] == kbm::parse_json(readable && i == 17 ? "[500,501,502,503,504]" : "[]"));
        }
    };
    report(3, 18, true);
    area.scheme = 4;
    r.g.unreadable_scheme = true;
    watch.tend(keys, 1100ms);
    CHECK(log.size() == 2);
    ++area.fills;
    watch.tend(keys, 1600ms);
    CHECK(log.size() == 3 && log.back().first == "scheme_page");
    report(4, 19, false);
    CHECK(r.g.writes.empty());
    watch.tend(std::vector<kbm::diag::SchemeText>{}, 1700ms);
    CHECK(!r.g.box().scheme && log.size() == 4 && log.back().second == ",\"texts\":0");
}

TEST(scheme_page_reverting_immediately_after_a_failed_refresh_restores_the_original_keys) {
    using namespace std::chrono_literals;
    SchemeReady r;
    r.open();
    unsigned told = 0;
    kbm::diag::SchemePage watch(*r.tab, [&](const auto& type, const auto&) { CHECK(type == "scheme"); ++told; });
    const std::vector<kbm::diag::SchemeText> a{{0, 11, false, "JUMP: A"}}, b{{0, 11, false, "JUMP: B"}};
    watch.tend(a, 0ms);
    CHECK(r.first(11) == "JUMP: A" && told == 1);
    r.g.fails_at = refresh_scheme;
    watch.tend(b, 100ms);
    CHECK(r.first(11) == "JUMP: B" && told == 1);
    r.g.fails_at = 0;
    watch.tend(a, 200ms);
    CHECK(r.first(11) == "JUMP: A" && told == 2);
}

TEST(scheme_page_a_message_during_a_write_is_applied_in_full_on_the_next_pass) {
    using namespace std::chrono_literals;
    SchemeReady r;
    r.open();
    kbm::diag::SchemePage watch(*r.tab, [](const auto&, const auto&) {});
    std::optional<std::vector<kbm::diag::SchemeText>> last = std::vector<kbm::diag::SchemeText>{{0, 11, false, "A"}, {0, 7, true, "B"}};
    r.g.during_access = [&] { *last = {{0, 11, false, "C"}, {0, 7, false, "D"}}; };
    watch.tend(last, 0ms);
    r.g.during_access = {};
    CHECK(r.first(11) == "A" && r.first(7) == "B");
    watch.tend(last, 100ms);
    CHECK(r.first(11) == "C" && r.first(7) == "D");
}

TEST(scheme_page_keeps_all_eight_previews_separate_and_in_rotation_order) {
    SchemeReady r;
    r.open();
    kbm::diag::SchemePage watch(*r.tab, [](const auto&, const auto&) {});
    kbm::diag::PromptListener listener;
    const auto texts = kbm::diag::scheme_texts(kbm::default_config());
    CHECK(!listener.take(kbm::diag::scheme_message(texts), kbm::Time{0}) && listener.scheme() == texts);
    watch.tend(listener.scheme(), kbm::Time{0});
    CHECK(r.g.box().scheme == 1);
    const auto& pages = r.g.area().use[0];
    unsigned counts[8][18]{};
    for (const auto& t : texts) {
        if (t.words.empty()) continue;  // key picture only
        CHECK(t.situation < 8 && t.place < 18);
        auto& next = counts[t.situation][t.place];
        const auto& at = pages[t.situation][t.place];
        CHECK(next < at.count && next < 5);
        CHECK(r.g.words(at.text[next].number) == t.words && at.text[next].held == t.held);
        ++next;
    }
    for (unsigned s = 0; s < 8; ++s) for (unsigned p = 0; p < 18; ++p) CHECK(pages[s][p].count == counts[s][p]);
}

TEST(settings_tab_controller_reports_only_visible_caption_indices_and_fails_closed) {
    SchemeReady r;
    CHECK(!r.tab->controller());
    r.open();
    auto& menu = r.g.menu;
    SettingsTab::Controller expected;
    CHECK(r.tab->controller() == expected);
    menu.page.number = TabBox::scheme_page;
    expected.page = true;
    expected.scheme = menu.scheme_number = 3;
    expected.situation = menu.situation = 7;
    auto& place = menu.scheme[17];
    place.count = 100;
    for (u32 i = 0; i < 5; ++i) place.text[i] = {TabBox::first_caption + SchemeArea::most_texts + i, 0};
    for (u32 i = 0; i < 5; ++i) {
        place.shown = place.text[i].number;
        expected.text[17] = i;
        CHECK(r.tab->controller() == expected);
    }
    expected.text[17].reset();
    place.count = 4;
    CHECK(r.tab->controller() == expected);  // the previous fifth text is outside this rotation
    for (auto number : {game_text, TabBox::first_caption - 1, TabBox::first_caption + 2 * SchemeArea::most_texts}) {
        place.shown = place.text[0].number = number;
        CHECK(r.tab->controller() == expected);
    }
    for (auto* unavailable : {&r.g.unreadable_menu, &r.g.unreadable_place, &r.g.unreadable_page, &r.g.unreadable_scheme}) {
        *unavailable = true;
        CHECK(!r.tab->controller());
        *unavailable = false;
    }
    menu.state = 0;
    CHECK(!r.tab->controller() && r.g.writes.empty());
}

TEST(scheme_page_pictures_follow_each_visible_text_as_the_game_rotates_and_changes_preview) {
    using namespace std::chrono_literals;
    SchemeReady r;
    r.open();
    auto& menu = r.g.menu;
    kbm::diag::SchemePage watch(*r.tab, [](const auto&, const auto&) {});
    const auto texts = kbm::diag::scheme_texts(kbm::default_config());
    watch.tend(texts, 0ms);
    const auto& pages = r.g.area().use[r.g.box().scheme - 1];
    const auto expect = [&](unsigned number, std::string_view key) {
        const auto all = watch.pictures();
        const auto at = std::find_if(all.begin(), all.end(), [&](const auto& p) { return p.number == number; });
        if (key.empty()) CHECK(at == all.end());
        else CHECK(at != all.end() && at->key == key && !at->shape.empty());
    };
    const auto show = [&](u32 situation, u32 turn) {
        menu.page.number = TabBox::scheme_page;
        menu.situation = situation;
        for (u32 i = 0; i < 18; ++i) {
            auto& at = menu.scheme[i];
            const auto& use = pages[situation][i];
            at.count = use.count;
            for (u32 n = 0; n < use.count; ++n) at.text[n] = {use.text[n].number, use.text[n].held};
            at.shown = use.count ? at.text[turn % use.count].number : game_text;
        }
    };
    CHECK(watch.look(0ms));  // Settings is open. Pictures for the first preview are ready.
    expect(34, "Tab");
    show(0, 0);
    CHECK(!watch.look(20ms));
    expect(33, "E");
    expect(17, "W+S+A+D");
    expect(26, "Mouse up down left right");
    expect(16, "LShift");
    expect(25, "C");
    CHECK(!watch.look(3s));  // the game has not turned yet
    show(0, 1);
    CHECK(watch.look(3020ms));
    expect(34, "X");
    expect(33, "F");
    expect(16, "CapsLock");
    expect(25, "CapsLock");
    show(0, 2);
    CHECK(watch.look(6020ms));
    expect(34, "Tab");
    expect(33, "E");
    show(5, 0);
    CHECK(watch.look(6030ms));
    expect(32, "Q");
    expect(31, "E");
    expect(30, "Space");  // picture only, the original text stays
    expect(16, "G");
    show(7, 0);
    CHECK(watch.look(6040ms));
    expect(4, "WheelUp");
    expect(5, "WheelDown");
    expect(25, "V");
    menu.scheme_number = 1;
    CHECK(watch.look(6050ms) && watch.pictures().empty());
    menu.scheme_number = 0;
    CHECK(watch.look(6060ms));
    menu.page.number = audio_page;
    CHECK(!watch.look(6070ms));
    expect(25, "V");
    menu.state = 0;
    CHECK(watch.look(6100ms) && watch.pictures().empty());
    CHECK(!watch.look(6200ms));
}

TEST(scheme_page_no_pictures_before_install_after_a_failed_write_or_when_reopening_another_scheme) {
    using namespace std::chrono_literals;
    SchemeReady r;
    r.open();
    auto& menu = r.g.menu;
    menu.page.number = TabBox::scheme_page;
    kbm::diag::SchemePage watch(*r.tab, [](const auto&, const auto&) {});
    auto texts = kbm::diag::scheme_texts(kbm::default_config());
    CHECK(!watch.look(0ms) && watch.pictures().empty());
    r.g.no_writes = true;
    watch.tend(texts, 20ms);
    CHECK(!watch.look(20ms) && watch.pictures().empty());
    r.g.no_writes = false;
    watch.tend(texts, 120ms);
    CHECK(watch.look(120ms) && !watch.pictures().empty());
    texts.front().keys = {kbm::Key::J};
    r.g.no_writes = true;
    watch.tend(texts, 220ms);
    CHECK(watch.look(220ms) && watch.pictures().empty());
    r.g.no_writes = false;
    watch.tend(texts, 320ms);
    CHECK(watch.look(320ms) && watch.pictures().front().key == "J");
    menu.scheme_number = 2;
    CHECK(watch.look(340ms) && watch.pictures().empty());
    menu.state = 0;
    CHECK(!watch.look(360ms));
    menu.state = 2;
    menu.page.number = audio_page;
    CHECK(!watch.look(380ms) && watch.pictures().empty());
    menu.page.number = TabBox::scheme_page;
    CHECK(!watch.look(400ms) && watch.pictures().empty());
    menu.scheme_number = 0;
    CHECK(watch.look(420ms) && !watch.pictures().empty());
}

TEST(settings_tab_without_it_the_pretend_game_works) {
    Ready r;
    CHECK(r.g.open_list() == r.g.base() + 0x052BE1A0 && r.g.tabs.empty());
    r.g.open_page(audio_page);
    CHECK(r.g.sorted_count == 0);
    CHECK(r.g.words(game_text) == "the game's own" && !r.g.text(TabBox::first_text));
    CHECK(!r.g.way_out(first_screen, TabBox::first_button));
    CHECK(r.g.lookups.size() == 1 && r.g.lookups[0] == std::pair{first_screen, u64{TabBox::first_button}});
}
TEST(settings_tab_is_added_after_the_others_with_its_title) {
    Ready r;
    CHECK(r.tab->install(page).empty());
    r.g.tabs = {1, 2, 3};
    CHECK(r.g.open_list() == r.g.base() + 0x052BE1A0);  // what the game wanted there
    CHECK(r.g.tabs.size() == 4 && r.g.tabs[2] == 3 && r.g.made == 1);
    const auto* t = reinterpret_cast<const u32*>(r.g.tabs[3]);
    const auto* t8 = reinterpret_cast<const u64*>(r.g.tabs[3]);
    CHECK(t8[0] == r.g.base() + 0x0A0DD8C0 && t8[2] == r.g.base() + 0x0A0CCF00 && t[10] == TabBox::page && t[13] == 0xE4DF46D5 && t[14] == 0);
    CHECK(r.g.words(t[12]) == "Our tab");
    CHECK(r.tab->news()->tabs_made == 1);
}
TEST(settings_tab_page_has_our_groups_behind_those_of_other_mods) {
    Ready r;
    CHECK(r.tab->install(page).empty());
    Group other{};
    r.g.builder.all = &other;
    r.g.builder.room = 1;
    r.g.open_page(audio_page);
    CHECK(r.g.sorted_count == 0 && r.tab->news()->other_pages == 1);
    r.g.open_list();
    for (const u32 before : {0u, 1u}) {  // another mod may already have put a group on the page
        r.g.builder.count = before;
        reinterpret_cast<void (*)(void*, u32)>(r.g.image + rows_at)(&r.g.builder, TabBox::page);
        auto& b = r.g.builder;
        CHECK(b.count == before + 2 && r.g.sorted_count == b.count && r.g.sorted_first == reinterpret_cast<u64>(b.all) && r.g.sorted_last == reinterpret_cast<u64>(b.all + b.count));
        const auto &first = b.all[before], &second = b.all[before + 1];
        CHECK(r.g.words(first.title) == "First group" && first.count == 2 && first.order > second.order && second.count == 1);
        const auto &a = Game::row(first, 0), &c = Game::row(first, 1);
        CHECK(r.g.words(a.label) == "A button" && r.g.words(a.about) == "What it does" && a.enabled && !a.disabled && a.order > c.order && c.order > 0);
        CHECK(r.g.words(Game::row(second, 0).label) == "Third");
        CHECK(reinterpret_cast<const u64*>(a.second)[-2] == ~u64{7});  // what the game has in front of the table
    }
    CHECK(r.tab->news()->pages_made == 2);
}
namespace {
constexpr u32 circle = 0x37418674, other_number = 0xA1590312;
TabRow button(const char* label, std::optional<unsigned> opens) { return {.label = label, .about = "Button help", .opens = opens}; }
const TabRow way_back{.label = "Back", .about = "Button help", .goes_back = true};
// Interleave a second page with the list. A row's position on the screen need not be its number in the box.
const TabPage pages{"Keyboard and mouse", {
    {"On foot", {button("Jump", 2), {"Normal", "", 1, TabRange{0.1, 5, 0.05}}}},
    {"Jump", {button("Space", {}), way_back}, 2},
    {"More", {button("Interact", 1), button("Told", {})}},
    {"Interact", {button("E", {}), button("F", {}), way_back, button("Told", {})}, 1},
    {"Other", {button("Named", {})}, 1}
}};

struct Pages : Ready {
    GameMenu& menu = g.menu;
    const TabPage& layout;
    explicit Pages(const TabPage& layout_ = pages) : layout(layout_) {
        CHECK(tab->install(layout).empty());
        const auto m = *tab->news();
        CHECK(!m.taken && !m.view && !m.presses && m.settled && !m.first && !m.end && !m.lines);
        g.open_list();
        g.open_page(TabBox::page);
        CHECK(tab->news()->taken && g.builder.count == layout.groups.size());
    }
    void visible(u32 view) {
        CHECK(tab->news()->view == view);
        for (u32 i = 0; i < g.builder.count; ++i) {
            const auto& group = g.builder.all[i];
            const bool shown = layout.groups[i].page == view;
            CHECK(group.count == layout.groups[i].rows.size());
            for (u32 n = 0; n < group.count; ++n) {
                auto& row = Game::row(group, n);
                CHECK(row.enabled && row.disabled == (shown ? 0 : 2));
                CHECK(Game::there(row) == shown);
                row.disabled = shown ? 2 : 0;  // the game asks again, having changed the mark
                CHECK(Game::there(row) == shown && row.disabled == (shown ? 0 : 2));
            }
        }
    }
    void enter(u32 group, u32 index, u32 number) {
        auto& row = Game::row(g.builder.all[group], index);
        CHECK(Game::there(row) && row.widget == TabBox::button_widget && row.number == TabBox::first_button + number);
        const auto before = tab->news()->presses;
        CHECK(g.way_out(first_screen, row.number) && g.lookups.empty());
        CHECK(tab->news()->presses == before + 1 && tab->news()->pressed == number);
    }
    void passed_to_game(u64 screen, u32 number) {
        // The game uses esi for the number, but both registers must survive in full.
        const u64 argument = 0xDEADBEEF00000000 | number;
        for (const bool yes : {false, true}) {
            g.way_result = yes;
            CHECK(g.way_out(screen, argument) == yes);
            CHECK(g.lookups.size() == 1 && g.lookups.front() == std::pair{screen, argument});
            g.lookups.clear();
        }
        g.way_result = false;
    }
    void picture_only(GameMenu& object) {
        g.pictured = nullptr;
        object.picture();
        CHECK(g.pictured == &object && g.calls == std::vector{CallInPicture::Picture});
        CHECK(g.selections.empty());
        g.calls.clear();
    }
    void moved(u32 view, std::int32_t selected) {
        visible(view);
        CHECK(menu.page.anew == 1 && menu.rows_anew == 1 && menu.page.first == static_cast<u32>(selected));
        CHECK(menu.selected == selected && g.box().new_lines == 1 && !tab->news()->settled);
        CHECK(g.selections.empty() && g.calls.empty());
        u32 lines = 0;
        for (const auto& group : layout.groups) if (group.page == view) lines += static_cast<u32>(group.rows.size());
        g.ready_lines = lines;
        g.pictured = nullptr;
        menu.picture();
        CHECK(g.pictured == &menu && g.calls == std::vector{CallInPicture::Picture, CallInPicture::Load, CallInPicture::Select,
                                                        CallInPicture::Select, CallInPicture::Scroll});
        CHECK(g.selections == std::vector<std::int32_t>{selected ? selected - 1 : 1, selected});
        CHECK(menu.selected == selected && !g.box().new_lines && !menu.page.anew && !menu.rows_anew);
        const auto m = *tab->news();
        CHECK(m.settled && m.first == 0 && (!view || (m.end == std::min(lines, 17u) && m.lines == lines)));
        menu.page.first = ~u32{0};
        g.selections.clear();
        g.calls.clear();
        picture_only(menu);  // the next picture does not reload or move the selection
    }
};
}  // namespace

TEST(settings_tab_buttons_open_only_their_rows_and_back_returns_to_the_visible_position) {
    Pages r;
    r.visible(0);
    const auto& first = Game::row(r.g.builder.all[0], 0);
    const auto& second = Game::row(r.g.builder.all[2], 0);
    CHECK(first.widget == TabBox::button_widget && first.number == TabBox::first_button);
    CHECK(second.widget == TabBox::button_widget && second.number == TabBox::first_button + 4);
    CHECK(second.main == first.main);
    CHECK(r.g.words(second.label) == "Interact" && r.g.words(second.about) == "Button help");
    const auto code = r.g.base() + tab_at::code;
    CHECK(reinterpret_cast<const u64*>(first.main)[14] == code + TabEntry::there && reinterpret_cast<const u64*>(second.main)[14] == code + TabEntry::there);
    CHECK(r.g.box().menu_pictures == r.g.at<u64>(menu_table + 20 * 8));
    CHECK(reinterpret_cast<const u64*>(r.menu.table)[20] == code + TabEntry::menu_pictures && reinterpret_cast<const u64*>(r.menu.table)[13] == code + TabEntry::menu_closes);
    for (u64 i = 0; i < 32; ++i) if (i != 20 && i != 13)
        CHECK(reinterpret_cast<const u64*>(r.menu.table)[i] == r.g.at<u64>(menu_table + i * 8));
    r.menu.selected = 2;  // Interact is the third visible row, the fifth in storage
    r.enter(2, 0, 4);
    r.moved(1, 0);
    r.menu.selected = 2;  // Back is in the same position in the new list
    r.enter(3, 2, 8);
    r.moved(0, 2);
    r.menu.selected = 0;
    r.enter(0, 0, 0);
    r.moved(2, 0);
    r.enter(1, 1, 3);
    r.moved(0, 0);
    CHECK(r.tab->news()->changes == 0);
}

TEST(settings_tab_pictures_wait_for_the_game_to_finish_the_rows_then_load_once) {
    Pages r;
    r.picture_only(r.menu);
    r.enter(2, 0, 4);
    for (int i = 0; i < 2; ++i) {
        r.picture_only(r.menu);
        CHECK(r.menu.rows_anew == 1 && !r.tab->news()->settled && r.menu.selected == 0);
    }
    r.moved(1, 0);  // the original function clears the marks during this picture
    r.picture_only(r.menu);
}

TEST(settings_tab_two_switches_before_one_picture_load_only_the_final_view_and_selection) {
    Pages r;
    r.enter(2, 0, 4);
    r.visible(1);
    CHECK(!r.tab->news()->settled && !r.menu.selected && r.g.calls.empty());
    r.enter(3, 2, 8);
    r.moved(0, 2);
}

TEST(settings_tab_another_menus_picture_and_close_leave_our_pending_load_alone) {
    Pages r;
    r.enter(2, 0, 4);
    GameMenu other;
    other.table = r.menu.table;
    other.state = 2;
    other.page.number = TabBox::page;
    r.picture_only(other);
    other.close();
    CHECK(!r.tab->news()->settled && r.tab->news()->view == 1);
    r.moved(1, 0);
}

TEST(settings_tab_no_load_while_closed_or_on_another_tab_even_if_the_game_finished_the_rows) {
    for (const bool closed : {false, true}) {
        Pages r;
        r.enter(2, 0, 4);
        if (closed) r.menu.state = 0;
        else r.menu.page.number = audio_page;
        r.g.ready_lines = 5;
        r.picture_only(r.menu);
        CHECK(!r.menu.rows_anew && !r.tab->news()->settled);
        r.picture_only(r.menu);
        if (closed) r.menu.close();
        else r.g.open_page(audio_page);
        CHECK(r.tab->news()->settled);
        r.picture_only(r.menu);
    }
}

TEST(settings_tab_closing_or_building_new_rows_cancels_the_load_even_without_another_picture) {
    for (const bool close : {false, true}) {
        Pages r;
        r.enter(2, 0, 4);
        CHECK(!r.tab->news()->settled);
        if (close) r.menu.close();
        else r.g.open_page(audio_page);
        CHECK(r.tab->news()->view == 0 && r.tab->news()->settled);
        if (close) r.g.open_list();
        r.g.open_page(TabBox::page);
        r.g.ready_lines = 4;
        r.picture_only(r.menu);
        r.visible(0);
    }
}

TEST(settings_tab_menu_reports_the_loaded_window_or_zero_when_the_page_is_unreadable) {
    Pages r;
    r.enter(2, 0, 4);
    r.moved(1, 0);
    auto& p = r.menu.page;
    p.loaded_first = 7;
    p.loaded_end = 12;
    p.lines = 14;
    p.unused_lines[0] = 45;
    p.unused_lines[1] = 67;
    const auto window = *r.tab->news();
    CHECK(window.first == 7 && window.end == 12 && window.lines == 14 && window.settled);
    r.g.unreadable_page = true;
    const auto failed = *r.tab->news();
    CHECK(failed.view == 1 && failed.taken && !failed.first && !failed.end && !failed.lines);
    r.g.unreadable_page = false;
    CHECK(r.tab->news()->first == 7);
}



namespace {
// The original methods have different answers, both of which must survive the round trip.
void forwarded(Game& g, GameMenu& menu, const Event& e) {
    for (const bool yes : {true, false}) {
        g.asks_result = yes;
        g.does_result = !yes;
        g.passed.clear();
        CHECK(menu.asks(e) == yes && menu.does(e) == !yes);
        CHECK(g.passed.size() == 2 && g.passed[0].asking && !g.passed[1].asking);
        for (const auto& call : g.passed) CHECK(call.object == &menu && call.event == &e);
    }
    g.passed.clear();
    g.asks_result = g.does_result = false;
}
}  // namespace


TEST(settings_tab_circle_from_either_screen_leads_back_without_learning_a_number) {
    Pages r;
    CHECK(TabBox::circle == circle);
    for (const auto screen : {first_screen, other_screen}) {
        r.enter(2, 0, 4);
        r.moved(1, 0);
        r.passed_to_game(screen, other_number);
        r.visible(1);
        CHECK(r.g.way_out(screen, circle) && r.g.lookups.empty());
        r.moved(0, 2);
    }
}

TEST(settings_tab_way_out_keeps_the_games_arguments_and_answer_on_the_list) {
    Pages r;
    for (const auto what : {0u, circle, 42u, TabBox::first_button - 1, TabBox::first_button + TabBox::most_rows, ~0u}) {
        r.passed_to_game(first_screen, what);
        r.passed_to_game(other_screen, what);
    }
    r.passed_to_game(other_screen, circle);
    CHECK(r.g.selections.empty());
    r.visible(0);
}




TEST(settings_tab_forwards_unrelated_events_and_ignores_other_menus_and_pages) {
    Pages r;
    for (const u32 what : {0u, 42u, TabBox::first_button - 1, TabBox::first_button + 11, ~u32{0}})
        forwarded(r.g, r.menu, Event{{}, what});
    r.enter(2, 0, 4);
    r.moved(1, 0);
    GameMenu other;
    other.table = r.menu.table;
    other.state = 2;
    other.page.number = TabBox::page;
    for (const auto what : {TabBox::first_button + 6, circle, other_number})
        forwarded(r.g, other, Event{{}, what});
    CHECK(r.tab->news()->view == 1 && r.g.labels.empty());
    r.menu.page.number = audio_page;  // tab changed, even before its rows are made
    r.passed_to_game(first_screen, circle);
    forwarded(r.g, r.menu, Event{{}, other_number});
    CHECK(r.g.way_out(first_screen, TabBox::first_button + 6) && r.g.labels.empty() && r.g.lookups.empty());
    CHECK(r.tab->news()->view == 1);
    r.g.open_page(audio_page);
    CHECK(r.tab->news()->view == 0);
    for (const auto what : {TabBox::first_button, circle, other_number})
        forwarded(r.g, r.menu, Event{{}, what});
    CHECK(r.g.selections.empty());
    r.g.open_page(TabBox::page);
    r.visible(0);
}

TEST(settings_tab_hidden_buttons_and_non_buttons_cannot_be_chosen_by_old_events) {
    Pages r;
    const auto ignored = [&](u32 n) {
        const auto before = *r.tab->news();
        const auto view = r.tab->news()->view;
        CHECK(r.g.way_out(first_screen, TabBox::first_button + n) && r.g.lookups.empty());
        CHECK(r.tab->news()->view == view && r.g.selections.empty() && r.g.labels.empty());
        const auto after = *r.tab->news();
        CHECK(before.presses == after.presses && before.pressed == after.pressed && before.changes == after.changes && before.values == after.values);
    };
    ignored(11);  // no such row, but still one of our numbers
    ignored(TabBox::most_rows - 1);
    ignored(6);  // hidden E
    ignored(1);  // slider
    r.enter(2, 0, 4);
    r.moved(1, 0);
    ignored(4);  // the event that got us here, once more
    ignored(0);  // Jump would take us to the wrong page
    for (const auto state : {0, 1, 3}) {
        r.menu.state = static_cast<std::uint8_t>(state);
        ignored(6);  // visible E, but Settings is not open
        ignored(8);  // visible Back
        forwarded(r.g, r.menu, Event{{}, circle});
        r.passed_to_game(first_screen, circle);
        CHECK(r.tab->news()->view == 1);
    }
}

TEST(settings_tab_rejects_code_missing_the_way_out_entry_before_any_write) {
    Ready r;
    CHECK(TabEntry::way_out == 224 && TabEntry::scheme == 256 && TabEntry::last == TabEntry::scheme);
    for (const auto end : {TabEntry::way_out, TabEntry::scheme}) {
        SettingsTab short_code(r.g, r.g.base(), std::span(tab_code).first(end));
        CHECK(short_code.install(pages) == "bad_code" && !short_code.changed() && r.g.writes.empty());
    }
}

TEST(settings_tab_a_menu_already_changed_by_another_mod_keeps_its_own_table) {
    Ready r;
    CHECK(r.tab->install(pages).empty());
    std::array<u64, 32> foreign;
    std::copy_n(reinterpret_cast<const u64*>(r.g.menu.table), foreign.size(), foreign.begin());
    const auto before = foreign;
    r.g.menu.table = reinterpret_cast<u64>(foreign.data());
    r.g.open_list();
    r.g.open_page(TabBox::page);
    CHECK(r.g.menu.table == reinterpret_cast<u64>(foreign.data()) && foreign == before);
    CHECK(!r.tab->news()->taken && r.g.box().menu_taken == 0);
    forwarded(r.g, r.g.menu, Event{{}, TabBox::first_button});
    CHECK(!r.tab->news()->view);
    CHECK(r.g.way_out(first_screen, TabBox::first_button + 4) && r.g.lookups.empty());
    CHECK(r.tab->news()->view == 1 && !r.tab->news()->taken);
    r.g.ready_lines = 5;
    r.g.menu.picture();
    CHECK(r.g.pictured == &r.g.menu && r.g.calls == std::vector{CallInPicture::Picture});
    CHECK(r.tab->news()->settled);  // no picture of ours can follow on the foreign table
    forwarded(r.g, r.g.menu, Event{{}, circle});
    CHECK(r.tab->news()->view == 1);
    CHECK(r.g.way_out(first_screen, circle) && r.tab->news()->view == 0);
    CHECK(r.g.menu.table == reinterpret_cast<u64>(foreign.data()) && foreign == before);
}

TEST(settings_tab_closing_our_menu_resets_the_view_before_the_game_gets_it) {
    Pages r;
    r.enter(2, 0, 4);
    r.moved(1, 0);
    GameMenu other;
    other.table = r.menu.table;
    other.state = 2;
    other.close();
    CHECK(r.g.closed.size() == 1 && r.g.closed[0] == std::pair{&other, 1u});
    r.visible(1);
    r.menu.close();
    CHECK(r.g.closed.size() == 2 && r.g.closed[1] == std::pair{&r.menu, 0u});
    CHECK(!r.menu.state && !r.tab->news()->view);
    r.passed_to_game(first_screen, circle);
    CHECK(r.g.way_out(first_screen, TabBox::first_button + 4) && r.g.lookups.empty());
    CHECK(r.tab->news()->view == 0 && r.g.selections.empty());
    r.g.open_list();
    r.g.open_page(TabBox::page);
    r.visible(0);
    r.enter(2, 0, 4);
    r.moved(1, 0);
}

TEST(settings_tab_three_levels_return_one_at_a_time_to_the_right_row_of_the_whole_list) {
    // As in the test on the console, Interact is far down the list. A second way in checks the parent can change.
    TabPage tree{"Settings", {
        {"Change keys", {button("Driving", {}), button("On foot", 1), button("Other", 1)}},
        {"On foot", std::vector<TabRow>(12, button("Action", {})), 1},
        {"More", {button("Interact", 2), way_back}, 1},
        {"Interact", {button("E", {}), button("F", {}), button("Add", {}), button("Default", {}), way_back}, 2}
    }};
    Pages r(tree);
    for (const u32 start : {1u, 2u}) {
        r.enter(0, start, start);
        r.moved(1, 0);
        r.menu.selected = 12;
        r.enter(2, 0, 15);
        r.moved(2, 0);
        r.enter(3, 0, 17);
        CHECK(r.g.box().more[1].from == start && r.g.box().more[2].from == 15);
        if (start == 1) {
            CHECK(r.g.way_out(first_screen, circle) && r.g.lookups.empty());
            CHECK(r.tab->news()->pressed == 17);
        } else {
            r.enter(3, 4, 21);
        }
        // The game has made 14 lines, but still has only the five from Interact loaded.
        std::optional<SettingsTab::News> during;
        r.g.during_load = [&] { during = r.tab->news(); };
        r.moved(1, 12);
        r.g.during_load = {};
        CHECK(during && during->end == 5 && during->lines == 14 && !during->settled);
        CHECK(r.tab->news()->end == 14);
        if (start == 1) r.enter(2, 1, 16);
        else CHECK(r.g.way_out(other_screen, circle) && r.g.lookups.empty());
        r.moved(0, static_cast<std::int32_t>(start));
    }
}


TEST(settings_tab_reopening_always_shows_the_list) {
    Pages r;
    for (const bool reopen_list : {false, true}) {
        r.enter(2, 0, 4);
        r.enter(3, 0, 6);
        CHECK(r.tab->news()->view == 1 && r.g.words(Game::row(r.g.builder.all[3], 0).label) == "E");
        if (reopen_list) {
            r.g.tabs.clear();
            r.g.open_list();
            CHECK(r.tab->news()->taken && r.tab->news()->view == 0 && r.g.tabs.size() == 1);
        }
        r.g.open_page(TabBox::page);
        r.visible(0);
        CHECK(r.g.words(Game::row(r.g.builder.all[3], 0).label) == "E");
    }
}

namespace {
const TabPage changing_rows{"Keys", {
    {"Actions", {button("Open", 1), button("Another", 1)}},
    {"Keys", {{.label = "E", .about = "", .changes = true}, {.label = "F", .about = "", .changes = true}, way_back}, 1, true}
}};
}  // namespace

TEST(settings_tab_failed_writes_can_be_retried_without_publishing_a_partial_change) {
    Pages r(changing_rows);
    auto& first = Game::row(r.g.builder.all[1], 0);
    auto& second = Game::row(r.g.builder.all[1], 1);
    const auto title = r.g.builder.all[1].title;
    CHECK(!r.tab->label(0, "fixed") && !r.tab->title(0, "fixed"));
    CHECK(!r.tab->label(2, std::string(48, 'x')) && !r.tab->title(1, std::string(48, 'x')));
    CHECK(!r.tab->move(5, 1) && !r.tab->opened_from(1, 5) && !r.tab->opened_from(TabBox::most_rows, 0));
    const SettingsTab::Rows open{0, 1, 3};
    const auto writes = r.g.writes.size();
    r.g.no_writes = true;
    CHECK(!r.tab->label(2, "Space") && !r.tab->title(1, "Jump") && !r.tab->move(2, tab_nowhere));
    CHECK(!r.tab->opened_from(1, 1) && !r.tab->send(open) && !r.tab->send());
    CHECK(r.g.writes.size() == writes && !r.tab->news()->waits);
    r.picture_only(r.menu);
    CHECK(r.g.words(first.label) == "E" && r.g.words(title) == "Keys" && r.g.box().more[1].from == 0);
    r.g.no_writes = false;
    // The text itself was written but its number could not be given to the row.
    r.g.fails_at = tab_at::box + offsetof(TabBox, wanted) + 2 * sizeof(TabBox::Wanted) + offsetof(TabBox::Wanted, label);
    CHECK(!r.tab->label(2, "Space") && r.tab->send());
    r.picture_only(r.menu);
    CHECK(r.g.words(first.label) == "E");
    r.g.fails_at = 0;
    CHECK(r.tab->label(2, "Space") && r.tab->title(1, "Jump") && r.tab->move(2, tab_nowhere));
    CHECK(r.tab->opened_from(1, 1));
    r.g.fails_at = tab_at::box + offsetof(TabBox, go);
    CHECK(!r.tab->send(open) && !r.tab->news()->waits);
    r.picture_only(r.menu);
    CHECK(r.g.words(first.label) == "E" && !r.tab->news()->view);
    r.g.fails_at = 0;
    CHECK(r.tab->send(open) && r.tab->news()->waits && !r.tab->news()->selected);
    r.g.ready_lines = 3;
    r.menu.picture();
    CHECK(!r.tab->news()->waits && r.tab->news()->view == 1 && r.tab->news()->selected == 3);
    CHECK(!Game::there(first) && Game::there(second) && r.menu.selected == 0);
    CHECK(r.g.words(first.label) == "Space" && r.g.words(second.label) == "F" && r.g.words(title) == "Jump");
    CHECK(r.g.way_out(first_screen, circle) && r.menu.selected == 1 && !r.tab->news()->view);
}

TEST(settings_tab_stale_send_changes_only_labels_and_keeps_the_selected_row) {
    Pages r(changing_rows);
    r.enter(0, 0, 0);
    r.moved(1, 0);
    auto& first = Game::row(r.g.builder.all[1], 0);
    CHECK(r.tab->news()->selected == 2);
    CHECK(r.tab->move(2, tab_nowhere) && r.tab->label(2, "Space"));
    CHECK(r.tab->send(SettingsTab::Rows{0, 1, 3}) && r.tab->news()->waits);
    CHECK(r.tab->news()->selected == 2 && r.g.words(first.label) == "E");
    r.picture_only(r.menu);
    CHECK(r.g.words(first.label) == "Space" && r.g.labels.size() == 1 && r.g.labels[0] == std::pair{2u, first.label});
    CHECK(!r.tab->news()->waits && r.tab->news()->view == 1 && !r.menu.rows_anew && !r.menu.selected);
    CHECK(Game::there(first) && r.tab->news()->selected == 2);
}

TEST(settings_tab_five_thousand_label_changes_keep_other_rows_and_the_title_intact) {
    Pages r(changing_rows);
    r.enter(0, 0, 0);
    r.moved(1, 0);
    const auto title = r.g.builder.all[1].title;
    CHECK(r.tab->title(1, "F"));
    std::array<std::string, 2> wanted{"E", "F"};
    const auto check_words = [&] {
        for (u32 j = 0; j < wanted.size(); ++j) CHECK(r.g.words(Game::row(r.g.builder.all[1], j).label) == wanted[j]);
        CHECK(r.g.words(title) == "F");
    };
    for (u32 i = 0; i < 5000; ++i) {
        const auto row = i % 2;
        const auto next = i % 7 == 0 ? wanted[1 - row] : "Key " + std::to_string(i);
        CHECK(r.tab->label(2 + row, next));
        check_words();  // what the game is still showing
        CHECK(r.tab->send());
        check_words();
        r.picture_only(r.menu);
        wanted[row] = next;
        check_words();
    }
}

TEST(settings_tab_seventeen_lines_fit_and_an_eighteenth_line_is_refused_before_any_write) {
    for (const bool split : {false, true}) {
        TabPage layout{"Keys", {{"First", std::vector<TabRow>(split ? 7 : 16, button("Action", {})), 1}}};
        if (split) layout.groups.push_back({"Second", std::vector<TabRow>(7, button("Action", {})), 1});
        layout.groups.push_back({"List", {button("Open", 1)}});
        CHECK(tab_lines(layout, 1) == 17 && tab_lines(layout, 0) == 2 && tab_lines(layout, 2) == 0);
        CHECK(Ready().tab->install(layout).empty());
        layout.groups.front().rows.push_back(way_back);
        Ready r;
        CHECK(tab_lines(layout, 1) == 18 && r.tab->install(layout) == "too_much");
        CHECK(!r.tab->changed() && r.g.writes.empty());
    }
}

TEST(settings_tab_other_texts_are_found_as_before) {
    Ready r;
    CHECK(r.tab->install(page).empty());
    CHECK(r.g.words(game_text) == "the game's own");
    for (const u32 n : {0u, TabBox::first_text - 1, TabBox::first_text + TabBox::most_fixed - 1, TabBox::first_text + TabBox::most_texts, TabBox::page, ~0u}) CHECK(!r.g.text(n));
    CHECK(r.tab->news()->texts_read == 0);
}
TEST(settings_tab_without_memory_the_game_goes_on) {
    Ready r;
    CHECK(r.tab->install(page).empty());
    r.g.no_memory = r.g.no_rows = true;
    r.g.open_list();
    r.g.open_page(TabBox::page);
    CHECK(r.g.tabs.empty() && r.g.sorted_count == 0 && r.tab->news()->refused == 2);
}
TEST(settings_tab_is_gone_after_the_end_and_open_settings_go_on) {
    Ready r;
    CHECK(r.tab->install(page).empty());
    r.g.open_list();
    r.g.open_page(TabBox::page);
    auto& row = Game::row(r.g.builder.all[0], 0);
    CHECK(r.tab->uninstall());
    CHECK(r.g.words(row.label) == "A button");
    r.g.tabs.clear();
    CHECK(r.g.open_list() == r.g.base() + 0x052BE1A0 && r.g.tabs.empty());
    // The same program again, with other words. What the game may still hold is left as it is.
    const auto before = row;
    auto again = r.again();
    CHECK(again->install({"New", {{"G", {{"S", ""}}}}}).empty());
    CHECK(std::memcmp(&before, &row, sizeof row) == 0);
    r.g.open_list();
    CHECK(r.g.tabs.size() == 1 && r.g.words(reinterpret_cast<const u32*>(r.g.tabs[0])[12]) == "New");
}
TEST(settings_tab_changes_nothing_when_a_place_is_not_as_expected) {
    const auto refused = [](const char* why, auto change) {
        Ready r;
        change(r.g);
        const std::vector<std::uint8_t> before(r.g.image + 0x051D2500, r.g.image + 0x051D2520);
        const auto got = r.tab->install(page);
        CHECK(got == why);
        CHECK(r.g.writes.empty() && !r.tab->changed() && r.tab->uninstall() && std::equal(before.begin(), before.end(), r.g.image + 0x051D2500));
    };
    refused("place_taken", [](Game& g) { g.image[0x051D2513] = 0xE8; });
    refused("place_taken", [](Game& g) { g.image[0x052BF08E] ^= 1; });
    refused("place_taken", [](Game& g) { g.image[0x01F6B351] = 0xE9; });
    refused("place_taken", [](Game& g) { g.image[way_out_at] = 0xE9; });
    refused("place_taken", [](Game& g) { g.image[way_out_at + 5] ^= 1; });
    refused("code_taken", [](Game& g) { g.image[tab_at::code + 5] ^= 1; });
    refused("data_taken", [](Game& g) { g.image[tab_at::box_end - 1] = 1; });
    for (const u64 at : {u64{0x0A31EA48}, u64{0x0A31EE68}, menu_table})
        refused("other_version", [at](Game& g) { g.at<u64>(at) = 12; });
    Ready r;
    CHECK(r.tab->install(page).empty() && r.again()->install(page).empty());  // the program before it ended without a word
    r.g.image[tab_at::code] ^= 1;
    CHECK(r.again()->install(page) == "restart_game");
    CHECK(Ready().tab->install({"T", {{"G", std::vector<TabRow>(TabBox::most_rows + 1)}}}) == "too_much");
    CHECK(Ready().tab->install({std::string(TabBox::words_size, 'x'), {{"G", {{"S", ""}}}}}) == "too_much");
}
TEST(settings_tab_works_next_to_the_jumps_of_other_mods) {
    Ready r;
    // The places others use, and the bytes they change there
    r.g.code_at(0x01F6B340, {0xE9, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0xE9, 0x90, 0x90, 0x90, 0x90});
    r.g.code_at(0x052BF070, {0xE9, 0x90, 0x90, 0x90, 0x90, 0xE8, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90});
    r.g.code_at(0x051D2470, {0xE8, 0x90, 0x90, 0x90, 0x90});
    const auto copy = std::vector<std::uint8_t>(r.g.image + 0x01F6B340, r.g.image + 0x01F6B351);
    CHECK(r.tab->install(page).empty());
    CHECK(std::equal(copy.begin(), copy.end(), r.g.image + 0x01F6B340));
    CHECK(r.tab->uninstall());
}
TEST(settings_tab_a_failed_write_leaves_no_tab) {
    for (const u64 at : {tab_at::code, tab_at::box, way_out_at, u64{0x01F6B351}, u64{0x052BF088}, u64{0x051D2513}}) {
        Ready r;
        r.g.fails_at = at;
        CHECK(r.tab->install(page) == "write_failed");
        r.g.open_list();
        r.g.open_page(TabBox::page);
        CHECK(r.g.tabs.empty() && r.g.words(game_text) == "the game's own");
    }
}
TEST(settings_tab_someone_elses_change_is_not_taken_back) {
    Ready r;
    CHECK(r.tab->install(page).empty());
    r.g.image[0x051D2514] ^= 1;
    r.g.writes.clear();
    CHECK(!r.tab->uninstall() && r.g.writes.empty());
}


TEST(settings_tab_reopening_settings_keeps_one_tab_and_rebuilds_the_page) {
    Ready r;
    CHECK(r.tab->install({"Keyboard and mouse", {{"First test", {{"Test button", "No action"}}}}}).empty());
    for (u32 i = 0; i < 512; ++i) {
        r.g.tabs = {1, 2};
        r.g.open_list();
        CHECK(r.g.tabs.size() == 3 && r.g.tabs[0] == 1 && r.g.tabs[1] == 2);
        r.g.open_page(audio_page);
        CHECK(r.g.sorted_count == 0);
        r.g.open_page(TabBox::page);
        CHECK(r.g.sorted_count == 1 && r.g.builder.all[0].count == 1);
        auto& row = Game::row(r.g.builder.all[0], 0);
        CHECK(row.enabled && !row.disabled);
        CHECK(r.g.words(row.label) == "Test button");
        row.disabled = 1;  // a change in the open page must not become a default
    }
    const auto n = r.tab->news();
    CHECK(n && n->tabs_made == 512 && n->pages_made == 512 && n->other_pages == 512);
    CHECK(n->texts_read == 512 && !n->changes && n->values.empty() && !n->refused);
}


namespace { const TabPage sliders{"T", {{"Mouse", {{"Normal", "", 1.7, TabRange{0.1, 5, 0.05}}, {"Aiming", "", 1.2, TabRange{0.1, 5, 0.05}}, {"Button", ""}}}}}; }
TEST(settings_tab_a_slider_has_its_limits_and_moves_its_bar) {
    Ready r;
    CHECK(r.tab->install(sliders).empty());
    r.g.open_page(TabBox::page);
    const auto& g = r.g.builder.all[0];
    auto& s = *reinterpret_cast<SettingsSlider*>(g.rows[0]);
    CHECK(g.count == 3 && s.value == 1.7f && s.low == 0.1f && s.high == 5.0f && s.step == 0.05f && s.from_low == 1.7f - 0.1f && s.range == 5.0f - 0.1f && s.enabled && !s.disabled && s.order == 3);
    Game::slide(s, 1.75f);
    auto n = *r.tab->news();
    CHECK(n.changes == 1 && n.values.size() == 2 && std::abs(n.values[0] - 1.75) < 1e-6 && std::abs(n.values[1] - 1.2) < 1e-6);
    CHECK(s.from_low == 1.75f - 0.1f && r.g.told == std::vector<float>{1.75f - 0.1f});
    using Plain = int (*)(void*);
    for (const int i : {1, 13, 15}) reinterpret_cast<Plain*>(s.main)[i](&s);
    reinterpret_cast<Plain*>(s.listener)[1](&s.listener);
    CHECK(Game::there(s));
    // The same kind of row as the game's switch, so that Restore Default leaves it alone
    for (u64 i = 4; i < 8; ++i) CHECK(reinterpret_cast<u64*>(s.main)[i] == r.g.at<u64>(0x0A31EA48 + 8 * i));
    r.g.open_page(TabBox::page);
    CHECK(reinterpret_cast<SettingsSlider*>(r.g.builder.all[0].rows[0])->value == 1.75f);
}
TEST(settings_tab_a_value_set_from_outside_shows_with_the_next_page) {
    Ready r;
    CHECK(!r.tab->set(0, 1) && r.tab->install(sliders).empty());
    CHECK(r.tab->set(1, 2.5) && !r.tab->set(2, 0) && !r.tab->set(3, 1));
    r.g.open_page(TabBox::page);
    const auto& g = r.g.builder.all[0];
    CHECK(reinterpret_cast<SettingsSlider*>(g.rows[1])->value == 2.5f && reinterpret_cast<SettingsSlider*>(g.rows[1])->from_low == 2.5f - 0.1f);
    CHECK(r.tab->news()->changes == 0);
    CHECK(r.tab->set(1, 1.5));
    const auto& slider = *reinterpret_cast<SettingsSlider*>(g.rows[1]);
    CHECK(slider.value == 1.5f && slider.from_low == 1.5f - slider.low && r.tab->news()->changes == 0);
    r.g.at<u64>(0x0E76F540) = 0;  // the game has no menus yet: nobody to tell
    Game::slide(*reinterpret_cast<SettingsSlider*>(g.rows[1]), 3);
    CHECK(r.g.told.empty() && r.tab->news()->values[1] == 3);
}

namespace {
using namespace std::chrono_literals;
using kbm::Time;
using kbm::diag::Sensitivity;
std::optional<kbm::diag::TabKeyState> names() {
    kbm::diag::TabKeyState s;
    const auto config = kbm::default_config();
    for (const auto& row : kbm::diag::tab_keys().at(s.page).keys) s.names.push_back(kbm::diag::tab_row_words(config, row));
    return s;
}
// The tab with a mod that takes what it is asked for, or not.
struct Link {
    Ready r;
    std::optional<Sensitivity> mod = Sensitivity{1.7, 1.2};  // what it uses
    std::optional<kbm::diag::TabKeyState> keys = names();
    std::optional<kbm::diag::PromptListener::Used> heard_of_it;  // what of that arrived
    std::vector<kbm::diag::SensitivityWish> asked;
    std::vector<std::string> told;
    bool takes = true, answers = true;
    Time now{1s}, repeat{0};
    void say() { if (mod && answers) heard_of_it = {*mod, heard_of_it ? heard_of_it->times + 1 : 1}; }
    kbm::diag::SensitivityTab tab{*r.tab, [this](const std::string& type, const std::string& more) { told.push_back(type + more); },
                                  [this](const std::string& m) {
                                      const auto s = kbm::diag::read_sensitivity(m);
                                      CHECK(s);
                                      asked.push_back(*s);
                                      if (!takes) return;
                                      mod = Sensitivity{s->normal.value_or(mod->normal), s->aim.value_or(mod->aim)};
                                      say();
                                  }};
    void pass(Time time) {
        for (const auto until = now + time; now < until; now += 4ms) {
            if (now >= repeat) { say(); repeat = now + 500ms; }
            tab.tend(heard_of_it, keys, now);
        }
    }
    SettingsSlider& slider(u32 n) { return *reinterpret_cast<SettingsSlider*>(r.g.builder.all[0].rows[n]); }
    void open() { r.g.open_list(); r.g.open_page(TabBox::page); }
    bool heard(const std::string& what) const { return std::any_of(told.begin(), told.end(), [&](const auto& t) { return t.find(what) != std::string::npos; }); }
};
bool only(const kbm::diag::SensitivityWish& s, std::optional<double> normal, std::optional<double> aim) {
    const auto as = [](std::optional<double> a, std::optional<double> b) { return a.has_value() == b.has_value() && (!a || std::abs(*a - *b) < 1e-9); };
    return as(s.normal, normal) && as(s.aim, aim);
}
bool is(const Sensitivity& s, double normal, double aim) { return std::abs(s.normal - normal) < 1e-9 && std::abs(s.aim - aim) < 1e-9; }
}  // namespace
TEST(sensitivity_tab_waits_for_the_mod_and_shows_what_it_uses) {
    Link l;
    l.mod.reset();
    l.pass(1s);
    CHECK(l.r.g.writes.empty() && l.told.empty());
    l.mod = Sensitivity{2.345, 0.8};
    l.pass(1s);
    CHECK(l.heard("tab,\"ok\":true"));
    l.open();
    CHECK(l.slider(0).value == 2.35f && l.slider(1).value == 0.8f && l.r.g.words(l.slider(0).label) == "Normal" && l.r.g.words(l.slider(1).label) == "Aiming");
    CHECK(l.asked.empty());  // only showing it changes nothing
}
TEST(sensitivity_tab_a_moved_slider_reaches_the_mod_and_the_other_value_stays) {
    Link l;
    l.mod = Sensitivity{1.7, 1.2345};
    l.pass(200ms);
    l.open();
    Game::slide(l.slider(0), 1.7f + 0.05f);
    l.pass(200ms);
    CHECK(l.asked.size() == 1 && only(l.asked[0], 1.75, {}) && is(*l.mod, 1.75, 1.2345));
    Game::slide(l.slider(1), 3.0f);
    l.pass(1s);
    CHECK(l.asked.size() == 2 && only(l.asked[1], {}, 3));
    l.open();
    CHECK(l.slider(0).value == 1.75f && l.slider(1).value == 3.0f);
}
TEST(sensitivity_tab_asks_again_and_shows_the_old_value_when_it_is_not_taken) {
    Link l;
    l.takes = false;
    l.pass(200ms);
    l.open();
    Game::slide(l.slider(0), 4);
    l.pass(1s);
    CHECK(l.asked.size() >= 3 && only(l.asked.back(), 4, {}));
    l.takes = true;  // the first ones got lost
    l.pass(1s);
    const auto n = l.asked.size();
    l.pass(6s);
    CHECK(l.asked.size() == n && is(*l.mod, 4, 1.2) && !l.heard("tab_refused"));
    l.takes = false;
    Game::slide(l.slider(1), 5);
    l.pass(6s);
    CHECK(l.heard("tab_refused"));
    l.open();
    CHECK(l.slider(1).value == 1.2f);
}
TEST(sensitivity_tab_follows_the_web_page) {
    Link l;
    l.pass(200ms);
    l.mod = Sensitivity{0.5, 9};  // more than the slider has
    l.pass(1s);
    l.open();
    CHECK(l.slider(0).value == 0.5f && l.slider(1).value == 5.0f && l.asked.empty());
    CHECK(is(*l.mod, 0.5, 9));
}
// Found in review by Vito.
TEST(sensitivity_tab_a_value_taken_back_before_the_answer_stays_back) {
    Link l;
    l.mod = Sensitivity{1, 1};
    l.pass(200ms);
    l.open();
    l.answers = false;  // the mod takes it, but what it says is lost
    Game::slide(l.slider(0), 1.05f);
    l.pass(200ms);
    Game::slide(l.slider(0), 1);
    l.pass(200ms);
    l.answers = true;
    l.pass(2s);
    CHECK(is(*l.mod, 1, 1) && only(l.asked.back(), 1, {}));
    l.open();
    CHECK(l.slider(0).value == 1);
}
TEST(sensitivity_tab_does_not_bring_back_an_old_value_of_the_other) {
    Link l;
    l.mod = Sensitivity{1, 0.05};  // the other one may even be one the slider does not have
    l.pass(200ms);
    l.open();
    l.answers = false;
    Game::slide(l.slider(0), 1.05f);
    l.pass(200ms);
    l.mod->aim = 2;  // on the web page
    l.pass(1s);
    l.answers = true;
    l.pass(1s);
    CHECK(is(*l.mod, 1.05, 2));
    l.open();
    CHECK(l.slider(1).value == 2 && std::none_of(l.asked.begin(), l.asked.end(), [](const auto& a) { return a.aim.has_value(); }));
}
TEST(sensitivity_tab_ends_once_and_stays_away) {
    Link l;
    l.pass(200ms);
    l.tab.end();
    l.tab.end();
    l.pass(1s);
    l.r.g.open_list();
    CHECK(l.r.g.tabs.empty() && std::count_if(l.told.begin(), l.told.end(), [](const auto& t) { return t.starts_with("tab_end"); }) == 1);
    Link busy;
    busy.r.g.image[0x051D2513] ^= 1;
    busy.pass(1s);
    busy.tab.end();
    CHECK(busy.told.size() == 2 && busy.told[0].starts_with("tab_begin") && busy.heard("place_taken"));  // said once, and not tried again and again
}

TEST(sensitivity_tab_six_seconds_of_fast_sliding_only_send_the_latest_position) {
    Link l;
    l.takes = false;
    l.pass(200ms);
    l.open();
    // Move every 4 ms, far faster than the tab asks. Each look sees a new position.
    for (int i = 0; i < 1500; ++i) {
        Game::slide(l.slider(0), static_cast<float>(2 + i % 99) / 20);
        l.pass(4ms);
    }
    CHECK(l.asked.size() == 60 && !l.heard("tab_refused"));
    for (std::size_t i = 0; i < l.asked.size(); ++i)
        CHECK(only(l.asked[i], static_cast<double>(2 + i * 25 % 99) / 20, {}));
    l.takes = true;
    Game::slide(l.slider(0), 5);
    Game::slide(l.slider(1), 0.1f);
    l.pass(6s);
    CHECK(l.asked.size() == 61 && only(l.asked.back(), 5, 0.1));
    CHECK(is(*l.mod, 5, 0.1) && !l.heard("tab_refused"));
    l.open();
    CHECK(l.slider(0).value == 5 && l.slider(1).value == 0.1f);
}

TEST(sensitivity_tab_a_late_answer_to_a_previous_position_cannot_end_the_current_request) {
    Link l;
    l.takes = false;
    l.pass(200ms);
    l.open();
    Game::slide(l.slider(0), 2);
    l.pass(100ms);
    Game::slide(l.slider(0), 3);
    l.pass(100ms);
    CHECK(l.asked.size() == 2 && only(l.asked[0], 2, {}) && only(l.asked[1], 3, {}));
    l.mod->normal = 2;  // the first request only just reached the mod
    l.say();
    l.pass(200ms);
    l.takes = true;
    l.pass(1s);
    CHECK(l.asked.size() == 3 && only(l.asked.back(), 3, {}) && is(*l.mod, 3, 1.2));
    l.open();
    CHECK(l.slider(0).value == 3);
}

TEST(sensitivity_tab_retries_only_the_unanswered_slider_while_the_web_page_changes_the_other) {
    Link l;
    l.takes = false;
    l.pass(200ms);
    l.open();
    Game::slide(l.slider(0), 0.1f);
    Game::slide(l.slider(1), 5);
    l.pass(100ms);
    CHECK(l.asked.size() == 1 && only(l.asked.front(), 0.1, 5));
    l.mod->normal = 0.1;
    l.say();
    l.pass(300ms);
    CHECK(l.asked.size() == 2 && only(l.asked.back(), {}, 5));
    l.mod->normal = 2.3456;  // the web page, before the next retry arrives
    l.takes = true;
    l.pass(1s);
    CHECK(l.asked.size() == 3 && only(l.asked.back(), {}, 5));
    CHECK(is(*l.mod, 2.3456, 5));
    l.open();
    CHECK(l.slider(0).value == 2.35f && l.slider(1).value == 5);
}

TEST(sensitivity_tab_losing_every_answer_then_hearing_the_mod_does_not_send_an_old_value_back) {
    Link l;
    l.pass(200ms);
    l.open();
    l.answers = false;
    Game::slide(l.slider(1), 0.1f);
    l.pass(5s);
    CHECK(!l.heard("tab_refused") && is(*l.mod, 1.7, 0.1));
    l.pass(100ms);
    CHECK(l.heard("tab_refused"));
    l.open();
    CHECK(l.slider(1).value == 1.2f);
    const auto requests = l.asked.size();
    l.answers = true;
    l.pass(1s);
    l.open();
    CHECK(l.asked.size() == requests && l.slider(1).value == 0.1f);
}

TEST(sensitivity_tab_restart_in_the_same_game_discards_a_request_that_never_arrived) {
    Link l;
    l.pass(200ms);
    l.open();
    l.takes = false;
    Game::slide(l.slider(0), 4);
    l.pass(100ms);
    CHECK(l.asked.size() == 1);
    l.tab.end();
    l.pass(1s);
    CHECK(l.asked.size() == 1);
    auto again = l.r.again();
    kbm::diag::SensitivityTab next(*again, [](const auto&, const auto&) {}, [](const auto&) { CHECK(false); });
    l.r.g.tabs.clear();
    next.tend({}, {}, l.now);
    l.r.g.open_list();
    CHECK(l.r.g.tabs.empty());
    const kbm::diag::PromptListener::Used saved{{0.1, 5}, 1};
    next.tend(saved, names(), l.now + 500ms);
    l.open();
    CHECK(l.r.g.tabs.size() == 1 && l.slider(0).value == 0.1f && l.slider(1).value == 5);
    next.tend(saved, names(), l.now + 1s);
    next.end();
}

namespace {
using kbm::Action;
using kbm::Context;
using kbm::Key;
using kbm::Scope;
// The real programs on both ends of the prompt link, with a keyboard at one end and the pretend game at the other. The
// game's part of the menu is played here: which row is selected, and what the buttons of the controller do there.
struct ConnectedTab {
    using Hid = kbm::console::SimulatedHid;
    Ready r;
    GameMenu& menu = r.g.menu;
    kbm::diag::SimulatedBus bus;
    kbm::console::HidPad pad{Hid::call, Hid::clock};
    kbm::diag::PromptListener listener;
    std::deque<std::string> incoming;
    std::vector<std::string> log;
    std::vector<kbm::Config> kept;
    std::string web;
    bool duplicate = false, deaf = false, mute = false;  // deaf: the mod hears nothing; mute: it is not heard
    int lose_requests = 0, lose_answers = 0;
    std::uint32_t buttons = 0;
    int left_tab = 0;                      // Circle that was for the game
    std::vector<std::uint32_t> pressed;    // each button that went down
    std::vector<u32> on_screen = std::vector<u32>(TabBox::most_rows);  // the label the game last looked at
    std::size_t told = 0;
    Time next_picture{0};
    kbm::diag::SensitivityTab tab{*r.tab, [this](const auto& type, const auto& text) { log.push_back(type + text); }, [this](const std::string& line) {
        if (deaf) return;
        if (lose_requests) { --lose_requests; return; }
        incoming.push_back(line);
        if (duplicate) incoming.push_back(line);
    }};
    std::unique_ptr<kbm::diag::PadTest> mod;

    ConnectedTab() {
        Hid::reset();
        Hid::now = 1s;
        start_mod();
        CHECK(listener.sensitivity() && listener.tab() && !listener.tab()->row);
        open_settings();
    }
    void start_mod() {
        bus.devices["keyboard"] = kbm::diag::simulated_keyboard();
        kbm::diag::PadTestOptions opt;
        opt.mode = kbm::diag::PadTestOptions::Mode::Play;
        if (!kept.empty()) opt.config = kept.back();
        opt.live = [](const auto&) { return true; };
        opt.read = [this] { return std::exchange(web, {}); };
        opt.keep = [this](const auto& config) { kept.push_back(config); };
        opt.from_prompts = [this] {
            if (incoming.empty()) return std::string{};
            auto line = incoming.front();
            incoming.pop_front();
            return line;
        };
        opt.prompts = [this](const auto& line) {
            if (mute) return;
            if (lose_answers && line.find("\"op\":\"names\"") != std::string::npos) { --lose_answers; return; }
            listener.take(line, Hid::now);
            if (duplicate) listener.take(line, Hid::now);
        };
        mod = std::make_unique<kbm::diag::PadTest>(pad, bus, opt, [](const auto&) { return true; }, [](Time dt) { return Hid::now += dt; });
        mod->start(Hid::now);
        pass(64ms);
        type(Key::F1);  // menu
        pass(160ms);
    }
    void restart_mod() {
        mute = true;  // no last message on a lost connection
        mod->stop("pc", Hid::now);
        mod.reset();
        CHECK(Hid::handle < 0);
        incoming.clear();
        mute = false;
        start_mod();
    }
    void open_settings() {
        r.g.open_list();
        r.g.open_page(TabBox::page);
        menu.selected = 0;
        rebuilt();
        pass(40ms);
    }
    static u32 number(const SettingsRow& row) { return static_cast<u32>((reinterpret_cast<u64>(&row) - game->box().place) / sizeof(TabRowInGame)); }
    std::vector<SettingsRow*> rows() {
        std::vector<SettingsRow*> all;
        for (u32 i = 0; i < r.g.builder.count; ++i) for (u32 n = 0; n < r.g.builder.all[i].count; ++n)
            if (auto& row = Game::row(r.g.builder.all[i], n); row.disabled != 2) all.push_back(&row);
        return all;
    }
    // Title and rows as the player reads them
    std::string title() {
        for (u32 i = 0; i < r.g.builder.count; ++i) if (Game::row(r.g.builder.all[i], 0).disabled != 2 || Game::row(r.g.builder.all[i], r.g.builder.all[i].count - 1).disabled != 2) return r.g.words(r.g.builder.all[i].title);
        return {};
    }
    std::vector<std::string> screen() {
        std::vector<std::string> all;
        for (const auto* row : rows()) all.push_back(r.g.words(on_screen[number(*row)]));
        return all;
    }
    SettingsSlider& slider(u32 n) { return *reinterpret_cast<SettingsSlider*>(r.g.builder.all[0].rows[n]); }
    std::string at() { const auto s = screen(); CHECK(menu.selected >= 0 && static_cast<std::size_t>(menu.selected) < s.size()); return s[static_cast<std::size_t>(menu.selected)]; }
    void rebuilt() { for (const auto* row : rows()) on_screen[number(*row)] = row->label; }
    void picture() {
        if (menu.rows_anew) {
            u32 lines = 0;
            for (u32 i = 0; i < r.g.builder.count; ++i) {
                u32 n = 0;
                for (u32 k = 0; k < r.g.builder.all[i].count; ++k) n += Game::there(Game::row(r.g.builder.all[i], k));
                if (n) lines += n + 2;
            }
            r.g.ready_lines = lines - 1;
        }
        const bool anew = menu.rows_anew;
        const auto calls = r.g.calls.size();
        if (r.g.box().go && !anew) picture_with_go();
        else menu.picture();
        if (anew || std::count(r.g.calls.begin() + static_cast<std::ptrdiff_t>(calls), r.g.calls.end(), CallInPicture::Load)) rebuilt();
        for (; told < r.g.labels.size(); ++told) on_screen[r.g.labels[told].first] = r.g.labels[told].second;
        CHECK(menu.page.lines <= TabBox::most_lines);
    }
    // The rows change within this picture, before the game makes its lines.
    void picture_with_go() {
        menu.picture();
        if (menu.rows_anew) picture();
    }
    void press(std::uint32_t button) {
        pressed.push_back(button);
        const auto all = rows();
        if (button == 0x40 && static_cast<std::size_t>(menu.selected) + 1 < all.size()) ++menu.selected;
        if (button == 0x10 && menu.selected > 0) --menu.selected;
        if (button == 0x4000 && all[static_cast<std::size_t>(menu.selected)]->widget == TabBox::button_widget)
            CHECK(r.g.way_out(first_screen, all[static_cast<std::size_t>(menu.selected)]->number));
        if (button == 0x2000 && !r.g.way_out(first_screen, circle)) ++left_tab;
    }
    void pass(Time duration) {
        for (const auto until = Hid::now + duration; Hid::now < until;) {
            Hid::now += 1ms;
            CHECK(mod->step(Hid::now));
            const auto now = static_cast<std::uint32_t>(Hid::report.buttons);
            for (const std::uint32_t b : {0x10u, 0x40u, 0x2000u, 0x4000u}) if ((now & b) && !(buttons & b) && menu.state == 2) press(b);
            buttons = now;
            tab.tend(listener.sensitivity(), listener.tab(), Hid::now);
            if (Hid::now >= next_picture && menu.state == 2) { picture(); next_picture = Hid::now + 16ms; }
        }
    }
    void usb(std::uint8_t code) { bus.devices["keyboard"].waiting[0x81].push_back({0, 0, code, 0, 0, 0, 0, 0}); }
    static std::uint8_t usage(Key key) {
        for (unsigned u = 4; u < 0x100; ++u) if (kbm::key_from_hid_usage(u) == key) return static_cast<std::uint8_t>(u);
        CHECK(false);
        return 0;
    }
    void type(Key key, Time held = 40ms, Time after = 120ms) {
        usb(usage(key));
        pass(held);
        usb(0);
        pass(after);
    }
    void to(const std::string& text) {
        const auto s = screen();
        const auto it = std::find_if(s.begin(), s.end(), [&](const auto& t) { return t.starts_with(text); });
        CHECK(it != s.end());
        const auto wanted = static_cast<std::int32_t>(it - s.begin());
        for (std::size_t n = 0; menu.selected != wanted && n < s.size(); ++n) type(menu.selected < wanted ? Key::Down : Key::Up);
        CHECK(menu.selected == wanted);
    }
    void choose(const std::string& text) { to(text); type(Key::Enter); }
    void interactions() {
        if (r.tab->news()->view == 0) choose("On foot");
        choose("Interaction");
    }
    void interact() {
        interactions();
        choose("Interact:");
        CHECK(title() == "Interact");
    }
    auto circles() const { return std::count(pressed.begin(), pressed.end(), 0x2000u); }
    using Texts = std::vector<std::string>;
};
}  // namespace

TEST(keys_tab_a_key_is_added_replaced_removed_and_reset_with_the_keyboard) {
    ConnectedTab c;
    CHECK(c.screen() == ConnectedTab::Texts{"Normal", "Aiming", "Reset mouse sensitivity", "On foot", "Vehicles", "Wheels"});
    c.interactions();
    CHECK(c.title() == "On foot: Interaction and menus" && c.at() == "Interact: E (also F)" && c.screen().back() == "Back");
    c.type(Key::Enter);
    CHECK(c.title() == "Interact" && c.screen() == ConnectedTab::Texts({"E", "F (from Enter vehicle)", "Add a key", "Back"}) && c.at() == "E");
    c.choose("Add");
    CHECK(c.at() == "Press a key, click or scroll (Esc cancels)");
    c.type(Key::F);
    CHECK(c.screen() == ConnectedTab::Texts({"E", "F", "Add a key", "Reset to default", "Back"}) && c.at() == "F");
    c.type(Key::Enter);
    c.type(Key::E);
    CHECK(c.at() == "Already on this action. Try another or Esc");
    c.type(Key::F3);
    CHECK(c.at() == "Reserved. Try another key or Esc");
    c.type(Key::Down);  // an arrow is a key like any other here
    CHECK(c.screen() == ConnectedTab::Texts({"E", "Down arrow", "F (from Enter vehicle)", "Add a key", "Reset to default", "Back"}) && c.at() == "Down arrow");
    const auto circles = std::count(c.pressed.begin(), c.pressed.end(), 0x2000u);
    c.to("E");
    c.type(Key::Backspace);
    c.pass(200ms);  // so soon after a move, the row has to be sure first
    CHECK(c.screen() == ConnectedTab::Texts({"Down arrow", "F (from Enter vehicle)", "Add a key", "Reset to default", "Back"}) && c.at() == "Down arrow");
    CHECK(std::count(c.pressed.begin(), c.pressed.end(), 0x2000u) == circles);
    c.type(Key::Escape);
    CHECK(c.title() == "On foot: Interaction and menus" && c.at() == "Interact: Down arrow (also F)" && !c.listener.tab()->row);
    c.type(Key::Enter);
    c.choose("Reset");
    CHECK(c.screen() == ConnectedTab::Texts({"E", "F (from Enter vehicle)", "Add a key", "Back"}) && c.at() == "E");
    CHECK(c.kept.size() == 4 && c.kept.back().keys(Context::Gameplay, Action::Interact) == kbm::default_config().keys(Context::Gameplay, Action::Interact));
    c.choose("Back");
    CHECK(c.at() == "Interact: E (also F)");
    c.choose("Back");
    CHECK(c.at() == "Interaction and menus" && c.left_tab == 0);
    c.type(Key::Escape);
    CHECK(c.at() == "On foot" && c.left_tab == 0);
    c.type(Key::Escape);
    CHECK(c.left_tab == 1);
}

TEST(keys_tab_connected_removing_each_key_never_sends_circle_and_the_empty_action_can_be_filled) {
    for (const auto key : {Key::Backspace, Key::Delete}) {
        ConnectedTab c;
        c.interact();
        c.type(key);
        c.pass(200ms);
        CHECK(c.screen() == ConnectedTab::Texts{"F (from Enter vehicle)", "Add a key", "Reset to default", "Back"} && c.at() == "Add a key");
        CHECK(!c.circles() && !c.left_tab && c.kept.size() == 1 && c.kept.back().keys(Context::Gameplay, Action::Interact).empty());
        c.type(Key::Escape);
        CHECK(c.at() == "Interact: No key (also F)");
        c.type(Key::Enter);
        CHECK(c.at() == "Add a key" && c.title() == "Interact");
        c.type(Key::Enter);
        c.type(Key::J);
        CHECK(c.screen() == ConnectedTab::Texts{"J", "F (from Enter vehicle)", "Add a key", "Reset to default", "Back"} && c.at() == "J");
        CHECK(c.kept.size() == 2 && c.circles() == 1);
    }
}

TEST(keys_tab_connected_backspace_and_delete_do_nothing_on_add_or_back_but_actions_keep_menu_navigation) {
    ConnectedTab c;
    c.interact();
    for (const auto* row : {"Add a key", "Back"}) {
        c.to(row);
        for (const auto key : {Key::Backspace, Key::Delete}) {
            c.type(key);
            c.pass(500ms);
            CHECK(!c.circles() && c.at() == row && c.title() == "Interact" && c.kept.empty());
        }
    }
    c.type(Key::Escape);
    CHECK(c.at() == "Interact: E (also F)");
    c.type(Key::Backspace);
    CHECK(c.at() == "Interaction and menus" && c.circles() == 2 && !c.left_tab && c.kept.empty());
}

TEST(keys_tab_connected_four_keys_hide_add_and_removing_the_last_selects_its_neighbour) {
    ConnectedTab c;
    c.web = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\ninteract = E, F, J, K\n"})" "\n";
    c.pass(150ms);
    c.interact();
    CHECK(c.screen() == ConnectedTab::Texts{"E", "F", "J", "K", "Reset to default", "Back"});
    c.to("K");
    c.type(Key::Backspace);
    c.pass(200ms);
    CHECK(c.screen() == ConnectedTab::Texts{"E", "F", "J", "Add a key", "Reset to default", "Back"} && c.at() == "J");
    c.choose("Add");
    c.type(Key::L);
    CHECK(c.screen() == ConnectedTab::Texts{"E", "F", "J", "L", "Reset to default", "Back"} && c.at() == "L");
    CHECK(c.kept.size() == 3 && !c.circles());
}

TEST(keys_tab_connected_quick_down_and_backspace_never_remove_the_previous_key) {
    for (const auto gap : {1ms, 20ms, 60ms, 180ms}) {
        ConnectedTab c;
        c.web = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\ninteract = E, F\n"})" "\n";
        c.pass(150ms);
        c.interact();
        CHECK(c.at() == "E");
        c.type(Key::Down, 8ms, gap);
        CHECK(c.at() == "F");
        c.type(Key::Backspace);
        c.pass(500ms);
        // If the row was still moving, doing nothing is safer than taking the wrong one.
        CHECK(!c.circles() && !c.left_tab && !c.kept.empty());
        const auto& keys = c.kept.back().keys(Context::Gameplay, Action::Interact);
        if (gap < 60ms && c.kept.size() == 1) CHECK(keys == std::vector{kbm::Binding(Key::E), kbm::Binding(Key::F)} && c.at() == "F");
        else CHECK(c.kept.size() == 2 && keys == std::vector{kbm::Binding(Key::E)} && c.at() == "E");
    }
}

TEST(keys_tab_connected_a_controller_move_during_confirmation_cancels_the_deletion) {
    ConnectedTab c;
    c.web = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\ninteract = E, F\n"})" "\n";
    c.pass(200ms);
    c.interact();
    CHECK(c.at() == "E");
    c.type(Key::Delete, 10ms, 40ms);  // the tab has seen E but is still waiting for the row to settle
    CHECK(c.listener.tab()->typed && !c.listener.tab()->calm && c.kept.size() == 1);
    c.press(0x40);  // another controller moves down to F
    c.pass(500ms);
    CHECK(c.kept.size() == 1 && c.at() == "F" && !c.circles());
    CHECK(c.screen() == ConnectedTab::Texts{"E", "F", "Add a key", "Reset to default", "Back"});
}

TEST(keys_tab_connected_two_actions_in_a_row_have_their_own_title_and_keys) {
    ConnectedTab c;
    c.interact();
    c.choose("Add");
    c.type(Key::J);
    c.type(Key::Escape);
    CHECK(c.at() == "Interact: E / J (also F)");
    c.choose("Enter vehicle:");
    CHECK(c.title() == "Enter vehicle" && c.screen() == ConnectedTab::Texts{"F", "E (from Interact)", "J (from Interact)", "Add a key", "Back"});
    c.choose("Back");
    CHECK(c.at() == "Enter vehicle: F (also E / J)");
    c.choose("Interact:");
    CHECK(c.title() == "Interact" && c.screen() == ConnectedTab::Texts{"E", "J", "F (from Enter vehicle)", "Add a key", "Reset to default", "Back"});
}

TEST(keys_tab_connected_web_edit_while_waiting_replaces_the_screen_and_ends_the_wait) {
    ConnectedTab c;
    c.interact();
    c.choose("Add");
    CHECK(c.listener.tab()->waiting);
    c.web = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\ninteract = J, K\n"})" "\n";
    c.pass(250ms);
    CHECK(!c.listener.tab()->waiting && c.listener.tab()->how == "changed" && c.kept.size() == 1);
    c.type(Key::L);
    c.pass(2600ms);
    CHECK(c.screen() == ConnectedTab::Texts{"J", "K", "F (from Enter vehicle)", "Add a key", "Reset to default", "Back"} && c.kept.size() == 1);
    c.type(Key::Escape);
    CHECK(c.at() == "Interact: J / K (also F)");
}

TEST(keys_tab_connected_lost_and_doubled_requests_and_answers_change_the_keys_once) {
    for (const bool requests : {false, true}) {
        ConnectedTab c;
        c.duplicate = true;
        c.interactions();
        auto& lost = requests ? c.lose_requests : c.lose_answers;
        lost = 2;
        c.type(Key::Enter);
        c.pass(360ms);
        CHECK(c.title() == "Interact" && c.at() == "E");
        c.to("Add");
        lost = 2;
        c.type(Key::Enter);
        c.pass(360ms);
        CHECK(c.listener.tab()->waiting);
        c.lose_answers = 3;
        c.type(Key::J);
        c.pass(600ms);
        CHECK(c.kept.size() == 1 && !c.listener.tab()->waiting && c.at() == "J");
        CHECK(c.screen() == ConnectedTab::Texts{"E", "J", "F (from Enter vehicle)", "Add a key", "Reset to default", "Back"});
        c.lose_requests = 3;  // lose all three messages about leaving the page
        c.type(Key::Escape);
        c.pass(700ms);
        CHECK(!c.listener.tab()->row && c.at() == "Interact: E / J (also F)");
    }
}

TEST(keys_tab_connected_the_mod_gives_up_if_the_tab_program_stops_sending) {
    ConnectedTab c;
    c.interact();
    c.choose("Add");
    CHECK(c.listener.tab()->waiting);
    c.deaf = true;
    c.pass(620ms);
    CHECK(!c.listener.tab()->waiting && !c.listener.tab()->row);
    c.type(Key::J);
    CHECK(c.kept.empty());
}

namespace {
enum class Editing { Asked, Opening, Shown, Waiting };
enum class ExitPage { Escape, Close, OtherTab };

void leave_and_reopen(Editing stage, ExitPage by) {
    ConnectedTab c;
    c.interactions();
    if (stage == Editing::Asked) c.mute = true;  // the answer about the keys has not arrived
    if (stage == Editing::Opening) c.next_picture = ConnectedTab::Hid::now + 1s;  // sent, not yet taken
    c.type(Key::Enter);
    if (stage == Editing::Asked || stage == Editing::Opening) {
        CHECK(c.at() == "Interact: E (also F)" && c.r.tab->news()->waits == (stage == Editing::Opening));
    } else {
        CHECK(c.title() == "Interact" && c.at() == "E");
        if (stage == Editing::Waiting) c.choose("Add");
        CHECK(c.listener.tab()->waiting == (stage == Editing::Waiting));
    }
    if (by == ExitPage::Escape) {
        if (stage == Editing::Waiting) {
            c.type(Key::Escape);
            CHECK(c.title() == "Interact" && !c.listener.tab()->waiting && !c.circles());  // first Esc cancels
        }
        c.type(Key::Escape);
    } else if (by == ExitPage::Close) c.menu.close();
    else c.r.g.open_page(audio_page);
    c.mute = false;
    c.next_picture = ConnectedTab::Hid::now;
    c.pass(1200ms);
    CHECK(!c.listener.tab()->waiting && !c.listener.tab()->row && c.kept.empty());
    if (by == ExitPage::Escape) {
        CHECK(c.circles() == 1 && !c.left_tab);
        if (stage == Editing::Shown || stage == Editing::Waiting) {
            CHECK(c.at() == "Interact: E (also F)");
            c.type(Key::Escape);
        }
        CHECK(c.at() == "Interaction and menus");
    } else {
        if (by == ExitPage::Close) c.open_settings();
        else {
            c.r.g.open_page(TabBox::page);
            c.menu.selected = 0;
            c.rebuilt();
            c.pass(100ms);
        }
        CHECK(c.at() == "Normal");
    }
    c.interact();
    CHECK(c.screen() == ConnectedTab::Texts{"E", "F (from Enter vehicle)", "Add a key", "Back"} && c.at() == "E");
    c.choose("Add");
    c.type(Key::J);
    CHECK(c.at() == "J" && c.kept.size() == 1);
}
}  // namespace

TEST(keys_tab_connected_leave_after_asking_for_an_action_before_its_answer) {
    for (auto by : {ExitPage::Escape, ExitPage::Close, ExitPage::OtherTab}) leave_and_reopen(Editing::Asked, by);
}
TEST(keys_tab_connected_leave_after_sending_the_page_before_the_next_picture) {
    for (auto by : {ExitPage::Escape, ExitPage::Close, ExitPage::OtherTab}) leave_and_reopen(Editing::Opening, by);
}
TEST(keys_tab_connected_leave_while_the_page_is_shown) {
    for (auto by : {ExitPage::Escape, ExitPage::Close, ExitPage::OtherTab}) leave_and_reopen(Editing::Shown, by);
}
TEST(keys_tab_connected_leave_while_waiting_for_a_key) {
    for (auto by : {ExitPage::Escape, ExitPage::Close, ExitPage::OtherTab}) leave_and_reopen(Editing::Waiting, by);
}

TEST(keys_tab_connected_backspace_before_down_removes_the_first_key) {
    for (const auto gap : {1ms, 20ms, 60ms, 100ms}) {
        ConnectedTab c;
        c.web = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\ninteract = E, F\n"})" "\n";
        c.pass(200ms);
        c.interact();
        c.pass(200ms);
        CHECK(c.at() == "E");
        c.usb(ConnectedTab::usage(Key::Backspace));
        c.pass(gap);
        c.type(Key::Down);
        c.pass(500ms);
        CHECK(c.kept.size() == 2 && c.kept.back().keys(Context::Gameplay, Action::Interact) == std::vector{kbm::Binding(Key::F)});
        CHECK(c.screen().front() == "F" && !c.circles() && !c.left_tab);
    }
}

TEST(keys_tab_connected_enter_cannot_replace_a_key_whose_new_label_is_not_on_screen_yet) {
    ConnectedTab c;
    c.interact();
    c.next_picture = ConnectedTab::Hid::now + 1s;
    c.web = R"({"play":1,"id":3,"op":"keys","text":"version = 2\n[bindings.gameplay]\ninteract = J\n"})" "\n";
    c.pass(80ms);
    CHECK(c.at() == "E" && c.r.tab->news()->waits && c.kept.size() == 1);
    c.type(Key::Enter);
    c.next_picture = ConnectedTab::Hid::now;
    c.pass(180ms);
    CHECK(!c.listener.tab()->waiting);
    c.type(Key::K);
    c.pass(2600ms);
    CHECK(c.at() == "J" && c.kept.size() == 1);
    c.type(Key::Enter);
    c.type(Key::L);
    CHECK(c.at() == "L" && c.kept.size() == 2);
}

TEST(keys_tab_connected_controller_circle_cancels_the_keyboard_wait) {
    for (const auto delay : {1ms, 5ms, 15ms, 50ms, 100ms}) {
        ConnectedTab c;
        c.interact();
        c.choose("Add");
        CHECK(c.listener.tab()->waiting);
        c.press(0x2000);
        c.pass(delay);
        c.type(Key::J);
        c.pass(500ms);
        CHECK(!c.listener.tab()->waiting && !c.listener.tab()->row && c.at() == "Interact: E (also F)");
        CHECK(c.kept.empty());
    }
}

TEST(keys_tab_connected_a_web_change_while_a_deletion_is_pending_keeps_the_new_assignment) {
    ConnectedTab c;
    c.interact();
    c.type(Key::Backspace, 8ms, 1ms);  // the tab has not yet confirmed the row
    CHECK(c.listener.tab()->typed && c.kept.empty());
    c.web = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\ninteract = J\n"})" "\n";
    c.pass(800ms);
    CHECK(c.kept.size() == 1 && c.kept.back().keys(Context::Gameplay, Action::Interact) == std::vector{kbm::Binding(Key::J)});
    c.pass(2500ms);
    CHECK(c.at() == "J" && !c.circles());
}

namespace {
struct AllActions {
    std::string change;
    std::vector<ConnectedTab::Texts> labels;
};
AllActions new_bindings() {
    const auto& sections = kbm::diag::tab_keys();
    auto config = kbm::default_config();
    constexpr Key choices[]{Key::F6, Key::F7, Key::F8, Key::F9, Key::F11, Key::F12};
    std::size_t n = 0;
    for (const auto& section : sections) for (const auto& row : section.keys) {
        const auto key = choices[n++ % std::size(choices)];
        config.edit(row.scope, row.action) = {key};
        if (row.also) config.edit(*row.also, row.action) = {key};
    }
    std::string change = R"({"play":1,"id":3,"op":"keys","text":"version = 2\n)";
    for (std::size_t i = 0; i < kbm::scope_count; ++i) {
        const auto scope = Scope::at(i);
        if (config.own[i].none()) continue;
        change += "[bindings." + std::string(kbm::scope_id(scope)) + "]\\n";
        for (std::size_t a = 0; a < kbm::action_count; ++a) if (config.own[i][a]) {
            const auto action = static_cast<Action>(a);
            change += std::string(kbm::action_id(action)) + " = " + std::string(kbm::key_name(config.keys(scope, action).front().key)) + "\\n";
        }
    }
    std::vector<ConnectedTab::Texts> labels;
    for (const auto& section : sections) {
        labels.emplace_back();
        for (const auto& row : section.keys) labels.back().push_back(kbm::diag::tab_row_words(config, row));
        labels.back().push_back("Reset this page");
        labels.back().push_back("Back");
    }
    CHECK(n == 324 && sections.size() == 35);
    return {change + "\"}\n", std::move(labels)};
}
}  // namespace

TEST(keys_tab_connected_a_batch_of_web_edits_preserves_visible_names_until_the_next_picture) {
    ConnectedTab c;
    c.choose("On foot");
    c.choose("Tap a controller button");
    const auto before = c.screen();
    c.next_picture = ConnectedTab::Hid::now + 1s;
    const auto all = new_bindings();
    c.web = all.change;
    c.pass(200ms);
    CHECK(c.kept.size() == 1 && c.r.tab->news()->waits);
    const auto shown = c.screen();
    CHECK(shown.size() == before.size());
    for (std::size_t i = 0; i < before.size(); ++i)
        if (shown[i] != before[i]) fail_check(__FILE__, __LINE__, before[i] + " became " + shown[i] + " before the next picture");
    c.next_picture = ConnectedTab::Hid::now;
    for (int picture = 0; picture < 40; ++picture) {
        c.pass(16ms);
        const auto current = c.screen();
        CHECK(current.size() == before.size());
        for (std::size_t i = 0; i < before.size(); ++i) CHECK(current[i] == before[i] || current[i] == all.labels[4][i]);
    }
    CHECK(c.screen() == all.labels[4]);
}

TEST(keys_tab_connected_every_page_and_action_is_reachable_after_a_web_edit) {
    ConnectedTab c;
    const auto& sections = kbm::diag::tab_keys();
    const auto all = new_bindings();
    c.web = all.change;
    c.pass(300ms);
    CHECK(c.kept.size() == 1);
    std::size_t visited = 0;
    for (std::size_t i = 0; i < sections.size(); ++i) {
        const auto& section = sections[i];
        if (!i || std::string_view(section.group) != sections[i - 1].group) {
            if (i) {
                c.choose("Back");
                CHECK(c.at() == sections[i - 1].group);
                if (std::string_view(sections[i - 1].group) != "On foot") {
                    c.type(Key::Escape);
                    CHECK(c.at() == "Vehicles");
                }
            }
            if (i && std::string_view(section.group) != "Wheels") c.choose("Vehicles");
            c.choose(section.group);
        }
        c.choose(section.title);
        CHECK(c.title() == std::string(section.brief) + ": " + section.title);
        CHECK(c.menu.page.lines == section.keys.size() + 3 && c.menu.page.lines <= 17);  // title, Reset, Back
        CHECK(c.screen() == all.labels[i] && c.listener.tab()->page == i);
        const std::string_view title = section.title;
        const bool pictures = title == "Tap a controller button" || title == "Hold a controller button" || title == "D-pad";
        CHECK(c.tab.pictures() == pictures);
        for (const auto& row : section.keys) {
            const auto label = kbm::diag::tab_key_label(row);
            c.choose(kbm::diag::tab_row_words(c.kept.back(), row));
            CHECK(!c.tab.pictures() && c.title() == label && c.listener.tab()->row == visited++);
            CHECK(c.at() == kbm::diag::binding_words(c.kept.back().keys(row.scope, row.action).front()));
            c.type(Key::Escape);
            CHECK(c.tab.pictures() == pictures && c.at() == kbm::diag::tab_row_words(c.kept.back(), row));
        }
        c.type(Key::Escape);
        CHECK(!c.tab.pictures() && c.at() == section.title);
    }
    c.choose("Back");
    CHECK(c.at() == "Wheels" && visited == 324 && !c.left_tab && c.kept.size() == 1);
}

TEST(keys_tab_all_sections_fit_the_box_and_vehicles_returns_to_its_opener) {
    ConnectedTab c;
    const auto& box = c.r.g.box();
    CHECK(box.groups == 10 && box.groups < TabBox::most_groups);
    CHECK(box.rows == 80 && box.rows < TabBox::most_rows);
    std::size_t fixed = 0, bytes = 0;
    for (u32 i = 0; i < TabBox::most_fixed; ++i) if (box.text[i].text) {
        ++fixed;
        bytes += c.r.g.words(TabBox::first_text + i).size() + 1;
    }
    CHECK(fixed == 64 && fixed <= TabBox::most_fixed && bytes < TabBox::words_size);
    CHECK(!box.names[TabBox::most_names - 1][0]);
    for (std::size_t g = 0; g < box.groups; ++g) {
        CHECK(box.group[g].first + box.group[g].count <= box.rows);
        CHECK(box.group[g].count + 1 <= TabBox::most_lines);
    }
    c.choose("Vehicles");
    CHECK(c.screen() == ConnectedTab::Texts{"Cars and boats", "Motorcycles and bicycles", "Planes and helicopters", "Back"});
    for (const auto* section : {"Cars and boats", "Motorcycles and bicycles", "Planes and helicopters"}) {
        c.choose(section);
        CHECK(c.title() == section);
        c.type(Key::Escape);
        CHECK(c.title() == "Vehicles" && c.at() == section);
    }
    c.choose("Back");
    CHECK(c.at() == "Vehicles" && !c.left_tab);
}

TEST(keys_tab_dpad_holds_and_sticks_have_separate_pages_in_each_group) {
    using enum Action;
    for (const auto& [group, scope] : {std::pair<const char*, Scope>{"On foot", Context::Gameplay},
                                      {"Cars and boats", Context::Vehicle}, {"Motorcycles and bicycles", Context::Motorcycle},
                                      {"Planes and helicopters", Context::Plane}, {"Wheels", kbm::Layer::WeaponWheel}}) {
        const auto check = [&](std::string_view title, const std::vector<Action>& actions) {
            const auto& pages = kbm::diag::tab_keys();
            const auto page = std::find_if(pages.begin(), pages.end(), [&](const auto& p) {
                return std::string_view(p.group) == group && p.title == title;
            });
            CHECK(page != pages.end() && page->keys.size() == actions.size());
            for (std::size_t i = 0; i < actions.size(); ++i) {
                const auto& row = page->keys[i];
                CHECK(row.action == actions[i] && row.scope == scope);
                if (scope.is_layer()) CHECK(row.also == Scope{kbm::Layer::Radio});
                else if (scope == Scope{Context::Motorcycle}) CHECK(row.also == Scope{Context::Bicycle});
                else CHECK(!row.also);
            }
        };
        std::vector<Action> dpad;
        if (!scope.is_layer()) dpad = {PadUp, PadDown, PadLeft, PadRight};
        dpad.insert(dpad.end(), {HoldUp, HoldDown, HoldLeft, HoldRight});
        check("D-pad", dpad);
        check("Sticks", {LeftStickUp, LeftStickDown, LeftStickLeft, LeftStickRight,
                         RightStickUp, RightStickDown, RightStickLeft, RightStickRight});
    }
}

TEST(sensitivity_tab_a_broadcast_during_the_read_cannot_acknowledge_a_lost_undo) {
    Link l;
    l.mod = Sensitivity{1, 1};
    l.pass(200ms);
    l.open();
    l.answers = false;
    Game::slide(l.slider(0), 1.05f);
    l.pass(100ms);
    CHECK(is(*l.mod, 1.05, 1) && l.asked.size() == 1);
    Game::slide(l.slider(0), 1);
    l.takes = false;  // the first request to go back to 1.00 is lost
    const auto before = l.heard_of_it->times;
    l.r.g.during_access = [&] { l.heard_of_it = {{1, 1}, before + 1}; };  // broadcast sent before 1.05
    l.pass(100ms);
    l.r.g.during_access = {};
    CHECK(l.heard_of_it->times == before + 1 && l.asked.size() == 2 && only(l.asked.back(), 1, {}));
    CHECK(is(*l.mod, 1.05, 1));
    l.takes = true;
    l.pass(300ms);
    CHECK(l.asked.size() == 3 && only(l.asked.back(), 1, {}) && is(*l.mod, 1, 1));
    l.answers = true;
    l.say();
    l.pass(1s);
    CHECK(l.asked.size() == 3 && !l.heard("tab_refused"));
}

TEST(keys_tab_backspace_right_after_a_move_removes_the_right_key_or_none_and_never_goes_back) {
    for (const auto gap : {1ms, 20ms, 60ms, 150ms, 400ms}) {
        ConnectedTab c;
        c.interactions();
        c.type(Key::Enter);
        c.choose("Add");
        c.type(Key::F);
        CHECK(c.at() == "F");
        c.type(Key::Up, 20ms, gap);  // to E
        c.type(Key::Backspace);
        c.pass(700ms);
        CHECK(c.title() == "Interact" && c.kept.size() >= 1);
        if (gap >= 60ms) CHECK(c.screen()[0] == "F" && c.screen()[1] == "Add a key");
        else CHECK((c.screen()[0] == "F" && c.screen()[1] == "Add a key") || (c.screen()[0] == "E" && c.screen()[1] == "F"));
        c.to("Add");
        c.type(Key::Backspace);  // nothing to remove here, and no way back either
        c.pass(700ms);
        CHECK(c.title() == "Interact" && std::count(c.pressed.begin(), c.pressed.end(), 0x2000u) == 0);
    }
}
TEST(keys_tab_goes_on_after_the_mod_heard_nothing_for_a_while) {
    ConnectedTab c;
    c.interactions();
    c.type(Key::Enter);
    c.choose("Add");
    c.deaf = true;
    c.pass(1s);
    c.deaf = false;
    c.pass(300ms);
    CHECK(c.title() == "Interact" && c.at() == "Add a key" && !c.listener.tab()->waiting);
    c.type(Key::Enter);
    c.type(Key::G);
    CHECK(c.at() == "G");
}

TEST(keys_tab_wheels_edit_both_layers_without_touching_on_foot_or_driving) {
    ConnectedTab c;
    c.choose("Wheels");
    c.choose("Hold a controller button");
    CHECK(c.screen().size() == 14 && c.menu.page.lines <= 17);
    c.choose("Hold ~INPUT_SCRIPT_RS~:");
    CHECK(c.screen() == ConnectedTab::Texts{"Add a key", "Back"});
    const auto both = [&](const std::vector<kbm::Binding>& wanted) {
        const auto& config = c.kept.back();
        for (auto layer : {kbm::Layer::WeaponWheel, kbm::Layer::Radio})
            CHECK(config.keys(layer, Action::HoldR3) == wanted);
        for (auto context : {Context::Gameplay, Context::Vehicle}) CHECK(config.keys(context, Action::HoldR3).empty());
    };
    c.choose("Add");
    c.type(Key::J);
    CHECK(c.kept.size() == 1 && c.at() == "J");
    both({Key::J});
    c.type(Key::Enter);
    c.type(Key::K);
    both({Key::K});
    c.type(Key::Delete);
    c.pass(200ms);
    both({});
    c.choose("Add");
    c.type(Key::L);
    both({Key::L});
    c.choose("Reset to default");
    CHECK(c.kept.size() == 5 && c.kept.back() == kbm::default_config());
}

TEST(keys_tab_other_keys_show_their_action_and_cannot_be_edited_here) {
    ConnectedTab c;
    c.choose("Vehicles");
    c.choose("Cars and boats");
    c.choose("Combat");
    c.to("Duck:");
    CHECK(c.at() == "Duck: X (also Left Ctrl / H)");
    c.type(Key::Enter);
    CHECK(c.screen() == ConnectedTab::Texts{"X", "Left Ctrl (from Close phone)", "H (from Headlights)", "Add a key", "Back"});
    c.choose("Left Ctrl");
    CHECK(c.at() == "Change this key under the other action" && !c.listener.tab()->waiting);
    c.type(Key::Delete);
    c.pass(2600ms);
    CHECK(c.at() == "Left Ctrl (from Close phone)" && c.kept.empty() && !c.circles());
}

TEST(keys_tab_page_and_section_reset_each_need_two_presses_and_change_only_their_own_keys) {
    ConnectedTab c;
    c.web = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\njump = J\nfire = F8\n[bindings.aiming]\nzoom_in = K\n[bindings.vehicle]\nduck = H\n"})" "\n";
    c.pass(150ms);
    CHECK(c.kept.size() == 1);
    auto expected = c.kept.back();
    c.choose("On foot");
    c.choose("Movement");
    c.choose("Reset this page");
    CHECK(c.at() == "Press Enter again to reset this page" && c.kept.size() == 1);
    c.duplicate = true;
    c.lose_answers = 2;
    c.type(Key::Enter);
    c.pass(600ms);
    expected = kbm::reset_bindings(expected, Context::Gameplay, Action::Jump);
    CHECK(c.at() == "Page keys reset" && c.kept.size() == 2 && c.kept.back() == expected);
    c.to("Jump:");
    CHECK(c.at() == "Jump: Space");
    c.type(Key::Escape);
    c.choose("Reset this section");
    CHECK(c.at() == "Press Enter again to reset this section" && c.kept.size() == 2);
    c.lose_requests = 2;
    c.type(Key::Enter);
    c.pass(600ms);
    expected = kbm::reset_bindings(expected, Context::Gameplay, Action::Fire);
    // The unmarked profile also gave F8 to the parachute. It belongs to this section too.
    expected = kbm::reset_bindings(expected, Context::Parachute, Action::Fire);
    expected = kbm::reset_bindings(expected, kbm::Layer::Aim, Action::ZoomIn);
    CHECK(c.at() == "Section keys reset" && c.kept.size() == 3 && c.kept.back() == expected);
    CHECK(c.kept.back().keys(Context::Vehicle, Action::Duck) == std::vector{kbm::Binding(Key::H)});
}

TEST(keys_tab_reset_confirmation_expires_on_time_movement_and_back) {
    ConnectedTab c;
    c.choose("On foot");
    c.choose("Movement");
    for (int how = 0; how < 3; ++how) {
        c.choose("Reset this page");
        CHECK(c.at() == "Press Enter again to reset this page");
        if (how == 0) c.pass(5100ms);
        if (how == 1) { c.type(Key::Up); c.type(Key::Down); }
        if (how == 2) { c.type(Key::Escape); c.choose("Movement"); c.to("Reset this page"); }
        CHECK(c.at() == "Reset this page" && c.kept.empty());
    }
}

TEST(keys_tab_web_edit_between_the_two_reset_presses_is_preserved) {
    ConnectedTab c;
    c.choose("Vehicles");
    c.choose("Cars and boats");
    c.choose("Combat");
    c.choose("Reset this page");
    c.web = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.vehicle]\nduck = J\n"})" "\n";
    c.pass(250ms);
    c.type(Key::Enter);
    c.pass(250ms);
    CHECK(c.at() == "Keys changed. Check them and try again");
    CHECK(c.kept.size() == 1 && c.kept.back().keys(Context::Vehicle, Action::Duck) == std::vector{kbm::Binding(Key::J)});
}

TEST(sensitivity_tab_reset_requires_two_presses_and_updates_both_visible_bars) {
    ConnectedTab c;
    c.web = R"({"play":1,"id":2,"op":"sensitivity","normal":2.5,"aim":3})" "\n";
    c.pass(300ms);
    const auto check = [&](float normal, float aim) {
        for (u32 i = 0; i < 2; ++i) {
            const auto& slider = c.slider(i);
            CHECK(slider.value == (i ? aim : normal));
            CHECK(slider.from_low == slider.value - slider.low);
        }
    };
    c.choose("Reset mouse sensitivity");
    CHECK(c.at() == "Press Enter again to reset sensitivity" && c.kept.size() == 1);
    check(2.5f, 3.0f);
    c.type(Key::Enter);
    c.pass(300ms);
    CHECK(c.at() == "Normal 1.70 and Aiming 1.20 restored" && c.kept.size() == 2);
    check(1.7f, 1.2f);
    CHECK(is(c.listener.sensitivity()->is, 1.7, 1.2));
}

TEST(keys_tab_a_restarted_mod_does_not_take_a_key_for_an_old_request) {
    ConnectedTab c;
    c.interact();
    c.choose("Add");
    CHECK(c.listener.tab()->waiting);
    c.restart_mod();
    c.pass(500ms);
    CHECK(!c.listener.tab()->waiting && c.title() == "Interact" && c.at() == "Add a key");
    c.type(Key::J);
    CHECK(c.kept.empty());
    c.type(Key::Enter);
    c.type(Key::K);
    CHECK(c.kept.size() == 1 && c.at() == "K");
}

TEST(keys_tab_wheels_show_a_radio_only_binding_and_preserve_it_when_adding_another) {
    ConnectedTab c;
    c.web = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.radio]\ntap_cross = J\n"})" "\n";
    c.pass(150ms);
    c.choose("Wheels");
    c.choose("Tap a controller button");
    CHECK(c.at() == "Press ~INPUT_SCRIPT_RDOWN~: J (radio menu)");
    c.type(Key::Enter);
    CHECK(c.screen() == ConnectedTab::Texts{"J (radio menu)", "Add a key", "Reset to default", "Back"});
    c.choose("Add");
    c.type(Key::K);
    CHECK(c.kept.size() == 2 && c.at() == "K");
    CHECK(c.kept.back().keys(kbm::Layer::WeaponWheel, Action::TapCross) == std::vector{kbm::Binding(Key::K)});
    CHECK(c.kept.back().keys(kbm::Layer::Radio, Action::TapCross) == std::vector{kbm::Binding(Key::J), kbm::Binding(Key::K)});
    c.type(Key::Escape);
    CHECK(c.at() == "Press ~INPUT_SCRIPT_RDOWN~: K / J (radio menu)");
    c.choose("Reset this page");
    c.type(Key::Enter);
    c.pass(250ms);
    CHECK(c.kept.size() == 3 && c.kept.back() == kbm::default_config());
}

TEST(sensitivity_tab_moving_a_slider_cancels_the_first_reset_press) {
    ConnectedTab c;
    c.choose("Reset mouse sensitivity");
    c.to("Normal");
    Game::slide(c.slider(0), 3.0f);
    c.pass(250ms);
    CHECK(c.kept.size() == 1 && c.kept.back().mouse.sensitivity == 3.0);
    c.choose("Reset mouse sensitivity");
    CHECK(c.at() == "Press Enter again to reset sensitivity" && c.kept.size() == 1);
    CHECK(c.slider(0).value == 3.0f);
}

TEST(sensitivity_tab_reset_does_not_claim_success_without_the_mod_or_send_half_a_reset) {
    for (bool lost : {false, true}) {
        ConnectedTab c;
        c.web = R"({"play":1,"id":2,"op":"sensitivity","normal":3,"aim":2})" "\n";
        c.pass(300ms);
        CHECK(c.kept.size() == 1 && c.slider(0).value == 3.0f && c.slider(1).value == 2.0f);
        c.choose("Reset mouse sensitivity");
        if (lost) c.deaf = true;
        else c.r.g.fails_at = tab_at::box + offsetof(TabBox, value) + sizeof(float);
        c.type(Key::Enter);
        for (int i = 0; i < 65; ++i) {
            CHECK(c.at().find("restored") == std::string::npos);
            c.pass(16ms);
        }
        CHECK(c.at() == (lost ? "No answer. Try again" : "That didn't work. Nothing was changed"));
        if (lost) c.pass(5s);
        CHECK(c.kept.size() == 1 && c.slider(0).value == 3.0f && c.slider(1).value == 2.0f);
        CHECK(is(c.listener.sensitivity()->is, 3, 2));
    }
}

TEST(keys_tab_tap_hold_and_dpad_use_button_pictures_and_every_row_fits) {
    constexpr std::string_view buttons[]{
        "~INPUT_SCRIPT_RDOWN~", "~INPUT_SCRIPT_RRIGHT~", "~INPUT_SCRIPT_RLEFT~", "~INPUT_SCRIPT_RUP~",
        "~INPUT_SCRIPT_LB~", "~INPUT_SCRIPT_RB~", "~INPUT_SCRIPT_LT~", "~INPUT_SCRIPT_RT~",
        "~INPUT_SCRIPT_LS~", "~INPUT_SCRIPT_RS~", "~INPUT_SCRIPT_SELECT~", "~INPUT_FRONTEND_PAUSE~"};
    constexpr std::string_view ways[]{"~INPUT_SCRIPT_PAD_UP~", "~INPUT_SCRIPT_PAD_DOWN~", "~INPUT_SCRIPT_PAD_LEFT~", "~INPUT_SCRIPT_PAD_RIGHT~"};
    const auto defaults = kbm::default_config();
    int lists = 0;
    for (const auto& section : kbm::diag::tab_keys()) {
        const std::string_view title = section.title;
        const bool taps = title == "Tap a controller button", holds = title == "Hold a controller button", dpad = title == "D-pad";
        const bool pictures = taps || holds || dpad;
        CHECK(kbm::diag::has_pictures(section) == pictures);
        if (pictures) ++lists;
        if (taps || holds) CHECK(section.keys.size() == std::size(buttons));
        for (std::size_t i = 0; i < section.keys.size(); ++i) {
            const auto& row = section.keys[i];
            const bool hold = holds || (dpad && i + std::size(ways) >= section.keys.size());
            const auto prefix = pictures ? (hold ? "Hold " : "Press ") + std::string(dpad ? ways[i % std::size(ways)] : buttons[i]) + ": "
                                         : kbm::diag::tab_key_label(row) + ": ";
            const auto usual = kbm::diag::tab_row_words(defaults, row);
            if (!usual.starts_with(prefix)) fail_check(__FILE__, __LINE__, usual + " should start with " + prefix);
            CHECK(usual.size() <= 47);
            if (row.scope == Scope{Context::Plane} && row.action == Action::TapCross) CHECK(usual == prefix + "Space");
            else if (taps || hold) CHECK(usual == prefix + "No key");
            if (dpad && !hold && !i) CHECK(usual == "Press ~INPUT_SCRIPT_PAD_UP~: Up arrow (also N)");
            auto config = defaults;
            auto& keys = config.edit(row.scope, row.action);
            keys = {Key::J, Key::K, Key::L, Key::O};
            if (row.also) config.edit(*row.also, row.action) = keys;
            const auto short_keys = kbm::diag::tab_row_words(config, row);
            CHECK(short_keys.starts_with(prefix + "J") && short_keys.size() <= 47);
            keys = {{Key::Backspace, kbm::Trigger::Press, Key::RShift}, Key::MouseMiddle, Key::PageDown, Key::WheelDown};
            if (row.also) config.edit(*row.also, row.action) = keys;
            const auto long_keys = kbm::diag::tab_row_words(config, row);
            CHECK(long_keys.starts_with(prefix) && long_keys.size() <= 47);
            if (pictures) CHECK(long_keys == prefix + "4 keys");
        }
    }
    CHECK(lists == 15);
}

TEST(keys_tab_pictures_start_at_enter_and_end_on_timeout_another_tab_or_closing_settings) {
    enum class End { Timeout, Back, OtherTab, Close, CloseWhileOpening };
    for (const auto by : {End::Timeout, End::Back, End::OtherTab, End::Close, End::CloseWhileOpening}) {
        ConnectedTab c;
        c.choose("Wheels");
        c.to("Tap a controller button");
        CHECK(!c.tab.pictures());
        c.mute = true;  // the first request cannot have an answer yet
        c.type(Key::Enter, 16ms, 16ms);
        CHECK(c.tab.pictures() && c.title() == "Wheels");
        if (by == End::Timeout) {
            c.pass(1100ms);  // the page never arrived
            CHECK(!c.tab.pictures() && c.at() == "Tap a controller button");
            continue;
        }
        if (by != End::CloseWhileOpening) {
            c.mute = false;
            c.pass(250ms);
            CHECK(c.tab.pictures() && c.at() == "Press ~INPUT_SCRIPT_RDOWN~: No key");
        }
        if (by == End::Back) c.choose("Back");
        else if (by == End::OtherTab) c.r.g.open_page(audio_page);
        else c.menu.close();
        c.pass(40ms);
        CHECK(!c.tab.pictures());
    }
}

TEST(keys_tab_quick_back_then_another_page_ignores_the_first_reply_and_pending_picture) {
    for (bool answered : {false, true}) {
        ConnectedTab c;
        c.choose("On foot");
        c.to("Tap a controller button");
        CHECK(!c.tab.pictures());
        if (answered) c.next_picture = ConnectedTab::Hid::now + 1s;
        else c.mute = true;
        c.type(Key::Enter);
        CHECK(c.tab.pictures() && c.at() == "Tap a controller button" && c.r.tab->news()->waits == answered);
        c.type(Key::Escape);
        c.mute = false;
        c.next_picture = ConnectedTab::Hid::now;
        c.pass(50ms);
        CHECK(!c.tab.pictures() && c.at() == "On foot");
        c.choose("Vehicles");
        c.choose("Cars and boats");
        c.choose("Hold a controller button");
        CHECK(c.title() == "Cars and boats: Hold a controller button" && c.at() == "Hold ~INPUT_SCRIPT_RDOWN~: No key");
        auto late = *c.listener.tab();
        late.page = 4;
        for (std::size_t i = 0; i < late.names.size(); ++i)
            late.names[i] = kbm::diag::tab_row_words(kbm::default_config(), kbm::diag::tab_keys()[4].keys[i]);
        c.listener.take(kbm::diag::tab_state(late), ConnectedTab::Hid::now);
        c.pass(250ms);
        CHECK(c.tab.pictures() && c.at() == "Hold ~INPUT_SCRIPT_RDOWN~: No key" && c.listener.tab()->page == 12);
        c.type(Key::Enter);
        CHECK(c.title() == "Hold Cross" && c.at() == "Add a key");
        c.type(Key::Enter);
        c.type(Key::J);
        CHECK(c.kept.size() == 1 && c.kept.back().keys(Context::Vehicle, Action::HoldCross) == std::vector{kbm::Binding(Key::J)});
        CHECK(c.kept.back().keys(Context::Gameplay, Action::TapCross).empty());
    }
}

TEST(keys_tab_a_lost_page_times_out_and_only_a_new_press_opens_it) {
    ConnectedTab c;
    c.choose("Wheels");
    c.mute = true;
    c.choose("Radio menu");
    c.pass(1100ms);
    CHECK(c.title() == "Wheels" && c.at() == "Radio menu");
    c.mute = false;
    c.pass(650ms);
    CHECK(c.title() == "Wheels" && c.at() == "Radio menu" && c.kept.empty());
    c.lose_requests = 2;
    c.type(Key::Enter);
    c.pass(450ms);
    CHECK(c.title() == "Wheels: Radio menu" && c.listener.tab()->page == 30);
}

TEST(sensitivity_tab_moving_a_slider_while_waiting_for_reset_does_not_claim_success) {
    ConnectedTab c;
    c.choose("Reset mouse sensitivity");
    c.deaf = true;
    c.type(Key::Enter);
    c.to("Normal");
    Game::slide(c.slider(0), 3.0f);
    c.pass(200ms);
    c.deaf = false;
    c.pass(500ms);
    CHECK(c.screen().at(2) == "Reset mouse sensitivity");
    CHECK(c.slider(0).value == 3.0f && is(c.listener.sensitivity()->is, 3.0, 1.2));
}

TEST(keys_tab_web_changes_before_a_page_reply_or_picture_and_while_shown_use_the_current_keys) {
    for (bool action : {false, true}) for (auto stage : {Editing::Asked, Editing::Opening, Editing::Shown}) {
        ConnectedTab c;
        c.choose("On foot");
        c.to("Tap a controller button");
        if (action) c.type(Key::Enter);
        if (stage == Editing::Asked) c.mute = true;
        if (stage == Editing::Opening) c.next_picture = ConnectedTab::Hid::now + 1s;
        c.type(Key::Enter);
        CHECK(c.r.tab->news()->waits == (stage == Editing::Opening));
        const auto before = c.screen();
        c.web = R"({"play":1,"id":2,"op":"keys","text":"version = 2\n[bindings.gameplay]\ntap_cross = J\n"})" "\n";
        c.pass(120ms);
        CHECK(c.kept.size() == 1);
        if (stage != Editing::Shown) CHECK(c.screen() == before);
        c.mute = false;
        c.next_picture = ConnectedTab::Hid::now;
        c.pass(500ms);
        if (action) {
            CHECK(c.title() == "Tap Cross" && c.screen() == ConnectedTab::Texts{"J", "Add a key", "Reset to default", "Back"});
            c.type(Key::Escape);
        }
        CHECK(c.title() == "On foot: Tap a controller button" && c.at() == "Press ~INPUT_SCRIPT_RDOWN~: J");
    }
}
