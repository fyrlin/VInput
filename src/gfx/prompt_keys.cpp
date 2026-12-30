// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gfx/prompt_keys.hpp"
#include "kbm/gfx/settings_tab.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

namespace kbm::gfx {
namespace {
// From the start of the image. gta6-phone-menu 66f2e92, src/gta6_offsets.h and src/ps5_injector.c
constexpr std::uint64_t acquire_slot = 0x0A2CAFF0, acquire = 0x01753B30, play_state_at = 0x0AD94BA0;
constexpr std::uint32_t free_roam = 0x30003;
// Where the game updates a menu: it moves it on and then hands its picture over. Found in the owner's own copy
// of 01.002.001 (docs/INGAME-PROMPTS.md). The first call lies within 8 aligned bytes, so it changes in one step.
constexpr std::uint64_t advance_call = 0x01C8D449, advance = 0x004FE6F0, capture_call = 0x01C8D474, capture = 0x01192F00;
constexpr std::uint64_t advance_word = advance_call & ~std::uint64_t{7};
static_assert(advance_call + 5 <= advance_word + 8);
constexpr std::uint64_t by_kind[5]{0x08DDF110, 0x01D4F9B0, 0x01D49810, 0x01D4C170, 0x01D516D0};  // find, create, get, set, call
constexpr std::uint64_t box_begin = 0x0E7C5700, box_end = 0x0E7C6000;    // unused end of the data
constexpr std::uint64_t code_begin = 0x08F69300, code_end = 0x08F6C000;  // unused end of the code, if agent_places are taken
constexpr std::uint64_t box_marker = 0x4b424d5f424f5821;                 // menu_agent.cpp

// What the game reserves for us: calls, their names and arguments, values, and then what is watched
// The console gave 1 MB in one session of the game and refused all sizes in others.
constexpr std::uint64_t large_sizes[]{std::uint64_t{4} << 20, std::uint64_t{7} << 18, std::uint64_t{1} << 20};
constexpr std::uint64_t small_sizes[]{std::uint64_t{512} << 10, std::uint64_t{256} << 10};
constexpr std::uint64_t calls_at = 0, names_at = 0x8000, args_at = 0xA000, covers_at = 0x17000, scratch_at = 0x1F000, found_at = 0x1FC00, words_at = 0x1FE00, ready_at = 0x1FF00, menus_at = 0x20000, slots_at = 0x21000;
// With enough room the keys are drawn in the game: two halves for what each button shows, used in turns. The usual keys need
// 62 KB in Settings with the page of the controller, the largest pictures of any keys 142,380 bytes (Vito).
constexpr std::uint64_t enough = std::uint64_t{1} << 20, recipes_at = slots_at, recipes_half = 0x24000, slots_after_recipes = recipes_at + 2 * recipes_half;
constexpr std::uint32_t keep_ready = 30;  // 20 icons came within a second in a session on the console
constexpr std::uint64_t look_for_menus = 30;  // ms
constexpr std::uint32_t scratch_values = 64;
constexpr std::size_t most_calls = 512, most_covers = (scratch_at - covers_at) / sizeof(Cover);
constexpr int most_failures = 5;
constexpr std::uint64_t slots_to_clean_up = 256;
constexpr std::uint64_t still_shown = 250;  // ms since the game last came by
constexpr std::uint64_t map_opened = 200;    // ms with them: another page may be on its way there, a button at a time
constexpr std::uint64_t map_closed = 150;    // ms without the prompts of the map: the game may be making them anew
constexpr std::uint64_t may_come_back = 3000;  // ms an icon that was taken away is kept as it is
constexpr std::uint64_t soon_back = 200;  // ms, when places run short
static_assert(scratch_at + scratch_values * sizeof(MenuValue) == found_at && found_at + AgentBox::ring * 4 == words_at && words_at + sizeof(AgentWords) <= ready_at && ready_at + AgentBox::most_ready * 8 <= menus_at && menus_at + AgentBox::most_menus * sizeof(WatchedMenu) <= slots_at);

std::string number(std::uint64_t n) { return std::to_string(n); }
std::string yes(bool b) { return b ? "true" : "false"; }
std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) out += c >= 32 && c < 127 && c != '"' && c != '\\' ? c : '?';
    return out + "\"";
}
std::string file_of(const Menu& m) {
    const auto from = m.name.find(','), to = m.name.find(',', from + 1);
    return from == std::string::npos || to == std::string::npos ? "" : m.name.substr(from + 1, to - from - 1);
}
// Looking for the rows of the menus, in ms: so long at a time, and again after so long.
constexpr std::uint64_t rows_at_most = 3, rows_at_most_for_a_click = 12, rows_every = 100, click_every = 8;
constexpr std::size_t most_told_there = 4;
bool same_menu(const Menu& a, const Menu& b) { return a.object == b.object && a.movie == b.movie; }
// The file most menus are made from, with the prompts. The others (the HUD, the phone) may have some too, such as L1
// and R1 at the top of the map, but must not take the room these need.
constexpr unsigned l1 = 34, r1 = 36;
bool has_prompts(const Menu& m) { return m.name.find(",314637,") != std::string::npos; }
constexpr std::uint32_t most_of_others = 1200;  // objects, and all together a quarter of the places (menu_agent.cpp)
constexpr std::ptrdiff_t most_other_menus = AgentBox::most_menus / 2;
// A light arrow with a dark edge, 32 high, its tip at 0, 0. As in key_shapes.hpp, after assets/pointer.svg.
constexpr std::int32_t pointer_shape[]{0x1b3035, 1, 7, 0, 0, 381, 338, 224, 345, 283, 483, 160, 545, 101, 407, 8, 511,
                                       0xecf7f6, 1, 7, 21, 46, 341, 323, 192, 323, 256, 473, 170, 515, 106, 366, 21, 473};
static_assert(std::size(pointer_shape) == 2 * 17);  // two outlines of seven points
constexpr std::uint64_t check_pointer_every = 500;  // ms. The game may have taken it out
constexpr std::uint64_t pointer_at = 0x20E00;  // PointerList, behind the watched menus
static_assert(0x20000 + sizeof(WatchedMenu) * AgentBox::most_menus <= pointer_at && pointer_at + sizeof(PointerList) + 4 <= 0x21000);
constexpr std::uint64_t menu_size_at = 0xA0;   // in a menu: its width and height, two floats
constexpr std::size_t most_from_outside = 700;  // numbers in a drawing that fits into one list of calls
std::optional<unsigned> button(const std::string& kind) {
    const auto at = kind.rfind("Main_Button_");
    if (at == std::string::npos) return {};
    unsigned n = 0;
    std::size_t digits = 0;
    for (auto i = at + 12; i < kind.size(); ++i, ++digits) {
        if (kind[i] < '0' || kind[i] > '9' || digits > 3) return {};
        n = n * 10 + unsigned(kind[i] - '0');
    }
    if (!digits) return {};
    return n;
}
}  // namespace

void PromptKeys::tell(const std::string& type, const std::string& more) {
    host_.write("{\"prompts\":1,\"type\":\"" + type + "\",\"ms\":" + number(host_.now() - begun_) + more + "}\n");
}
// The only way anything is written, and only to these places.
bool PromptKeys::put_bytes(std::uint64_t address, std::span<const std::uint8_t> bytes) {
    const auto inside = [&](std::uint64_t begin, std::uint64_t end) { return address >= begin && bytes.size() <= end - begin && address <= end - bytes.size(); };
    if (!host_.game_runs()) return false;
    if (!inside(image_ + acquire_slot, image_ + acquire_slot + 8) && !inside(image_ + advance_word, image_ + advance_word + 8) && !inside(image_ + box_begin, image_ + box_end) &&
        !inside(image_ + code_begin, image_ + code_end) &&
        std::none_of(std::begin(agent_places), std::end(agent_places), [&](const AgentPlace& p) { return inside(image_ + p.begin, image_ + p.end); }) && !(arena_ && inside(arena_, arena_ + arena_size_))) return false;
    return memory_.write(address, bytes);
}
std::uint32_t PromptKeys::play_state() const {
    std::uint32_t v = 0;
    return get(image_ + play_state_at, v) ? v : 0;
}

// 8 bytes of code with a call in them, and where that goes.
std::optional<std::uint64_t> PromptKeys::called_from(std::uint64_t call, std::uint64_t* word) const {
    std::array<std::uint8_t, 5> code{};
    if (!memory_.read(call, code) || code[0] != 0xE8 || (word && !get(call & ~std::uint64_t{7}, *word))) return {};
    std::int32_t far;
    std::memcpy(&far, code.data() + 1, 4);
    return call + 5 + static_cast<std::uint64_t>(std::int64_t{far});
}
// So that a key is there before the picture with its icon is shown. Without it all works, a picture later.
const char* PromptKeys::go_before_the_picture() {
    const auto ours = code_at_ + AgentBox::second_entry;
    std::uint64_t word = 0;
    const auto leads_to = called_from(image_ + advance_call, &word);
    if ((leads_to != image_ + advance && leads_to != ours) || called_from(image_ + capture_call, nullptr) != image_ + capture) return "other_code";
    const auto far = static_cast<std::int64_t>(ours) - static_cast<std::int64_t>(image_ + advance_call + 5);
    if (far != static_cast<std::int32_t>(far)) return "too_far";
    const auto to = [&](std::int64_t distance) {
        auto changed = word;
        const auto d = static_cast<std::int32_t>(distance);
        std::memcpy(reinterpret_cast<std::uint8_t*>(&changed) + (advance_call - advance_word) + 1, &d, 4);
        return changed;
    };
    const auto changed = to(far);
    // From here on it has to be taken back. It may be ours already, if the program was ended by force the last time.
    word_before_ = to(static_cast<std::int64_t>(advance) - static_cast<std::int64_t>(advance_call + 5));
    if (!put(image_ + advance_word, changed) || called_from(image_ + advance_call, nullptr) != ours) return "write_failed";
    return "on";
}
// True: nothing leads to our code from there.
bool PromptKeys::leave_the_picture() {
    if (!word_before_) return true;
    const auto to = called_from(image_ + advance_call, nullptr);
    if (to == code_at_ + AgentBox::second_entry && (!put(image_ + advance_word, *word_before_) || called_from(image_ + advance_call, nullptr) != image_ + advance)) return false;
    if (to != code_at_ + AgentBox::second_entry && to != image_ + advance) return false;  // someone else's: ours may still be called
    word_before_.reset();
    return true;
}

// Our code of an earlier run, which someone who came after it still calls.
PromptKeys::Asleep PromptKeys::wake() {
    std::vector<std::uint8_t> data(box_end - box_begin);
    if (!memory_.read(image_ + box_begin, data)) return Asleep::Unknown;
    for (std::size_t at = 0; at + sizeof(AgentBox) <= data.size(); at += 64) {
        AgentBox box;
        std::memcpy(&box, data.data() + at, sizeof box);
        if ((box.magic & 0xffffffffffffULL) != (AgentBox::expected_magic & 0xffffffffffffULL)) continue;  // of any version
        auto code = code_;
        const auto box_at = image_ + box_begin + at;
        for (std::size_t i = 0; i + 8 <= code.size(); ++i) {
            std::uint64_t v;
            std::memcpy(&v, code.data() + i, 8);
            if (v == box_marker) std::memcpy(code.data() + i, &box_at, 8);
        }
        std::uint64_t code_at = 0;
        const auto look = [&](std::uint64_t begin, std::uint64_t end) {
            std::vector<std::uint8_t> room(end - begin);
            if (!memory_.read(image_ + begin, room)) return false;
            const auto found = std::search(room.begin(), room.end(), code.begin(), code.end());
            if (found != room.end()) code_at = image_ + begin + static_cast<std::uint64_t>(found - room.begin());
            return true;
        };
        if (!look(code_begin, code_end)) return Asleep::Unknown;
        const bool at_the_end = code_at != 0;
        for (const auto& p : agent_places) if (!code_at && !look(p.begin, p.end)) return Asleep::Unknown;
        const auto busy = [](std::uint32_t phase) { return phase == AgentBox::Asked || phase == AgentBox::Running; };
        const bool alone = before_ == image_ + acquire || (box.left && before_ != code_at);  // nobody leads to it any more
        if (box.magic != AgentBox::expected_magic || !code_at || box.text_form || box.watching || box.pointer || busy(box.function_phase) || busy(box.phase) || !box.original)
            return alone ? Asleep::None : Asleep::Unknown;  // cut off in the middle of its work, or of another version
        if (alone) box.original = before_;
        else if (before_ != code_at) {  // or whoever came after it put it back
            // Only if the others really call it. To go in once more in front of them could make a ring that never ends.
            auto seen = box.seen;
            for (int i = 0; i < 40 && seen == box.seen; ++i) {
                host_.wait(50);
                if (!get(box_at + offsetof(AgentBox, seen), seen)) return Asleep::Unknown;
            }
            if (seen == box.seen) return Asleep::Unknown;
        }
        AgentBox fresh;
        fresh.magic = box.magic;
        fresh.original = before_ = box.original;
        fresh.advance = image_ + advance;
        fresh.play = image_ + play_state_at;
        fresh.play_value = free_roam;
        for (int i = 0; i < 5; ++i) fresh.functions[i] = image_ + by_kind[i];
        fresh.error_of = functions_.error;
        // The game may be in it right now, so its count stays.
        const std::span all(reinterpret_cast<const std::uint8_t*>(&fresh), sizeof fresh);
        constexpr auto count = offsetof(AgentBox, inside);
        if (!put(box_at + offsetof(AgentBox, original), fresh.original) || !put_bytes(box_at + count + 4, all.subspan(count + 4))) return Asleep::Unknown;
        code_at_ = code_at;
        box_at_ = box_at;
        if (at_the_end) was_.assign(code_.size(), 0);  // elsewhere nobody knows any more what the game had there
        hooked_ = true;
        if (alone && !put(image_ + acquire_slot, code_at)) return Asleep::Unknown;
        return Asleep::Again;
    }
    return Asleep::None;
}
// Another mod that ends may put the game's own function back over us. Only then we go in again: behind anyone else's we may still be called.
void PromptKeys::stay_in_place() {
    std::uint64_t now = 0;
    if (!hooked_ || !get(image_ + acquire_slot, now) || now != image_ + acquire) return;
    if (!put(box_at_ + offsetof(AgentBox, original), image_ + acquire)) return;
    before_ = image_ + acquire;
    const bool ok = put(image_ + acquire_slot, code_at_);
    tell("in_again", ",\"ok\":" + yes(ok));
}

