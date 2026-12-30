// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A program that this one carries, given to the loader of the same console, as a PC would do it. So a player has one file
// to load. Nothing here waits: step() is called between two controller reports.
#include "kbm/types.hpp"
#include <arpa/inet.h>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <fcntl.h>
#include <functional>
#include <netinet/in.h>
#include <optional>
#include <poll.h>
#include <span>
#include <string>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

namespace kbm::diag {
class CarriedProgram {
public:
    enum class State : std::uint8_t { Idle, Connecting, Sending, Running, Pausing, Ended, Failed };
    static constexpr std::uint16_t loader = 9021;
    static constexpr std::size_t piece = 64 * 1024;
    static constexpr Time connects_within = std::chrono::seconds(3), sent_within = std::chrono::seconds(15);
    static constexpr Time eof_after = std::chrono::seconds(2);  // older loaders start a program only when nothing more can come
    static constexpr Time speaks_within = std::chrono::seconds(15), again_after = std::chrono::seconds(10);

    explicit CarriedProgram(std::span<const std::byte> program, std::uint16_t port = loader) : program_(program), port_(port) {}
    CarriedProgram(const CarriedProgram&) = delete;
    CarriedProgram& operator=(const CarriedProgram&) = delete;
    ~CarriedProgram() { shut(); }

    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] int error() const { return error_; }  // of the connection, when it failed
    void start(Time now) {
        if (state_ != State::Idle) return;
        shut();
        sent_ = 0;
        spoke_ = again_ = ended_ = half_ = false;
        received_.clear();
        socket_ = socket(AF_INET, SOCK_STREAM, 0);
        const int f = socket_ < 0 ? -1 : fcntl(socket_, F_GETFL);
        if (f < 0 || fcntl(socket_, F_SETFL, f | O_NONBLOCK) != 0 || fcntl(socket_, F_SETFD, FD_CLOEXEC) != 0) return fail(errno);
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(port_);
        to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (connect(socket_, reinterpret_cast<const sockaddr*>(&to), sizeof to) != 0 && errno != EINPROGRESS && errno != EINTR) return fail(errno);
        go(State::Connecting, now);
    }
    // Each whole line the program says goes to `line`.
    void step(Time now, const std::function<void(const std::string&)>& line) {
        switch (state_) {
            case State::Connecting: {
                if (!ready(POLLOUT)) {
                    if (now - since_ >= connects_within) fail(ETIMEDOUT);
                    return;
                }
                int e = 0;
                socklen_t size = sizeof e;
                if (getsockopt(socket_, SOL_SOCKET, SO_ERROR, &e, &size) != 0) e = errno;
                if (e) return fail(e);
                return go(State::Sending, now);
            }
            case State::Sending: {
                const auto left = program_.subspan(sent_);
                const auto n = send(socket_, left.data(), left.size() < piece ? left.size() : piece, MSG_NOSIGNAL);
                if (n > 0) sent_ += static_cast<std::size_t>(n);
                else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return fail(errno);
                if (sent_ == program_.size()) return go(State::Running, now);
                if (now - since_ >= sent_within) fail(ETIMEDOUT);
                return;
            }
            case State::Running: return listen(now, line);
            case State::Pausing:
                if (now - since_ < again_after) return;
                state_ = State::Idle;
                return start(now);
            default: return;
        }
    }
private:
    [[nodiscard]] bool ready(short what) const {
        pollfd p{socket_, what, 0};
        return poll(&p, 1, 0) > 0;
    }
    void listen(Time now, const std::function<void(const std::string&)>& line) {
        char data[4096];
        for (int i = 0; i < 4; ++i) {
            const auto n = recv(socket_, data, sizeof data, 0);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) break;
            if (n <= 0) {  // the program is gone
                shut();
                if (again_) return go(State::Pausing, now);
                return go(ended_ ? State::Ended : State::Failed, now);
            }
            received_.append(data, static_cast<std::size_t>(n));
            for (std::size_t end; (end = received_.find('\n')) != std::string::npos; received_.erase(0, end + 1)) hear(received_.substr(0, end + 1), line);
            if (received_.size() > 64 * 1024) received_.clear();
        }
        if (spoke_) return;
        if (!half_ && now - since_ >= eof_after) half_ = shutdown(socket_, SHUT_WR) == 0 || errno != EINTR;
        if (now - since_ >= speaks_within) fail(ETIMEDOUT);
    }
    void hear(const std::string& text, const std::function<void(const std::string&)>& line) {
        if (!text.starts_with("{\"prompts\":1,")) return;  // the loader may say something itself
        spoke_ = true;
        const auto is = [&](const char* what) { return text.find(what) != std::string::npos; };
        // Too early, as the PC sees it too: tools/prompt_keys.py
        if (is("\"type\":\"refused\"")) again_ = is("\"why\":\"no_game\"") || is("\"why\":\"not_playing\"");
        if (is("\"type\":\"end\"") || is("\"type\":\"tab_only\"")) ended_ = true;
        if (line) line(text);
    }
    void go(State to, Time now) {
        state_ = to;
        since_ = now;
    }
    void fail(int e) {
        shut();
        error_ = e;
        state_ = State::Failed;
    }
    void shut() {
        if (socket_ >= 0) close(std::exchange(socket_, -1));
    }
    std::span<const std::byte> program_;
    std::uint16_t port_;
    State state_ = State::Idle;
    Time since_{0};
    std::size_t sent_ = 0;
    std::string received_;
    int socket_ = -1, error_ = 0;
    bool spoke_ = false, again_ = false, ended_ = false, half_ = false;
};
}  // namespace kbm::diag
