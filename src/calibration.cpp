// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/calibration.hpp"
#include <cmath>

namespace kbm {
namespace { constexpr double cm_per_inch = 2.54; }

std::optional<double> measured_dpi(MouseCounts moved, double cm) {
    const auto counts = std::hypot(static_cast<double>(moved.x), static_cast<double>(moved.y));
    if (!std::isfinite(cm) || cm < 1 || counts < 100) return std::nullopt;
    const auto dpi = counts / cm * cm_per_inch;
    if (dpi > 100000) return std::nullopt;
    return dpi;
}
double cm_per_turn(const MouseSettings& s, double dpi) {
    return 360. / (s.degrees_per_count * s.sensitivity) / dpi * cm_per_inch;
}
std::optional<double> sensitivity_for_turn(const MouseSettings& s, double dpi, double cm) {
    if (!std::isfinite(dpi) || !std::isfinite(cm) || dpi <= 0 || cm <= 0) return std::nullopt;
    Config c = default_config();
    c.mouse = s;
    c.mouse.sensitivity = 360. / (cm / cm_per_inch * dpi * s.degrees_per_count);
    if (has_errors(validate(c))) return std::nullopt;
    return c.mouse.sensitivity;
}
}  // namespace kbm
