// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// This runs inside the game, when it opens its Settings. Built by tools/tab_agent.sh into plain code for one fixed
// place, so it reaches the game's functions and our data directly: tools/tab_agent.ld says where they are.
// No data of its own, no library.
//
// The game comes here by a jump in five of its functions. Each time the instruction the jump stands
// for is carried out here, and then the game goes on behind it. Other mods change other places of the same functions.
#include "kbm/gfx/tab_agent.hpp"
using namespace kbm::gfx;
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

#pragma GCC visibility push(hidden)
extern "C" {
extern TabBox kbm_tab_box;
void* kbm_game_new(u64 size);
void kbm_game_make_tab(void* tab);
void kbm_game_add_tab(void* list, void* tab);
void kbm_game_more_groups(void* groups, u32 room);
void kbm_game_more_rows(void* group, u32 room);
void kbm_game_new_lines(u64 page, u32 lines);  // loads as many as it keeps at once, 17
void kbm_game_to_line(u64 page);
extern const u64 kbm_game_tab_table[], kbm_game_tab_second[], kbm_game_menu_table[];

void kbm_tab_list(void* list);
void kbm_tab_rows(u8* builder, u32 page);
void kbm_game_tell(u64 manager, const void* field, const u32* what, u32 more);
extern const u64 kbm_game_ui_manager;
void kbm_tab_slid(SettingsSlider* row);
bool kbm_tab_there(SettingsRow* row);
void kbm_tab_menu_pictures(u8* menu);
void kbm_tab_menu_closes(u8* menu);
u32 kbm_tab_scheme(u64 page, u64 place, SchemeUse* list);
void kbm_game_fill_scheme(u64 page);
bool kbm_tab_way_out(u64, u32 number);
}
#pragma GCC visibility pop

// 1. The list of tabs is complete (the list in r13). Only rax is needed by what follows.
// 2. The rows of a page are there, and are about to be sorted (its builder in r12, its number in r15d).
// 3. A text is looked up: its number in esi; rdi, edx and rcx are still needed. Many threads, very often.
// 4. A number is looked up among the ways out of a screen (rdi, esi): of a button, or of Circle. Begins with its first instructions.
// 5. The texts for a button on the page "Control Scheme" are together, and are about to be copied to their place (rbx): the page is
//    in the rbx of the caller, the list at rbp - 0x60 (its size, how many there are, then they), their number in r15 as well.
__asm__(".pushsection .text.entry,\"ax\",@progbits\n"
        ".globl kbm_tab_entry\nkbm_tab_entry:\n"
        "\tmovq %r13, %rdi\n\tcall kbm_tab_list\n"
        "\tleaq kbm_game_after_tabs(%rip), %rax\n\tjmp kbm_game_tabs_go_on\n\t.balign 32, 0xcc\n"
        "\tmovq %r12, %rdi\n\tmovl %r15d, %esi\n\tcall kbm_tab_rows\n"
        "\tmovq 0x220(%r12), %rdi\n\tmovl 0x21c(%r12), %edx\n\tmovq %rdx, %rsi\n\tshlq $5, %rsi\n\taddq %rdi, %rsi\n\tjmp kbm_game_rows_go_on\n\t.balign 16, 0xcc\n"
        "\tmovq %rcx, %r15\n\tmovq %rdi, %r14\n"
        "\tleal -0x4b4d5400(%rsi), %eax\n\tcmpl $152, %eax\n\tjae kbm_tab_caption\n"
        "\tshll $4, %eax\n\tleaq kbm_tab_box+3096(%rip), %r11\n\taddq %r11, %rax\n\tcmpq $0, 8(%rax)\n\tje 1f\n"
        "\tlock incl kbm_tab_box+36(%rip)\n\tjmp kbm_game_text_found\n"
        "1:\tjmp kbm_game_text_go_on\n\t.balign 16, 0xcc\n"
        "\tjmp kbm_tab_slid\n\t.balign 16, 0xcc\n"
        "\tsubq $0x60, %rdi\n\tjmp kbm_tab_slid\n\t.balign 16, 0xcc\n"
        "\tjmp kbm_tab_there\n\t.balign 16, 0xcc\n\tjmp kbm_tab_menu_pictures\n\t.balign 16, 0xcc\n\tjmp kbm_tab_menu_closes\n\t.balign 16, 0xcc\n"
        "\tpushq %rdi\n\tpushq %rsi\n\tpushq %rsi\n\tcall kbm_tab_way_out\n\tpopq %rsi\n\tpopq %rsi\n\tpopq %rdi\n"
        "\ttestb %al, %al\n\tje 1f\n\tret\n"
        "1:\tpushq %rbp\n\tmovq %rsp, %rbp\n\tpushq %r14\n\tjmp kbm_game_way_out_go_on\n\t.balign 16, 0xcc\n"
        "\tmovq -0x28(%rbp), %rdi\n\tmovq %rbx, %rsi\n\tleaq -0x5c(%rbp), %rdx\n\tcall kbm_tab_scheme\n\tmovl %eax, %r15d\n"
        "\tleaq -0x58(%rbp), %rsi\n\tmovq %r15, %rdx\n\tshlq $3, %rdx\n\tjmp kbm_game_scheme_go_on\n\t.balign 16, 0xcc\n"
        "kbm_tab_caption:\n\tleal -0x4b4d5800(%rsi), %eax\n\tcmpl $256, %eax\n\tjae 1f\n"
        "\tmovq kbm_tab_box+56(%rip), %r11\n\ttestq %r11, %r11\n\tje 1f\n"
        "\tshll $4, %eax\n\tleaq 0x3600(%r11,%rax), %rax\n\tcmpq $0, 8(%rax)\n\tje 1f\n\tjmp kbm_game_text_found\n"
        "1:\tjmp kbm_game_text_go_on\n.popsection");
