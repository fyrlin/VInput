// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Pictures of keys as filled outlines, and which one belongs on which button icon of GTA VI.
#include "kbm/game.hpp"
#include <span>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kbm::gfx {
// For each fill: colour, number of outlines, then for each its number of points and x, y in 1/16
// of a pixel, 64 by 64. Empty: there is no picture. tools/make_key_shapes.py
std::span<const std::int32_t> key_shape(std::string_view glyph);

struct ButtonPicture {
    unsigned number = 0;  // N of the game's Main_Button_N
    std::string key;
    std::span<const std::int32_t> shape;
};
// The numbers are from truekeys d7e3326, tools/build_icon_library.py. On the PS5, 30 to 39, 4 to 7
// and 16 were seen with the buttons they should have. A stick, or the D-pad as a whole, shows the keys for its
// directions together, or a mouse with arrows. Buttons without one right key are left out.
std::vector<ButtonPicture> button_pictures(const Config& config, const PadLayout& layout, Context context, std::optional<Layer> open = {});
// The same from which key each button has.
std::vector<ButtonPicture> button_pictures(const std::array<std::optional<Binding>, pad_output_count>& keys, std::optional<PadLayout::Stick> mouse = {},
                                          std::optional<PadLayout::Stick> wheel = {}, std::optional<std::array<Key, 2>> zoom = {});  // zoom: in and out, through a scope; up and down in the weapon wheel
// One picture made of some keys: of one, of two that are held together, or of those for up, down, left and right (Key::Count: none).
// Empty if there is none for them. For a stick without keys, the mouse.
std::optional<ButtonPicture> keys_picture(unsigned number, std::span<const Key> keys);
ButtonPicture mouse_picture(unsigned number);
}  // namespace kbm::gfx
