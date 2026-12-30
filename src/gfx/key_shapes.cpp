// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gfx/key_shapes.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <map>
#include <mutex>

namespace kbm::gfx {
namespace {
struct KeyShape { std::string_view glyph; const std::int32_t* data; std::size_t size; };
#include "key_shapes.inc"

constexpr std::pair<unsigned, PadOutput> numbers[]{
    {4, PadOutput::Up}, {5, PadOutput::Down}, {6, PadOutput::Left}, {7, PadOutput::Right},
    {16, PadOutput::L3}, {25, PadOutput::R3},
    {30, PadOutput::Cross}, {31, PadOutput::Circle}, {32, PadOutput::Square}, {33, PadOutput::Triangle},
    {34, PadOutput::L1}, {35, PadOutput::L2}, {36, PadOutput::R1}, {37, PadOutput::R2}, {38, PadOutput::Options}, {39, PadOutput::Touchpad},
};
// Icons for several directions at once.
enum Ways : unsigned { Up = 1, Down = 2, Left = 4, Right = 8, Vertical = Up | Down, Horizontal = Left | Right, All = Vertical | Horizontal };
enum class From { Pad, LeftStick, RightStick };
struct Group { unsigned number; From from; unsigned ways; };
constexpr Group groups[]{
    {8, From::Pad, All}, {9, From::Pad, All}, {10, From::Pad, Horizontal}, {11, From::Pad, Vertical},
    {12, From::LeftStick, Up}, {13, From::LeftStick, Down}, {14, From::LeftStick, Left}, {15, From::LeftStick, Right},
    {17, From::LeftStick, All}, {18, From::LeftStick, Vertical}, {19, From::LeftStick, Horizontal}, {20, From::LeftStick, All}, {58, From::LeftStick, All},
    {21, From::RightStick, Up}, {22, From::RightStick, Down}, {23, From::RightStick, Left}, {24, From::RightStick, Right},
    {26, From::RightStick, All}, {27, From::RightStick, Vertical}, {28, From::RightStick, Horizontal}, {29, From::RightStick, All}, {59, From::RightStick, All},
};
using Shape = std::vector<std::int32_t>;
struct Part { std::string_view glyph; double x, y, scale; };  // its corner, in px of 64
void add(Shape& to, const Part& part) {
    const auto from = key_shape(part.glyph);
    for (std::size_t i = 0; i + 2 <= from.size();) {
        to.insert(to.end(), {from[i], from[i + 1]});
        const auto lines = from[i + 1];
        i += 2;
        for (std::int32_t l = 0; l < lines; ++l) {
            const auto points = from[i++];
            to.push_back(points);
            for (std::int32_t p = 0; p < points; ++p, i += 2) {
                to.push_back(static_cast<std::int32_t>(std::lround(from[i] * part.scale + part.x * 16)));
                to.push_back(static_cast<std::int32_t>(std::lround(from[i + 1] * part.scale + part.y * 16)));
            }
        }
    }
}
// A light arrowhead with a dark edge, at the middle of one side.
void add_arrow(Shape& to, unsigned way) {
    const auto head = [&](std::int32_t color, double tip, double base, double half) {
        to.insert(to.end(), {color, 1, 3});
        for (const auto& [out, side] : {std::pair{tip, 0.0}, {base, half}, {base, -half}}) {  // from the edge inwards, and along it
            const double x = way == Left ? out : way == Right ? 64 - out : 32 + side, y = way == Up ? out : way == Down ? 64 - out : 32 + side;
            to.insert(to.end(), {static_cast<std::int32_t>(std::lround(x * 16)), static_cast<std::int32_t>(std::lround(y * 16))});
        }
    };
    head(0x241d29, 0, 14, 14);
    head(0xfffdf7, 3.5, 12, 8.5);
}
Shape draw_keys(const std::array<std::string_view, 4>& keys, unsigned ways) {  // up, down, left, right
    Shape out;
    if (ways == Vertical) for (const auto& p : {Part{keys[0], 16, 0, 0.5}, {keys[1], 16, 32, 0.5}}) add(out, p);
    else if (ways == Horizontal) for (const auto& p : {Part{keys[2], 0, 16, 0.5}, {keys[3], 32, 16, 0.5}}) add(out, p);
    else for (const auto& p : {Part{keys[0], 20.8, 9, 0.35}, {keys[2], -0.4, 31, 0.35}, {keys[1], 20.8, 31, 0.35}, {keys[3], 42, 31, 0.35}}) add(out, p);
    return out;
}
Shape draw_mouse(unsigned ways) {
    Shape out;
    const double scale = ways & Vertical ? 0.53 : 0.8, at = 32 - 32 * scale;
    add(out, {"mouse", at, at, scale});
    for (const auto way : {Up, Down, Left, Right}) if (ways & way) add_arrow(out, way);
    return out;
}
// Drawn once and then kept, as pictures only point to their drawing.
template <class Draw> std::span<const std::int32_t> kept(const std::string& name, Draw draw) {
    static std::mutex one;
    static std::map<std::string, Shape> all;
    const std::lock_guard lock(one);
    const auto [it, fresh] = all.try_emplace(name);
    if (fresh) it->second = draw();
    return it->second;
}
}  // namespace

std::span<const std::int32_t> key_shape(std::string_view glyph) {
    for (const auto& s : key_shapes) if (s.glyph == glyph) return {s.data, s.size};
    return {};
}
std::vector<ButtonPicture> button_pictures(const Config& config, const PadLayout& layout, Context context, std::optional<Layer> open) {
    return button_pictures(button_keys(config, layout, context, open), layout.mouse_on(context));
}
std::vector<ButtonPicture> button_pictures(const std::array<std::optional<Binding>, pad_output_count>& keys, std::optional<PadLayout::Stick> mouse, std::optional<PadLayout::Stick> wheel,
                                          std::optional<std::array<Key, 2>> zoom) {
    std::vector<ButtonPicture> out;
    for (const auto& [number, output] : numbers) {
        const auto& key = keys[index(output)];
        if (!key) continue;
        if (const auto shape = key_shape(key_glyph(key->key)); !shape.empty()) out.push_back({number, std::string(key_name(key->key)), shape});
    }
    const auto way_keys = [&](PadOutput up) {  // each group is in the order up, down, left, right
        std::array<std::optional<Binding>, 4> four;
        for (std::size_t i = 0; i < 4; ++i) four[i] = keys[index(up) + i];
        return four;
    };
    const auto has = [&](const std::array<std::optional<Binding>, 4>& four, unsigned ways) {
        for (std::size_t i = 0; i < 4; ++i) if ((ways & 1u << i) && (!four[i] || key_shape(key_glyph(four[i]->key)).empty())) return false;
        return true;
    };
    const auto pad = way_keys(PadOutput::Up);
    for (const auto& [number, from, all] : groups) {
        auto ways = all;
        auto four = from == From::Pad ? pad : way_keys(from == From::LeftStick ? PadOutput::LeftStickUp : PadOutput::RightStickUp);
        // The game shows left and right there, but it is up and down.
        if (zoom && from == From::Pad && all == Horizontal) if (const std::array<std::string_view, 4> glyphs{key_glyph((*zoom)[0]), key_glyph((*zoom)[1])}; !key_shape(glyphs[0]).empty() && !key_shape(glyphs[1]).empty()) {
            const auto name = std::string(key_name((*zoom)[0])) + "/" + std::string(key_name((*zoom)[1]));
            out.push_back({number, name, kept(name, [&] { return draw_keys(glyphs, Vertical); })});
            continue;
        }
        if (wheel && from == (*wheel == PadLayout::Stick::Left ? From::LeftStick : From::RightStick) && !(all & ~Vertical)) {
            const std::string name = all == Vertical ? "Wheel up/down" : all == Up ? "WheelUp" : "WheelDown";
            out.push_back({number, name, all == Vertical ? kept(name, [] { return draw_keys({"wheelup", "wheeldown"}, Vertical); }) : key_shape(all == Up ? "wheelup" : "wheeldown")});
            continue;
        }
        const bool moves = mouse && from == (*mouse == PadLayout::Stick::Left ? From::LeftStick : From::RightStick);
        // A menu takes both, and there the keys press the D-pad.
        if (!moves && from == From::LeftStick && std::none_of(four.begin(), four.end(), [](const auto& key) { return key.has_value(); })) four = pad;
        if (ways == All && !moves && !has(four, All)) ways = has(four, Horizontal) ? Horizontal : has(four, Vertical) ? Vertical : All;  // a car only steers with it
        if (has(four, ways)) {
            std::string name;
            std::array<std::string_view, 4> glyphs;
            for (std::size_t i = 0; i < 4; ++i) if (ways & 1u << i) {
                name += (name.empty() ? "" : ways == Vertical ? "/" : "+") + std::string(key_name(four[i]->key));
                glyphs[i] = key_glyph(four[i]->key);
            }
            const auto shape = std::has_single_bit(ways) ? key_shape(glyphs[static_cast<std::size_t>(std::countr_zero(ways))]) : kept(name, [&] { return draw_keys(glyphs, ways); });
            out.push_back({number, name, shape});
        } else if (moves) {
            // Not the name of a key: Mouse4 is one.
            std::string name = "Mouse";
            for (const auto& [way, text] : {std::pair{Up, " up"}, {Down, " down"}, {Left, " left"}, {Right, " right"}}) if (ways & way) name += text;
            out.push_back({number, name, kept(name, [&] { return draw_mouse(ways); })});
        }
    }
    return out;
}
std::optional<ButtonPicture> keys_picture(unsigned number, std::span<const Key> keys) {
    std::array<std::string_view, 4> glyphs{};
    std::array<std::string, 4> names;
    const auto take = [&](std::size_t at, Key key) {
        if (key == Key::Count || key_shape(key_glyph(key)).empty()) return;
        glyphs[at] = key_glyph(key);
        names[at] = key_name(key);
    };
    if (keys.size() == 1) take(2, keys[0]);
    if (keys.size() == 2) take(2, keys[0]), take(3, keys[1]);
    if (keys.size() == 4) for (std::size_t i = 0; i < 4; ++i) take(i, keys[i]);
    if (keys.size() == 1) return glyphs[2].empty() ? std::nullopt : std::optional(ButtonPicture{number, names[2], key_shape(glyphs[2])});
    unsigned ways = 0;
    for (std::size_t i = 0; i < 4; ++i) if (!glyphs[i].empty()) ways |= 1u << i;
    // As button_pictures() draws and names them: one name is one drawing.
    for (const auto drawn : {All, Horizontal, Vertical}) {
        if ((ways & drawn) != drawn) continue;
        std::string name;
        for (std::size_t i = 0; i < 4; ++i) if (drawn & 1u << i) name += (name.empty() ? "" : drawn == Vertical ? "/" : "+") + names[i];
        return ButtonPicture{number, name, kept(name, [&] { return draw_keys(glyphs, drawn); })};
    }
    return {};
}
ButtonPicture mouse_picture(unsigned number) { return {number, "Mouse up down left right", kept("Mouse up down left right", [] { return draw_mouse(All); })}; }
}  // namespace kbm::gfx
