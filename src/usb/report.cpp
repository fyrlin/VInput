// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Device Class Definition for HID 1.11, chapters 5, 6.2.2 and 8, and HID Usage Tables 1.12.
#include "kbm/usb.hpp"
#include "kbm/hid.hpp"
#include <algorithm>
#include <utility>

namespace kbm::usb {
namespace {
constexpr std::uint32_t usage(std::uint32_t page, std::uint32_t id) { return page << 16 | id; }
constexpr std::uint32_t desktop = 1, keyboard_page = 7, button_page = 9;
constexpr std::uint32_t max_bits = 8 * 1024;     // the most an interrupt transfer can hold
constexpr std::size_t max_descriptor = 4096;     // the same limit as Linux had for years

std::optional<Key> key_of(std::uint32_t u) {
    if (u >> 16 == keyboard_page) return key_from_hid_usage(u & 0xffff);
    constexpr Key buttons[]{Key::MouseLeft, Key::MouseRight, Key::MouseMiddle, Key::Mouse4, Key::Mouse5};
    if (u >> 16 == button_page && (u & 0xffff) >= 1 && (u & 0xffff) <= std::size(buttons)) return buttons[(u & 0xffff) - 1];
    return {};
}
std::uint32_t read_bits(Bytes data, std::uint32_t at, unsigned size) {
    std::uint64_t v = 0;
    const auto first = at / 8, last = (at + size - 1) / 8;
    for (auto i = first; i <= last; ++i) v |= std::uint64_t{data[i]} << 8 * (i - first);
    return static_cast<std::uint32_t>(v >> at % 8 & ((std::uint64_t{1} << size) - 1));
}
std::int32_t extend(std::uint32_t v, unsigned size) {
    const auto top = std::uint32_t{1} << (size - 1);
    return static_cast<std::int32_t>((v ^ top) - top);
}
bool is_modifier(Key k) {
    return k == Key::LCtrl || k == Key::LShift || k == Key::LAlt || k == Key::RCtrl || k == Key::RShift || k == Key::RAlt;
}
}  // namespace

struct Parser {
    struct Global {
        std::uint32_t page = 0, size = 0, count = 0;
        std::int32_t lowest = 0;
        std::uint8_t id = 0;
    };
    ReportFormat out;
    Global now;
    std::vector<Global> saved;
    std::vector<ReportFormat::Range> usages;
    std::optional<std::uint32_t> first;       // of a usage range
    std::vector<std::uint32_t> applications;  // of each open collection
    enum class Set { None, Open, Taken } set = Set::None;  // alternatives: only the first counts

    ReportFormat::Report& report() {
        const auto at = std::find_if(out.reports_.begin(), out.reports_.end(), [&](const auto& r) { return r.id == now.id; });
        if (at != out.reports_.end()) return *at;
        auto& r = out.reports_.emplace_back();
        r.id = now.id;
        r.bits = now.id ? 8 : 0;
        return r;
    }
    void local(ReportFormat::Range r) {
        if (set == Set::Taken) return;
        usages.push_back(r);
        if (set == Set::Open) set = Set::Taken;
    }
    // Two bytes are an ID in the page that holds when the main item comes.
    [[nodiscard]] std::uint32_t full(std::uint32_t u) const { return u >> 16 ? u : usage(now.page, u); }
    bool input(std::uint32_t flags) {
        if (out.ids_ && !now.id) return false;
        const auto total = std::uint64_t{now.size} * now.count;
        auto& r = report();
        if (r.bits + total > max_bits) return false;
        const auto start = r.bits;
        r.bits += static_cast<std::uint32_t>(total);
        const bool constant = flags & 1, variable = flags & 2, relative = flags & 4;
        if (constant || !total || now.size > 32 || usages.empty()) return true;
        for (auto& u : usages) u = {full(u.first), full(u.last)};
        const auto application = applications.empty() ? 0 : applications.front();
        const bool pointer = application == usage(desktop, 1) || application == usage(desktop, 2);
        const auto wanted = [&](std::uint32_t u) { return key_of(u) && (pointer || u >> 16 == keyboard_page); };
        const auto size = static_cast<std::uint8_t>(now.size);
        const bool is_signed = now.lowest < 0;
        if (!variable) {
            const bool any = std::any_of(usages.begin(), usages.end(), [&](const auto& u) {
                for (auto i = u.first; i <= u.last && i - u.first < 256; ++i) if (wanted(i)) return true;
                return false;
            });
            if (!any) return true;
            r.lists.push_back({{start, size, is_signed}, now.count, now.lowest, usages});
            (usages.front().first >> 16 == keyboard_page ? out.keyboard_ : out.mouse_) = true;
            return true;
        }
        // One usage for each field. The last stands for all that follow.
        auto range = usages.begin();
        auto next = range->first;
        for (std::uint32_t i = 0; i < now.count; ++i) {
            const auto u = next;
            if (next < range->last) ++next;
            else if (std::next(range) != usages.end()) next = (++range)->first;
            const Bits bits{start + i * now.size, size, is_signed};
            if (wanted(u)) {
                r.buttons.push_back({bits, *key_of(u)});
                (u >> 16 == keyboard_page ? out.keyboard_ : out.mouse_) = true;
            } else if (pointer && relative && (u == usage(desktop, 0x30) || u == usage(desktop, 0x31) || u == usage(desktop, 0x38))) {
                r.movements.push_back({bits, u == usage(desktop, 0x30) ? ReportFormat::Axis::X : u == usage(desktop, 0x31) ? ReportFormat::Axis::Y : ReportFormat::Axis::Wheel});
                out.mouse_ = true;
            }
        }
        return true;
    }
    using Bits = ReportFormat::Bits;

