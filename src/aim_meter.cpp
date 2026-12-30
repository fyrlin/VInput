// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/aim_meter.hpp"
#include <cmath>

namespace kbm {
namespace {
constexpr MouseCounts minus(MouseCounts a, MouseCounts b) { return {a.x - b.x, a.y - b.y}; }
constexpr Angles minus(Angles a, Angles b) { return {a.yaw - b.yaw, a.pitch - b.pitch}; }
using Seconds = std::chrono::duration<double>;
}  // namespace

void AimMeter::update(const Snapshot& s, MouseCounts raw, std::uint64_t reports, MouseCounts sent, Angles turned, bool stick_out, Time now) {
    MouseCounts direct;
    for (const auto& m : s.moved) direct = {direct.x + m.direct_counts.x, direct.y + m.direct_counts.y};
    const auto last = totals_;
    totals_ = {raw, minus(raw, s.motion), minus(s.motion, direct), minus(direct, sent), sent, turned};

    if (!rate_since_) { rate_since_ = now; rate_from_ = reports; }
    else if (now - *rate_since_ >= std::chrono::seconds(1)) {
        rate_ = static_cast<double>(reports - rate_from_) / Seconds(now - *rate_since_).count();
        rate_since_ = now;
        rate_from_ = reports;
    }

    const bool counts = reports != reports_;
    if (counts && !moving_) {
        moving_ = true;
        before_ = last;
        reports_before_ = reports_;
        began_ = last_update_ == Time{0} ? now : last_update_;  // the first report came after that
        recent_[0] = {began_, last.raw};
        next_ = filled_ = 1;
        peak_ = 0;
        stick_seen_ = false;
        done_.reset();
    }
    reports_ = reports;
    last_update_ = now;
    if (!moving_) return;

    if (stick_out) { stick_seen_ = true; stick_last_ = now; }
    if (counts) {
        last_count_ = now;
        at_stop_ = turned;  // of these counts too: they were handed over in this very frame
    }
    if (now - recent_[(next_ + recent_.size() - 1) % recent_.size()].at >= window / 3) {
        recent_[next_] = {now, raw};
        next_ = (next_ + 1) % recent_.size();
        filled_ = std::min(filled_ + 1, recent_.size());
        if (filled_ == recent_.size()) {
            const auto& first = recent_[next_];
            const auto moved = minus(raw, first.raw);
            peak_ = std::max(peak_, std::hypot(static_cast<double>(moved.x), static_cast<double>(moved.y)) / Seconds(now - first.at).count());
        }
    }
    // In a minigame the stick stays where it is, so do not wait for it for ever.
    if (now - last_count_ < rest || (stick_out && now - last_count_ < longest_tail)) return;
    moving_ = false;
    done_ = Move{last_count_ - began_, reports - reports_before_, minus(raw, before_.raw), minus(sent, before_.sent), minus(turned, before_.turned), peak_,
                 minus(turned, at_stop_), stick_seen_ ? std::optional(std::max(stick_last_ - last_count_, Time{0})) : std::nullopt};
}
}  // namespace kbm