static_assert(TabBox::first_caption == 0x4b4d5800 && 2 * SchemeArea::most_texts == 256 && offsetof(TabBox, place) == 56 && sizeof(TabRowInGame) * TabBox::most_rows == 0x3600 && offsetof(SchemeArea, text) == 0);
static_assert(TabBox::first_text == 0x4b4d5400 && TabBox::most_texts == 152 && offsetof(TabBox, texts_read) == 36 && sizeof(GameText) == 16 && offsetof(TabBox, text) == 3096);

namespace {
struct Groups { u32 room, count; struct Group* all; };
struct Group { u32 room, count; SettingsRow** rows; u32 title, order; u8 visible, unused[7]; };
static_assert(sizeof(Group) == 32);
struct Tab {
    u64 table, u8_, second, u18;
    u32 u20; u8 u24, u25[3];
    u32 page, link, title, layout;
    u8 chosen, u39[7];
};
static_assert(sizeof(Tab) == 0x40 && offsetof(Tab, page) == 0x28 && offsetof(Tab, layout) == 0x34 && offsetof(Tab, chosen) == 0x38);
void count(u32& n) { __atomic_fetch_add(&n, 1, __ATOMIC_RELAXED); }
// 8 bytes at a time, and so that the compiler makes no call of a library out of it
void copy(void* to, const void* from, u64 size) {
    for (u64 i = 0; i < size / 8; ++i) static_cast<volatile u64*>(to)[i] = from ? static_cast<const u64*>(from)[i] : 0;
}
constexpr u64 place_size = sizeof(TabRowInGame) * TabBox::most_rows + sizeof(SchemeArea);
static_assert(place_size % 8 == 0);
TabRowInGame* places() { return reinterpret_cast<TabRowInGame*>(kbm_tab_box.place); }
template <class T> T& in(u64 at) { return *reinterpret_cast<T*>(at); }
u8 hidden(u64 n) { return kbm_tab_box.more[n].view == kbm_tab_box.view ? 0 : 2; }
// Where the open Settings keep things, from its start.
constexpr u64 tabs_in_menu = 0xEA0, page_in_menu = 0xFD0, page_number = 0x22C, page_anew = 0x230, page_first = 0x238, page_lines = 0x128, selected = 0x1B40, rows_anew = 0x1B5C;
constexpr u64 state = 0x22, scheme_in_menu = 0x1518, scheme_number = 0x438, situation_number = 0x43C;
bool open_at_ours() { const auto menu = kbm_tab_box.menu; return menu && in<u8>(menu + state) == 2 && in<u32>(menu + page_in_menu + page_number) == TabBox::page; }
}  // namespace