const char* PromptKeys::install() {
    switch (wake()) {
        case Asleep::Again: return nullptr;
        case Asleep::Unknown: return "in_use";
        case Asleep::None: break;
    }
    const auto zero = [](Bytes b) { return std::all_of(b.begin(), b.end(), [](auto x) { return x == 0; }); };
    constexpr std::size_t guard = 16;
    std::vector<std::uint8_t> room(code_end - code_begin), data(box_end - box_begin);
    if (!memory_.read(image_ + code_begin, room) || !memory_.read(image_ + box_begin, data)) return "unreadable";
    for (const auto& p : agent_places) {
        std::vector<std::uint8_t> there(p.end - p.begin);
        if (code_at_ || code_.size() > there.size()) continue;
        if (!memory_.read(image_ + p.begin, there)) return "unreadable";
        if (SettingsTab::checksum(there) != p.check) continue;
        code_at_ = image_ + p.begin;
        was_.assign(there.begin(), there.begin() + static_cast<std::ptrdiff_t>(code_.size()));
    }
    if (!code_at_) was_.assign(code_.size(), 0);
    for (std::size_t at = guard; !code_at_ && at + code_.size() + guard <= room.size(); at += 16)
        if (zero(Bytes(room).subspan(at - guard, code_.size() + 2 * guard))) code_at_ = image_ + code_begin + at;
    for (std::size_t at = 0; !box_at_ && at + sizeof(AgentBox) <= data.size(); at += 64)
        if (zero(Bytes(data).subspan(at, sizeof(AgentBox)))) box_at_ = image_ + box_begin + at;
    if (!code_at_ || !box_at_) {
        // What is there, for the log: another mod has its own places.
        const auto taken = [&](const char* name, Bytes b, std::uint64_t begin) {
            const auto first = std::find_if(b.begin(), b.end(), [](auto x) { return x != 0; });
            const auto last = std::find_if(b.rbegin(), b.rend(), [](auto x) { return x != 0; });
            if (first == b.end()) return;
            full_ += std::string(",\"") + name + "\":[" + number(begin + static_cast<std::uint64_t>(first - b.begin())) + "," + number(begin + static_cast<std::uint64_t>(b.rend() - last)) + "]";
        };
        if (!code_at_) taken("code", room, code_begin);
        if (!box_at_) taken("data", data, box_begin);
        return "no_room";
    }

    int marks = 0;
    for (std::size_t i = 0; i + 8 <= code_.size(); ++i) {
        std::uint64_t v;
        std::memcpy(&v, code_.data() + i, 8);
        if (v == box_marker) { ++marks; std::memcpy(code_.data() + i, &box_at_, 8); }
    }
    if (marks != 1 || code_.size() <= AgentBox::second_entry) return "bad_code";
    AgentBox box;
    box.magic = AgentBox::expected_magic;
    box.original = before_;
    box.advance = image_ + advance;
    box.play = image_ + play_state_at;
    box.play_value = free_roam;
    for (int i = 0; i < 5; ++i) box.functions[i] = image_ + by_kind[i];
    box.error_of = functions_.error;
    std::vector<std::uint8_t> check(code_.size());
    AgentBox box_check;
    const bool ok = put(box_at_, box) && get(box_at_, box_check) && std::memcmp(&box, &box_check, sizeof box) == 0 &&
                    put_bytes(code_at_, code_) && memory_.read(code_at_, check) && check == code_;
    std::uint64_t now = 0;
    if (!ok || !get(image_ + acquire_slot, now) || now != before_) return "write_failed";
    hooked_ = true;  // from here on it has to be taken back
    if (!put(image_ + acquire_slot, code_at_) || !get(image_ + acquire_slot, now) || now != code_at_) return "write_failed";
    return nullptr;
}
bool PromptKeys::uninstall() {
    std::uint64_t now = 0;
    if (hooked_) {
        const bool left = leave_the_picture();
        if (!get(image_ + acquire_slot, now)) return false;
        if (now == code_at_) {
            if (!put(image_ + acquire_slot, before_) || !get(image_ + acquire_slot, now)) return false;
            if (now != before_) return false;
        } else if (now != image_ + acquire) {  // someone came after us and still calls ours, which only passes the call on from now on
            hooked_ = false;
            asleep_ = left;
            return left;
        }
        if (!left) return false;  // someone else's: ours may still be called
        host_.wait(1000);  // for threads just about to enter
        std::uint32_t inside = 1;
        for (int i = 0; i < 20 && get(box_at_ + offsetof(AgentBox, inside), inside) && inside; ++i) host_.wait(100);
        if (inside) return true;  // the code stays, unused
    }
    if (std::exchange(hooked_, false)) {
        // The next start may have come while we waited, and use it.
        if (!get(image_ + acquire_slot, now)) return false;
        if (now == code_at_ || called_from(image_ + advance_call, nullptr) == code_at_ + AgentBox::second_entry) return true;
    }
    if (code_at_ && was_.empty()) return put(box_at_ + offsetof(AgentBox, left), std::uint64_t{1});  // it stays, with its box, for the next start: wake()
    if (code_at_ && !put_bytes(code_at_, was_)) return false;
    if (box_at_) put(box_at_, AgentBox{});
    return true;
}
std::optional<PromptKeys::Answer> PromptKeys::call(std::uint64_t function, std::array<std::uint64_t, 6> arguments) {
    const auto phase_at = box_at_ + offsetof(AgentBox, function_phase);
    if (no_answer_ || !put(box_at_ + offsetof(AgentBox, function), function) || !put(box_at_ + offsetof(AgentBox, arguments), arguments) ||
        !put(box_at_ + offsetof(AgentBox, answer), std::uint64_t{0}) || !put(box_at_ + offsetof(AgentBox, error), std::uint32_t{0}) ||
        !put(phase_at, std::uint32_t{AgentBox::Asked})) return {};
    for (int i = 0; i < 1000 && host_.go_on(); ++i) {
        std::uint32_t phase = 0;
        AgentBox box;
        if (get(phase_at, phase) && phase == AgentBox::Done && get(box_at_, box)) return Answer{box.answer, {box.cells[0], box.cells[1]}, box.error};
        host_.wait(15);
    }
    no_answer_ = true;  // it may still come, so nothing else can be asked for
    tell("no_answer");
    return {};
}
bool PromptKeys::use(const char* way, std::uint64_t size, std::uint64_t at, std::uint32_t error) {
    const char* why = nullptr;
    std::uint64_t checked = 0;
    std::array<std::uint8_t, 4096> page;
    if (at < 0x100000 || at >> 47) why = "not_given";
    else if (at & 15) why = "not_aligned";
    else if (!call(0, {at, size})) why = "no_answer";
    while (!why && checked < size) {
        const auto part = std::span(page).first(static_cast<std::size_t>(std::min<std::uint64_t>(size - checked, page.size() - (at + checked) % page.size())));
        if (!memory_.read(at + checked, part)) why = "unreadable";
        else if (std::any_of(part.begin(), part.end(), [](auto b) { return b != 0; })) why = "not_empty";
        else checked += part.size();
    }
    tell("room", ",\"way\":" + quoted(way) + ",\"size\":" + number(size) + ",\"at\":" + number(at) + ",\"error\":" + number(std::uint64_t{error}) +
                 ",\"checked\":" + number(checked) + ",\"why\":" + quoted(why ? why : ""));
    if (why) return false;
    arena_ = at;
    arena_size_ = size;
    fast_ = size >= enough;
    const auto slots = fast_ ? slots_after_recipes : slots_at;
    next_slot_ = slots_ = arena_ + slots;
    nodes_ = arena_ + slots + (size - slots) / 4 / 4096 * 4096;
    return put(arena_ + words_at, AgentWords{}) && put(box_at_ + offsetof(AgentBox, found), arena_ + found_at) && put(box_at_ + offsetof(AgentBox, words), arena_ + words_at) && put(box_at_ + offsetof(AgentBox, nodes), nodes_) && put(box_at_ + offsetof(AgentBox, menus), arena_ + menus_at) &&
           put(box_at_ + offsetof(AgentBox, scratch), arena_ + scratch_at) && put(box_at_ + offsetof(AgentBox, scratch_left), scratch_values - 1) &&
           put(box_at_ + offsetof(AgentBox, used), std::uint32_t{1} + AgentBox::most_menus * 8) &&
           put(box_at_ + offsetof(AgentBox, capacity), static_cast<std::uint32_t>((arena_ + arena_size_ - nodes_) / sizeof(WatchNode)));
}
// The game has several budgets for memory, and any may be used up. What is given stays with the
// game until it ends: the menus keep pointers into it.
bool PromptKeys::get_memory() {
    const auto cell = box_at_ + offsetof(AgentBox, cells);
    std::string left;
    if (functions_.flexible_left) if (const auto a = call(functions_.flexible_left, {cell})) left += ",\"flexible\":" + number(a->cells[0]) + ",\"flexible_answer\":" + number(a->value & 0xffffffff);
    if (functions_.direct_left && !no_answer_)
        if (const auto a = call(functions_.direct_left, {0, ~std::uint64_t{0} >> 1, 0x10000, cell, cell + 8})) left += ",\"direct\":" + number(a->cells[1]) + ",\"direct_answer\":" + number(a->value & 0xffffffff);
    tell("budget", left);

    const auto by_mmap = [&](std::uint64_t size) {
        const auto a = call(functions_.mmap, {0, size, 3, 0x1002, ~std::uint64_t{0}, 0});  // to read and write, private, no file
        return a && use("mmap", size, a->value + 1 ? a->value : 0, a->value + 1 ? 0 : a->error);
    };
    for (const auto size : large_sizes) {
        if (by_mmap(size)) return true;
        if (no_answer_ || arena_) return false;
    }
    if (functions_.direct && functions_.map_direct) for (const auto type : {std::uint64_t{11}, std::uint64_t{0}}) {  // ordinary cached memory: PS5, PS4
        constexpr std::uint64_t size = std::uint64_t{1} << 20, align = 0x10000;
        if (!put(cell, std::array<std::uint64_t, 2>{})) return false;
        auto a = call(functions_.direct, {size, align, type, cell});
        const auto given = a ? a->cells[0] : 0;
        if (a && !(a->value & 0xffffffff)) {
            if (!put(cell + 8, std::uint64_t{0})) return false;
            a = call(functions_.map_direct, {cell + 8, size, 3, 0, given, align});
        }
        if (no_answer_ || !a) return false;
        const auto bad = static_cast<std::uint32_t>(a->value);
        if (use("direct", size, bad ? 0 : a->cells[1], bad)) return true;
        if (no_answer_ || arena_) return false;
    }
    if (functions_.malloc) {
        constexpr std::uint64_t size = std::uint64_t{1} << 20;
        const auto a = call(functions_.malloc, {size});
        if (a && use("malloc", size, a->value, a->error)) return true;
        if (no_answer_ || arena_) return false;
    }
    for (const auto size : small_sizes) {
        if (by_mmap(size)) return true;
        if (no_answer_ || arena_) return false;
    }
    return false;
}

