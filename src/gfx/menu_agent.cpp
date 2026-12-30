// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// This runs inside the game, when it prepares a menu. Built by tools/build_prompt_keys.sh into plain
// code: no data of its own, no library, no other function. Tests include this file.
//
// The game comes here from two places. A menu is updated in this order: it is opened for work
// (kbm_menu_agent), the game's orders are carried out and it is moved on (kbm_menu_advance), and then its
// picture is handed over. Icons are made in the middle, so only the second place sees them in time.
#include "kbm/gfx/menu_agent.hpp"

#ifndef KBM_AGENT_BOX
// The two ways in, at fixed places. At the second the game has the menu in rbx; the function it calls takes three
// numbers and a float, so the fourth is free to hand it on.
__asm__(".pushsection .text.entry,\"ax\",@progbits\n"
        ".globl kbm_menu_entry\nkbm_menu_entry:\n\tjmp kbm_menu_agent\n\t.balign 32, 0xcc\n"
        "\tmovq %rbx, %rcx\n\tjmp kbm_menu_advance\n\t.balign 16, 0xcc\n.popsection");
static_assert(kbm::gfx::AgentBox::second_entry == 32);
static __attribute__((noinline)) kbm::gfx::AgentBox* agent_box() {  // once, as the address is written into it
    std::uint64_t at;
    __asm__("movabsq $0x4b424d5f424f5821, %0" : "=r"(at));  // replaced by the address when it is put in place
    return reinterpret_cast<kbm::gfx::AgentBox*>(at);
}
#define KBM_AGENT_BOX agent_box()
#endif

namespace kbm::gfx { namespace {
using u64 = std::uint64_t;
using i64 = std::int64_t;
consteval u64 eight(const char* s) {
    u64 v = 0;
    for (int i = 0; i < 8 && s[i]; ++i) v |= static_cast<u64>(static_cast<unsigned char>(s[i])) << (8 * i);
    return v;
}
inline u64 clock_now() {
    std::uint32_t low, high;
    __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
    return static_cast<u64>(high) << 32 | low;
}
inline void clear(MenuValue* v) { v->link[0] = v->link[1] = ~u64{0}; v->owner = 0; v->type = v->pad = 0; v->value = v->extra = 0; }
inline bool holds(const MenuValue* v) { return (v->type & MenuValue::managed) && v->value; }

using Member = bool (*)(u64, u64, u64, u64, u64, u64);
using Method = bool (*)(u64, u64, u64, u64, u64, u64, u64);

struct Watcher {
    AgentBox* box;
    u64 movie;
    const AgentWords* words() const { return reinterpret_cast<const AgentWords*>(box->words); }
    __attribute__((noinline)) void member(u64 on, const char* name, MenuValue* out) const { reinterpret_cast<Member>(box->functions[MenuCall::Get])(movie, on, reinterpret_cast<u64>(name), reinterpret_cast<u64>(out), 0, 0); }
    __attribute__((noinline)) void method(u64 on, const char* name, const MenuValue* args, u64 count, MenuValue* out) const {
        reinterpret_cast<Method>(box->functions[MenuCall::Call])(movie, on, reinterpret_cast<u64>(out), reinterpret_cast<u64>(name), reinterpret_cast<u64>(args), count, 0);
    }
    MenuValue* scratch() const { auto* v = reinterpret_cast<MenuValue*>(box->scratch); if (v) clear(v); return v; }  // null: none left
    // -1: no number. An answer the movie holds must stay where it is, so another place is used from then on.
    i64 number(const MenuValue* v) const {
        if (v->type & MenuValue::managed) {
            if (box->scratch_left) { --box->scratch_left; box->scratch += sizeof(MenuValue); }
            else box->scratch = box->text_form = 0;  // the watching ends, this pass included
            return -1;
        }
        switch (v->type) {
        case MenuValue::boolean: return static_cast<i64>(v->value & 0xff);
        case MenuValue::integer: case MenuValue::whole: return static_cast<std::int32_t>(v->value);
        case MenuValue::number: { double d; __builtin_memcpy(&d, &v->value, 8); return static_cast<i64>(d); }
        default: return -1;
        }
    }
    i64 ask(u64 on, const char* name) const { auto* v = scratch(); if (!v) return -1; member(on, name, v); return number(v); }
    i64 ask(u64 on, const char* name, const MenuValue* arg) const { auto* v = scratch(); if (!v) return -1; method(on, name, arg, 1, v); return number(v); }

