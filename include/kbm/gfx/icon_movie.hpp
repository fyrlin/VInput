// Copyright (C) 2026 fyrlin
// Copyright (C) 2026 the authors of gta-vi-controller-icons-mod, larp and Darner
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The game's button pictures: one small UI movie with a numbered icon for each control.
// From gta-vi-controller-icons-mod ffaa879, native/src/gfx.rs and prompts.rs
// (third_party/controller-icons), adapted from gamingwithhomie/larp 459db13 with credits to
// Darner. Rewritten from Rust to C++ on 2026-12-26. Changed: only recognising, no drawing yet;
// a refusal says more; every count is bounded, because the input is the memory of a running game.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace kbm::gfx {
using Bytes = std::span<const std::uint8_t>;
inline constexpr std::size_t header_bytes = 8;
inline constexpr std::size_t largest_movie = 1 << 20;  // the icon movie of the Xbox build has 28 KB

// The length a movie's header gives, with the header itself. Empty: no header, or no sensible length.
std::optional<std::size_t> movie_length(Bytes header);

enum class Verdict : std::uint8_t {
    NotAMovie,      // the header is right, the rest is not
    OtherMovie,     // of something else
    Unreadable,     // the icons, but built in a way we do not read
    Icons           // the icons, and we could draw them anew
};
std::string_view verdict_id(Verdict v);

struct Icon {
    std::uint32_t number = 0;           // of the control it shows: 30 to 33 are the four face buttons
    std::vector<std::uint16_t> shapes;  // back to front
    bool replaceable = false;           // its shapes are drawn nowhere else
};
struct MovieReport {
    Verdict verdict = Verdict::NotAMovie;
    std::uint8_t version = 0;
    std::size_t shapes = 0, sprites = 0;
    std::vector<std::string> names;  // of what the movie exports
    std::vector<Icon> icons;         // empty unless the verdict is Icons
};
MovieReport inspect(Bytes movie);
}  // namespace kbm::gfx