std::uint64_t PromptKeys::slot() {
    std::uint64_t at = 0;
    while (!at && !free_.empty()) {
        MenuValue v;
        if (get(free_.back(), v) && !(v.type & MenuValue::managed)) at = free_.back();  // never one the movie holds
        free_.pop_back();
    }
    if (!at && next_slot_ + sizeof(MenuValue) <= nodes_) { at = next_slot_; next_slot_ += sizeof(MenuValue); }
    if (at && !put(at, MenuValue{})) return 0;
    return at;
}
MenuCall& PromptKeys::ask(MenuCall::Kind kind, std::uint64_t object, std::uint64_t out, const char* name, std::initializer_list<double> numbers, std::uint64_t value) {
    MenuCall c;
    c.kind = kind;
    c.object = object;
    c.out = out;
    const auto* const end = name + std::strlen(name) + 1;
    auto at = std::search(names_.begin(), names_.end(), name, end);  // most come again and again
    if (at == names_.end()) at = names_.insert(at, name, end);
    c.name = arena_ + names_at + static_cast<std::uint64_t>(at - names_.begin());
    if (value) { c.args = value; c.count = 1; }
    else if (numbers.size()) {
        c.args = arena_ + args_at + args_.size() * sizeof(MenuValue);
        c.count = static_cast<std::uint32_t>(numbers.size());
        for (const double n : numbers) {
            MenuValue v;
            v.type = MenuValue::number;
            v.value = std::bit_cast<std::uint64_t>(n);
            args_.push_back(v);
        }
    }
    calls_.push_back(c);
    return calls_.back();
}
void PromptKeys::ask_visible(std::uint64_t object, bool visible) {
    ask(MenuCall::Set, object, 0, "visible", {0});
    args_.back().type = MenuValue::boolean;
    args_.back().value = visible;
}
bool PromptKeys::perform(const Menu& menu) {
    answers_ = std::exchange(calls_, {});
    const auto names = std::exchange(names_, {});
    const auto args = std::exchange(args_, {});
    const auto leaving = std::exchange(leaving_, {});
    if (answers_.empty()) return true;
    if (stuck_ || answers_.size() > most_calls || names.size() > args_at - names_at || args.size() * sizeof(MenuValue) > covers_at - args_at) return false;
    const auto raw = [](const auto& v) { return Bytes(reinterpret_cast<const std::uint8_t*>(v.data()), v.size() * sizeof v[0]); };
    const auto phase_at = box_at_ + offsetof(AgentBox, phase);
    if (!put_bytes(arena_ + calls_at, raw(answers_)) || !put_bytes(arena_ + names_at, names) || (!args.empty() && !put_bytes(arena_ + args_at, raw(args))) ||
        !put(box_at_ + offsetof(AgentBox, calls), arena_ + calls_at) || !put(box_at_ + offsetof(AgentBox, count), static_cast<std::uint32_t>(answers_.size())) ||
        !put(box_at_ + offsetof(AgentBox, movie), menu.movie) || !put(box_at_ + offsetof(AgentBox, object), menu.object) ||
        !put(phase_at, std::uint32_t{AgentBox::Asked})) return false;
    std::uint32_t phase = AgentBox::Asked;
    const auto wait_for = [&](std::uint32_t wanted, int tries) {
        for (int i = 0; i < tries && host_.game_runs(); ++i) {
            if (get(phase_at, phase) && phase == wanted) return true;
            host_.wait(4);
        }
        return false;
    };
    if (!wait_for(AgentBox::Done, 80)) {  // this menu is not being shown
        put(box_at_ + offsetof(AgentBox, object), std::uint64_t{0});
        host_.wait(100);  // it may just have started
        if (get(phase_at, phase) && phase == AgentBox::Asked) { put(phase_at, std::uint32_t{AgentBox::Idle}); return false; }
        if (!wait_for(AgentBox::Done, 500)) {
            stuck_ = true;
            // How far it came: the first 0 is the call that did not return.
            const bool known = memory_.read(arena_ + calls_at, {reinterpret_cast<std::uint8_t*>(answers_.data()), answers_.size() * sizeof(MenuCall)});
            tell("unfinished", ",\"results\":\"" + (known ? results() : "") + "\"");
            return false;
        }
    }
    free_.insert(free_.end(), leaving.begin(), leaving.end());  // slot() takes none that is still held
    return memory_.read(arena_ + calls_at, {reinterpret_cast<std::uint8_t*>(answers_.data()), answers_.size() * sizeof(MenuCall)}) &&
           put(phase_at, std::uint32_t{AgentBox::Idle});
}
std::string PromptKeys::results() const {
    std::string out;
    for (const auto& a : answers_) out += std::to_string(a.result);
    return out;
}
MenuValue PromptKeys::take(std::uint64_t slot) {
    MenuValue v;
    if (!slot || !get(slot, v)) return {};
    if (!(v.type & MenuValue::managed)) free_.push_back(slot);
    return v;
}
std::optional<double> PromptKeys::take_number(std::uint64_t slot) {
    const auto v = take(slot);
    switch (v.type) {
    case MenuValue::boolean: return (v.value & 0xff) != 0;
    case MenuValue::integer: return static_cast<std::int32_t>(v.value);
    case MenuValue::whole: return static_cast<std::uint32_t>(v.value);
    case MenuValue::number: { const auto d = std::bit_cast<double>(v.value); if (std::isfinite(d)) return d; break; }
    default: break;
    }
    return {};
}
std::string PromptKeys::text_at(std::uint64_t address) const {
    std::string out;
    for (char c = 0; address >= 0x100000 && out.size() < 95 && get(address + out.size(), c); out += c) {
        if (!c) return out;
        if (c < 32 || c > 126) break;
    }
    return {};
}
// Text the movie holds is behind another pointer, as far as we know. Before anything in the game
// follows it, this looks at one from outside, where a wrong guess does no harm.
bool PromptKeys::learn_text() {
    const auto until = host_.now() + wait_for_play;
    while (host_.go_on() && !stuck_ && host_.now() < until) {
        for (const auto& menu : list_menus(memory_, image_).menus) {
            if (!has_prompts(menu) || !host_.go_on() || stuck_) continue;
            const auto root = slot(), text = slot();
            if (!root || !text) return false;
            ask(MenuCall::Find, 0, root, "root");
            ask(MenuCall::Call, root, text, "toString");
            if (!perform(menu)) {
                if (!stuck_) for (const auto s : {root, text}) free_.push_back(s);  // nothing was done
                continue;
            }
            MenuValue v;
            if (!get(text, v) || (v.type & 0x3f) != MenuValue::text) continue;
            std::uint64_t inner = 0;
            const auto is = [&](std::uint64_t at) { return text_at(at).starts_with("[object "); };
            const std::uint32_t form = is(v.value) ? 1 : get(v.value, inner) && is(inner) ? 2 : 0;
            tell("text", ",\"form\":" + number(std::uint64_t{form}) + ",\"value\":" + number(std::uint64_t{v.type}));
            text_form_ = form;
            if (form) try_letting_go(menu, root, text);
            fast_ = fast_ && releases_ && form && !stuck_ && put(box_at_ + offsetof(AgentBox, covers), arena_ + covers_at) &&
                    put(box_at_ + offsetof(AgentBox, cover_count), static_cast<std::uint32_t>(most_covers)) && put(box_at_ + offsetof(AgentBox, ready), arena_ + ready_at);
            if (fast_) {
                make_ready();
                recipes_due_ = !send_recipes();
            }
            return form && !stuck_ && put(box_at_ + offsetof(AgentBox, text_form), form);
        }
        host_.wait(200);
    }
    return false;
}

// The places for values run out in some minutes of play unless they can be used again. In Scaleform
// a value lets go of what it holds when something else is written into it. Whether the function of
// this game does so is seen from the list that runs through the values: afterwards its neighbours
// must no longer name this place. If that cannot be seen, no place is ever used twice.
void PromptKeys::try_letting_go(const Menu& menu, std::uint64_t root, std::uint64_t value) {
    MenuValue v;
    if (!get(value, v)) return;
    const auto named = [&](std::uint64_t neighbour) {
        std::array<std::uint64_t, 2> link{};
        return neighbour >= 0x100000 && !(neighbour >> 47) && neighbour != value && get(neighbour, link) && (link[0] == value || link[1] == value);
    };
    const int before = named(v.link[0]) + named(v.link[1]);
    int after = -1;
    if (before) {
        tell("step", ",\"what\":\"letting go\"");
        ask(MenuCall::Get, root, value, "numChildren").release = 1;
        MenuValue now;
        if (perform(menu) && get(value, now) && !(now.type & MenuValue::managed) && now.type) after = named(v.link[0]) + named(v.link[1]);
    }
    releases_ = before && !after && put(box_at_ + offsetof(AgentBox, may_release), std::uint32_t{1});
    if (releases_) free_.push_back(value);
    tell("letting_go", ",\"ok\":" + yes(releases_) + ",\"before\":" + number(std::uint64_t(before)) + ",\"after\":" + std::to_string(after));
}
void PromptKeys::let_go(std::uint64_t root, std::uint64_t slot) {
    MenuValue v;
    if (!slot || !get(slot, v)) return;
    if (!(v.type & MenuValue::managed)) { free_.push_back(slot); return; }
    if (!releases_) return;  // held until the game ends
    ask(MenuCall::Get, root, slot, "numChildren").release = 1;
    leaving_.push_back(slot);
}

// Watches the menus there are, and no longer those that are gone.
void PromptKeys::find_menus() {
    const auto list = list_menus(memory_, image_);
    if (list.state != MenuList::State::Ok || list.broken) return;
    phone_open_ = std::any_of(list.menus.begin(), list.menus.end(), [](const Menu& m) { return m.name.find(",1379793,") != std::string::npos; });
    const auto at = [&](std::size_t i) { return arena_ + menus_at + i * sizeof(WatchedMenu); };
    const auto there = [&](const Menu& m) { return std::any_of(list.menus.begin(), list.menus.end(), [&](const Menu& o) { return same_menu(o, m); }); };
    for (std::size_t i = 0; i < watched_.size(); ++i) {
        if (!watched_[i].root || there(watched_[i].menu)) continue;
        // Only a movie that has emptied its values is really gone; the list may miss one for a moment.
        WatchNode n;
        const auto root = watched_[i].root;
        if (!get(node_at(root), n) || ((n.self.type | n.text.type) & MenuValue::managed)) continue;
        std::erase_if(icons_, [&](Icon& icon) {
            if (icon.root != root) return false;
            forget(icon);
            return true;
        });
        drop_pointers(root);
        if (put(at(i) + offsetof(WatchedMenu, on), std::uint32_t{2})) watched_[i].root = 0;
    }
    for (const bool prompts : {true, false}) {
        if (!prompts) came_ = true;  // all of the prompts' file are known now
        for (const auto& m : list.menus) {
            if (has_prompts(m) != prompts || std::any_of(watched_.begin(), watched_.end(), [&](const Watch& w) { return w.root && same_menu(w.menu, m); })) continue;
            // Only where places can be used again: without that, a HUD that keeps changing would use up all of them.
            if (!prompts && (!fast_ || std::count_if(watched_.begin(), watched_.end(), [](const Watch& w) { return w.root && !has_prompts(w.menu); }) >= most_other_menus)) return;
            const auto free = std::find_if(watched_.begin(), watched_.end(), [&](const Watch& w) {
                std::uint32_t on = 1;
                return !w.root && get(at(static_cast<std::size_t>(&w - watched_.data())) + offsetof(WatchedMenu, on), on) && !on;
            });
            const auto root = free == watched_.end() ? 0 : new_root();
            if (!root) return;
            const auto i = static_cast<std::size_t>(free - watched_.begin());
            WatchNode n;
            n.menu = root;
            WatchedMenu w;
            w.object = m.object;
            w.movie = m.movie;
            w.first = w.last = root;
            w.most = prompts ? 0 : most_of_others;
            std::uint32_t busy = 0;
            if (!get(box_at_ + offsetof(AgentBox, watching), busy) || busy || !put(node_at(root), n) || !put(at(i), w) || !put(at(i) + offsetof(WatchedMenu, on), std::uint32_t{1})) return;
            *free = {m, root, 0, 0, came_};
            tell("menu", ",\"movie\":" + number(m.movie) + ",\"name\":" + quoted(m.name));
        }
    }
}