    bool main(unsigned tag, std::uint32_t value) {
        bool ok = true;
        if (tag == 8) ok = input(value);
        else if (tag == 10) {
            const auto what = usages.empty() ? 0 : full(usages.front().first);
            // Joystick, gamepad, multi-axis controller; and everything on the simulation and game pages.
            if (value == 1 && (what == usage(desktop, 4) || what == usage(desktop, 5) || what == usage(desktop, 8) || what >> 16 == 2 || what >> 16 == 5)) out.controller_ = true;
            applications.push_back(value == 1 && !usages.empty() ? what : applications.empty() ? 0 : applications.front());
        }
        else if (tag == 12) {
            ok = !applications.empty();
            if (ok) applications.pop_back();
        }
        usages.clear();
        first.reset();
        set = Set::None;
        return ok;
    }
    bool global(unsigned tag, std::uint32_t value, unsigned bytes) {
        switch (tag) {
            case 0: now.page = value; return value <= 0xffff;
            case 1: now.lowest = bytes ? extend(value, 8 * bytes) : 0; return true;
            case 7: now.size = value; return true;
            case 8:
                now.id = static_cast<std::uint8_t>(value);
                // Either every report has an ID or none has.
                if (!value || value > 255 || (!out.ids_ && !out.reports_.empty())) return false;
                return out.ids_ = true;
            case 9: now.count = value; return true;
            case 10: saved.push_back(now); return saved.size() <= 16;
            case 11:
                if (saved.empty()) return false;
                now = saved.back();
                saved.pop_back();
                return true;
            default: return true;  // units and upper limits do not matter here
        }
    }
    bool local(unsigned tag, std::uint32_t value) {
        switch (tag) {
            case 0: local(ReportFormat::Range{value, value}); return true;
            case 1: first = value; return true;
            case 2:
                if (!first) return false;
                if (value < *first) return false;
                local(ReportFormat::Range{*first, value});
                first.reset();
                return true;
            case 10: set = value ? Set::Open : Set::None; return true;
            default: return true;
        }
    }
};

std::optional<ReportFormat> ReportFormat::parse(Bytes d) {
    if (d.size() > max_descriptor) return {};
    Parser p;
    while (!d.empty()) {
        const auto head = d[0];
        if (head == 0xfe) {  // a long item; none is defined
            if (d.size() < 3 || d.size() < 3u + d[1]) return {};
            d = d.subspan(3u + d[1]);
            continue;
        }
        const unsigned bytes = (head & 3) == 3 ? 4 : head & 3;
        if (d.size() < 1 + bytes) return {};
        std::uint32_t value = 0;
        for (unsigned i = 0; i < bytes; ++i) value |= std::uint32_t{d[1 + i]} << 8 * i;
        const unsigned type = head >> 2 & 3, tag = head >> 4;
        if (!(type == 0 ? p.main(tag, value) : type == 1 ? p.global(tag, value, bytes) : type == 2 ? p.local(tag, value) : true)) return {};
        d = d.subspan(1 + bytes);
    }
    if (!p.applications.empty()) return {};
    std::erase_if(p.out.reports_, [](const Report& r) { return r.bits == 0; });
    return std::move(p.out);
}
ReportFormat ReportFormat::boot_keyboard() {
    ReportFormat f;
    f.keyboard_ = true;
    auto& r = f.reports_.emplace_back();
    r.bits = 64;
    for (std::uint32_t i = 0; i < 8; ++i)
        if (const auto key = key_from_hid_usage(0xe0 + i)) r.buttons.push_back({{i, 1, false}, *key});
    r.lists.push_back({{16, 8, false}, 6, 0, {{usage(keyboard_page, 0), usage(keyboard_page, 0xff)}}});
    return f;
}
ReportFormat ReportFormat::boot_mouse() {
    ReportFormat f;
    f.mouse_ = true;
    auto& r = f.reports_.emplace_back();
    r.bits = 24;
    for (std::uint32_t i = 0; i < 3; ++i) r.buttons.push_back({{i, 1, false}, *key_of(usage(button_page, i + 1))});
    r.movements = {{{8, 8, true}, Axis::X}, {{16, 8, true}, Axis::Y}};
    return f;
}
std::size_t ReportFormat::longest() const {
    std::size_t bits = 0;
    for (const auto& r : reports_) bits = std::max<std::size_t>(bits, r.bits);
    return (bits + 7) / 8;
}

void HidDevice::connect() { if (!gone_) hub_.connect(id_, keys()); }
KeySet HidDevice::keys() const {
    KeySet all;
    for (const auto& p : parts_) all |= p.buttons | p.listed;
    return all;
}
void HidDevice::add(std::uint8_t interface, const ReportFormat& format) {
    if (format.ids_) with_ids_.push_back(interface);
    for (const auto& r : format.reports_) parts_.push_back({interface, r, {}, {}});
}
bool HidDevice::report(std::uint8_t interface, Bytes data, Time t) {
    if (gone_ || data.empty()) return false;
    const bool ids = std::find(with_ids_.begin(), with_ids_.end(), interface) != with_ids_.end();
    const auto part = std::find_if(parts_.begin(), parts_.end(), [&](const Part& p) { return p.interface == interface && p.format.id == (ids ? data[0] : 0); });
    if (part == parts_.end()) return false;
    const auto& format = part->format;
    const auto here = [&](const ReportFormat::Bits& b, std::uint32_t count = 1) { return b.at + std::uint64_t{b.size} * count <= data.size() * 8; };
    // Half a key state would release keys that are down.
    for (const auto& b : format.buttons) if (!here(b.bits)) return false;
    for (const auto& l : format.lists) if (!here(l.bits, l.count)) return false;

    auto before = keys();
    KeySet buttons, listed;
    for (const auto& b : format.buttons) if (read_bits(data, b.bits.at, b.bits.size)) buttons.set(index(b.key));
    bool readable = true;
    for (const auto& l : format.lists)
        for (std::uint32_t i = 0; i < l.count; ++i) {
            const auto raw = read_bits(data, l.bits.at + i * l.bits.size, l.bits.size);
            auto at = std::int64_t{l.bits.is_signed ? extend(raw, l.bits.size) : static_cast<std::int64_t>(raw)} - l.lowest;
            if (at < 0) continue;
            for (const auto& r : l.usages) {
                if (at > r.last - r.first) { at -= std::int64_t{r.last - r.first} + 1; continue; }
                const auto u = static_cast<std::uint32_t>(r.first + at);
                if (u >= usage(keyboard_page, 1) && u <= usage(keyboard_page, 3)) readable = false;  // too many keys at once
                if (const auto key = key_of(u)) listed.set(index(*key));
                break;
            }
        }
    part->buttons = buttons;
    if (readable) part->listed = listed;
    const auto after = keys();
    // After lost reports, what is down now was not pressed now. Buttons and modifiers are known
    // again with any report, a list of keys only with a readable one.
    KeySet held_already;
    if (std::exchange(part->unsure_buttons, false)) held_already |= buttons;
    if (readable && std::exchange(part->unsure_list, false)) held_already |= listed;
    if ((held_already & ~before).any()) hub_.connect(id_, before |= held_already);
    if (before != after)
        // Keys of one report change together. Combinations need their first key to be down first and to go last.
        for (const auto& [down, modifiers] : {std::pair{false, false}, {false, true}, {true, true}, {true, false}})
            for (std::size_t k = 0; k < key_count; ++k)
                if (const auto key = static_cast<Key>(k); before[k] != after[k] && after[k] == down && is_modifier(key) == modifiers) hub_.key(id_, key, down, t);

    MouseCounts moved;
    double notches = 0;
    for (const auto& m : format.movements) {
        if (!here(m.bits)) continue;
        const auto raw = read_bits(data, m.bits.at, m.bits.size);
        const auto v = m.bits.is_signed ? extend(raw, m.bits.size) : static_cast<std::int64_t>(raw);
        if (m.axis == ReportFormat::Axis::X) moved.x += v;
        else if (m.axis == ReportFormat::Axis::Y) moved.y += v;
        else notches += static_cast<double>(v);
    }
    if (moved.x || moved.y) {
        moved_ = {moved_.x + moved.x, moved_.y + moved.y};
        ++movements_;
        hub_.mouse(id_, moved, t);
    }
    if (notches != 0) hub_.wheel(id_, notches, t);
    return true;
}
void HidDevice::doubt() { for (auto& p : parts_) p.unsure_buttons = p.unsure_list = true; }
void HidDevice::lost(Time t) {
    if (gone_) return;
    for (auto& p : parts_) { p.buttons.reset(); p.listed.reset(); }
    doubt();
    hub_.disconnect(id_, t);  // a key let go here must not count as a short press
    hub_.connect(id_);
}
void HidDevice::disconnect(Time t) {
    if (std::exchange(gone_, true)) return;
    for (auto& p : parts_) { p.buttons.reset(); p.listed.reset(); }
    hub_.disconnect(id_, t);
}
}  // namespace kbm::usb
