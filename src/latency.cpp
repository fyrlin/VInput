// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/latency.hpp"
#include <algorithm>

namespace kbm {
void LatencyStats::add(Time sample) {
    if (sample < Time{0}) { ++rejected_; return; }
    if (samples_.size() < window_) samples_.push_back(sample);
    else samples_[next_] = sample;
    next_ = (next_ + 1) % window_;
}
LatencySummary LatencyStats::summary() const {
    LatencySummary out;
    out.samples = samples_.size();
    out.rejected = rejected_;
    if (samples_.empty()) return out;
    auto sorted = samples_;
    std::sort(sorted.begin(), sorted.end());
    const auto rank = [&](std::size_t percent) { return sorted[(sorted.size() * percent + 99) / 100 - 1]; };
    out.min = sorted.front();
    out.median = rank(50);
    out.p95 = rank(95);
    out.p99 = rank(99);
    out.max = sorted.back();
    return out;
}
void ReportRate::add(Time t) {
    // Longer gaps mean the mouse stopped, not that it reports slowly.
    if (last_ && t > *last_ && t - *last_ < std::chrono::milliseconds(50)) gaps_.add(t - *last_);
    last_ = t;
}
double ReportRate::hertz() const {
    const auto s = gaps_.summary();
    return s.samples < 20 || s.median <= Time{0} ? 0 : 1e6 / static_cast<double>(s.median.count());
}
}  // namespace kbm