// A place for the first object of a menu. When a menu closes, its movie empties it, and it can be used again.
std::uint32_t PromptKeys::new_root() {
    std::array<WatchedMenu, AgentBox::most_menus> menus;
    if (!get(arena_ + menus_at, menus)) return 0;
    for (std::uint32_t i = 1; i < roots_; ++i) {
        WatchNode n;
        if (std::none_of(menus.begin(), menus.end(), [&](const WatchedMenu& w) { return w.on && w.first == i; }) && get(node_at(i), n) &&
            !((n.self.type | n.text.type) & MenuValue::managed)) return i;
    }
    return roots_ <= AgentBox::most_menus * 8 ? roots_++ : 0;
}

void PromptKeys::read_news() {
    AgentBox box;
    std::array<WatchedMenu, AgentBox::most_menus> menus;
    if (!get(box_at_, box) || !get(arena_ + menus_at, menus)) return;
    for (std::size_t i = 0; i < watched_.size(); ++i)
        if (watched_[i].root && menus[i].passes != watched_[i].passes) { watched_[i].passes = menus[i].passes; watched_[i].shown = host_.now(); }
    if (box.found_count == found_) return;
    for (; found_ != box.found_count; ++found_) {
        std::uint32_t node = 0;
        if (!get(arena_ + found_at + found_ % AgentBox::ring * 4, node)) return;
        if (node && node < box.used) add_icon(node);
    }
    put(box_at_ + offsetof(AgentBox, found_read), found_);
}
// Whether the game's side has ended the pass it may have been in. What was taken back before is then no longer used.
bool PromptKeys::pass_over() {
    std::uint32_t busy = 1;
    for (int i = 0; i < 25; ++i) {
        if (get(box_at_ + offsetof(AgentBox, watching), busy) && !busy) return true;
        host_.wait(1);
    }
    return false;
}
void PromptKeys::forget(const Icon& icon) {
    if (icon.asked_off) {
        std::array<std::uint64_t, AgentBox::most_off> asked{};
        const auto places = box_at_ + offsetof(AgentBox, take_off);
        bool back = get(places, asked);
        for (std::size_t i = 0; i < asked.size(); ++i) if (asked[i] == icon.cover) back = put(places + i * 8, std::uint64_t{0}) && back;
        if (!back || !pass_over()) return;  // it may still be working on it: then nothing of this one is used again
    }
    for (const auto s : {icon.shape, icon.graphics}) if (s) free_.push_back(s);
    const auto& own = icon.kit.empty() ? icon.own : icon.kit;
    free_.insert(free_.end(), own.begin(), own.end());
    if (icon.cover) covers_[cover_index(icon.cover)] = false;
}
std::size_t PromptKeys::cover_index(std::uint64_t cover) const { return (cover - arena_ - covers_at) / sizeof(Cover); }

// Which key each button shows from now on. The game uses one half while the other is written, and all icons change in one pass.
bool PromptKeys::send_recipes() {
    std::uint32_t busy = 0;
    for (int i = 0; !get(box_at_ + offsetof(AgentBox, watching), busy) || busy; ++i) {  // it may still be reading the half from before
        if (i == 5) return false;
        host_.wait(1);
    }
    // On the way to a hold, first the hold, then the table; on the way back the table first. So a key that is there never changes for what only may open.
    if (pictures_.soon && !put(box_at_ + offsetof(AgentBox, hold), std::uint32_t{1})) return false;
    std::array<Recipe, Recipe::most * Recipe::tables> table{};
    std::vector<std::int32_t> shapes;
    std::map<std::string, std::uint64_t> placed;
    const auto to = arena_ + recipes_at + half_ * recipes_half;
    static const std::vector<ButtonPicture> none;
    const std::array<const std::vector<ButtonPicture>*, Recipe::tables> sets{&pictures_.now, pictures_.map.empty() ? &pictures_.now : &pictures_.map,
                                                                            pictures_.pair.empty() ? &pictures_.now : &pictures_.pair, pictures_.page_plain ? &none : &pictures_.page};
    // With very unusual keys there is not room for the map, too. It comes last: there are pictures for the page of the controller only
    // while Settings is open, and then no map is.
    static_assert(Recipe::tables == 4);
    const auto add = [&](std::size_t which, std::uint32_t button, const ButtonPicture& p) {
        if (button >= Recipe::most || p.shape.empty()) return;
        const auto [place, fresh] = placed.try_emplace(p.key, to + sizeof table + shapes.size() * sizeof(std::int32_t));
        if (fresh) {
            if (sizeof table + (shapes.size() + p.shape.size()) * sizeof(std::int32_t) > recipes_half) { placed.erase(place); return; }  // that button keeps the game's picture
            shapes.insert(shapes.end(), p.shape.begin(), p.shape.end());
        }
        auto id = std::find(ids_.begin(), ids_.end(), p.key);
        if (id == ids_.end()) id = ids_.insert(ids_.end(), p.key);
        table[button + which * Recipe::most] = {place->second, static_cast<std::uint32_t>(p.shape.size()), static_cast<std::uint32_t>(id - ids_.begin()) + 1};
    };
    for (const std::size_t which : {0u, 3u, 2u, 1u}) {
        for (const auto& p : *sets[which]) add(which, p.number, p);
        // Above the pages L1 and R1 are what they are in that menu, also over the controller and over a page with the game's pictures.
        for (const auto& p : which == KeyTable::Plain ? pictures_.now : *sets[which])
            if (p.number == l1 || p.number == r1) add(which, p.number == l1 ? Recipe::tab_left : Recipe::tab_right, p);
    }
    if (!put(to, table) || (!shapes.empty() && !put_bytes(to + sizeof table, Bytes(reinterpret_cast<const std::uint8_t*>(shapes.data()), shapes.size() * sizeof(std::int32_t)))) ||
        !put(box_at_ + offsetof(AgentBox, recipes), to)) return false;
    if (!pictures_.soon && !put(box_at_ + offsetof(AgentBox, hold), std::uint32_t{0})) return false;
    half_ ^= 1;
    return true;
}
void PromptKeys::make_ready() {
    std::uint32_t taken = 0;
    if (!fast_ || !get(box_at_ + offsetof(AgentBox, ready_taken), taken)) return;
    covers_.resize(most_covers);
    for (; given_ - taken < keep_ready; ++given_) {
        const auto free = std::find(covers_.begin(), covers_.end(), false);
        if (free == covers_.end() || (next_slot_ + slots_to_clean_up * sizeof(MenuValue) > nodes_ && free_.size() < slots_to_clean_up)) break;
        Cover c;
        c.state = Cover::Ready;
        c.shape = slot();
        c.graphics = slot();
        std::vector<std::uint64_t> kit;
        for (std::uint32_t i = 0; i < Cover::most; ++i) kit.push_back(c.own[i] = slot());
        const auto at = arena_ + covers_at + static_cast<std::uint64_t>(free - covers_.begin()) * sizeof(Cover);
        if (!c.shape || !c.graphics || std::find(kit.begin(), kit.end(), 0u) != kit.end() || !put(at, c) || !put(arena_ + ready_at + given_ % AgentBox::most_ready * 8, at) ||
            !put(box_at_ + offsetof(AgentBox, ready_given), given_ + 1)) {
            for (const auto s : {c.shape, c.graphics}) if (s) free_.push_back(s);
            for (const auto s : kit) if (s) free_.push_back(s);
            break;
        }
        *free = true;
        kits_[at] = std::move(kit);
    }
}
void PromptKeys::attach(Icon& icon, std::uint64_t cover, const Cover& c) {
    icon.kit = std::move(kits_[cover]);
    kits_.erase(cover);
    icon.cover = cover;
    icon.shape = c.shape;
    icon.graphics = c.graphics;
    icon.settled = true;
    icon.drawn = icon.changed = 0;
    if (icon.number < Recipe::most && std::find(begun_with_.begin(), begun_with_.end(), icon.number) == begun_with_.end()) {
        begun_with_.push_back(icon.number);
        tell("step", ",\"button\":" + number(std::uint64_t{icon.number}) + ",\"own\":" + std::to_string(c.children - 1));
    }
    follow(icon, c);
}
void PromptKeys::follow(Icon& icon, const Cover& c) {
    if (c.changed != icon.changed) {
        icon.changed = c.changed;
        if (told_++ < 5000) tell("changed", ",\"button\":" + number(std::uint64_t{icon.number}) + ",\"children\":" + std::to_string(c.children) + ",\"own\":" + number(std::uint64_t(std::popcount(c.hid))));
    }
    if (c.drawn == icon.drawn || c.drawn > ids_.size()) return;
    const bool again = !icon.key.empty();
    icon.drawn = c.drawn;
    icon.key = c.drawn ? ids_[c.drawn - 1] : "";
    count_ += c.drawn != 0;
    if (told_++ < 5000)
        tell("icon", ",\"button\":" + number(std::uint64_t{icon.number}) + ",\"movie\":" + number(icon.in.movie) + ",\"key\":" + quoted(icon.key) + ",\"ok\":true" +
                     (again ? ",\"again\":true" : "") + ",\"inside\":true,\"took\":0");
}
void PromptKeys::collect() {
    for (auto it = kits_.begin(); it != kits_.end();) {
        const auto at = it->first;
        Cover c;
        ++it;  // attach() takes this one out
        if (!get(at, c) || (c.state != Cover::Used && c.state != Cover::Over)) continue;
        WatchNode n;
        MenuValue shape;
        if (c.state == Cover::Used && !get(c.shape, shape)) continue;
        if (c.state == Cover::Used && (shape.type & MenuValue::managed)) {
            if (!get(node_at(c.node), n) || !(n.self.type & MenuValue::managed) || n.self.value != c.object) continue;  // read in the middle of a change
            auto icon = std::find_if(icons_.begin(), icons_.end(), [&](const Icon& i) { return i.node == c.node && i.root == c.menu; });
            if (icon == icons_.end()) { add_icon(c.node); continue; }  // it attaches it
            if (!icon->shape) attach(*icon, at, c);
            continue;
        }
        // It did not work, or its menu has closed since. A place that is still held is never given out again.
        for (const auto s : {c.shape, c.graphics}) free_.push_back(s);
        const auto kit = kits_.extract(at);
        free_.insert(free_.end(), kit.mapped().begin(), kit.mapped().end());
        covers_[cover_index(at)] = false;
    }
}
void PromptKeys::add_icon(std::uint32_t node) {
    WatchNode n;
    if (!get(node_at(node), n) || !(n.self.type & MenuValue::managed)) return;
    const auto in = std::find_if(watched_.begin(), watched_.end(), [&](const Watch& w) { return w.root && w.root == n.menu; });
    if (in == watched_.end()) return;
    // The game may take an icon away and bring the same one back, with our key still in it. The
    // values keep the objects alive, so the same address is the same icon.
    for (auto& icon : icons_) {
        if (icon.old || icon.root != n.menu || icon.object != n.self.value) continue;
        if (icon.node == node) return;
        if (!icon.kit.empty() && n.cover != icon.cover) continue;  // its key was taken off before it came back
        std::swap(icon.node, node);
        icon.gone = 0;
        if (icon.kit.empty()) icon.settled = false;  // the situation may be another by now
        if (icon.cover && icon.cover != n.cover) put(node_at(icon.node) + offsetof(WatchNode, cover), icon.cover);
        Icon left;  // only to give the old node back
        left.node = node;
        left.root = n.menu;
        left.in = in->menu;
        left.object = n.self.value;
        left.gone = 1;
        left.settled = left.old = true;
        icons_.push_back(std::move(left));
        return;
    }
    std::uint64_t text = n.text.value;  // an address can look like text itself: go by what learn_text() found
    if (text_form_ == 2 && !get(text, text)) return;
    auto kind = text_at(text);
    if (kind.ends_with(']')) kind.pop_back();
    const auto which = button(kind);
    Icon icon;
    icon.node = node;
    icon.root = n.menu;
    icon.in = in->menu;
    icon.number = which.value_or(0);
    icon.object = n.self.value;
    icon.settled = !which;
    icon.since = host_.now();
    if (Cover c; n.cover && kits_.contains(n.cover) && get(n.cover, c) && c.state == Cover::Used && c.node == icon.node) attach(icon, n.cover, c);
    icons_.push_back(std::move(icon));
}
const ButtonPicture* PromptKeys::wanted(const Icon& icon) const {
    const auto p = std::find_if(pictures_.now.begin(), pictures_.now.end(), [&](const ButtonPicture& b) { return b.number == icon.number; });
    return p == pictures_.now.end() || (!fast_ && (pictures_.soon || p->shape.size() > most_from_outside)) ? nullptr : &*p;
}
void PromptKeys::tend_icons() {
    std::array<std::uint32_t, AgentBox::most_let_go> leaving{};
    bool leaving_read = false;
    // One that comes back later is only given its key anew, in the same pass.
    const bool scarce = fast_ && std::count(covers_.begin(), covers_.end(), true) > static_cast<std::ptrdiff_t>(most_covers / 2);
    std::erase_if(icons_, [&](Icon& icon) {
        if (stuck_ || !host_.go_on()) return false;
        if (icon.gone && !releases_) return false;  // kept, to put it back at the end
        WatchNode n;
        if (!get(node_at(icon.node), n)) return false;
        if (!(n.self.type & MenuValue::managed) || n.self.value != icon.object || n.menu != icon.root) {  // its movie was emptied, and the node may be another's by now
            forget(icon);
            return true;
        }
        const auto now = host_.now();
        if ((n.flags & WatchNode::Gone) && !icon.gone) icon.gone = now;
        if (icon.tab && n.flags >> WatchNode::number_shift == icon.number) number_tab(icon);  // it is in another node now, or the game wrote at the same time
        icon.visible = !(n.flags & (WatchNode::Hidden | WatchNode::Skipped));
        const auto in = std::find_if(watched_.begin(), watched_.end(), [&](const Watch& w) { return w.root == icon.root; });
        if (in == watched_.end() || now - in->shown > still_shown || now < icon.retry || play_state() != free_roam) return false;
        if (icon.gone) {
            if (!(n.flags & WatchNode::Gone)) return false;  // still in the list
            if (now - icon.gone < (scarce ? soon_back : may_come_back)) return false;
            if (!leaving_read) leaving_read = get(box_at_ + offsetof(AgentBox, let_go), leaving);
            const auto place = std::find(leaving.begin(), leaving.end(), 0u);
            if (!leaving_read || place == leaving.end()) return false;
            if (icon.kit.empty() && fast_ && n.cover) return false;  // see collect()
            if (!icon.kit.empty() && !taken_off(icon)) return false;
            if (icon.shape && !put_away(icon)) { icon.retry = now + 500; return false; }
            *place = icon.node;
            const auto offset = offsetof(AgentBox, let_go) + static_cast<std::size_t>(place - leaving.begin()) * 4;
            if (!put(box_at_ + offset, icon.node)) return false;
            ++put_away_;
            return true;
        }
        if (n.flags & (WatchNode::Hidden | WatchNode::Skipped)) return false;
        Done done = Done::Yes;
        Cover drawn;
        if (!icon.kit.empty()) {
            if (!get(icon.cover, drawn)) return false;
            follow(icon, drawn);
            return false;
        }
        if (fast_) {  // the game's side does it; see collect()
            if (!icon.settled && !wanted(icon)) paint(icon, n, nullptr);  // only says so
            return false;
        }
        if (!icon.settled) done = paint(icon, n, wanted(icon));
        else if (Cover c; icon.cover && get(icon.cover, c) && c.changed) done = look_again(icon);
        else return false;
        icon.settled = done != Done::Later;
        if (done == Done::Later) icon.retry = host_.now() + 100;
        return false;
    });
}

