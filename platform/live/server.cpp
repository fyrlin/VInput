// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "server.hpp"
#include "http.hpp"
#include "kbm/settings.hpp"
#include <arpa/inet.h>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <deque>
#include <fcntl.h>
#include <list>
#include <poll.h>
#include <sys/socket.h>
#include <system_error>
#include <thread>

namespace kbm::live {
namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
constexpr std::size_t max_pages = 4, max_connections = 32;

std::string aim_fields(const Options& options, AimBackend backend) {
    const auto fallback = backend == AimBackend::Native ? AimRoute::None : AimRoute::Stick;
    AimState state{AimStatus::Unavailable, fallback};
    if (options.aim) {
        try { state = options.aim(); }
        catch (...) { state = {AimStatus::Unavailable, fallback}; }
    }
    if (state.status != AimStatus::Available && state.in_use == AimRoute::Native) state.in_use = fallback;
    return ",\"aim\":{\"status\":\"" + std::string(aim_status_id(state.status)) +
           "\",\"in_use\":\"" + std::string(aim_route_id(state.in_use)) + "\"}";
}

std::string context_fields(const Options& options) {
    std::string fields = options.simulated ? ",\"simulated\":true" : "";
    if (!options.context) return fields;
    ContextState state{ContextFrom::Game, NoContext::NoFacts};
    try { state = options.context(); }
    catch (...) { return fields + ",\"no_context\":\"no_facts\""; }
    const bool manual = state.from == ContextFrom::Player;
    const auto source = manual ? "player" : state.from == ContextFrom::Simulated ? "simulated" : "game";
    const auto why = manual ? NoContext::None : state.why;
    const bool assumed = !manual && why == NoContext::None && state.assumed;
    return fields + ",\"context_from\":\"" + source + "\",\"no_context\":\"" + std::string(no_context_id(why)) +
           "\",\"context_assumed\":" + (assumed ? "true" : "false");
}

void require(bool ok, const char* operation) {
    if (!ok) throw std::system_error(errno, std::generic_category(), operation);
}
void nonblocking(int fd) {
    require(::fcntl(fd, F_SETFL, O_NONBLOCK) == 0 && ::fcntl(fd, F_SETFD, FD_CLOEXEC) == 0, "live socket flags");
}
std::string device_line(const Devices& devices) {
    std::string line = R"({"type":"devices","devices":[)";
    for (const auto& device : devices.devices) {
        if (line.back() != '[') line += ',';
        line += R"({"name":")";
        for (char c : device.name) {
            if (c == '"' || c == '\\') line += '\\';
            line += static_cast<unsigned char>(c) < 32 ? '?' : c;
        }
        line += device.keyboard ? R"(","keyboard":true)" : R"(","keyboard":false)";
        line += device.mouse ? R"(,"mouse":true})" : R"(,"mouse":false})";
    }
    return line + "],\"report_hz\":" + std::to_string(std::isfinite(devices.report_hz) ? devices.report_hz : 0) + "}\n";
}

// One short HTTP exchange, or one long-lived stream. Ordered lines cannot be
// overwritten. A state frame remains replaceable until transmission begins.
struct Peer {
    explicit Peer(Fd& socket) : handle(std::exchange(socket.fd, -1)) { nonblocking(handle.fd); }
    Fd handle;
    Request request;
    std::string input, state, previous;
    std::deque<std::string> output;
    std::size_t offset = 0, queued = 0;
    bool headers = false, answered = false, done = false, initial = true;
    std::uint64_t client = 0;
    Clock::time_point progress = Clock::now(), activity = progress, next_frame{};

    bool pending() const { return !output.empty() || !state.empty(); }
    void queue(std::string text, bool replace = false) {
        if (done) return;
        if (!pending()) progress = Clock::now();
        if (replace) queued -= state.size();
        queued += text.size();
        if (queued > max_waiting) { done = true; return; }
        if (replace) state = std::move(text);
        else output.push_back(std::move(text));
    }
    void answer(std::string text) { answered = true; queue(std::move(text)); }
    void flush() {
        if (output.empty() && !state.empty()) output.push_back(std::exchange(state, {}));
        if (output.empty()) return;
        const auto& text = output.front();
        const auto n = ::send(handle.fd, text.data() + offset, text.size() - offset, MSG_NOSIGNAL);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return;
        if (n <= 0) { done = true; return; }
        progress = activity = Clock::now();
        offset += static_cast<std::size_t>(n);
        queued -= static_cast<std::size_t>(n);
        if (offset == text.size()) { output.pop_front(); offset = 0; }
        if (!client && output.empty()) done = true;
    }
};
}  // namespace