void kbm_tab_list(void* list) {
    auto& box = kbm_tab_box;
    if (box.magic != TabBox::expected_magic || !__atomic_load_n(&box.on, __ATOMIC_ACQUIRE)) return;
    if (!box.place) {  // once in each run of the game; Settings opens on one thread
        auto* const place = kbm_game_new(place_size);
        if (!place) return count(box.refused);
        copy(place, nullptr, place_size);
        __atomic_store_n(&box.place, reinterpret_cast<u64>(place), __ATOMIC_RELEASE);
    }
    auto* const tab = static_cast<Tab*>(kbm_game_new(sizeof(Tab)));
    if (!tab) return count(box.refused);
    copy(tab, nullptr, sizeof(Tab));
    kbm_game_make_tab(tab);
    tab->u18 = 0;
    tab->u20 = 0;
    tab->u24 = 0;
    tab->table = reinterpret_cast<u64>(kbm_game_tab_table);
    tab->second = reinterpret_cast<u64>(kbm_game_tab_second);
    tab->page = TabBox::page;
    tab->link = TabBox::link;
    tab->title = box.title;
    tab->layout = 0xE4DF46D5;  // a plain list, as Audio and most others
    tab->chosen = 0;
    kbm_game_add_tab(list, tab);
    box.view = 0;
    // Two functions of the menu lead to us from here on, and we ask the game's own.
    // Only if the table is the game's: another mod may have put its own there.
    box.menu = reinterpret_cast<u64>(list) - tabs_in_menu;
    const auto ours = reinterpret_cast<u64>(box.menu_table + 2);
    if (in<u64>(box.menu) == reinterpret_cast<u64>(kbm_game_menu_table)) in<u64>(box.menu) = ours;
    box.menu_taken = in<u64>(box.menu) == ours;
    count(box.tabs_made);
}

void kbm_tab_rows(u8* builder, u32 page) {
    auto& box = kbm_tab_box;
    if (box.magic != TabBox::expected_magic) return;
    box.view = 0;  // whoever comes back begins at the list
    box.new_lines = 0;
    __atomic_store_n(&box.go, 0, __ATOMIC_RELAXED);  // the rows are made of what is wanted now
    if (page != TabBox::page) return count(box.other_pages);
    if (!box.place) return count(box.refused);
    auto& groups = *reinterpret_cast<Groups*>(builder + 0x218);
    for (u32 g = 0; g < box.groups && g < TabBox::most_groups; ++g) {
        const auto from = box.group[g];
        if (!from.count || from.first >= TabBox::most_rows || from.count > TabBox::most_rows - from.first) { count(box.refused); continue; }
        if (groups.count == groups.room) kbm_game_more_groups(&groups, groups.count + (groups.count < 3 ? 1 : groups.count / 2));
        if (!groups.all || groups.count >= groups.room) return count(box.refused);
        auto& group = groups.all[groups.count];
        copy(&group, nullptr, sizeof group);
        group.title = from.title;
        group.order = ~u32{0} - g;  // the highest comes first
        kbm_game_more_rows(&group, from.count < 8 ? 8 : from.count);
        if (!group.rows || group.room < from.count) return count(box.refused);
        ++groups.count;
        for (u32 i = 0; i < from.count; ++i) {
            const auto n = from.first + i;
            const auto& wanted = box.wanted[n];
            auto& row = places()[n];
            box.more[n].view = wanted.view;
            copy(&row, nullptr, sizeof row);
            row.one.second = reinterpret_cast<u64>(box.second + 2);
            row.one.third = reinterpret_cast<u64>(box.third + 2);
            row.one.label = __atomic_load_n(&wanted.label, __ATOMIC_ACQUIRE);
            row.one.about = wanted.about;
            row.one.enabled = 1;
            row.one.disabled = hidden(n);
            if (wanted.kind == TabBox::Slider) {
                const auto& limits = box.limits[wanted.slider % TabBox::most_sliders];
                auto& s = row.slider;
                s.main = reinterpret_cast<u64>(box.slider + 2);
                s.listener = reinterpret_cast<u64>(box.slider_listener + 2);
                s.widget = TabBox::slider_widget;
                s.property = 1;
                s.list = 0x0D2A5170;  // none
                s.low = limits.low;
                s.high = limits.high;
                s.step = limits.step;
                s.range = s.high - s.low;
                s.value = __builtin_bit_cast(float, __atomic_load_n(&box.value[n], __ATOMIC_ACQUIRE));
                s.from_low = s.value - s.low;
            } else {
                row.one.main = reinterpret_cast<u64>(box.button + 2);
                row.one.widget = TabBox::button_widget;
                row.one.number = TabBox::first_button + n;
            }
            row.one.order = from.count - i;
            group.rows[group.count++] = &row.one;
        }
    }
    count(box.pages_made);
}

