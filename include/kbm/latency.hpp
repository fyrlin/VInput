// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "kbm/types.hpp"
#include <vector>

namespace kbm {

struct LatencySummary {
    std::size_t samples = 0;   // in the current window
    std::size_t rejected = 0;  // negative: the two timestamps used different clocks
    Time min{0}, median{0}, p95{0}, p99{0}, max{0};
};

// Keeps the most recent samples. Not thread-safe.
class LatencyStats {
public:
    explicit LatencyStats(std::size_t window = 4096) : window_(window ? window : 1) {}
    void add(Time sample);
    void reset() { samples_.clear(); next_ = rejected_ = 0; }
    [[nodiscard]] LatencySummary summary() const;  // nearest-rank percentiles
private:
    std::size_t window_, next_ = 0, rejected_ = 0;
    std::vector<Time> samples_;
};

// Report rate of one mouse, from the median gap between reports while it moves.
class ReportRate {
public:
    void add(Time timestamp);
    void reset() { gaps_.reset(); last_.reset(); }
    [[nodiscard]] double hertz() const;  // 0 until there is enough data
private:
    LatencyStats gaps_{1024};
    std::optional<Time> last_;
};

}  // namespace kbm
