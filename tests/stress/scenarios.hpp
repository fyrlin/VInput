// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "kbm/types.hpp"
#include <random>
#include <span>
#include <string>
#include <vector>

namespace stress {
enum class Op {
    Key, Tap, Combo, Replug, Wheel, Move, Frame, Drain, Controller, Stick,
    Focus, Capture, Context, Facts, Radial, Rebind, Invalid, Reports,
    Eviction, Threshold, Recovery, Equip, Capacity, Handoff, Hold
};

struct Event {
    Op op;
    int id = 0;
    int value = 0;
    kbm::Key key = kbm::Key::Count;
    kbm::Time delay{};
};
using Trace = std::vector<Event>;

struct Failure {
    std::string what;
    std::string detail;
    std::size_t step = 0;
};

struct Suite {
    std::string_view name;
    Trace (*generate)(std::mt19937&, int steps);
    void (*run)(std::span<const Event>);
};
extern const Suite suites[6];
std::string describe(Event e);
}  // namespace stress