    // The number in "Main_Button_33]", from the "Main_But".
    static std::uint32_t button_number(const char* s) {
        std::uint32_t rest = 0;
        for (int i = 0; i < 4; ++i) { if (!s[8 + i]) return WatchNode::no_number; rest |= static_cast<std::uint32_t>(static_cast<unsigned char>(s[8 + i])) << (8 * i); }
        if (rest != static_cast<std::uint32_t>(eight("ton_"))) return WatchNode::no_number;
        std::uint32_t n = 0, digits = 0;
        for (s += 12; *s >= '0' && *s <= '9' && digits < 4; ++s, ++digits) n = n * 10 + static_cast<std::uint32_t>(*s - '0');
        return digits && digits < 4 && (!*s || *s == ']') ? n : WatchNode::no_number;
    }
    std::uint32_t kind(const MenuValue& text) const {  // of "[object Shape]". For an icon with its number
        if ((text.type & 0x3f) != MenuValue::text || !text.value) return 0;
        const char* s = box->text_form == 2 ? *reinterpret_cast<const char* const*>(text.value) : reinterpret_cast<const char*>(text.value);
        if (!s) return 0;
        for (int i = 0; i < 8; ++i, ++s) if (!*s) return 0;
        u64 v = 0;
        int n = 0;
        for (; n < 8 && s[n]; ++n) v |= static_cast<u64>(static_cast<unsigned char>(s[n])) << (8 * n);
        if (n < 8) return v == eight("Shape]") || v == eight("Bitmap]") || v == eight("Video]") ? WatchNode::Leaf : 0u;
        u64 last = v;  // "package::Main_Button_33" too
        for (int i = 8; ; ++i) {
            if (last == eight("Main_But")) return WatchNode::Button | button_number(s + i - 8) << WatchNode::number_shift;
            if (i == 80 || !s[i - 1] || !s[i]) break;
            last = last >> 8 | static_cast<u64>(static_cast<unsigned char>(s[i])) << 56;
        }
        if (v == eight("TextField") || v == eight("MorphShape") || v == eight("StaticText")) return WatchNode::Leaf;
        return 0;
    }
    WatchNode* node(std::uint32_t i) const { return &reinterpret_cast<WatchNode*>(box->nodes)[i]; }
    // The menu lets go of what a value holds when it writes a number into it.
    bool release(MenuValue* v, u64 on) const {
        if (!(v->type & MenuValue::managed)) return true;
        if (!box->may_release || !on) return false;
        member(on, words()->children, v);
        if (v->type & MenuValue::managed) { ++box->still_held; return false; }
        return true;
    }
    // Free from the next pass on: others may still name it as their parent in this one.
    void give_back(std::uint32_t i, u64 on) const {
        auto* const n = node(i);
        if (!release(&n->text, on) || !release(&n->self, on)) return;  // one that is held is lost, no more
        n->next = box->freed;
        box->freed = i;
    }
    void free_the_freed() const {
        while (const auto i = box->freed) { box->freed = node(i)->next; node(i)->next = box->free_head; box->free_head = i; }
    }
    std::uint32_t new_node() const {  // 0: none
        if (const auto i = box->free_head) { box->free_head = node(i)->next; ++box->reused; return i; }
        return box->used < box->capacity ? box->used++ : 0;
    }
    void show(const MenuValue* v, bool yes) const {
        MenuValue is;
        clear(&is);
        is.type = MenuValue::boolean;
        is.value = yes;
        reinterpret_cast<Member>(box->functions[MenuCall::Set])(movie, v->value, reinterpret_cast<u64>(words()->visible), reinterpret_cast<u64>(&is), 0, 0);
    }
    // n / 16, without a constant in floating point, which would be data.
    static void sixteenth(MenuValue* v, i64 n) {
        clear(v);
        v->type = MenuValue::number;
        double d;
        __asm__("cvtsi2sdq %1, %0" : "=x"(d) : "r"(n));
        __builtin_memcpy(&v->value, &d, 8);
        if (n) v->value -= u64{4} << 52;
    }
    // False: the table is not as it should be.
    bool draw(const MenuValue* graphics, const Recipe& r) const {
        const auto* const s = reinterpret_cast<const std::int32_t*>(r.shape);
        MenuValue args[2];
        std::uint32_t i = 0;
        while (i + 2 <= r.size) {
            sixteenth(&args[0], static_cast<i64>(s[i]) * 16);
            sixteenth(&args[1], 16);
            method(graphics->value, words()->begin_fill, args, 2, nullptr);
            const auto lines = s[i + 1];
            i += 2;
            for (std::int32_t l = 0; l < lines; ++l) {
                if (i >= r.size) return false;
                const auto points = static_cast<std::uint32_t>(s[i++]);
                if (!points || points > (r.size - i) / 2) return false;
                for (std::uint32_t k = 0; k <= points; ++k) {
                    const auto at = i + (k == points ? 0 : k) * 2;
                    sixteenth(&args[0], s[at]);
                    sixteenth(&args[1], s[at + 1]);
                    method(graphics->value, k ? words()->line_to : words()->move_to, args, 2, nullptr);
                }
                i += points * 2;
            }
            method(graphics->value, words()->end_fill, nullptr, 0, nullptr);
        }
        return i && i == r.size;
    }
    static MenuValue* value(u64 at) { return reinterpret_cast<MenuValue*>(at); }
    // Holds everything the icon has now, except our key, and hides what is visible.
    // False: our key is not in it or something could not be held; then nothing more is hidden.
    bool cover_own(u64 icon, Cover* c, u64 on) const {
        const auto key = value(c->shape)->value;
        for (std::uint32_t k = 0; k < Cover::most; ++k) {
            auto* const own = value(c->own[k]);
            if (!holds(own) || ask(icon, words()->contains, own) != 0) continue;
            if (c->hid & 1u << k) show(own, true);  // no longer in it: leave it as the game had it
            c->hid &= ~(1u << k);
            release(own, on);
        }
        const auto count = ask(icon, words()->children);
        bool all = count >= 0, there = false;
        std::uint32_t free = 0;
        for (i64 i = 0; i < count; ++i) {
            while (free < Cover::most && (value(c->own[free])->type & MenuValue::managed)) ++free;
            if (free == Cover::most) { all = false; break; }
            auto* const own = value(c->own[free]);
            MenuValue which;
            sixteenth(&which, i * 16);
            clear(own);
            method(icon, words()->child_at, &which, 1, own);
            if (!holds(own)) { all = false; continue; }
            bool known = own->value == key;
            there = there || known;
            for (std::uint32_t k = 0; k < Cover::most && !known; ++k) known = k != free && holds(value(c->own[k])) && value(c->own[k])->value == own->value;
            if (known) release(own, on);
        }
        if (!all || !there) return false;
        for (std::uint32_t k = 0; k < Cover::most; ++k) {
            const auto* const own = value(c->own[k]);
            if (!holds(own) || own->value == key || ask(own->value, words()->visible) == 0) continue;
            show(own, false);
            c->hid |= 1u << k;
        }
        return true;
    }
    // The key to the front, and everything else hidden. If that is not possible, the icon goes back to the game's pictures for good.
    bool cover_again(WatchNode* n, Cover* c, u64 on) const {
        method(n->self.value, words()->add_child, value(c->shape), 1, nullptr);  // also when it is there already
        const bool ok = cover_own(n->self.value, c, on);
        c->children = static_cast<std::int32_t>(ask(n->self.value, words()->children));
        if (!ok) give_up(n, c);
        return ok;
    }
    void give_up(WatchNode* n, Cover* c) const {
        uncover(c);
        show(value(c->shape), false);
        c->drawn = 0;
        n->flags |= WatchNode::Refused;
        ++box->refused;
    }
    void uncover(Cover* c) const {  // only what was hidden for the key
        for (std::uint32_t k = 0; k < Cover::most; ++k) if ((c->hid & 1u << k) && holds(value(c->own[k]))) show(value(c->own[k]), true);
        c->hid = 0;
    }
    void end_cover(Cover* c, u64 on) const {
        uncover(c);
        if (holds(value(c->graphics))) method(value(c->graphics)->value, words()->clear, nullptr, 0, nullptr);
        if (holds(value(c->shape))) show(value(c->shape), false);
        for (const auto at : c->own) release(value(at), on);
        release(value(c->graphics), on);
        release(value(c->shape), on);
        __atomic_store_n(&c->state, static_cast<std::uint32_t>(Cover::Over), __ATOMIC_RELEASE);
    }
    // The game may take an icon away and bring the same one back, with our key still in it.
    void find_cover(std::uint32_t i, WatchNode* n) const {
        auto* const covers = reinterpret_cast<Cover*>(box->covers);
        for (std::uint32_t k = 0; k < box->cover_count; ++k) {
            auto& c = covers[k];
            if (c.state != Cover::Used || c.object != n->self.value || c.menu != n->menu || !(node(c.node)->flags & WatchNode::Gone) || !holds(value(c.shape))) continue;
            node(c.node)->cover = 0;
            c.node = i;
            n->cover = reinterpret_cast<u64>(&c);
            return;
        }
    }
    // After all icons were looked at, so one that has come back keeps its key.
    void take_off(const WatchedMenu* menu, u64 on) const {
        for (auto& at : box->take_off) {
            auto* const c = reinterpret_cast<Cover*>(__atomic_load_n(&at, __ATOMIC_ACQUIRE));
            if (!c || c->menu != menu->first) continue;
            if (c->state == Cover::Used && (node(c->node)->flags & WatchNode::Gone)) {
                node(c->node)->cover = 0;
                end_cover(c, on);
            }
            __atomic_store_n(&at, u64{0}, __ATOMIC_RELEASE);
        }
    }
    void put_on(std::uint32_t i, WatchNode* n, const Recipe& r, u64 on) const {
        if (box->ready_taken == __atomic_load_n(&box->ready_given, __ATOMIC_ACQUIRE)) return;  // with a later pass
        if (box->this_pass >= AgentBox::most_dressed) { box->more = 1; return; }
        const auto before = ask(n->self.value, words()->children);
        if (before < 0 || before > static_cast<i64>(Cover::most)) { n->flags |= WatchNode::Refused; ++box->refused; return; }
        auto* const c = reinterpret_cast<Cover*>(reinterpret_cast<const u64*>(box->ready)[box->ready_taken % AgentBox::most_ready]);
        auto* const shape = value(c->shape);
        auto* const graphics = value(c->graphics);
        ++box->this_pass;
        c->object = n->self.value;
        c->node = i;
        c->menu = n->menu;
        reinterpret_cast<Member>(box->functions[MenuCall::Create])(movie, c->shape, reinterpret_cast<u64>(words()->shape), 0, 0, 0);
        if (holds(shape)) member(shape->value, words()->graphics, graphics);
        bool ok = holds(shape) && holds(graphics) && draw(graphics, r);
        if (ok) {  // nothing is hidden before the key is in it
            method(n->self.value, words()->add_child, shape, 1, nullptr);
            ok = ask(n->self.value, words()->children) == before + 1 && cover_own(n->self.value, c, on);
        }
        if (ok) {
            c->children = static_cast<std::int32_t>(before + 1);
            c->drawn = r.id;
            n->cover = reinterpret_cast<u64>(c);
            ++box->dressed;
            __atomic_store_n(&c->state, static_cast<std::uint32_t>(Cover::Used), __ATOMIC_RELEASE);
        } else {
            end_cover(c, on);
            if ((n->flags & WatchNode::Tries) == WatchNode::Tries) { n->flags |= WatchNode::Refused; ++box->refused; }
            else n->flags += WatchNode::Tried;
        }
        __atomic_store_n(&box->ready_taken, box->ready_taken + 1, __ATOMIC_RELEASE);
    }
    void dress(std::uint32_t i, WatchNode* n, const Recipe* recipes, bool keep, u64 on) const {
        const auto number = n->flags >> WatchNode::number_shift;
        if (!recipes || number >= Recipe::most || (n->flags & WatchNode::Refused)) return;
        const auto& r = recipes[number];
        if (!n->cover) { if (r.id) put_on(i, n, r, on); return; }
        if (keep) return;
        auto* const c = reinterpret_cast<Cover*>(n->cover);
        if (!c->graphics || c->state != Cover::Used || c->drawn == r.id || !holds(value(c->shape)) || !holds(value(c->graphics))) return;
        if (box->this_pass >= AgentBox::most_switched) { box->more = 1; return; }
        ++box->this_pass;
        method(value(c->graphics)->value, words()->clear, nullptr, 0, nullptr);
        ++box->switched;
        if (r.id && !draw(value(c->graphics), r)) return give_up(n, c);
        if (!r.id) uncover(c);
        else if (!c->drawn && !cover_again(n, c, on)) return;  // the game may have changed its pictures while they showed
        show(value(c->shape), r.id);
        c->drawn = r.id;
    }
    void keep_covered(WatchNode* n, WatchedMenu* menu, u64 on) const {
        auto* const cover = reinterpret_cast<Cover*>(n->cover);
        if (cover->graphics && !cover->drawn) return;  // the game's own picture shows
        bool changed = ask(n->self.value, words()->children) != cover->children;
        for (std::uint32_t k = 0; k < Cover::most; ++k) {
            const auto* const own = reinterpret_cast<const MenuValue*>(cover->own[k]);
            if (!own || !holds(own)) continue;
            if (ask(own->value, words()->visible) == 1) {
                show(own, false);
                cover->hid |= 1u << k;
                ++menu->hidden_again;
            }
            changed = changed || ask(n->self.value, words()->contains, own) == 0;
        }
        if (!changed) return;
        if (!cover->graphics) { cover->changed = 1; return; }  // the program outside looks at it
        if (cover->state != Cover::Used || !holds(value(cover->shape))) return;
        cover_again(n, cover, on);
        ++cover->changed;
    }
    // The menus of other files share a quarter of the places, so the prompts always find some.
    bool room_for(const WatchedMenu* menu, std::uint32_t more) const {
        if (!menu->most) return true;
        std::uint32_t others = 0;
        for (std::uint32_t i = 0; i < AgentBox::most_menus; ++i) if (const auto& m = reinterpret_cast<const WatchedMenu*>(box->menus)[i]; m.on && m.most) others += m.live;
        return menu->live + more <= menu->most && others + more <= box->capacity / 4;
    }
    void look(WatchedMenu* menu) const {
        constexpr std::uint32_t most_children = 400, most_new = 600;
        auto* const root = node(menu->first);
        if (!holds(&root->self)) {  // new, or the movie was made anew and has emptied everything
            if (root->self.type & MenuValue::managed) return;  // still in the list of the movie
            clear(&root->self);
            reinterpret_cast<Member>(box->functions[MenuCall::Find])(movie, reinterpret_cast<u64>(&root->self), reinterpret_cast<u64>(words()->root), 0, 0, 0);
            if (!holds(&root->self)) return;
            for (std::uint32_t i = root->next; i;) { const auto after = node(i)->next; node(i)->flags |= WatchNode::Gone; give_back(i, 0); i = after; }
            root->next = 0;
            root->children = -1;
            root->flags = 0;
            menu->last = menu->first;
            ++menu->news;
        }
        const u64 on = root->self.value;
        const auto* recipes = reinterpret_cast<const Recipe*>(__atomic_load_n(&box->recipes, __ATOMIC_ACQUIRE));
        const bool keep = __atomic_load_n(&box->hold, __ATOMIC_ACQUIRE) && menu->table != KeyTable::Map;
        if (recipes) recipes += (menu->table & KeyTable::which) * Recipe::most;
        box->this_pass = 0;
        for (auto& i : box->let_go) if (i && node(i)->menu == menu->first) { give_back(i, on); i = 0; }
        // Where something was taken away, something else may have come at once: then look a second time.
        std::uint32_t live = 0;
        u64 icons = 0;  // that can be seen, a bit for each number
        bool replaced = true;
        for (int round = 0; round < 3 && replaced; ++round) {
        std::uint32_t added = 0;
        replaced = false;
        live = 0;
        icons = 0;
        for (std::uint32_t before = 0, i = menu->first; i;) {
            auto* const n = node(i);
            const auto after = n->next;
            ++live;
            if (i != menu->first) {
                auto* const parent = node(n->parent);
                bool gone = (parent->flags & WatchNode::Gone) || !holds(&n->self);
                if (!gone && (parent->flags & (WatchNode::Hidden | WatchNode::Skipped))) {
                    n->flags |= WatchNode::Skipped;
                    before = i;
                    i = after;
                    continue;
                }
                if (!gone && ask(parent->self.value, words()->contains, &n->self) == 0) {
                    gone = true;
                    parent->children = -1;  // another may have taken its place
                    replaced = true;
                }
                if (gone) {
                    n->flags |= WatchNode::Gone;
                    node(before)->next = after;
                    if (menu->last == i) menu->last = before;
                    ++menu->news;
                    if (!(n->flags & WatchNode::Button)) give_back(i, on);  // icons: when the program outside says so
                    i = after;
                    continue;
                }
                n->flags &= ~std::uint32_t{WatchNode::Skipped};
            }
            if (ask(n->self.value, words()->visible) == 0) n->flags |= WatchNode::Hidden;
            else {
                n->flags &= ~std::uint32_t{WatchNode::Hidden};
                if (!(n->flags & WatchNode::Known) && box->found_count - box->found_read < AgentBox::ring) {
                    if (!n->text.type) method(n->self.value, words()->to_string, nullptr, 0, &n->text);
                    const auto k = kind(n->text);
                    if (k & WatchNode::Button) n->children = static_cast<std::int32_t>(ask(n->self.value, words()->children));
                    n->flags |= WatchNode::Known | k;
                    if (k & WatchNode::Button) {
                        if (recipes && !n->cover) find_cover(i, n);
                        reinterpret_cast<std::uint32_t*>(box->found)[box->found_count % AgentBox::ring] = i;
                        __atomic_store_n(&box->found_count, box->found_count + 1, __ATOMIC_RELEASE);
                    }
                    ++menu->news;
                }
                if (n->flags & WatchNode::Button) {
                    if (const auto number = n->flags >> WatchNode::number_shift; number < 64) icons |= u64{1} << number;
                    dress(i, n, recipes, keep, on);
                }
                if (n->cover) keep_covered(n, menu, on);
                if ((n->flags & WatchNode::Known) && !(n->flags & (WatchNode::Leaf | WatchNode::Button))) {
                    i64 count = ask(n->self.value, words()->children);
                    if (count > most_children) count = most_children;
                    const auto want = static_cast<std::uint32_t>(count > 0 ? count : 0);
                    if (count >= 0 && count != n->children && !room_for(menu, added + (n->children > 0 ? (want > static_cast<std::uint32_t>(n->children) ? want - static_cast<std::uint32_t>(n->children) : 0) : want))) box->full = 1;
                    else if (count >= 0 && count != n->children && added && added + want > most_new) box->more = 1;
                    else if (count >= 0 && count != n->children) {
                        added += want;
                        bool all = true;
                        for (std::uint32_t c = 0; c < want; ++c) {
                            const auto at = new_node();
                            if (!at) { box->full = 1; all = false; break; }
                            auto* const m = node(at);
                            clear(&m->self);
                            clear(&m->text);
                            m->parent = i;
                            m->next = 0;
                            m->flags = 0;
                            m->depth = n->depth + 1;
                            m->children = -1;
                            m->menu = n->menu;
                            m->cover = 0;
                            MenuValue which;
                            clear(&which);
                            which.type = MenuValue::number;
                            double d;  // written out: counting up in doubles would need a constant, and data is not possible here
                            __asm__("cvtsi2sdq %1, %0" : "=x"(d) : "r"(static_cast<i64>(c)));
                            __builtin_memcpy(&which.value, &d, 8);
                            method(n->self.value, words()->child_at, &which, 1, &m->self);
                            bool fresh = holds(&m->self) && m->depth < 40;
                            for (std::uint32_t j = n->next; fresh && j; j = node(j)->next)
                                if (node(j)->parent == i && node(j)->self.value == m->self.value) fresh = false;
                            if (!fresh) { m->flags = WatchNode::Gone; give_back(at, on); continue; }  // known already
                            node(menu->last)->next = at;
                            menu->last = at;
                            ++menu->news;
                        }
                        if (all) n->children = static_cast<std::int32_t>(count);
                    }
                }
            }
            before = i;
            i = n->next;
        }
        }
        menu->live = live;
        // All prompts of a page are made at once, so with the next look they have the right keys in the same picture.
        if (icons) if (const auto table = KeyTable::of(icons, menu->table); table != menu->table) { menu->table = table; box->more = 1; }
        take_off(menu, on);
        free_the_freed();
    }
    // The movie is gone and has emptied its values. The first node belongs to the program outside.
    void clear_away(WatchedMenu* menu) const {
        for (std::uint32_t i = node(menu->first)->next; i;) {
            const auto after = node(i)->next;
            node(i)->flags |= WatchNode::Gone;
            give_back(i, 0);
            i = after;
        }
        node(menu->first)->next = 0;
        for (auto& i : box->let_go) if (i && node(i)->menu == menu->first) { give_back(i, 0); i = 0; }  // these had left the list before
        free_the_freed();
        __atomic_store_n(&menu->on, 0u, __ATOMIC_RELEASE);
    }
};
}}  // namespace

