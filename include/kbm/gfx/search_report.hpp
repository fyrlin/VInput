// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// What the icon finder sends to the PC: one JSON object per line. It describes movies and
// never contains one. Read by tools/find_icons.py.
#include "kbm/gfx/movie_search.hpp"

namespace kbm::gfx {
using WriteLine = std::function<void(const std::string&)>;
// Looks through everything. `go_on` is asked before each piece: false ends the search early.
void search_and_report(std::uint64_t top_table, const ReadPhysical& read, const std::function<bool()>& go_on, const WriteLine& write);
}  // namespace kbm::gfx