struct Server::Loop {
    Input& input;
    Options options;
    SettingsService service;
    Fd root, listener;
    std::string token, instance, port;
    std::uint64_t next_client = 0;
    std::list<Peer> peers;
    std::atomic<bool> stop{false};
    std::thread worker;
    Clock::time_point next_devices{};
    std::string devices;

    Loop(Input& source, Options opts)
        : input(source), options(std::move(opts)), service(input, options.config_path),
          root(::open(options.root.c_str(), O_RDONLY | O_CLOEXEC | O_DIRECTORY)),
          listener(::socket(AF_INET, SOCK_STREAM, 0)) {
        require(root.fd >= 0, "live files");
        require(listener.fd >= 0, "live socket");
        nonblocking(listener.fd);
        int yes = 1;
        require(::setsockopt(listener.fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes) == 0, "live reuse address");
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(options.port);
        require(::bind(listener.fd, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0, "live bind");
        require(::listen(listener.fd, 16) == 0, "live listen");
        socklen_t len = sizeof address;
        require(::getsockname(listener.fd, reinterpret_cast<sockaddr*>(&address), &len) == 0, "live port");
        port = std::to_string(ntohs(address.sin_port));
        token = access_token();
        instance = random_hex();
        // Keep identifiers exact in JavaScript, and distinct across restarts.
        std::from_chars(instance.data(), instance.data() + 12, next_client, 16);
    }
    ~Loop() {
        stop = true;
        if (worker.joinable()) worker.join();
    }
    Time now() const {
        return options.now ? options.now() : std::chrono::duration_cast<Time>(Clock::now().time_since_epoch());
    }
    Peer* page(std::uint64_t id) {
        for (auto& p : peers) if (!p.done && p.client == id) return &p;
        return nullptr;
    }
    void deliver(const std::vector<SettingsMessage>& replies) {
        for (const auto& reply : replies)
            if (auto* p = page(reply.client)) p->queue("{\"type\":\"reply\",\"reply\":" + reply.json + "}\n");
    }
    void stream(Peer& p) {
        const auto pages = std::count_if(peers.begin(), peers.end(), [](const Peer& q) { return q.client && !q.done; });
        if (static_cast<std::size_t>(pages) >= max_pages) return p.answer(response(503));
        int buffer = 32768;
        ::setsockopt(p.handle.fd, SOL_SOCKET, SO_SNDBUF, &buffer, sizeof buffer);
        p.client = ++next_client;
        p.answer(response(200, {}, "application/x-ndjson"));
        p.queue("{\"type\":\"hello\",\"contract\":1,\"client\":" + std::to_string(p.client) +
                ",\"instance\":\"" + instance + "\"}\n");
    }
    void read(Peer& p) {
        std::array<char, 8192> data{};
        const auto n = ::recv(p.handle.fd, data.data(), data.size(), 0);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return;
        if (n <= 0 || p.client) { p.done = true; return; }
        p.input.append(data.data(), static_cast<std::size_t>(n));
        if (!p.headers) {
            const auto end = p.input.find("\r\n\r\n");
            if (end == p.input.npos && p.input.size() < max_headers) return;
            if (end == p.input.npos || end + 4 > max_headers) return p.answer(response(431));
            if (int status = p.request.parse(std::string_view(p.input).substr(0, end + 4), port, token))
                return p.answer(response(status));
            p.input.erase(0, end + 4);
            p.headers = true;
        }
        if (p.input.size() < p.request.length) return;
        if (p.input.size() != p.request.length) return p.answer(response(400));
        switch (p.request.route) {
            case Request::Route::File: return p.answer(serve(root.fd, p.request.path));
            case Request::Route::Stream: return stream(p);
            case Request::Route::Message:
                if (!page(p.request.client)) return p.answer(response(409));
                deliver(service.handle(p.request.client, p.input, now()));
                return p.answer(response(202));
        }
    }
    void update(Clock::time_point t) {
        bool sample_state = false, any = false;
        for (const auto& p : peers) if (p.client) {
            any = true;
            if (t >= p.next_frame) sample_state = true;
        }
        if (!any) return;
        deliver(service.poll(now()));
        if (sample_state) {
            const auto view = input.view(now());
            auto ui = make_ui_state(view.snapshot, *view.config);
            // Compare all public fields except the two that advance on idle reads.
            ui.revision = 0;
            ui.time = Time{};
            const auto status = aim_fields(options, view.config->aim.backend) + context_fields(options);
            const auto key = to_json(ui) + status;
            std::string line;
            for (auto& p : peers) {
                if (!p.client || t < p.next_frame) continue;
                p.next_frame = t + 33334us;
                if (p.previous == key) continue;
                if (line.empty()) {
                    ui.revision = view.snapshot.revision;
                    ui.time = view.snapshot.time;
                    line = "{\"type\":\"state\",\"state\":" + to_json(ui) + status + "}\n";
                }
                p.previous = key;
                p.queue(line, !p.initial);
                if (p.initial && !devices.empty()) p.queue(devices);
                p.initial = false;
            }
        }
        if (options.devices && t >= next_devices) {
            next_devices = t + 1s;
            try {
                if (auto sample = options.devices()) {
                    auto line = device_line(*sample);
                    if (line != devices) {
                        devices = std::move(line);
                        for (auto& p : peers) if (p.client) p.queue(devices);
                    }
                }
            } catch (...) { /* A missing diagnostics sample need not end a session. */ }
        }
    }
    void reap() {
        peers.remove_if([&](const Peer& p) {
            if (!p.done) return false;
            if (p.client) service.disconnected(p.client, now());
            return true;
        });
    }
    void run() noexcept {
        try {
            while (!stop) {
                std::array<pollfd, max_connections + 1> fds{};
                fds[0] = {listener.fd, POLLIN, 0};
                std::size_t count = 1;
                for (auto& p : peers) {
                    short flags = p.answered && !p.client ? 0 : POLLIN;
                    if (p.pending()) flags |= POLLOUT;
                    fds[count++] = {p.handle.fd, flags, 0};
                }
                const auto result = ::poll(fds.data(), count, 10);
                if (result < 0 && errno == EINTR) continue;
                if (result < 0 || stop) break;
                const auto t = Clock::now();
                std::size_t i = 1;
                for (auto& p : peers) {
                    const short ready = fds[i++].revents;
                    try {
                        if (ready & (POLLERR | POLLHUP | POLLNVAL)) p.done = true;
                        if (!p.done && (ready & POLLIN)) read(p);
                        if (!p.done && (ready & POLLOUT)) p.flush();
                        if (!p.answered && t - p.progress > 3s) p.answer(response(408));
                        if (p.pending() && t - p.progress > 3s) p.done = true;
                        if (p.client && !p.pending() && t - p.activity >= 2s) p.queue("{\"type\":\"ping\"}\n");
                    } catch (...) { p.done = true; }
                }
                reap();
                if (fds[0].revents & POLLIN) {
                    Fd socket(::accept(listener.fd, nullptr, nullptr));
                    if (socket.fd >= 0 && peers.size() < max_connections) {
                        try { peers.emplace_back(socket); }
                        catch (...) { /* Could not set up this connection. */ }
                    }
                }
                update(t);
            }
        } catch (...) { /* A server failure must never stop the input thread. */ }
        for (auto& p : peers) if (p.client) {
            try { service.disconnected(p.client, now()); } catch (...) {}
        }
        peers.clear();
    }
};

Server::Server(Input& input, Options options) {
    try {
        loop_ = std::make_unique<Loop>(input, std::move(options));
        url_ = "http://127.0.0.1:" + loop_->port + "/#token=" + loop_->token;
        loop_->worker = std::thread([loop = loop_.get()] { loop->run(); });
    } catch (const std::exception& e) {
        loop_.reset();
        url_.clear();
        error_ = e.what();
    }
}
Server::~Server() = default;
std::string Server::url() const { return url_; }
std::string Server::error() const { return error_; }
}  // namespace kbm::live
