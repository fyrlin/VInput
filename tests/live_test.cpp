// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Real loopback sockets and a simulated pad. No device discovery or SDL.
#include "test.hpp"
#include "kbm/output.hpp"
#include "server.hpp"
#include <arpa/inet.h>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace {
using namespace kbm;
using namespace std::chrono_literals;

struct Runtime {
    std::string path, previous;
    bool had_previous = false;
    Runtime() {
        auto dir = (std::filesystem::temp_directory_path() / "kbm-live-XXXXXX").string();
        CHECK(::mkdtemp(dir.data()));
        path = dir;
        if (const char* old = std::getenv("XDG_RUNTIME_DIR")) { previous = old; had_previous = true; }
        CHECK(::setenv("XDG_RUNTIME_DIR", path.c_str(), 1) == 0);
    }
    ~Runtime() {
        if (had_previous) ::setenv("XDG_RUNTIME_DIR", previous.c_str(), 1);
        else ::unsetenv("XDG_RUNTIME_DIR");
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
    live::Options options() const {
        return {0, path, path + "/test.cfg", [] { return Time{}; }, {}};
    }
};

struct Socket {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    std::string buffer;
    Socket() = default;
    Socket(const Socket&) = delete;
    ~Socket() { if (fd >= 0) ::close(fd); }
    void request(const std::string& port, const std::string& text) {
        timeval limit{4, 0};
        CHECK(::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit) == 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(static_cast<std::uint16_t>(std::stoi(port)));
        CHECK(::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) == 0);
        for (std::size_t sent = 0; sent < text.size();) {
            const auto n = ::send(fd, text.data() + sent, text.size() - sent, MSG_NOSIGNAL);
            CHECK(n > 0);
            sent += static_cast<std::size_t>(n);
        }
    }
    std::string line(std::string_view with) {
        for (int i = 0; i < 128; ++i) {
            while (buffer.find('\n') == buffer.npos) {
                char data[16384];
                const auto n = ::recv(fd, data, sizeof data, 0);
                CHECK(n > 0);
                buffer.append(data, static_cast<std::size_t>(n));
            }
            const auto end = buffer.find('\n') + 1;
            const auto row = buffer.substr(0, end);
            buffer.erase(0, end);
            if (row.find(with) != row.npos) return row;
        }
        throw std::runtime_error("missing stream line");
    }
};

struct Page {
    Socket stream;
    std::string port, auth, client;
    explicit Page(const live::Server& server) {
        auto url = server.url();
        CHECK(!url.empty());
        const auto start = url.rfind(':') + 1;
        port = url.substr(start, url.find('/', start) - start);
        auth = " HTTP/1.1\r\nHost: 127.0.0.1:" + port + "\r\nX-KBM-Token: " + url.substr(url.find('=') + 1) + "\r\n";
        stream.request(port, "GET /api/stream" + auth + "\r\n");
        auto hello = stream.line("\"type\":\"hello\"");
        const auto from = hello.find("\"client\":") + 9;
        client = hello.substr(from, hello.find(',', from) - from);
        stream.line("\"type\":\"state\"");
    }
    std::string call(const std::string& body) {
        Socket post;
        post.request(port, "POST /api/request" + auth + "X-KBM-Client: " + client +
                     "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
        post.line("HTTP/1.1 202");
        return stream.line("\"type\":\"reply\"");
    }
};

struct Output : PadSink {
    PadState frame;
    bool send(const PadState& state, Time) override { frame = state; return true; }
};
struct Simulation {
    Input input;
    PadLayout layout;
    Output sink;
    PadDriver driver{sink};
    GameState game;
    Simulation() {
        game.context = Context::Gameplay;
        layout.at(Context::Gameplay, Action::MoveForward) = PadOutput::LeftStickUp;
        layout.at(Context::Gameplay, Action::Fire) = PadOutput::R2;
        layout.at(Context::Gameplay, Action::Jump) = PadOutput::Cross;
        layout.at(Context::Gameplay, Action::PreviousWeapon) = PadOutput::Up;
    }
    PadState tick(unsigned i) {
        const auto t = Time{1000 * static_cast<Time::rep>(i)};
        game.time = t;
        input.key(Key::W, i % 11 < 8, t);
        input.key(Key::MouseLeft, i % 7 < 2, t);
        input.key(Key::Space, i % 5 == 0, t);
        input.mouse({1, -2}, t);
        if (i % 29 == 0) input.wheel(2, t);
        driver.update(input.snapshot(t), layout, game, t);
        return sink.frame;
    }
};
}  // namespace

TEST(live_context_reports_switches_and_missing_facts_while_input_is_idle) {
    Runtime runtime;
    auto options = runtime.options();
    std::atomic<int> stage{0};
    options.simulated = true;
    options.context = [&]() -> live::ContextState {
        switch (stage.load()) {
            case 1: return {live::ContextFrom::Simulated, NoContext::Settling};
            case 2: return {live::ContextFrom::Simulated, NoContext::None, true};
            case 3: throw std::runtime_error("no game state");
            default: return {live::ContextFrom::Player};
        }
    };
    Input input;
    live::Server server(input, options);
    Page page(server);
    const auto expect = [&](int step, std::string_view fields) {
        stage.store(step);
        const auto line = page.stream.line("\"type\":\"state\"");
        CHECK(line.find("\"simulated\":true") != line.npos);
        CHECK(line.find(fields) != line.npos);
    };
    expect(1, R"("context_from":"simulated","no_context":"settling","context_assumed":false)");
    expect(2, R"("context_from":"simulated","no_context":"none","context_assumed":true)");
    expect(3, R"("no_context":"no_facts")");
    expect(0, R"("context_from":"player","no_context":"none","context_assumed":false)");
}