namespace {
// Which row of ours it is; most_rows: none.
u64 number_of(const void* row) {
    const auto far = reinterpret_cast<u64>(row) - kbm_tab_box.place;
    return far < sizeof(TabRowInGame) * TabBox::most_rows && far % sizeof(TabRowInGame) == 0 ? far / sizeof(TabRowInGame) : u64{TabBox::most_rows};
}
void tell(const void* field) {
    const u32 what = 0x18872D8F;
    if (kbm_game_ui_manager) kbm_game_tell(kbm_game_ui_manager, field, &what, 0);
}
// Other rows of the same page. The game does it itself with the next picture; we only leave it the marks it uses for
// that, and say which row is selected then.
void show(u32 view, u32 row) {
    auto& box = kbm_tab_box;
    if (!box.place || !open_at_ours()) return;
    u32 select = 0;
    for (u32 i = 0; i < row; ++i) select += box.more[i].view == view;
    __atomic_store_n(&box.view, view, __ATOMIC_RELEASE);
    for (u32 i = 0; i < box.rows && i < TabBox::most_rows; ++i) places()[i].one.disabled = hidden(i);
    in<u32>(box.menu + page_in_menu + page_first) = select;
    in<u8>(box.menu + page_in_menu + page_anew) = 1;
    in<u8>(box.menu + rows_anew) = 1;
    in<u32>(box.menu + selected) = select;
    box.new_lines = box.menu_taken;  // else nobody would come to do it
}
// To the row this page was opened from.
void back() {
    const u32 n = kbm_tab_box.more[kbm_tab_box.view].from;
    show(kbm_tab_box.more[n].view, n);
}
// The player pressed a button of ours. Where it leads is known here, or else the program outside sees to it.
void chosen(u32 n) {
    auto& box = kbm_tab_box;
    const auto opens = box.more[n].opens;
    if (opens == TabBox::goes_back) back();
    else if (opens != TabBox::stays) {
        box.more[opens].from = static_cast<u8>(n);
        show(opens, 0);
    }
    __atomic_store_n(&box.pressed, ((box.pressed >> 8) + 1) << 8 | n, __ATOMIC_RELEASE);
}
// What the program outside has got ready.
void take() {
    auto& box = kbm_tab_box;
    if (!box.place || !open_at_ours()) return;
    const u32 go = __atomic_exchange_n(&box.go, 0, __ATOMIC_ACQ_REL), row = go >> 24;
    if (!go) return;
    for (u32 i = 0; i < box.rows && i < TabBox::most_rows; ++i) {
        auto& label = places()[i].one.label;
        const auto now = __atomic_load_n(&box.wanted[i].label, __ATOMIC_ACQUIRE);
        if (label == now) continue;
        label = now;
        if (!hidden(i)) tell(&label);
    }
    if ((go & TabBox::Go::rows) != TabBox::Go::rows || static_cast<u8>(go >> 8) != box.view || row >= box.rows) return;
    for (u32 i = 0; i < box.rows && i < TabBox::most_rows; ++i) box.more[i].view = box.wanted[i].view;
    show(static_cast<u8>(go >> 16), row);
}
}  // namespace

