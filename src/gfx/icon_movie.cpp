// Copyright (C) 2026 fyrlin
// Copyright (C) 2026 the authors of gta-vi-controller-icons-mod, larp and Darner
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gfx/icon_movie.hpp"
#include <algorithm>
#include <map>
#include <set>

namespace kbm::gfx {
namespace {
constexpr unsigned end_tag = 0, show_frame = 1, place = 4, remove = 5, button = 7, place_2 = 26, remove_2 = 28, shape_3 = 32,
                   button_2 = 34, sprite_tag = 39, place_3 = 70, symbol_class = 76;
constexpr std::size_t fewest_icons = 20;

std::optional<unsigned> u16_at(Bytes b, std::size_t at) {
    if (b.size() < 2 || at > b.size() - 2) return {};
    return b[at] | static_cast<unsigned>(b[at + 1]) << 8;
}
std::optional<std::uint32_t> u32_at(Bytes b, std::size_t at) {
    if (b.size() < 4 || at > b.size() - 4) return {};
    return b[at] | static_cast<std::uint32_t>(b[at + 1]) << 8 | static_cast<std::uint32_t>(b[at + 2]) << 16 | static_cast<std::uint32_t>(b[at + 3]) << 24;
}

struct Tag { unsigned code; Bytes body; };
// Up to the first end tag. Empty: one of them runs past the end.
std::optional<std::vector<Tag>> tags(Bytes b) {
    std::vector<Tag> out;
    for (std::size_t at = 0; at < b.size();) {
        const auto head = u16_at(b, at);
        if (!head) return {};
        at += 2;
        std::size_t size = *head & 0x3f;
        if (size == 0x3f) {
            const auto longer = u32_at(b, at);
            if (!longer) return {};
            size = *longer;
            at += 4;
        }
        if (size > b.size() - at) return {};
        out.push_back({*head >> 6, b.subspan(at, size)});
        if (out.back().code == end_tag) break;
        at += size;
    }
    return out;
}

struct Placement {
    enum class Kind : std::uint8_t { Place, Mask, Replace, Modify, Remove, Unread } kind;
    unsigned frame, depth, character = 0;
};
std::optional<std::vector<Placement>> placements(const std::vector<Tag>& all) {
    using K = Placement::Kind;
    std::vector<Placement> out;
    unsigned frame = 0;
    for (const auto& t : all) {
        const auto add = [&](K kind, std::optional<unsigned> depth, std::optional<unsigned> character) {
            if (!depth || !character) return false;
            out.push_back({kind, frame, *depth, *character});
            return true;
        };
        bool ok = true;
        switch (t.code) {
            case show_frame: ++frame; break;
            case place: ok = add(K::Place, u16_at(t.body, 2), u16_at(t.body, 0)); break;
            case place_2: {
                if (t.body.empty()) return {};
                const unsigned flags = t.body[0];
                const bool moves = flags & 1, names = flags & 2, clips = flags & 0x40;
                ok = add(!names ? K::Modify : moves ? K::Replace : clips ? K::Mask : K::Place, u16_at(t.body, 1), names ? u16_at(t.body, 3) : 0u);
                break;
            }
            case place_3: ok = add(K::Unread, u16_at(t.body, 2), 0u); break;
            case remove: ok = add(K::Remove, u16_at(t.body, 2), 0u); break;
            case remove_2: ok = add(K::Remove, u16_at(t.body, 0), 0u); break;
            default: break;
        }
        if (!ok) return {};
    }
    return out;
}
// What a sprite of one still frame draws, back to front.
std::optional<std::vector<std::uint16_t>> still_shapes(std::vector<Placement> all) {
    if (std::any_of(all.begin(), all.end(), [](const Placement& p) { return p.kind != Placement::Kind::Place || p.frame; })) return {};
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.depth < b.depth; });
    std::vector<std::uint16_t> out;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (i && all[i].depth == all[i - 1].depth) return {};
        out.push_back(static_cast<std::uint16_t>(all[i].character));
    }
    return out;
}

// The number after the last underscore, of the 38 that show a control.
std::optional<std::uint32_t> icon_number(std::string_view name) {
    const auto at = name.rfind('_');
    if (at == std::string_view::npos || name.size() - at - 1 - 1 > 3) return {};
    std::uint32_t n = 0;
    for (const char c : name.substr(at + 1)) {
        if (c < '0' || c > '9') return {};
        n = n * 10 + static_cast<std::uint32_t>(c - '0');
    }
    if ((n >= 4 && n <= 39) || n == 58 || n == 59) return n;
    return {};
}
}  // namespace

