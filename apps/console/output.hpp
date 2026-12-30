// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Clock, signals and a standard output that cannot hold the program up for ever.
#include "kbm/types.hpp"
#include <cerrno>
#include <csignal>
#include <ctime>
#include <fcntl.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace kbm::diag {
inline volatile std::sig_atomic_t stop_requested = 0;
inline void catch_signals() {
    struct sigaction a{};
    a.sa_handler = [](int) { stop_requested = 1; };
    for (const int s : {SIGINT, SIGTERM, SIGHUP}) sigaction(s, &a, nullptr);
    a.sa_handler = SIG_IGN;
    sigaction(SIGPIPE, &a, nullptr);
}
inline Time now() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return std::chrono::duration_cast<Time>(std::chrono::seconds(t.tv_sec) + std::chrono::nanoseconds(t.tv_nsec));
}
inline Time wait(Time time) {
    const auto until = now() + time;
    for (auto t = now(); t < until; t = now()) {
        const auto left = std::chrono::duration_cast<std::chrono::nanoseconds>(until - t).count();
        const timespec s{static_cast<std::time_t>(left / 1'000'000'000), static_cast<long>(left % 1'000'000'000)};
        nanosleep(&s, nullptr);
    }
    return now();
}
// Whether writing now returns at once.
inline bool unblocked_output() {
    const int f = fcntl(STDOUT_FILENO, F_GETFL);
    return f >= 0 && fcntl(STDOUT_FILENO, F_SETFL, f | O_NONBLOCK) == 0 && (fcntl(STDOUT_FILENO, F_GETFL) & O_NONBLOCK);
}
// False: writing could block for ever. Then no device may be taken.
inline bool bound_output() {
    if (unblocked_output()) return true;
    const timeval limit{5, 0};
    return setsockopt(STDOUT_FILENO, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit) == 0;
}
// False: the other end is closed, or took nothing for five seconds.
inline bool write_line(const std::string& line) {
    const auto until = now() + std::chrono::seconds(5);
    for (std::size_t done = 0; done < line.size();) {
        const auto n = ::write(STDOUT_FILENO, line.data() + done, line.size() - done);
        if (n > 0) { done += static_cast<std::size_t>(n); continue; }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno != EAGAIN) return false;
        // One limit for the whole line, however the waiting is done.
        const auto left = (until - now()) / std::chrono::milliseconds(1);
        pollfd p{STDOUT_FILENO, POLLOUT, 0};
        if (left <= 0 || poll(&p, 1, static_cast<int>(left)) == 0) return false;
    }
    return true;
}
// What the PC has sent, without waiting. elfldr makes the connection our standard input.
inline std::string read_input(bool& open) {
    pollfd p{STDIN_FILENO, POLLIN, 0};
    if (!open || poll(&p, 1, 0) <= 0 || !(p.revents & POLLIN)) return {};
    char data[4096];
    const auto n = ::read(STDIN_FILENO, data, sizeof data);
    if (n == 0 || (n < 0 && errno != EINTR && errno != EAGAIN)) open = false;
    return n > 0 ? std::string(data, static_cast<std::size_t>(n)) : std::string{};
}
// Notices a closed connection even while there is nothing to write.
inline bool reader_left() {
    pollfd p{STDOUT_FILENO, 0, 0};
    return poll(&p, 1, 0) > 0 && (p.revents & (POLLHUP | POLLERR | POLLNVAL));
}
template <class Diagnostic> void run(Diagnostic& d) {
    d.start(now());
    for (;;) {
        const auto t = wait(std::chrono::milliseconds(1));
        if (stop_requested) d.stop("signal", t);
        else if (reader_left()) d.stop("output_closed", t);
        if (!d.step(t)) return;
    }
}
}  // namespace kbm::diag