// The game has moved the value. The bar goes by another number, which the game's own rows set and announce themselves.
void kbm_tab_slid(SettingsSlider* row) {
    const auto n = number_of(row);
    if (n >= TabBox::most_rows) return;
    const float value = row->value, from_low = value - row->low;
    if (__builtin_bit_cast(u32, from_low) != __builtin_bit_cast(u32, row->from_low)) {
        row->from_low = from_low;  // before it is announced, as that may lead back to here
        tell(&row->from_low);
    }
    if (__atomic_exchange_n(&kbm_tab_box.value[n], __builtin_bit_cast(u32, value), __ATOMIC_ACQ_REL) != __builtin_bit_cast(u32, value)) count(kbm_tab_box.changes);
}
// The game asks each row whether it is there, and goes by what it finds in it.
bool kbm_tab_there(SettingsRow* row) {
    const auto n = number_of(row);
    if (n < TabBox::most_rows) row->disabled = hidden(n);
    return row->disabled != 2;
}
// Called for each picture. The game has just made the lines of other rows, but it still has only as many of them loaded
// as the page before had. So the same follows as when it opens another tab: a new list, the selected row, its line.
void kbm_tab_menu_pictures(u8* menu) {
    auto& box = kbm_tab_box;
    const auto at = reinterpret_cast<u64>(menu);
    if (at == box.menu) {
        take();  // first, so that other rows are there with this very picture
        if (box.scheme_anew && in<u8>(at + state) == 2 && in<u32>(at + page_in_menu + page_number) == TabBox::scheme_page) {
            __atomic_store_n(&box.scheme_anew, 0, __ATOMIC_RELEASE);
            kbm_game_fill_scheme(at + scheme_in_menu);
        }
    }
    reinterpret_cast<void (*)(u8*)>(box.menu_pictures)(menu);
    if (!box.new_lines || at != box.menu || in<u8>(at + rows_anew)) return;
    if (!open_at_ours()) return;
    const auto page = at + page_in_menu;
    kbm_game_new_lines(page, in<u32>(page + page_lines));
    // The game hears only of a change
    auto& now = in<u32>(at + selected);
    const auto select = now;
    now = select ? select - 1 : 1;
    tell(&now);
    now = select;
    tell(&now);
    kbm_game_to_line(page);
    __atomic_store_n(&box.new_lines, 0, __ATOMIC_RELEASE);
}
// Before anything of it is on the screen. `list` has room for five, and one of our lists never has more. Back: how many there are now.
u32 kbm_tab_scheme(u64 page, u64 place, SchemeUse* list) {
    auto& box = kbm_tab_box;
    const u32 half = __atomic_load_n(&box.scheme, __ATOMIC_ACQUIRE) - 1, n = static_cast<u32>(place - page) / 0x3C, game = list->count;
    if (!box.place || n >= SchemeArea::places) return game;
    auto& area = *reinterpret_cast<SchemeArea*>(places() + TabBox::most_rows);
    const u32 scheme = in<u32>(page + scheme_number), situation = in<u32>(page + situation_number);
    area.scheme = scheme;
    area.situation = situation;
    area.game[n][0] = game;
    area.game[n][1] = list->text[0].number;
    count(area.fills);
    if (half > 1 || scheme != box.scheme_is || situation >= SchemeArea::situations) return game;
    const auto& ours = area.use[half][situation][n];
    const u32 many = ours.count;
    if (!many || many > SchemeUse::most) return game;
    copy(list->text, ours.text, sizeof ours.text);
    return many;
}
// It is closed: whatever is looked up from now on is not for our page.
void kbm_tab_menu_closes(u8* menu) {
    if (reinterpret_cast<u64>(menu) == kbm_tab_box.menu) {
        kbm_tab_box.new_lines = 0;
        __atomic_store_n(&kbm_tab_box.view, 0, __ATOMIC_RELEASE);
    }
    reinterpret_cast<void (*)(u8*)>(kbm_tab_box.menu_closes)(menu);
}
// A button sends its number to the screen it is on, which looks for a way out by that number. The game has none for ours,
// so they end here. Below the list the way back is taken before the game leaves. True: the game need not look.
bool kbm_tab_way_out(u64, u32 number) {
    auto& box = kbm_tab_box;
    if (const auto n = number - TabBox::first_button; n < TabBox::most_rows) {
        // It may come late, when other rows are shown already.
        if (n < box.rows && box.wanted[n].kind == TabBox::Button && !hidden(n) && open_at_ours()) chosen(n);
        return true;
    }
    if (number != TabBox::circle || !box.view || !open_at_ours()) return false;
    back();
    return true;
}