// Whether one of these pictures is on the screen.
bool PromptKeys::shows(std::initializer_list<unsigned> numbers) const {
    const auto now = host_.now();
    return std::any_of(icons_.begin(), icons_.end(), [&](const Icon& i) {
        return i.visible && !i.gone && !i.old && std::find(numbers.begin(), numbers.end(), i.number) != numbers.end() &&
               std::any_of(watched_.begin(), watched_.end(), [&](const Watch& w) { return w.root && w.root == i.root && now - w.shown <= still_shown; });
    });
}
bool PromptKeys::both_triggers() const {
    const auto now = host_.now();
    return std::any_of(watched_.begin(), watched_.end(), [&](const Watch& w) {
        if (!w.root || now - w.shown > still_shown) return false;
        std::uint64_t seen = 0;
        for (const auto& i : icons_) if (i.root == w.root && i.visible && !i.gone && !i.old && i.number < 64) seen |= std::uint64_t{1} << i.number;
        constexpr std::uint64_t needs = std::uint64_t{1} << 31 | std::uint64_t{1} << 35 | std::uint64_t{1} << 37;
        constexpr std::uint64_t others = std::uint64_t{0b10111} << 32 & ~(std::uint64_t{1} << 35);  // 32, 33, 34, 36: also there when it is about weapons
        return (seen & needs) == needs && !(seen & others);
    });
}
bool PromptKeys::list_shown() const {
    const auto now = host_.now();
    return std::any_of(watched_.begin(), watched_.end(), [&](const Watch& w) {
        if (!w.root || !has_prompts(w.menu) || now - w.shown > still_shown) return false;
        std::uint64_t seen = 0;
        for (const auto& i : icons_) if (i.root == w.root && i.visible && !i.gone && !i.old && i.number < 64) seen |= std::uint64_t{1} << i.number;
        constexpr std::uint64_t needs = std::uint64_t{0b11} << 30;                                                    // Cross and Circle
        constexpr std::uint64_t allowed = needs | std::uint64_t{0xff} << 4 | std::uint64_t{0b100011} << 32;  // the D-pad, Square, Triangle, and R2, which zooms at a cash machine
        return (seen & needs) == needs && !(seen & ~allowed);
    });
}
// Which L1 and R1 are the ones above the pages. The controller on the page "Control Scheme" has both again, in the same menu and with
// other keys, but it comes after them: in all six openings in the owner's log by one round of this program at least. So they have their
// numbers before it is there. If anything of the controller was first, nobody knows, and all stays as it is.
void PromptKeys::know_tabs(std::uint32_t root) {
    std::array<Icon*, 2> first{};
    for (auto& icon : icons_) {
        if (icon.root != root || icon.gone || icon.old) continue;
        if (icon.number == l1 || icon.number == r1) {
            auto*& place = first[icon.number == r1];
            if (!place) place = &icon;
        } else if (icon.number < 64 && (KeyTable::others >> icon.number & 1)) break;
        if (first[0] && first[1]) break;
    }
    if (!first[0] || !first[1]) return;
    for (auto* icon : first) if (!std::exchange(icon->tab, true)) number_tab(*icon);
}
void PromptKeys::number_tab(const Icon& icon) {
    WatchNode n;
    const auto at = node_at(icon.node);
    if (!get(at, n) || !(n.self.type & MenuValue::managed) || n.self.value != icon.object || n.menu != icon.root || !(n.flags & WatchNode::Button)) return;
    // Only the upper half, which the game's side writes once. The lower one it changes all the time.
    static_assert(WatchNode::number_shift == 16 && std::endian::native == std::endian::little);
    put(at + offsetof(WatchNode, flags) + 2, static_cast<std::uint16_t>(icon.number == l1 ? Recipe::tab_left : Recipe::tab_right));
}
// What a menu shows, once seen: L1 and R1 above its pages, or a list for the D-pad. And whether its page is to keep the game's
// pictures, while the line at the bottom, which is another menu, keeps our keys.
void PromptKeys::know_menus() {
    for (std::size_t i = 0; i < watched_.size(); ++i) {
        auto& w = watched_[i];
        if (!w.root) continue;
        const auto has = [&](unsigned number) {
            return std::any_of(icons_.begin(), icons_.end(), [&](const Icon& icon) { return icon.root == w.root && icon.number == number && icon.visible && !icon.gone && !icon.old; });
        };
        const bool pages = has(l1) && has(r1);
        if (fast_ && has_prompts(w.menu)) know_tabs(w.root);
        // The pages of shops leave Square, Triangle, L2 and R2 to the line at the bottom. A display that has them is the usual one, which the
        // game makes anew after loading, and which has L1 and R1 for weapons.
        w.hud = w.hud || has(32) || has(33) || has(35) || has(37);
        w.tabs = w.tabs || (has_prompts(w.menu) && pages);
        w.lists = w.lists || (has_prompts(w.menu) && (pages || has(10) || has(11)));
        const bool plain = fast_ && pictures_.page_plain && (w.plain || (pages && has_prompts(w.menu)));
        const std::uint32_t table = plain ? KeyTable::Plain | KeyTable::Fixed : KeyTable::Now;
        if (plain != w.plain && put(arena_ + menus_at + i * sizeof(WatchedMenu) + offsetof(WatchedMenu, table), table)) w.plain = plain;
    }
}
// The line of prompts at the bottom of the map has L3 and R3 next to Square, however the map was
// opened. The page with the controller on it has them too, but also the others, of which some are
// there at any time; the line below it has Triangle. A published guide says that R3 depends on the
// zoom, so one of the two is enough to go on.
bool PromptKeys::map_shown() {
    constexpr unsigned others[] = {4, 5, 6, 7, 17, 26, 33, 35, 37, 38, 39};
    const auto now = host_.now();
    if (now - std::exchange(map_looked_, now) >= map_closed) {  // what was on the screen since is not known
        map_open_ = false;
        map_since_.reset();
    }
    const bool there = std::any_of(watched_.begin(), watched_.end(), [&](const Watch& w) {
        if (!w.root || now - w.shown > still_shown) return false;
        const auto has = [&](unsigned number) {
            return std::any_of(icons_.begin(), icons_.end(), [&](const Icon& i) { return i.root == w.root && i.number == number && i.visible && !i.gone && !i.old; });
        };
        return has(32) && (has(16) || (map_open_ && has(25))) && std::none_of(std::begin(others), std::end(others), has);
    });
    // To open it they have to stay without a break; once open, a short break does not close it.
    if (there == map_open_) map_since_.reset();
    else if (!map_since_) map_since_ = now;
    else if (now - *map_since_ >= (map_open_ ? map_closed : map_opened)) {
        map_open_ = there;
        map_since_.reset();
    }
    return map_open_;
}

bool PromptKeys::set_cover(Icon& icon, std::int32_t children) {
    if (!icon.cover) {
        covers_.resize(most_covers);
        const auto free = std::find(covers_.begin(), covers_.end(), false);
        if (free == covers_.end()) return false;
        *free = true;
        icon.cover = arena_ + covers_at + static_cast<std::uint64_t>(free - covers_.begin()) * sizeof(Cover);
    }
    Cover c;
    for (std::size_t i = 0; i < std::min<std::size_t>(icon.own.size(), Cover::most); ++i) c.own[i] = icon.own[i];
    c.children = children;
    const auto at = node_at(icon.node) + offsetof(WatchNode, cover);
    return put(at, std::uint64_t{0}) && put(icon.cover, c) && put(at, icon.cover);
}
void PromptKeys::drop_cover(Icon& icon) {
    if (!icon.cover || !put(node_at(icon.node) + offsetof(WatchNode, cover), std::uint64_t{0})) return;
    covers_[cover_index(icon.cover)] = false;
    icon.cover = 0;
}
void PromptKeys::ask_shape(std::uint64_t graphics, std::span<const std::int32_t> shape) {
    for (std::size_t i = 0; i + 2 <= shape.size();) {
        ask(MenuCall::Call, graphics, 0, "beginFill", {double(shape[i]), 1});
        const auto lines = shape[i + 1];
        i += 2;
        for (int l = 0; l < lines; ++l) {
            const auto points = static_cast<std::size_t>(shape[i++]);
            for (std::size_t k = 0; k <= points; ++k) {
                const auto at = i + k % points * 2;
                ask(MenuCall::Call, graphics, 0, k ? "lineTo" : "moveTo", {shape[at] / 16.0, shape[at + 1] / 16.0});
            }
            i += points * 2;
        }
        ask(MenuCall::Call, graphics, 0, "endFill");
    }
}

