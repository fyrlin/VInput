// SPDX-License-Identifier: GPL-3.0-only
// Ported to C++ from gta6-mnk-mod, by PhialsBasement. C++ version Copyright (C) 2026 fyrlin.
// The header lists what changed.
#include "kbm/mnk/look_stick.hpp"
#include "kbm/output.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace kbm::mnk {
namespace {
constexpr double reads = 127.;  // the game divides the byte, less 127.5, by this
double length(Vec2 v) { return std::hypot(v.x, v.y); }
Vec2 operator*(Vec2 v, double k) { return {v.x * k, v.y * k}; }
Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }

double limit(double degrees) { return std::cos(degrees * std::numbers::pi / 180); }
// Close to vertical and to horizontal the game shrinks the smaller part.
Vec2 snap(Vec2 way) {
    static const double vertical = limit(20), horizontal = limit(10);
    const auto keep = [](double big, double from) { return big > from ? 1 - (big - from) / (1 - from) : 1; };
    return {way.x * keep(std::abs(way.y), vertical), way.y * keep(std::abs(way.x), horizontal)};
}
Vec2 along(double angle) { return {std::cos(angle), std::sin(angle)}; }
// The direction to push so that it is `way` after snapping, as long as the game then needs.
Vec2 unsnap(Vec2 way) {
    const double wanted = std::atan2(std::abs(way.y), std::abs(way.x));
    double low = 0, high = std::numbers::pi / 2;
    for (int i = 0; i < 40; ++i) {
        const auto middle = (low + high) / 2;
        const auto got = snap(along(middle));
        (std::atan2(got.y, got.x) < wanted ? low : high) = middle;
    }
    const auto push = along(wanted == 0 ? 0 : wanted >= std::numbers::pi / 2 ? std::numbers::pi / 2 : (low + high) / 2);
    return Vec2{std::copysign(push.x, way.x), std::copysign(push.y, way.y)} * (1 / length(snap(push)));
}
Vec2 as_read(double x_byte, double y_byte) {  // y down in bytes, up here
    return {std::clamp((x_byte - 127.5) / reads, -1., 1.), -std::clamp((y_byte - 127.5) / reads, -1., 1.)};
}
}  // namespace

LookResponse::LookResponse(const StickAimSettings& s, bool aiming)
    : deadzone_(s.deadzone), exponent_(aiming ? s.aim_curve : s.curve), edge_(1),
      measured_(s.game_curve), aiming_(aiming), snaps_(s.undo_snapping) {
    edge_ = weight(1);
}
double LookResponse::weight(double m) const {
    m = std::clamp(m, 0., 1.);
    if (!measured_) return m > 0 ? std::pow(m, exponent_ - 1) : 0;
    const auto curve = aiming_   ? 0.6 * std::pow(m, 1.25)
                       : m <= 0.9 ? 0.7 * (m / 0.9) * (m / 0.9)
                                  : 0.7 + 0.05 * std::sqrt((m - 0.9) * 10);
    return std::min(curve, m);
}
double LookResponse::curve(double m) const { return m * weight(m) / edge_; }
double LookResponse::unbend(double turn) const {
    if (turn >= 1) return 1;
    double low = 0, high = 1;
    for (int i = 0; i < 40; ++i) (curve((low + high) / 2) < turn ? low : high) = (low + high) / 2;
    return (low + high) / 2;
}
Vec2 LookResponse::turn(Vec2 stick) const {
    const auto pushed = length(stick);
    if (pushed <= deadzone_) return {};
    auto v = stick * (std::min(1., (pushed - deadzone_) / (1 - deadzone_)) / pushed);
    if (snaps_) v = snap(v * (1 / length(v))) * length(v);
    const auto m = length(v);
    return m > 0 ? v * (weight(m) / edge_) : Vec2{};
}
Vec2 LookResponse::stick(Vec2 turn) const {
    const auto size = length(turn);
    if (size <= 0) return {};
    const auto way = turn * (1 / size);
    auto push = (snaps_ ? unsnap(way) : way) * unbend(size);
    if (const auto far = length(push); far > 1) push = push * (1 / far);
    const auto far = length(push);
    return push * ((deadzone_ + (1 - deadzone_) * far) / far);
}

double LookStick::chance() {
    random_ ^= random_ << 13;
    random_ ^= random_ >> 7;
    random_ ^= random_ << 17;
    return static_cast<double>(random_ >> 11) * 0x1p-53;
}

