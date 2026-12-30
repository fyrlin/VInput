// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gfx/menu_list.hpp"
#include "kbm/gfx/menu_agent.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <iterator>

namespace kbm::gfx {
namespace {
constexpr std::uint64_t present = 1, user = 4, write_through = 8, uncached = 16, large = 0x80, no_execute = std::uint64_t{1} << 63;
constexpr std::uint64_t frame = 0x000ffffffffff000;
// From the start of the image
constexpr std::uint64_t movie_list = 0x0E76F4D0, acquire_slot = 0x0A2CAFF0, acquire = 0x01753B30, image_size = 0x0E7C8000, code_end = 0x08F692DC;
constexpr std::array<std::uint64_t, AddressCheck::all_functions> functions{0x01D49810, 0x01D4C170, 0x01D4F9B0, 0x01D516D0, 0x08DDF110};  // get, set, create, call, find

bool plausible(std::uint64_t p) { return p >= 0x100000 && p < (std::uint64_t{1} << 47); }
std::string number(std::uint64_t n) { return std::to_string(n); }
std::string quoted(const std::string& text) {  // from the game's memory
    std::string out = "\"";
    for (const char c : text) out += c >= 32 && c < 127 && c != '"' && c != '\\' ? c : '?';
    return out + "\"";
}
}  // namespace

std::optional<ProgramMemory::Place> ProgramMemory::find(std::uint64_t address) const {
    if (address >> 47) return {};  // the kernel's half
    auto table = top_ & frame;
    bool code = true;
    for (int shift = 39; shift >= 12; shift -= 9) {
        std::array<std::uint8_t, 8> raw;
        if (!read_(table + (address >> shift & 511) * 8, raw)) return {};
        std::uint64_t e;
        std::memcpy(&e, raw.data(), 8);
        if (!(e & present) || !(e & user)) return {};
        code = code && !(e & no_execute);
        if (shift > 12 && (shift == 39 || !(e & large))) { table = e & frame; continue; }
        const auto size = std::uint64_t{1} << shift, inside = address & (size - 1);
        const auto attribute = shift == 12 ? large : std::uint64_t{1} << 12;
        if (e & (write_through | uncached | attribute)) return {};  // may belong to a device
        return Place{(e & frame & ~(size - 1)) + inside, size - inside, code};
    }
    return {};
}
bool ProgramMemory::read(std::uint64_t address, std::span<std::uint8_t> into) const {
    while (!into.empty()) {
        const auto place = find(address);
        if (!place) return false;
        const auto n = static_cast<std::size_t>(std::min<std::uint64_t>(place->left, into.size()));
        if (!read_(place->physical, into.first(n))) return false;
        address += n;
        into = into.subspan(n);
    }
    return true;
}
bool ProgramMemory::write(std::uint64_t address, std::span<const std::uint8_t> from, const WritePhysical& put) const {
    while (!from.empty()) {
        const auto place = find(address);
        if (!place) return false;
        const auto n = static_cast<std::size_t>(std::min<std::uint64_t>({place->left, from.size(), most_at_once}));
        if (!put(place->physical, from.first(n))) return false;
        address += n;
        from = from.subspan(n);
    }
    return true;
}
std::optional<std::uint64_t> Memory::pointer(std::uint64_t address) const {
    std::array<std::uint8_t, 8> raw;
    if (!read(address, raw)) return {};
    std::uint64_t p;
    std::memcpy(&p, raw.data(), 8);
    return p;
}

AddressCheck check_addresses(const Memory& memory, std::uint64_t image) {
    AddressCheck out;
    const auto now = memory.pointer(image + acquire_slot).value_or(0);
    out.slot = now == image + acquire;
    const bool ours = std::any_of(std::begin(agent_places), std::end(agent_places), [&](const AgentPlace& p) { return now >= image && p.has(now - image); });  // left in the game
    if (!out.slot && plausible(now) && (ours || now < image || now >= image + code_end) && memory.code(now)) out.other = now;
    for (const auto f : functions) out.functions += memory.code(image + f);
    return out;
}

const char* state_id(MenuList::State s) {
    switch (s) {
    case MenuList::State::Ok: return "ok";
    case MenuList::State::NoList: return "no_list";
    case MenuList::State::Implausible: return "implausible";
    case MenuList::State::Unreadable: break;
    }
    return "unreadable";
}
MenuList list_menus(const Memory& memory, std::uint64_t image) {
    using State = MenuList::State;
    MenuList out;
    const auto list = memory.pointer(image + movie_list);
    if (!list) return out;
    if (!*list) { out.state = State::NoList; return out; }
    out.state = State::Implausible;
    if (!plausible(*list)) return out;
    const auto count = memory.pointer(*list + 0x18), entries = memory.pointer(*list + 0x20);  // the count is the upper half
    if (!count || !entries) return out;
    out.count = static_cast<std::uint32_t>(*count >> 32);
    if (out.count > 4096 || (out.count && !plausible(*entries))) return out;
    out.state = State::Ok;

    enum class Step { Fine, Empty, Broken };
    const auto follow = [&](std::uint64_t& at, std::uint64_t offset) {
        const auto next = memory.pointer(at + offset);
        if (!next) return Step::Broken;
        at = *next;
        return !at ? Step::Empty : plausible(at) ? Step::Fine : Step::Broken;
    };
    const auto kind = [&](std::uint64_t object) {
        const auto first = memory.pointer(object);
        return first && *first >= image && *first < image + image_size ? *first - image : 0;
    };
    for (std::uint32_t i = 0; i < std::min(out.count, MenuList::most); ++i) {
        std::uint64_t at = *entries;
        Menu menu;
        auto step = follow(at, std::uint64_t{i} * 8);
        menu.entry = at;
        if (step == Step::Fine) step = follow(at, 0x1348);
        menu.object = at;
        if (step == Step::Fine) step = follow(at, 0xC0);
        menu.movie = at;
        if (step == Step::Fine) step = follow(menu.movie, 0x18);
        if (step == Step::Fine) step = follow(at, 0x48);
        if (step == Step::Fine) step = follow(at, 0x68);
        if (step != Step::Fine) { ++(step == Step::Empty ? out.empty : out.broken); continue; }
        while (menu.name.size() < 95) {
            std::array<std::uint8_t, 1> c;
            if (!memory.read(at + menu.name.size(), c)) { step = Step::Broken; break; }
            if (!c[0]) break;
            menu.name += static_cast<char>(c[0]);
        }
        if (step == Step::Broken) { ++out.broken; continue; }
        menu.object_kind = kind(menu.object);
        menu.movie_kind = kind(menu.movie);
        out.menus.push_back(std::move(menu));
    }
    return out;
}

void MenuWatch::start() {
    const auto check = check_addresses(memory_, image_);
    write_("{\"menus\":1,\"type\":\"addresses\",\"slot\":" + std::string(check.slot ? "true" : "false") + ",\"functions\":" + number(check.functions) +
           ",\"of\":" + number(AddressCheck::all_functions) + "}\n");
}
void MenuWatch::look(std::uint64_t ms) {
    constexpr std::uint64_t most_told = 5000;
    ++looks_;
    const auto now = list_menus(memory_, image_);
    const auto state = "\"state\":\"" + std::string(state_id(now.state)) + "\",\"count\":" + number(now.count) + ",\"empty\":" + number(now.empty) +
                       ",\"broken\":" + number(now.broken) + ",\"named\":" + number(now.menus.size());
    if (told_ >= most_told) return;
    if (state != last_) {
        ++told_;
        write_("{\"menus\":1,\"type\":\"list\",\"ms\":" + number(ms) + "," + state + "}\n");
        last_ = state;
    }
    if (now.state != MenuList::State::Ok || now.broken) return;  // half a list would look like closed menus
    const auto tell = [&](const char* type, const Menu& m) {
        ++told_;
        write_("{\"menus\":1,\"type\":\"" + std::string(type) + "\",\"ms\":" + number(ms) + ",\"name\":" + quoted(m.name) + ",\"object\":" + number(m.object) +
               ",\"movie\":" + number(m.movie) + ",\"object_kind\":" + number(m.object_kind) + ",\"movie_kind\":" + number(m.movie_kind) + "}\n");
    };
    for (const auto& m : open_) if (std::find(now.menus.begin(), now.menus.end(), m) == now.menus.end()) tell("closed", m);
    for (const auto& m : now.menus) if (std::find(open_.begin(), open_.end(), m) == open_.end()) tell("open", m);
    open_ = now.menus;
}
void MenuWatch::end(bool complete) {
    write_("{\"menus\":1,\"type\":\"end\",\"complete\":" + std::string(complete ? "true" : "false") + ",\"looks\":" + number(looks_) + "}\n");
}
}  // namespace kbm::gfx
