// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Follows mouse counts from the device to the camera and says where each of them went.
// Measures only: nothing here reaches a game.
#include "kbm/output.hpp"

namespace kbm {

// Takes what an adapter for a game would take, and only adds it up.
class AimRecorder : public AimSink {
public:
    bool publish(Angles total, std::uint32_t epoch) override {
        if (epoch_ == epoch) turned_ = {turned_.yaw + total.yaw - last_.yaw, turned_.pitch + total.pitch - last_.pitch};
        epoch_ = epoch;
        last_ = total;
        return true;
    }
    bool release() override { epoch_.reset(); return true; }
    [[nodiscard]] AimDelivery delivery() const override { return AimDelivery::NoInterface; }
    [[nodiscard]] Angles turned() const { return turned_; }
private:
    Angles turned_, last_;
    std::optional<std::uint32_t> epoch_;
};

class AimMeter {
public:
    // Net totals: raw = blocked + other + skipped + sent.
    struct Totals {
        MouseCounts raw;      // decoded from the devices' reports
        MouseCounts blocked;  // not accepted by Input: no focus, or too little to take over from a controller
        MouseCounts other;    // for something else than the camera: menu, wheel, minigame, meter
        MouseCounts skipped;  // for the camera, but not handed over: first frame, stall, unplugged
        MouseCounts sent;     // through the native path
        Angles turned;        // by those, in radians
    };
    // From the first count to the last, once the mouse has rested for `rest`.
    struct Move {
        Time lasted{0};
        std::uint64_t reports = 0;
        MouseCounts raw, sent;
        Angles turned;
        double peak = 0;                   // counts per second, over the fastest `window`
        Angles after;                      // the part of `turned` that came after the mouse had stopped
        std::optional<Time> stick_tail;    // how long the stick stayed out afterwards; empty: it was not used
    };
    static constexpr Time rest = std::chrono::milliseconds(200), window = std::chrono::milliseconds(24), longest_tail = std::chrono::seconds(1);

    // Once per controller frame, after GameLink::update(). `raw` and `reports`: totals over all
    // devices, of movement only. `stick_out`: the right stick is away from the centre.
    void update(const Snapshot& s, MouseCounts raw, std::uint64_t reports, MouseCounts sent, Angles turned, bool stick_out, Time now);
    [[nodiscard]] const Totals& totals() const { return totals_; }
    [[nodiscard]] double reports_per_second() const { return rate_; }  // over the last full second
    std::optional<Move> take_move() { return std::exchange(done_, std::nullopt); }
private:
    struct Point { Time at{0}; MouseCounts raw; };
    Totals totals_;
    std::uint64_t reports_ = 0, rate_from_ = 0;
    std::optional<Time> rate_since_;
    double rate_ = 0;
    Totals before_;                 // at the start of the current movement
    std::uint64_t reports_before_ = 0;
    Angles at_stop_;                // turned, in the frame of the latest count
    bool moving_ = false, stick_seen_ = false;
    Time began_{0}, last_count_{0}, stick_last_{0}, last_update_{0};
    std::array<Point, 4> recent_{};
    std::size_t next_ = 0, filled_ = 0;
    double peak_ = 0;
    std::optional<Move> done_;
};

}  // namespace kbm