TEST(live_aim_follows_the_adapter_even_when_input_is_idle) {
    Runtime runtime;
    auto options = runtime.options();
    std::atomic<int> stage{0};
    options.aim = [&]() -> live::AimState {
        switch (stage.load()) {
            case 1: return {AimStatus::Available, AimRoute::Native};
            case 2: return {AimStatus::Available, AimRoute::Stick};
            case 3: return {AimStatus::Available, AimRoute::None};
            case 4: return {AimStatus::Failed, AimRoute::Native};
            case 5: throw std::runtime_error("adapter stopped");
            default: return {};
        }
    };
    Input input;
    live::Server server(input, options);
    Page page(server);
    const auto expect = [&](int step, std::string_view fields) {
        stage.store(step);
        const auto line = page.stream.line("\"type\":\"state\"");
        CHECK(line.find(fields) != line.npos);
    };
    expect(1, R"("aim":{"status":"available","in_use":"native"})");
    expect(2, R"("aim":{"status":"available","in_use":"stick"})");
    expect(3, R"("aim":{"status":"available","in_use":"none"})");
    expect(4, R"("aim":{"status":"failed","in_use":"stick"})");
    expect(5, R"("aim":{"status":"unavailable","in_use":"stick"})");
}

TEST(live_native_without_an_interface_has_no_camera_fallback) {
    Runtime runtime;
    auto options = runtime.options();
    auto config = default_config();
    config.aim.backend = AimBackend::Native;
    Input input(config);
    std::atomic<int> stage{0};
    options.aim = [&]() -> live::AimState {
        switch (stage.load()) {
            case 1: return {AimStatus::Failed, AimRoute::Native};
            case 2: throw std::runtime_error("no interface");
            default: return {AimStatus::Available, AimRoute::Native};
        }
    };
    live::Server server(input, options);
    Page page(server);
    stage.store(1);
    CHECK(page.stream.line("\"type\":\"state\"").find(R"("aim":{"status":"failed","in_use":"none"})") != std::string::npos);
    stage.store(2);
    CHECK(page.stream.line("\"type\":\"state\"").find(R"("aim":{"status":"unavailable","in_use":"none"})") != std::string::npos);
}

TEST(live_settings_apply_to_the_input_and_reject_a_stale_page) {
    Runtime runtime;
    auto options = runtime.options();
    options.devices = [] { return live::Devices{{{"Test \"mouse\"", false, true}}, 125}; };
    Input input;
    live::Server server(input, options);
    Page page(server);
    const auto devices = page.stream.line("\"type\":\"devices\"");
    CHECK(devices.find("Test \\\"mouse\\\"") != devices.npos && devices.find("\"report_hz\":125") != devices.npos);
    auto read = page.call(R"({"api":2,"id":1,"op":"read"})");
    const auto from = read.find("\"config\":") + 9;
    auto config = read.substr(from, read.find(",\"saved_config\":", from) - from);
    const auto pos = config.find("\"mouse.sensitivity\":1");
    CHECK(pos != config.npos);
    config.replace(pos, std::string_view("\"mouse.sensitivity\":1").size(), "\"mouse.sensitivity\":2");
    const auto request = R"({"api":2,"id":2,"op":"apply","revision":0,"config":)" + config + "}";
    CHECK(page.call(request).find("\"ok\":true") != std::string::npos);
    CHECK(input.config().mouse.sensitivity == 2);
    input.key(Key::W, true, 1ms);
    input.mouse({100, 0}, 2ms);
    CHECK_NEAR(input.snapshot(2ms).aim.yaw, 4.4 * std::acos(-1.) / 180.);
    auto local = input.config();
    local.mouse.sensitivity = 3;
    CHECK(!has_errors(input.set_config(local, 3ms)));
    CHECK(page.call(R"({"api":2,"id":3,"op":"save","revision":1})").find("\"stale\"") != std::string::npos);
    CHECK(!std::filesystem::exists(options.config_path));
}

TEST(live_settings_traffic_does_not_change_any_pad_frame) {
    Runtime runtime;
    Simulation reference, actual;
    live::Server server(actual.input, runtime.options());
    Page page(server);
    std::atomic<unsigned> samples{0};
    std::atomic<bool> equal{true};
    std::jthread events([&](std::stop_token stop) {
        for (unsigned i = 1; !stop.stop_requested(); ++i) {
            if (actual.tick(i) != reference.tick(i)) equal = false;
            samples = i;
        }
    });
    for (unsigned i = 0; i < 100; ++i) {
        const auto request = i % 2 ? R"({"api":2,"id":1,"op":"describe"})" : R"({"api":2,"id":2,"op":"read"})";
        CHECK(page.call(request).find("\"ok\":true") != std::string::npos);
        if (i == 0) while (samples.load() < 100) std::this_thread::yield();
    }
    events.request_stop();
    events.join();
    CHECK(samples.load() >= 100 && equal.load());
}
