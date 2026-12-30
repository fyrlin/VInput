// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gfx/menu_snapshot.hpp"
#include <algorithm>
#include <cstring>
#include <deque>
#include <unordered_set>

namespace kbm::gfx {
namespace {
constexpr std::uint64_t image_size = 0x0E7C8000, variables = 0x0A800000;  // from the start of the image
bool plausible(std::uint64_t p) { return p >= 0x100000 && p < (std::uint64_t{1} << 47); }
}  // namespace

MenuSnapshot::Kept* MenuSnapshot::at(std::uint64_t address, std::size_t limit) {
    address &= ~(page - 1);
    if (address >= image_ && address - image_ < image_size) return nullptr;  // the game's program: known
    if (const auto it = kept_.find(address); it != kept_.end()) return it->second.get();
    if (count_ >= limit || kept_.size() - count_ >= most_missing) { full_ = true; return nullptr; }
    auto one = std::make_unique<Kept>();
    if (!memory_.read(address, one->bytes)) one.reset();
    count_ += one != nullptr;
    return (kept_[address] = std::move(one)).get();
}
void MenuSnapshot::take(std::span<const std::uint64_t> roots, std::size_t limit) {
    std::deque<std::uint64_t> next(roots.begin(), roots.end());
    while (!next.empty() && !full_) {
        const auto from = next.front() & ~std::uint64_t{7};
        next.pop_front();
        for (auto a = from; a < from + reach; a += 8) {
            auto* const p = at(a, limit);
            if (!p) { a |= page - 8; continue; }  // on to the next page
            const auto i = (a & (page - 1)) / 8;
            auto& word = p->followed[i / 64];
            if (word >> (i % 64) & 1) continue;
            word |= std::uint64_t{1} << (i % 64);
            std::uint64_t to;
            std::memcpy(&to, p->bytes.data() + i * 8, 8);
            if (plausible(to)) next.push_back(to);
        }
    }
}
std::vector<MenuSnapshot::Taken> MenuSnapshot::pages() const {
    std::vector<Taken> out;
    for (const auto& [address, kept] : kept_) if (kept) out.push_back({address, &kept->bytes});
    std::sort(out.begin(), out.end(), [](const Taken& a, const Taken& b) { return a.at < b.at; });
    return out;
}

std::vector<std::uint64_t> menu_tree(const Memory& memory, std::uint64_t image, std::uint64_t movie, std::size_t most) {
    constexpr std::uint64_t holder = 0x918, stage = 0x108, menu = 0x20, inside = 0xD8, count = 0xE0, most_inside = 1024;
    std::vector<std::uint64_t> out;
    std::unordered_set<std::uint64_t> seen;
    const auto add = [&](std::uint64_t at) {  // of this menu, and an object of the game's own kinds
        if (!plausible(at) || at & 7 || out.size() >= most || seen.contains(at)) return;
        const auto kind = memory.pointer(at), its = memory.pointer(at + menu);
        if (!kind || *kind < image || *kind - image >= image_size || !its || *its != movie) return;
        seen.insert(at);
        out.push_back(at);
    };
    if (const auto to = memory.pointer(movie + holder); to && plausible(*to)) if (const auto top = memory.pointer(*to + stage)) add(*top);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const auto list = memory.pointer(out[i] + inside), has = memory.pointer(out[i] + count);  // the count is 8 bytes here
        if (!list || !has || !plausible(*list) || *list & 7 || *has > most_inside) continue;
        for (std::uint64_t k = 0; k < *has; ++k) if (const auto one = memory.pointer(*list + k * 8)) add(*one);
    }
    return out;
}
std::vector<std::uint64_t> screen_lists(const Memory& memory, std::uint64_t image, std::size_t most, const std::function<bool()>& go_on) {
    const auto word = [&](std::uint64_t at) {
        std::array<std::uint8_t, 4> raw{};
        std::uint32_t v = 0;
        if (memory.read(at, raw)) std::memcpy(&v, raw.data(), 4);
        return v;
    };
    const auto heap = [&](std::uint64_t p) { return plausible(p) && !(p & 7) && (p < image || p - image >= image_size); };
    const auto fits = [&](std::uint64_t object) {
        const auto kind = memory.pointer(object);
        if (!kind || *kind < image || *kind - image >= image_size) return false;
        const auto depth = word(object + 0x5C);
        const auto entries = memory.pointer(object + 0x60);
        if (!depth || depth > 16 || !entries || !heap(*entries)) return false;
        for (std::uint32_t i = 0; i < depth; ++i) {
            const auto entry = memory.pointer(*entries + i * 8);
            if (!entry || !heap(*entry)) return false;
            const auto count = word(*entry + 0x2C);
            const auto screens = memory.pointer(*entry + 0x30);
            if (!count || count > 64 || !screens || !heap(*screens)) return false;
        }
        return true;
    };
    std::vector<std::uint64_t> out;
    std::unordered_set<std::uint64_t> seen;
    MenuSnapshot::Page bytes;
    for (auto at = variables; at < image_size && out.size() < most && (!go_on || go_on()); at += bytes.size()) {
        if (!memory.read(image + at, bytes)) continue;
        for (std::size_t i = 0; i < bytes.size() && out.size() < most; i += 8) {
            std::uint64_t to;
            std::memcpy(&to, bytes.data() + i, 8);
            if (heap(to) && seen.insert(to).second && fits(to)) out.push_back(to);
        }
    }
    return out;
}
}  // namespace kbm::gfx