PromptKeys::Done PromptKeys::paint(Icon& icon, const WatchNode& node, const ButtonPicture* picture) {
    const std::string key = picture ? picture->key : "";
    if (key == icon.key && (icon.shape || key.empty())) {
        if (key.empty() && !icon.shape && !std::exchange(icon.told, true) && told_++ < 5000)
            tell("icon", ",\"button\":" + number(std::uint64_t{icon.number}) + ",\"movie\":" + number(icon.in.movie) + ",\"key\":\"\"");
        return Done::Yes;
    }
    const auto say = [&](const std::string& more) {
        if (told_++ < 5000) tell("icon", ",\"button\":" + number(std::uint64_t{icon.number}) + ",\"movie\":" + number(icon.in.movie) + ",\"key\":" + quoted(key) + more);
    };
    const auto fail = [&](const char* why) {
        if (++icon.failures < most_failures) { icon.retry = host_.now() + 500; return Done::Later; }
        say(",\"ok\":false,\"why\":" + quoted(why));
        return Done::Never;
    };
    const auto at = node_at(icon.node) + offsetof(WatchNode, self);
    if (icon.shape) {  // another key, or the picture of the game again: nothing new is needed
        if (!picture) drop_cover(icon);
        for (const auto s : icon.own) ask_visible(s, !picture);
        ask(MenuCall::Call, icon.graphics, 0, "clear");
        if (picture) ask_shape(icon.graphics, picture->shape);
        ask_visible(icon.shape, picture != nullptr);
        const auto count = slot();
        if (!count) return fail("room");
        ask(MenuCall::Get, at, count, "numChildren");
        if (!perform(icon.in)) { free_.push_back(count); return stuck_ ? Done::Never : Done::Later; }
        const auto children = take_number(count);
        if (picture && !icon.cover) set_cover(icon, static_cast<std::int32_t>(children.value_or(0)));
        icon.key = key;
        say(",\"ok\":true,\"again\":true,\"took\":" + number(host_.now() - icon.since));
        count_ += picture != nullptr;
        return Done::Yes;
    }
    if (next_slot_ + slots_to_clean_up * sizeof(MenuValue) > nodes_ && free_.size() < slots_to_clean_up) return fail("room");
    icon.shape = slot();
    icon.graphics = slot();
    const auto before = slot(), after = slot();
    std::vector<std::uint64_t> seen;
    for (int i = 0; i < std::min<int>(node.children, Cover::most); ++i) { icon.own.push_back(slot()); seen.push_back(slot()); }
    const auto undo = [&] {  // nothing was done
        for (const auto s : {icon.shape, icon.graphics, before, after}) if (s) free_.push_back(s);
        for (const auto* v : {&icon.own, &seen}) for (const auto s : *v) if (s) free_.push_back(s);
        icon.shape = icon.graphics = 0;
        icon.own.clear();
    };
    const auto none = [](const auto& v) { return std::find(v.begin(), v.end(), 0u) != v.end(); };
    if (!icon.shape || !icon.graphics || !before || !after || none(icon.own) || none(seen)) { undo(); return fail("room"); }
    if (std::find(begun_with_.begin(), begun_with_.end(), icon.number) == begun_with_.end()) {  // should the game end here, the log says at what
        begun_with_.push_back(icon.number);
        tell("step", ",\"button\":" + number(std::uint64_t{icon.number}) + ",\"own\":" + number(std::uint64_t{icon.own.size()}));
    }
    // What a function answers is not trusted: creating an object returns nothing in Scaleform, so
    // that answer is chance. A call without its object is left out, and the children are counted.
    ask(MenuCall::Get, at, before, "numChildren");
    ask(MenuCall::Create, 0, icon.shape, "flash.display.Shape");
    ask(MenuCall::Get, icon.shape, icon.graphics, "graphics");
    ask_shape(icon.graphics, picture->shape);
    // Last: nothing half drawn is ever shown. The game's own picture is hidden, as wide keys do not cover it.
    for (std::size_t i = 0; i < icon.own.size(); ++i) {
        ask(MenuCall::Call, at, icon.own[i], "getChildAt", {double(i)});
        ask(MenuCall::Get, icon.own[i], seen[i], "visible");
        ask_visible(icon.own[i], false);
        calls_.back().needs = icon.graphics;
    }
    ask(MenuCall::Call, at, 0, "addChild", {}, icon.shape).needs = icon.graphics;
    ask(MenuCall::Get, at, after, "numChildren");
    if (!perform(icon.in)) {
        if (stuck_) { say(",\"ok\":false,\"why\":\"stuck\""); return Done::Never; }
        undo();
        return Done::Later;
    }
    const auto a = take_number(before), b = take_number(after);
    const bool ok = a && b && *b == *a + 1;
    const auto root = node_at(icon.root) + offsetof(WatchNode, self);
    for (std::size_t i = seen.size(); i--;)
        if (take_number(seen[i]) == 0.0) {  // was hidden already, and stays so
            let_go(root, icon.own[i]);
            icon.own.erase(icon.own.begin() + std::ptrdiff_t(i));
        }
    if (!ok) {
        for (const auto s : icon.own) { ask_visible(s, true); let_go(root, s); }
        ask_visible(icon.shape, false);
        for (const auto s : {icon.shape, icon.graphics}) let_go(root, s);
        perform(icon.in);
        icon.shape = icon.graphics = 0;
        icon.own.clear();
        return fail("not_added");
    }
    icon.key = key;
    set_cover(icon, static_cast<std::int32_t>(*b));
    ++count_;
    say(",\"ok\":true,\"took\":" + number(host_.now() - icon.since));
    return Done::Yes;
}
PromptKeys::Done PromptKeys::look_again(Icon& icon) {
    const auto at = node_at(icon.node) + offsetof(WatchNode, self), root = node_at(icon.root) + offsetof(WatchNode, self);
    const auto count = slot();
    if (!count) return Done::Never;
    ask(MenuCall::Get, at, count, "numChildren");
    if (!perform(icon.in)) { free_.push_back(count); return Done::Later; }
    const auto children = static_cast<int>(take_number(count).value_or(0));
    std::vector<std::uint64_t> kids, seen;
    for (int i = 0; i < std::min<int>(children, Cover::most + 1); ++i) { kids.push_back(slot()); seen.push_back(slot()); }
    for (std::size_t i = 0; i < kids.size(); ++i) {
        if (!kids[i] || !seen[i]) { free_.insert(free_.end(), kids.begin(), kids.end()); free_.insert(free_.end(), seen.begin(), seen.end()); std::erase(free_, 0u); calls_.clear(); names_.clear(); args_.clear(); return Done::Never; }
        ask(MenuCall::Call, at, kids[i], "getChildAt", {double(i)});
        ask(MenuCall::Get, kids[i], seen[i], "visible");
    }
    if (!kids.empty() && !perform(icon.in)) { free_.insert(free_.end(), kids.begin(), kids.end()); free_.insert(free_.end(), seen.begin(), seen.end()); return Done::Later; }

    const auto object = [&](std::uint64_t slot) { MenuValue v; return get(slot, v) && (v.type & MenuValue::managed) ? v.value : 0; };
    const auto key = object(icon.shape);
    std::vector<std::uint64_t> own, now;
    for (std::size_t i = 0; i < kids.size(); ++i) {
        const auto it = object(kids[i]);
        const auto shown = take_number(seen[i]);
        const auto known = std::find_if(icon.own.begin(), icon.own.end(), [&](std::uint64_t s) { return object(s) == it; });
        if (it && it != key && known != icon.own.end()) { own.push_back(*known); icon.own.erase(known); now.push_back(kids[i]); }
        else if (it && it != key && shown != 0.0) { own.push_back(kids[i]); ask_visible(kids[i], false); }  // new, or replaced by the game
        else now.push_back(kids[i]);
    }
    for (const auto s : icon.own) { ask_visible(s, true); now.push_back(s); }  // no longer in it: leave it as the game had it
    icon.own = own;
    ask(MenuCall::Call, at, 0, "addChild", {}, icon.shape).needs = icon.graphics;  // to the front, also when it is there already
    const auto after = slot();
    if (after) ask(MenuCall::Get, at, after, "numChildren");
    for (const auto s : now) let_go(root, s);
    if (!perform(icon.in)) { if (after) free_.push_back(after); return Done::Later; }
    set_cover(icon, static_cast<std::int32_t>(take_number(after).value_or(children)));
    if (told_++ < 5000) tell("changed", ",\"button\":" + number(std::uint64_t{icon.number}) + ",\"children\":" + number(std::uint64_t(children)) + ",\"own\":" + number(std::uint64_t{own.size()}));
    return Done::Yes;
}
bool PromptKeys::taken_off(Icon& icon) {
    Cover c;
    if (!get(icon.cover, c)) return false;
    if (c.state == Cover::Over) {
        for (const auto s : {icon.shape, icon.graphics}) free_.push_back(s);
        free_.insert(free_.end(), icon.kit.begin(), icon.kit.end());
        icon.kit.clear();
        covers_[cover_index(icon.cover)] = false;
        icon.cover = icon.shape = icon.graphics = 0;
        return true;
    }
    std::array<std::uint64_t, AgentBox::most_off> asked{};
    const auto at = box_at_ + offsetof(AgentBox, take_off);
    if (!get(at, asked) || std::find(asked.begin(), asked.end(), icon.cover) != asked.end()) return false;
    const auto place = std::find(asked.begin(), asked.end(), 0u);
    icon.asked_off = place != asked.end() && put(at + static_cast<std::size_t>(place - asked.begin()) * 8, icon.cover);
    return false;
}
bool PromptKeys::put_away(Icon& icon) {
    const auto root = node_at(icon.root) + offsetof(WatchNode, self);
    drop_cover(icon);
    for (const auto s : icon.own) { ask_visible(s, true); let_go(root, s); }
    ask(MenuCall::Call, icon.graphics, 0, "clear");
    ask_visible(icon.shape, false);
    for (const auto s : {icon.graphics, icon.shape}) let_go(root, s);
    if (!perform(icon.in)) return false;
    icon.shape = icon.graphics = 0;
    icon.own.clear();
    return true;
}
void PromptKeys::hide() {
    for (auto& icon : icons_) {  // the game's side has stopped: what it hid is shown again from here
        Cover c;
        if (icon.kit.empty()) continue;
        bool read = false;
        for (int i = 0; i < 10 && !(read = get(icon.cover, c)); ++i) host_.wait(4);
        if (!read || c.state == Cover::Over) icon.shape = 0;  // not known what to show again: rather the key than nothing
        for (std::uint32_t k = 0; k < Cover::most; ++k) if (c.hid & 1u << k) icon.own.push_back(c.own[k]);
    }
    std::erase_if(icons_, [](const Icon& i) { return !i.shape; });
    for (const auto& p : pointers_) {  // taken away in the same manner
        WatchNode n;
        MenuValue shape;
        if (!p.shape || !get(node_at(p.root), n) || !get(p.shape, shape) || !(shape.type & MenuValue::managed)) continue;  // its movie was made anew
        Icon icon;
        icon.node = icon.root = p.root;
        icon.in = p.in;
        icon.object = n.self.value;
        icon.shape = p.shape;
        icon.graphics = p.graphics;
        icons_.push_back(std::move(icon));
    }
    pointers_.clear();
    if (icons_.empty()) { tell("hidden", ",\"hidden\":0,\"gone\":0,\"left\":0"); return; }
    for (int i = 0; i < 100 && play_state() != free_roam && host_.game_runs(); ++i) host_.wait(200);
    std::uint64_t hidden = 0, gone = 0, left = 0;
    const auto list = list_menus(memory_, image_);
    // Icons that were taken away count too: the game may bring them back.
    std::erase_if(icons_, [&](const Icon& icon) {
        WatchNode n;
        const bool there = get(node_at(icon.node), n) && (n.self.type & MenuValue::managed) &&
                           std::any_of(list.menus.begin(), list.menus.end(), [&](const Menu& m) { return same_menu(m, icon.in); });
        gone += !there;
        return !there;
    });
    // A menu that is not on screen at the moment gets a few more chances.
    for (int round = 0; round < 8 && !icons_.empty() && !stuck_ && host_.game_runs(); ++round) {
        if (round) host_.wait(1000);
        std::vector<Icon> later;
        while (!icons_.empty()) {
            const auto menu = icons_.back().in;
            std::vector<Icon> batch, rest;
            std::vector<std::uint64_t> now;
            for (auto& icon : icons_) {
                if (!same_menu(icon.in, menu) || calls_.size() + 3 + icon.own.size() > most_calls) { rest.push_back(icon); continue; }
                for (const auto s : icon.own) ask_visible(s, true);
                ask(MenuCall::Call, icon.graphics, 0, "clear");
                ask_visible(icon.shape, false);
                now.push_back(slot());
                if (now.back()) ask(MenuCall::Get, icon.shape, now.back(), "visible");
                batch.push_back(icon);
            }
            const bool done = perform(menu);
            for (const auto s : now) {
                const auto shown = take_number(s);
                if (done) ++(shown == 0.0 ? hidden : left);
            }
            if (!done) {  // the others in it would only wait as long
                later.insert(later.end(), batch.begin(), batch.end());
                std::erase_if(rest, [&](const Icon& i) { if (!same_menu(i.in, menu)) return false; later.push_back(i); return true; });
            }
            icons_ = std::move(rest);
        }
        icons_ = std::move(later);
    }
    left += icons_.size();
    icons_.clear();
    tell("hidden", ",\"hidden\":" + number(hidden) + ",\"gone\":" + number(gone) + ",\"left\":" + number(left));
}