std::optional<std::size_t> movie_length(Bytes h) {
    if (h.size() < header_bytes || h[0] != 'G' || h[1] != 'F' || h[2] != 'X') return {};
    const std::size_t size = *u32_at(h, 4);
    if (size < 16 || size > largest_movie) return {};
    return size;
}

std::string_view verdict_id(Verdict v) {
    switch (v) {
        case Verdict::NotAMovie: return "not_a_movie";
        case Verdict::OtherMovie: return "other_movie";
        case Verdict::Unreadable: return "unreadable";
        case Verdict::Icons: return "icons";
    }
    return "not_a_movie";
}

MovieReport inspect(Bytes movie) {
    MovieReport out;
    if (movie_length(movie) != movie.size()) return out;
    out.version = movie[3];
    // The frame rectangle: a 5-bit width, then four fields of it. Frame rate and count follow.
    const std::size_t first = header_bytes + (5u + 4u * (movie[8] >> 3) + 7u) / 8u + 4u;
    if (first >= movie.size()) return out;
    const auto all = tags(movie.subspan(first));
    if (!all || all->empty() || all->back().code != end_tag) return out;  // a movie ends with its end tag

    std::map<unsigned, unsigned> definitions;
    std::map<unsigned, std::uint32_t> wanted;  // sprite, number
    std::set<std::uint32_t> numbers;
    bool buttons = false;
    for (const auto& t : *all) {
        buttons |= t.code == button || t.code == button_2;
        if (t.code == sprite_tag) ++out.sprites;
        if (t.code == shape_3) {
            ++out.shapes;
            if (const auto id = u16_at(t.body, 0)) ++definitions[*id];
        }
        if (t.code != symbol_class) continue;
        const auto count = u16_at(t.body, 0);
        if (!count) return out;
        std::size_t at = 2;
        for (unsigned i = 0; i < *count; ++i) {
            const auto id = u16_at(t.body, at);
            if (!id) return out;
            at += 2;
            const auto rest = t.body.subspan(at);
            const auto nul = std::find(rest.begin(), rest.end(), std::uint8_t{0});
            if (nul == rest.end()) return out;
            std::string name(rest.begin(), nul);
            at += name.size() + 1;
            if (const auto n = icon_number(name); n && numbers.insert(*n).second) wanted.emplace(*id, *n);
            out.names.push_back(std::move(name));
        }
    }
    // On the console five stretches of other data passed all of the above. They held nothing.
    if (!out.shapes && !out.sprites && out.names.empty()) return out;
    out.verdict = Verdict::OtherMovie;
    if (numbers.size() < fewest_icons || !numbers.contains(30) || !numbers.contains(31) || !numbers.contains(32) || !numbers.contains(33)) return out;

    out.verdict = Verdict::Unreadable;
    if (buttons) return out;
    std::map<unsigned, unsigned> uses;
    const auto count_uses = [&](const std::vector<Placement>& ps) {
        for (const auto& p : ps) {
            if (p.kind == Placement::Kind::Unread) return false;
            if (p.kind != Placement::Kind::Modify && p.kind != Placement::Kind::Remove) ++uses[p.character];
        }
        return true;
    };
    const auto timeline = placements(*all);
    if (!timeline || !count_uses(*timeline)) return out;
    std::vector<Icon> icons;
    for (const auto& t : *all) {
        if (t.code != sprite_tag) continue;
        const auto id = u16_at(t.body, 0);
        if (!id || t.body.size() < 4) return out;
        const auto own = tags(t.body.subspan(4));
        const auto placed = own ? placements(*own) : std::nullopt;
        if (!placed || !count_uses(*placed)) return out;
        if (const auto it = wanted.find(*id); it != wanted.end())
            if (auto shapes = still_shapes(*placed)) icons.push_back({it->second, std::move(*shapes), false});
    }
    if (std::count_if(icons.begin(), icons.end(), [](const Icon& i) { return i.shapes.size() >= 2; }) < static_cast<std::ptrdiff_t>(fewest_icons)) return out;
    for (auto& i : icons)
        i.replaceable = !i.shapes.empty() && std::all_of(i.shapes.begin(), i.shapes.end(), [&](unsigned s) { return uses[s] == 1 && definitions[s] == 1; });
    std::sort(icons.begin(), icons.end(), [](const Icon& a, const Icon& b) { return a.number < b.number; });
    out.icons = std::move(icons);
    out.verdict = Verdict::Icons;
    return out;
}
}  // namespace kbm::gfx
