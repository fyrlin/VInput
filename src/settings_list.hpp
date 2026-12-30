// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Private to the core: the one list of settings, and number formatting.
#include "kbm/config.hpp"
#include <locale>
#include <sstream>

namespace kbm {
// Streams with the classic locale instead of from_chars/strtod: floating-point
// from_chars is missing in older libc++, and strtod follows the global locale.
template <class T> bool read_number(std::string_view text, T& value) {
    std::istringstream in{std::string(text)};
    in.imbue(std::locale::classic());
    T parsed{};
    if (!(in >> parsed) || in.peek() != std::istringstream::traits_type::eof()) return false;
    value = parsed;
    return true;
}
std::string write_number(double value);  // the shortest text that reads back the same

// Drives parsing, validation, serialization and the settings service.
template <class C, class F> void each_setting(C& c, F f) {
    f("mouse", "degrees_per_count", c.mouse.degrees_per_count, 0.0001, 1.0, "Degrees per count");
    f("mouse", "sensitivity", c.mouse.sensitivity, 0.01, 100.0, "Sensitivity");
    f("mouse", "ads_sensitivity", c.mouse.ads_sensitivity, 0.01, 100.0, "Aim down sights");
    f("mouse", "vehicle_sensitivity", c.mouse.vehicle_sensitivity, 0.01, 100.0, "In vehicles");
    f("mouse", "vertical_scale", c.mouse.vertical_scale, 0.01, 10.0, "Vertical scale");
    f("mouse", "invert_x", c.mouse.invert_x, 0, 1, "Invert horizontal aim");
    f("mouse", "invert_y", c.mouse.invert_y, 0, 1, "Invert vertical aim");
    f("mouse", "cursor_speed", c.mouse.cursor_speed, 0.01, 100.0, "Cursor speed");
    f("mouse", "radial_counts", c.mouse.radial_counts, 10.0, 10000.0, "Radial menu radius (counts)");
    f("device", "mouse_threshold_counts", c.device.mouse_threshold_counts, 1, 10000, "Mouse travel (counts)");
    f("device", "mouse_window_ms", c.device.mouse_window_ms, 1, 5000, "Movement window (ms)");
    f("device", "cooldown_ms", c.device.cooldown_ms, 0, 5000, "Switch cooldown (ms)");
    f("device", "stick_enter", c.device.stick_enter, 0.01, 1.0, "Stick activation");
    f("device", "stick_release", c.device.stick_release, 0.0, 1.0, "Stick release");
    f("gestures", "hold_ms", c.gestures.hold_ms, 50, 2000, "Hold after (ms)");
    f("gestures", "pulse_ms", c.gestures.pulse_ms, 10, 1000, "Length of a short press (ms)");
    f("gestures", "drag_counts", c.gestures.drag_counts, 1, 1000, "Drag after (counts)");
    f("analog", "pressure_counts", c.analog.pressure_counts, 50, 10000, "Trigger pressure travel (counts)");
    f("analog", "precise", c.analog.precise, 0.05, 1.0, "Slow movement strength");
    f("analog", "stick_counts", c.analog.stick_counts, 50, 10000, "Mouse as stick: radius (counts)");
    f("analog", "stick_sensitivity", c.analog.stick_sensitivity, 0.05, 20.0, "Mouse as stick: speed");
    f("stick_aim", "turn_speed", c.stick_aim.turn_speed, 20.0, 2000.0, "Fastest turn (degrees per second)");
    f("stick_aim", "vertical_speed", c.stick_aim.vertical_speed, 20.0, 2000.0, "Fastest vertical turn (degrees per second)");
    f("stick_aim", "aim_turn_speed", c.stick_aim.aim_turn_speed, 20.0, 2000.0, "Fastest turn while aiming (degrees per second)");
    f("stick_aim", "aim_vertical_speed", c.stick_aim.aim_vertical_speed, 20.0, 2000.0, "Fastest vertical turn while aiming (degrees per second)");
    f("stick_aim", "deadzone", c.stick_aim.deadzone, 0.0, 0.5, "The game's stick deadzone");
    f("stick_aim", "game_curve", c.stick_aim.game_curve, 0, 1, "Use the measured response curves");
    f("stick_aim", "curve", c.stick_aim.curve, 1.0, 5.0, "Own response curve");
    f("stick_aim", "aim_curve", c.stick_aim.aim_curve, 1.0, 5.0, "Own response curve while aiming");
    f("stick_aim", "undo_snapping", c.stick_aim.undo_snapping, 0, 1, "Undo the game's direction snapping");
    f("stick_aim", "speed_ramp", c.stick_aim.speed_ramp, 0.0, 100.0, "How fast turns speed up (per second)");
    f("stick_aim", "smoothing_ms", c.stick_aim.smoothing_ms, 4.0, 100.0, "Smoothing (ms, one frame of the game)");
    f("stick_aim", "carry_ms", c.stick_aim.carry_ms, 0.0, 500.0, "Finish fast turns within (ms)");
    f("native_aim", "smoothing_ms", c.native_aim.smoothing_ms, 0.0, 100.0, "Native smoothing (ms)");
    f("native_aim", "acceleration", c.native_aim.acceleration, 0.0, 2.0, "Native acceleration");
}
}  // namespace kbm