void PromptKeys::drop_pointers(std::uint32_t root) {
    const bool free = steady_.root != root || steady(nullptr);  // otherwise the game may still move what lies there
    std::erase_if(pointers_, [&](const Pointer& p) {
        if (p.root != root) return false;
        if (!free) return true;
        for (const auto s : {p.shape, p.graphics}) if (s) free_.push_back(s);  // slot() takes none that is still held
        return true;
    });
    if (pointer_root_ == root) pointer_root_ = 0;
}
// The one with the most prompts that can be seen comes first: that is the page the player is on.
std::uint32_t PromptKeys::pointer_menu(unsigned layer) {
    struct Choice { std::uint32_t root; std::ptrdiff_t icons; bool prompts; };
    std::vector<Choice> all;
    const auto now = host_.now();
    for (const auto& w : watched_) {
        MenuValue v;
        if (!w.root || now - w.shown > still_shown || !get(node_at(w.root) + offsetof(WatchNode, self), v) || !(v.type & MenuValue::managed)) continue;
        all.push_back({w.root, std::count_if(icons_.begin(), icons_.end(), [&](const Icon& i) { return i.root == w.root && i.visible && !i.gone && !i.old; }), has_prompts(w.menu)});
    }
    if (all.empty()) return 0;
    if (layer == pointer_layer_ && std::any_of(all.begin(), all.end(), [&](const Choice& c) { return c.root == pointer_root_; })) return pointer_root_;  // it does not jump about
    std::stable_sort(all.begin(), all.end(), [](const Choice& a, const Choice& b) { return std::pair(a.prompts, a.icons) > std::pair(b.prompts, b.icons); });
    std::size_t next = 0;
    if (layer != pointer_layer_) {  // from the one it is in to the one after that
        const auto is = std::find_if(all.begin(), all.end(), [&](const Choice& c) { return c.root == pointer_root_; });
        if (is != all.end()) next = (static_cast<std::size_t>(is - all.begin()) + 1) % all.size();
    }
    pointer_layer_ = layer;
    return all[next].root;
}
// The game makes its menus for the resolution it runs at, 3840 by 2160 in the copies of 2026-12-27.
std::array<double, 2> PromptKeys::size_of(const Menu& menu) const {
    std::array<float, 2> size{};
    if (get(menu.object + menu_size_at, size) && size[0] >= 640 && size[0] <= 7680 && size[1] >= 360 && size[1] <= 4320) return {size[0], size[1]};
    return {3840, 2160};
}
bool PromptKeys::steady(const Pointer* p) {
    steady_.on = false;
    if (steady_.root) {
        if (!put(box_at_ + offsetof(AgentBox, pointer), std::uint64_t{0}) || !pass_over()) return false;
        steady_.root = 0;
    }
    if (!p) return true;
    PointerList list;
    const auto at = arena_ + pointer_at;
    list.object = p->in.object;
    list.movie = p->in.movie;
    for (std::size_t i = 0; i < 2; ++i) {
        list.calls[i].kind = MenuCall::Set;
        list.calls[i].count = 1;
        list.calls[i].object = p->shape;
        list.calls[i].name = arena_ + pointer_at + sizeof(PointerList) + i * 2;
        list.calls[i].args = at + offsetof(PointerList, at) + i * sizeof(MenuValue);
        list.at[i].type = MenuValue::number;
    }
    list.at[0].value = std::bit_cast<std::uint64_t>(steady_.at.x * p->width / 1920);
    list.at[1].value = std::bit_cast<std::uint64_t>(steady_.at.y * p->height / 1080);
    constexpr std::array<char, 4> names{'x', 0, 'y', 0};
    if (!put(at, list) || !put(at + sizeof list, names)) return false;
    steady_.root = p->root;
    if (!put(box_at_ + offsetof(AgentBox, pointer), at)) return false;
    steady_ = {true, p->root, p->width, p->height, steady_.at, {list.at[0], list.at[1]}};
    return true;
}
void PromptKeys::follow_pointer() {
    if (!host_.pointer) return;
    const auto want = host_.pointer();
    if (want && want->click) answer_click(*want->click);
    if (!steady_.on) return;
    if (!want || !want->shown || (want->x == steady_.at.x && want->y == steady_.at.y)) return;
    steady_.at = *want;
    steady_.values[0].value = std::bit_cast<std::uint64_t>(want->x * steady_.width / 1920);
    steady_.values[1].value = std::bit_cast<std::uint64_t>(want->y * steady_.height / 1080);
    if (put(arena_ + pointer_at + offsetof(PointerList, at), steady_.values)) ++pointer_moves_;
}
// Also in the middle of other work, as each press of the player's side waits for it.
void PromptKeys::answer_click(const ClickAt& click) {
    if (!host_.row || answering_) return;
    const auto now = host_.now();
    const bool asked = clicked_ && *clicked_ == click;
    if (asked && now - answered_at_ < click_every) return;
    answering_ = true;
    if (!clicked_ || clicked_->id != click.id) rows_next_ = 0;
    const auto answer = menu_rows_.answer(click);
    if (!asked || answer.way != answered_.way) click_told_ = false;
    clicked_ = click;
    answered_ = answer;
    answered_at_ = now;
    host_.row(answer);
    answering_ = false;
}
void PromptKeys::tell_click() {
    if (std::exchange(click_told_, true) || !clicked_) return;
    const auto& said = menu_rows_.said();
    const auto place = [](const char* name, const std::optional<MenuRows::Row>& r) {
        return r ? ",\"" + std::string(name) + "\":[" + std::to_string(std::lround(r->box.left)) + "," + std::to_string(std::lround(r->box.top)) + "," + std::to_string(std::lround(r->box.right)) + "," +
                       std::to_string(std::lround(r->box.bottom)) + "," + number(std::uint64_t{r->name}) + "]" : std::string();
    };
    std::string there;  // what is there that has no sign of being chosen we know, the innermost first, and what its parts hold
    if (answered_.way == ClickWay::None) {
        std::vector<const MenuRows::Other*> all;
        for (const auto& o : menu_rows_.others()) if (o.seen.has(clicked_->x * 2, clicked_->y * 2)) all.push_back(&o);
        const auto size = [](const MenuRows::Box& b) { return (b.right - b.left) * (b.bottom - b.top); };
        std::stable_sort(all.begin(), all.end(), [&](const auto* l, const auto* r) { return size(l->seen) < size(r->seen); });
        for (std::size_t i = 0; i < std::min(all.size(), most_told_there); ++i) {
            const auto& o = *all[i];
            there += (there.empty() ? "[" : ",[") + std::to_string(std::lround(o.seen.left)) + "," + std::to_string(std::lround(o.seen.top)) + "," + std::to_string(std::lround(o.seen.right)) + "," + std::to_string(std::lround(o.seen.bottom));
            for (const auto& part : o.parts) {
                std::array<std::uint8_t, 0x28> raw{};
                there += ",[" + number(std::uint64_t{part.kind}) + ",\"";
                constexpr const char* digits = "0123456789abcdef";
                if (memory_.read(part.at + 0x38, raw)) for (const auto byte : raw) { there += digits[byte >> 4]; there += digits[byte & 15]; }
                there += "\"]";
            }
            there += "]";
        }
    }
    tell("click", ",\"id\":" + number(std::uint64_t{clicked_->id}) + ",\"step\":" + number(std::uint64_t{clicked_->step}) + ",\"x\":" + number(static_cast<std::uint64_t>(clicked_->x)) + ",\"y\":" + number(static_cast<std::uint64_t>(clicked_->y)) +
                  ",\"way\":" + quoted(click_way_id(answered_.way)) + ",\"why\":" + quoted(said.why) + place("chosen", said.chosen) + place("wanted", said.wanted) + (there.empty() ? "" : ",\"there\":[" + there + "]"));
}
void PromptKeys::tend_rows() {
    if (!host_.row || !host_.pointer || stuck_) return;
    const auto want = host_.pointer();
    if (!want || !want->shown) {
        menu_rows_.forget();
        rows_next_ = 0;
        tell_click();
        return;
    }
    const auto now = host_.now();
    if (!menu_rows_.looking() && now >= rows_next_) {
        const auto list = list_menus(memory_, image_);
        if (list.state != MenuList::State::Ok) return;
        rows_since_ = now;
        menu_rows_.begin(list);
    }
    const auto most = want->click ? rows_at_most_for_a_click : rows_at_most;
    if (menu_rows_.look([&] { return host_.now() - now < most; })) {
        rows_next_ = host_.now() + rows_every;
        const auto& c = menu_rows_.count();
        const auto on = std::count_if(menu_rows_.rows().begin(), menu_rows_.rows().end(), [](const MenuRows::Row& r) { return r.chosen; });
        const auto is = ",\"screens\":" + number(std::uint64_t{c.screens}) + ",\"rows\":" + number(std::uint64_t{menu_rows_.rows().size()}) + ",\"chosen\":" + number(static_cast<std::uint64_t>(on)) + ",\"full\":" + yes(c.full);
        if (std::exchange(rows_told_, is) != is) tell("rows", is + ",\"objects\":" + number(std::uint64_t{c.objects}) + ",\"others\":" + number(std::uint64_t{c.others}) + ",\"took\":" + number(host_.now() - rows_since_));
    }
    tell_click();
}
bool PromptKeys::make_pointer(Pointer& p) {
    const auto root = node_at(p.root) + offsetof(WatchNode, self);
    p.shape = slot();
    p.graphics = slot();
    if (p.shape && p.graphics) {
        tell("step", ",\"what\":\"pointer\"");
        ask(MenuCall::Create, 0, p.shape, "flash.display.Shape");
        ask(MenuCall::Get, p.shape, p.graphics, "graphics");
        const auto size = size_of(p.in);
        p.width = size[0];
        p.height = size[1];
        std::vector<std::int32_t> arrow(std::begin(pointer_shape), std::end(pointer_shape));
        for (std::size_t i = 0; i < arrow.size(); i += 17) for (std::size_t k = i + 3; k < i + 17; ++k) arrow[k] = static_cast<std::int32_t>(std::lround(arrow[k] * p.height / 1080));
        ask_shape(p.graphics, arrow);
        ask_visible(p.shape, false);
        ask(MenuCall::Call, root, 0, "addChild", {}, p.shape).needs = p.graphics;
        const auto in = slot();
        if (in) ask(MenuCall::Call, root, in, "contains", {}, p.shape).needs = p.graphics;
        MenuValue shape, graphics;
        const bool done = perform(p.in);
        const bool added = in && !stuck_ && take_number(in) == 1.0;  // the answer of addChild says nothing
        if (done && added && get(p.shape, shape) && get(p.graphics, graphics) && (shape.type & graphics.type & MenuValue::managed)) {
            tell("pointer", ",\"ok\":true,\"file\":" + quoted(file_of(p.in)) + ",\"movie\":" + number(p.in.movie) + ",\"layer\":" + number(std::uint64_t{pointer_layer_}) + ",\"width\":" + number(static_cast<std::uint64_t>(p.width)) + ",\"height\":" + number(static_cast<std::uint64_t>(p.height)) + ",\"results\":\"" + results() + "\"");
            return true;
        }
    }
    if (!stuck_) for (const auto s : {p.shape, p.graphics}) let_go(root, s);
    if (!calls_.empty()) perform(p.in);
    p.shape = p.graphics = 0;
    ++p.failures;
    tell("pointer", ",\"ok\":false,\"file\":" + quoted(file_of(p.in)) + ",\"failures\":" + std::to_string(p.failures));
    return false;
}
void PromptKeys::tend_pointer() {
    if (!host_.pointer || stuck_ || !releases_ || play_state() != free_roam) return;
    const auto want = host_.pointer();
    const auto now = host_.now();
    const bool show = want && want->shown;
    const auto root = show ? pointer_menu(want->layer) : 0;
    const auto open = [&](std::uint32_t r) { return std::any_of(watched_.begin(), watched_.end(), [&](const Watch& w) { return w.root == r && now - w.shown <= still_shown; }); };
    for (auto& p : pointers_) {  // where it no longer belongs
        if (!p.shown || p.root == root || now < p.retry || !open(p.root)) continue;
        if (steady_.root == p.root) steady(nullptr);
        ask_visible(p.shape, false);
        if (perform(p.in)) p.shown = false;
        else p.retry = host_.now() + 500;
        if (stuck_) return;
    }
    if (!want) {
        pointer_root_ = 0;  // the next menu is looked at anew
        return;
    }
    if (root) {
        pointer_root_ = root;
        auto at = std::find_if(pointers_.begin(), pointers_.end(), [&](const Pointer& p) { return p.root == root; });
        if (MenuValue v; at != pointers_.end() && at->shape && get(at->shape, v) && !(v.type & MenuValue::managed)) {  // the movie was made anew
            drop_pointers(root);
            pointer_root_ = root;
            at = pointers_.end();
        }
        if (at == pointers_.end()) {
            const auto in = std::find_if(watched_.begin(), watched_.end(), [&](const Watch& w) { return w.root == root; });
            pointers_.push_back({});
            at = std::prev(pointers_.end());
            at->root = root;
            at->in = in->menu;
        }
        if (now < at->retry || at->failures >= most_failures) return;
        if (!at->shape && !make_pointer(*at)) { at->retry = host_.now() + 500; return; }
        if (!at->shown || now - at->checked >= check_pointer_every) {
            const bool fresh = !at->shown;
            const auto in = slot();
            const auto self = node_at(root) + offsetof(WatchNode, self);
            if (fresh) {
                steady_.at = *want;
                ask(MenuCall::Set, at->shape, 0, "x", {want->x * at->width / 1920});
                ask(MenuCall::Set, at->shape, 0, "y", {want->y * at->height / 1080});
                ask(MenuCall::Call, self, 0, "addChild", {}, at->shape).needs = at->graphics;  // to the front
                ask_visible(at->shape, true);
            }
            if (in) ask(MenuCall::Call, self, in, "contains", {}, at->shape).needs = at->graphics;
            at->checked = host_.now();
            const bool done = perform(at->in);
            const auto there = in && !stuck_ ? take_number(in) : std::nullopt;
            if (!done || !there || *there != 1) {  // not shown at the moment, or the game has taken it out
                steady(nullptr);
                if (done && at->shown) at->shown = false;  // then it is put in again
                else at->retry = host_.now() + 500;
                return;
            }
            at->shown = true;
            if (fresh) tell("pointer_shown", ",\"file\":" + quoted(file_of(at->in)) + ",\"movie\":" + number(at->in.movie) + ",\"x\":" + number(static_cast<std::uint64_t>(want->x)) +
                            ",\"y\":" + number(static_cast<std::uint64_t>(want->y)));
            if (fresh || !steady_.on) steady(&*at);
        }
        follow_pointer();
    }
}

