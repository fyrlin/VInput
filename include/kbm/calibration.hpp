// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Relates mouse settings to physical distance.
#include "kbm/config.hpp"

namespace kbm {
// DPI from moving the mouse `cm` in a straight line. nullopt if the numbers cannot be
// a real measurement (under 1 cm, under 100 counts, or over 100000 DPI).
std::optional<double> measured_dpi(MouseCounts moved, double cm);
// Distance for a full horizontal turn, without ADS or a run-time aim scale.
double cm_per_turn(const MouseSettings& settings, double dpi);
// Sensitivity that makes a full turn take `cm`. nullopt if outside the valid range.
std::optional<double> sensitivity_for_turn(const MouseSettings& settings, double dpi, double cm);
}  // namespace kbm
