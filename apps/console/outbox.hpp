// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Lines for the PC that never hold up the controller: what does not fit waits here.
#include "kbm/types.hpp"
#include <cerrno>
#include <functional>
#include <string>
#include <sys/types.h>

namespace kbm::diag {
class Outbox {
public:
    // Like write() on a file that does not block; a negative result leaves errno.
    using Put = std::function<ssize_t(const char* data, std::size_t size)>;
    using Clock = Time (*)();
    static constexpr std::size_t live_limit = 16 * 1024, limit = 1024 * 1024;
    static constexpr Time patience = std::chrono::seconds(5);
    Outbox(Put put, Clock clock) : put_(std::move(put)), clock_(clock), progress_(clock()) {}

    // False: nobody reads any more.
    bool write(const std::string& line) {
        if (waiting_.size() + line.size() > limit) closed_ = true;
        if (closed_) return false;
        if (waiting_.empty()) progress_ = clock_();
        waiting_ += line;
        return flush();
    }
    // A line that may be left out. False: it was.
    bool live(const std::string& line) {
        if (closed_ || waiting_.size() + line.size() > live_limit) return false;
        return write(line);
    }
    // Call often; it makes only a few attempts at a time. False: closed, or nothing was taken for `patience`.
    bool flush() {
        for (int tries = 0; tries < 4 && !closed_ && !waiting_.empty(); ++tries) {
            const auto n = put_(waiting_.data(), waiting_.size());
            if (n > 0) {
                waiting_.erase(0, static_cast<std::size_t>(n));
                progress_ = clock_();
                continue;
            }
            const bool interrupted = n < 0 && errno == EINTR;
            if ((n < 0 && !interrupted && errno != EAGAIN && errno != EWOULDBLOCK) || clock_() - progress_ >= patience) closed_ = true;
            if (!interrupted) break;
        }
        return !closed_;
    }
    [[nodiscard]] bool empty() const { return waiting_.empty(); }
    [[nodiscard]] bool closed() const { return closed_; }
private:
    Put put_;
    Clock clock_;
    std::string waiting_;
    Time progress_;
    bool closed_ = false;
};
}  // namespace kbm::diag