std::optional<std::vector<WatchNode>> PromptKeys::read_nodes(std::uint32_t* text_form) const {
    AgentBox box;
    if (!get(box_at_, box) || !box.text_form || box.used > box.capacity) return {};
    std::vector<WatchNode> nodes(box.used);
    for (std::size_t at = 0; at < nodes.size(); at += 32) {
        const auto part = std::span(nodes).subspan(at, std::min<std::size_t>(32, nodes.size() - at));
        if (!memory_.read(node_at(static_cast<std::uint32_t>(at)), {reinterpret_cast<std::uint8_t*>(part.data()), part.size_bytes()})) return {};
    }
    *text_form = box.text_form;
    return nodes;
}
std::string PromptKeys::kind_of(const WatchNode& n, std::uint32_t text_form) const {
    std::uint64_t at = n.text.value;
    if ((n.text.type & 0x3f) != MenuValue::text || (text_form == 2 && !get(at, at))) return "?";
    const auto text = text_at(at);
    return text.starts_with("[object ") && text.ends_with("]") ? text.substr(8, text.size() - 9) : "?";
}
// One line for each kind of object with the three it is in, once for each file. An icon that keeps the
// picture of the game is in this list under another name, or its menu is not.
void PromptKeys::tell_kinds() {
    std::uint32_t form = 0;
    const auto all = kinds_.size() < 600 ? read_nodes(&form) : std::nullopt;
    if (!all) return;
    const auto& nodes = *all;
    const auto kind = [&](const WatchNode& n) { return kind_of(n, form); };
    int asked = 0;
    for (std::uint32_t i = 1; i < nodes.size() && asked < 60; ++i) {
        const auto& n = nodes[i];
        if (!(n.flags & WatchNode::Known) || (n.flags & (WatchNode::Gone | WatchNode::Hidden | WatchNode::Skipped)) || !(n.self.type & MenuValue::managed)) continue;
        auto& before = kind_of_[i];
        if (before == n.self.value) continue;
        before = n.self.value;
        ++asked;
        const auto in = std::find_if(watched_.begin(), watched_.end(), [&](const Watch& w) { return w.root && w.root == n.menu; });
        if (in == watched_.end()) continue;
        auto path = kind(n);
        for (auto up = n.parent; up && up < nodes.size() && std::count(path.begin(), path.end(), '/') < 3; up = nodes[up].parent) path = kind(nodes[up]) + "/" + path;
        const auto file = file_of(in->menu);
        if (kinds_.insert(file + path).second) tell("kind", ",\"file\":" + quoted(file) + ",\"movie\":" + number(in->menu.movie) + ",\"path\":" + quoted(path) + ",\"children\":" + std::to_string(n.children));
    }
}

bool PromptKeys::run(std::uint64_t duration, std::uint64_t wait) {
    begun_ = host_.now();
    const auto refuse = [&](const std::string& why, const std::string& more = {}) { tell("refused", ",\"why\":\"" + why + "\"" + more); return false; };
    const auto check = check_addresses(memory_, image_);
    before_ = check.slot ? image_ + acquire : check.other;
    if (check.functions != AddressCheck::all_functions) return refuse("other_version");
    if (functions_.mmap < 0x100000) return refuse("no_mmap");
    std::string keys;
    for (const auto& p : pictures_.now) keys += (keys.empty() ? "\"" : ",\"") + number(std::uint64_t{p.number}) + "\":" + quoted(p.key);
    tell("ready", ",\"keys\":{" + keys + "}");
    for (auto next = host_.now(); host_.go_on() && play_state() != free_roam && host_.now() - begun_ < wait; host_.wait(200)) {
        if (host_.now() < next) continue;
        tell("waiting");  // now and then, so that the PC knows this still runs
        next = host_.now() + 30000;
    }
    if (!host_.go_on()) return refuse("stopped");
    if (play_state() != free_roam) return refuse("not_playing", ",\"state\":" + number(std::uint64_t{play_state()}));

    if (!get(image_ + acquire_slot, before_)) return refuse("unreadable");  // others may have come while we waited for the player
    if (before_ != image_ + acquire && check_addresses(memory_, image_).other != before_) {
        refuse("in_use");
        return true;
    }
    if (const char* why = install()) {
        const bool back = uninstall();
        refuse(why, ",\"back\":" + yes(back) + full_);
        return true;
    }
    tell("installed", std::string(",\"before_the_picture\":") + quoted(go_before_the_picture()) + (before_ != image_ + acquire ? ",\"after_another_mod\":true" : ""));
    bool worked = get_memory();
    tell("memory", ",\"ok\":" + yes(worked) + ",\"size\":" + number(arena_size_));
    if (worked && !learn_text()) { worked = false; tell("no_text"); }

    const auto start = host_.now();
    std::uint64_t next_look = 0, next_told = 0;
    while (worked && !stuck_ && host_.go_on() && host_.now() - start < duration) {
        const auto now = host_.now();
        if (now >= next_look) {
            find_menus();
            next_look = now + look_for_menus;
        }
        if (host_.pictures)
            if (auto other = host_.pictures(); other && (fast_ || !other->soon)) {  // from outside an icon cannot be told from one that is about to go
                pictures_ = std::move(*other);
                if (!fast_ && pictures_.page_plain) pictures_.now.clear();
                recipes_due_ = fast_;
                for (auto& icon : icons_) if (icon.kit.empty())
                    if (!icon.gone && icon.number) { icon.settled = false; icon.failures = 0; icon.since = now; }
            }
        if (recipes_due_) recipes_due_ = !send_recipes();
        read_news();
        know_menus();
        if (fast_) {
            collect();
            make_ready();
        }
        tend_icons();
        tend_pointer();
        tend_rows();
        if (host_.pointer_drawn) host_.pointer_drawn(std::any_of(pointers_.begin(), pointers_.end(), [&](const Pointer& p) { return p.shown && p.root == pointer_root_ && now >= p.retry &&
            std::any_of(watched_.begin(), watched_.end(), [&](const Watch& w) { return w.root == p.root && host_.now() - w.shown <= still_shown; }); }));
        if (host_.map) host_.map(map_shown());
        if (host_.phone) host_.phone(phone_open_, phone_open_ && shows({21, 22, 27}));
        if (host_.scope) host_.scope(shows({10}));
        if (host_.triggers) host_.triggers(both_triggers());
        if (host_.list) {
            constexpr std::uint64_t made_anew = 400;  // ms: the game takes the pictures of a row away and brings them back when another is chosen
            if (list_shown()) list_seen_ = host_.now();
            const bool is = list_seen_ && host_.now() - *list_seen_ < made_anew;
            if (std::exchange(list_told_, is) != is) tell("list", ",\"open\":" + yes(is));
            host_.list(is);
        }
        if (host_.shop) {
            const auto there = [&](bool Watch::* what) { return std::any_of(watched_.begin(), watched_.end(), [&](const Watch& w) { return w.root && w.late && !w.hud && w.*what && host_.now() - w.shown <= still_shown; }); };
            const std::array is{there(&Watch::lists), there(&Watch::tabs)};
            if (std::exchange(shop_told_, is) != is) tell("shop", ",\"open\":" + yes(is[0]) + ",\"tabs\":" + yes(is[1]));
            host_.shop(is[0], is[1]);
        }
        if (now >= next_told) {
            stay_in_place();
            AgentBox box;
            std::array<WatchedMenu, AgentBox::most_menus> menus;
            if (get(box_at_, box) && get(arena_ + menus_at, menus)) {
                std::uint64_t longest = 0, total = 0, passes = 0, live = 0, again = 0;
                for (const auto& m : menus) { longest = std::max(longest, m.longest); total += m.total; passes += m.looks; live += m.on ? m.live : 0; again += m.hidden_again; }
                std::string callers;
                for (const auto& c : box.callers) if (c.from) callers += (callers.empty() ? "[" : ",[") + number(c.from - image_) + "," + number(std::uint64_t{c.calls}) + "," + number(std::uint64_t{c.found}) + "," + number(c.waited) + "]";
                tell("time", ",\"left\":" + number(duration - std::min(duration, now - start)) + ",\"drawn\":" + number(count_) + ",\"nodes\":" + number(std::uint64_t{box.used}) +
                             ",\"capacity\":" + number(std::uint64_t{box.capacity}) + ",\"live\":" + number(live) + ",\"reused\":" + number(std::uint64_t{box.reused}) + ",\"still_held\":" + number(std::uint64_t{box.still_held}) +
                             ",\"dressed\":" + number(std::uint64_t{box.dressed}) + ",\"switched\":" + number(std::uint64_t{box.switched}) + ",\"refused\":" + number(std::uint64_t{box.refused}) +
                             ",\"hidden_again\":" + number(again) + ",\"icons\":" + number(std::uint64_t{icons_.size()}) + ",\"put_away\":" + number(put_away_) + ",\"free\":" + number(std::uint64_t{free_.size()}) + ",\"slots\":" + number((next_slot_ - slots_) / sizeof(MenuValue)) +
                             ",\"passes\":" + number(passes) + ",\"ticks_longest\":" + number(longest) + ",\"ticks_mean\":" + number(passes ? total / passes : 0) +
                             ",\"full\":" + yes(box.full) + ",\"watching\":" + yes(box.text_form) + ",\"too_busy\":" + number(std::uint64_t{box.too_busy}) + ",\"callers\":[" + callers + "]");
            }
            if (pointer_moves_) tell("pointer_time", ",\"moves\":" + number(pointer_moves_) + ",\"rounds\":" + number(rounds_) + ",\"longest_round\":" + number(longest_round_));
            pointer_moves_ = rounds_ = longest_round_ = 0;
            tell_kinds();
            next_told = now + 2000;
        }
        host_.wait(4);
        ++rounds_;
        longest_round_ = std::max(longest_round_, host_.now() - now);
    }
    steady(nullptr);
    if (host_.map) host_.map(false);
    if (host_.phone) host_.phone(false, false);
    if (host_.scope) host_.scope(false);
    if (host_.triggers) host_.triggers(false);
    if (host_.shop) host_.shop(false, false);
    if (host_.list) host_.list(false);
    if (host_.pointer_drawn) host_.pointer_drawn(false);
    // The covers go first, or the pictures of the game would be hidden again at once.
    // Nothing is watched any more before anything is taken away.
    if (arena_) put(box_at_ + offsetof(AgentBox, text_form), std::uint32_t{0});
    if (fast_ && worked && !stuck_) {  // what was put on up to the last moment has to come off too
        std::uint32_t busy = 1;
        for (int i = 0; i < 100 && host_.game_runs() && (!get(box_at_ + offsetof(AgentBox, watching), busy) || busy); ++i) host_.wait(4);
        read_news();
        collect();
    }
    if (!stuck_ && worked) hide();
    const bool back = uninstall();
    tell("end", ",\"back\":" + yes(back) + (asleep_ ? ",\"asleep\":true" : "") + ",\"stuck\":" + yes(stuck_) + ",\"gone\":" + yes(!host_.game_runs()));
    return true;
}
}  // namespace kbm::gfx