namespace kbm::gfx { namespace {
inline bool playing(const AgentBox* box) { return *reinterpret_cast<const volatile std::uint32_t*>(box->play) == box->play_value; }
// Both places use the same values, so only one thread at a time.
inline bool begin(AgentBox* box) {
    std::uint32_t free = 0;
    return __atomic_compare_exchange_n(&box->watching, &free, 1u, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}
inline void end(AgentBox* box) { __atomic_store_n(&box->watching, 0u, __ATOMIC_RELEASE); }
// Between begin() and end(). True: it is a menu that is watched, and was looked at.
__attribute__((noinline)) bool watch(AgentBox* box, u64 object, u64 came_from, bool in_time) {
    constexpr u64 lately = 400'000'000, long_look = 500'000;  // about 0.25 s and 0.3 ms
    if (box->text_form) for (std::uint32_t i = 0; i < AgentBox::most_menus; ++i) {
        auto& menu = reinterpret_cast<WatchedMenu*>(box->menus)[i];
        const auto on = __atomic_load_n(&menu.on, __ATOMIC_ACQUIRE);
        if (on == 2) Watcher{box, 0}.clear_away(&menu);
        if (on != 1 || menu.object != object) continue;
        const u64 inner = *reinterpret_cast<const u64*>(object + 0xC0);
        const u64 movie = inner ? *reinterpret_cast<const u64*>(inner + 0x18) : 0;
        if (!movie || movie != menu.movie) return false;
        ++menu.passes;
        // The game comes by several times for each picture. Every time counts: the last one before it is shown may be any.
        const u64 from = clock_now(), since = from - menu.called;
        if (in_time) menu.in_time = from;
        else if (from - menu.in_time < lately) return false;
        if (from < menu.rest) return false;
        menu.called = from;
        ++menu.looks;
        const auto found = box->found_count;
        box->more = 0;  // here, as a look can end before it begins
        Watcher{box, movie}.look(&menu);
        const u64 took = clock_now() - from;
        menu.total += took;
        if (took > menu.longest) menu.longest = took;
        // The HUD with very many objects gets a tenth of the time at most. Never the prompts: a look also seems long when
        // the console does something else in the middle of it, and an icon would show without its key.
        if (menu.most && took > long_look && !box->this_pass && !box->more && box->found_count == found) menu.rest = from + 10 * took;
        for (auto& caller : box->callers) {
            if (caller.from && caller.from != came_from) continue;
            caller.from = came_from;
            ++caller.calls;
            if (box->found_count != found) { ++caller.found; caller.waited += since; }
            break;
        }
        return true;
    }
    return false;
}
__attribute__((noinline)) void run(const AgentBox* box, u64 movie, MenuCall* calls, std::uint32_t count) {
    for (const auto* const last = calls + count; calls != last; ++calls) {
        auto& it = *calls;
        u64 on = 0;
        if (it.kind >= MenuCall::Get) {  // the movie empties its values when it goes
            const auto* v = reinterpret_cast<const MenuValue*>(it.object);
            if (!holds(v)) { it.result = MenuCall::NoObject; continue; }
            on = v->value;
        }
        if (it.out && !it.release && reinterpret_cast<const MenuValue*>(it.out)->type) { it.result = MenuCall::SlotInUse; continue; }
        if (it.needs && !holds(reinterpret_cast<const MenuValue*>(it.needs))) { it.result = MenuCall::NoObject; continue; }
        const u64 f = box->functions[it.kind];
        bool ok;
        if (it.kind <= MenuCall::Create) ok = reinterpret_cast<bool (*)(u64, u64, u64, u64, u64, u64)>(f)(movie, it.out, it.name, 0, 0, 0);
        else if (it.kind == MenuCall::Get) ok = reinterpret_cast<bool (*)(u64, u64, u64, u64, u64, u64)>(f)(movie, on, it.name, it.out, 0, 0);
        else if (it.kind == MenuCall::Set) ok = reinterpret_cast<bool (*)(u64, u64, u64, u64, u64, u64)>(f)(movie, on, it.name, it.args, 0, 0);
        else ok = reinterpret_cast<bool (*)(u64, u64, u64, u64, u64, u64, u64)>(f)(movie, on, it.out, it.name, it.args, it.count, 0);
        it.result = ok ? MenuCall::True : MenuCall::False;
    }
}
}}  // namespace

// In place of the game's function that moves a menu on. Icons that were made by now have not been shown yet.
extern "C" __attribute__((used)) float kbm_menu_advance(std::uint64_t inner, std::uint32_t steps, std::uint32_t capture, std::uint64_t object, float time) {
    using namespace kbm::gfx;
    constexpr u64 most_ticks = 3'000'000;  // about 2 ms. A look takes 0.01 ms, the longest seen took 3
    auto* const box = KBM_AGENT_BOX;
    const auto came_from = reinterpret_cast<u64>(__builtin_return_address(0));
    __atomic_add_fetch(&box->inside, 1, __ATOMIC_ACQ_REL);
    const float back = reinterpret_cast<float (*)(u64, std::uint32_t, std::uint32_t, float)>(box->advance)(inner, steps, capture, time);
    if (object && box->text_form && playing(box) && *reinterpret_cast<const u64*>(object + 0xC0) == inner) {
        const u64 from = clock_now();
        bool mine = begin(box);
        while (!mine && clock_now() - from < most_ticks) { __builtin_ia32_pause(); mine = begin(box); }
        if (mine) {
            for (std::uint32_t i = 0; i < AgentBox::most_looks && watch(box, object, came_from, true) && box->more; ++i) {}
            end(box);
        } else __atomic_add_fetch(&box->too_busy, 1, __ATOMIC_RELAXED);  // then as before: with the next look
    }
    __atomic_sub_fetch(&box->inside, 1, __ATOMIC_ACQ_REL);
    return back;
}

// In place of the game's function that opens a menu for work.
extern "C" __attribute__((used)) std::uint64_t kbm_menu_agent(std::uint64_t object, std::uint64_t b, std::uint64_t c, std::uint64_t d) {
    using namespace kbm::gfx;
    auto* const box = KBM_AGENT_BOX;
    const auto came_from = reinterpret_cast<u64>(__builtin_return_address(0));
    __atomic_add_fetch(&box->inside, 1, __ATOMIC_ACQ_REL);
    const u64 back = reinterpret_cast<u64 (*)(u64, u64, u64, u64)>(box->original)(object, b, c, d);
    __atomic_add_fetch(&box->seen, 1, __ATOMIC_RELAXED);
    const auto take = [](std::uint32_t* phase) {
        std::uint32_t asked = AgentBox::Asked;
        return __atomic_compare_exchange_n(phase, &asked, static_cast<std::uint32_t>(AgentBox::Running), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    };
    if (object && playing(box)) {
        if (take(&box->function_phase)) {
            const auto& a = box->arguments;
            if (!box->function) for (u64 at = a[0]; at + 8 <= a[0] + a[1]; at += 8) *reinterpret_cast<volatile u64*>(at) = 0;  // all of it: then it is really there
            else {
                box->answer = reinterpret_cast<u64 (*)(u64, u64, u64, u64, u64, u64)>(box->function)(a[0], a[1], a[2], a[3], a[4], a[5]);
                if (box->error_of) box->error = *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<u64 (*)()>(box->error_of)());
            }
            __atomic_store_n(&box->function_phase, static_cast<std::uint32_t>(AgentBox::Done), __ATOMIC_RELEASE);
        }
        if (begin(box)) {  // who comes too late does it the next time
            watch(box, object, came_from, false);
            auto* p = reinterpret_cast<PointerList*>(__atomic_load_n(&box->pointer, __ATOMIC_ACQUIRE));
            if (p && p->object != object) p = nullptr;
            const bool asked = object == box->object;
            const u64 inner = p || asked ? *reinterpret_cast<const u64*>(object + 0xC0) : 0;  // only of a menu we know
            const u64 movie = inner ? *reinterpret_cast<const u64*>(inner + 0x18) : 0;
            if (movie) {
                if (p && movie == p->movie) run(box, movie, p->calls, 2);
                if (asked && movie == box->movie && take(&box->phase)) {
                    run(box, movie, reinterpret_cast<MenuCall*>(box->calls), box->count);
                    __atomic_store_n(&box->phase, static_cast<std::uint32_t>(AgentBox::Done), __ATOMIC_RELEASE);
                }
            }
            end(box);
        }
    }
    __atomic_sub_fetch(&box->inside, 1, __ATOMIC_ACQ_REL);
    return back;
}