Vec2 LookStick::update(Angles moved, bool aiming, const StickAimSettings& s, Time now) {
    // After so long without us the controller is at rest, so nothing is left to finish.
    if (last_ && now - *last_ > pad_silence) {
        points_.clear();
        total_ = wanted_ = {};
        ramp_ = 0;
    }
    // Movement comes once per call, so nothing shorter than the time between two can be averaged.
    // Between two calls the stick stays where it is: a shorter window would turn too far.
    const auto least = std::chrono::duration_cast<Time>(std::chrono::duration<double, std::milli>(s.smoothing_ms));
    // After a break, movement counts as made just now, not as spread over the break.
    constexpr Time longest_call = std::chrono::milliseconds(20);
    const auto frame = last_ ? std::max(least, std::min(now - *last_, longest_call)) : least;
    const auto window = static_cast<double>(frame.count()) / 1e6;
    const auto before = last_ && now > *last_ ? std::max(*last_, now - frame) : now - std::min(frame, Time(1000));
    const auto dt = last_ ? static_cast<double>((now - before).count()) / 1e6 : 0.;
    last_ = now;
    const LookResponse response(s, aiming);
    constexpr double degrees = 180 / std::numbers::pi;
    const Vec2 fastest{aiming ? s.aim_turn_speed : s.turn_speed, aiming ? s.aim_vertical_speed : s.vertical_speed};
    const Vec2 movement{moved.yaw * degrees / fastest.x, moved.pitch * degrees / fastest.y};  // seconds of the fastest turn

    // What the stick could not turn since the last call: movement for later, within limits.
    Vec2 owed;
    if (const auto size = length(wanted_); size > 0) {
        const auto possible = std::min(size, 1.);
        const auto weight = response.weight(length(response.stick(wanted_ * (possible / size))));
        double grown = 1;
        if (s.speed_ramp > 0) {
            // The game lets it grow once per frame, so on average it is half a frame ahead of us.
            grown = weight > 0 ? std::min(1., (ramp_ + s.speed_ramp * window / 2) / weight) : 1;
            ramp_ = ramp_ < weight ? std::min(weight, ramp_ + s.speed_ramp * dt) : std::max(weight, ramp_ - s.speed_ramp * dt);
        }
        owed = wanted_ * ((1 - possible / size * grown) * dt);
        const auto waiting = (size - possible) * window, most = s.carry_ms / 1000;
        if (waiting > most) owed = owed * (most / waiting);
    } else {
        ramp_ = std::max(0., ramp_ - s.speed_ramp * dt);
    }
    // Turning back ends what was left of a fast movement.
    if (length(wanted_) > 1 && movement.x * wanted_.x + movement.y * wanted_.y < 0) {
        points_.clear();
        owed = {};
    }

    if (const auto add = movement + owed; add != Vec2{}) {
        if (points_.empty() || points_.back().time < before) points_.push_back({before, total_});
        total_ = total_ + add;
        points_.push_back({now, total_});
    }
    const auto start = now - frame;
    while (points_.size() >= 2 && points_[1].time <= start) points_.pop_front();
    if (points_.size() < 2) {
        points_.clear();
        total_ = wanted_ = {};
        return {};
    }
    auto from = points_[0].total;
    if (points_[0].time < start) {
        const auto part = static_cast<double>((start - points_[0].time).count()) / static_cast<double>((points_[1].time - points_[0].time).count());
        from = from + (points_[1].total - from) * part;
    }
    wanted_ = (total_ - from) * (1 / window);
    if (length(wanted_) < 1e-9) return {};

    // The stick has 256 steps. Between two of them it takes one at random, weighted so that
    // the turn to expect is the wanted one, whichever moments the game sees.
    const auto aim = length(wanted_) > 1 ? wanted_ * (1 / length(wanted_)) : wanted_;
    const auto exact = response.stick(aim);
    const auto choose = [&](double byte, double wanted, auto turn_with) {
        const auto low = std::clamp(std::floor(byte), 0., 254.);
        const auto a = turn_with(low), b = turn_with(low + 1);
        const auto high = a == b ? 0.5 : std::clamp((wanted - a) / (b - a), 0., 1.);
        return low + (chance() < high ? 1 : 0);
    };
    const auto x = 127.5 + reads * exact.x, y = 127.5 - reads * exact.y;
    const auto bx = choose(x, aim.x, [&](double b) { return response.turn(as_read(b, y)).x; });
    const auto by = choose(y, aim.y, [&](double b) { return response.turn(as_read(x, b)).y; });
    return {(bx - 127.5) / 127.5, -(by - 127.5) / 127.5};
}
}  // namespace kbm::mnk
