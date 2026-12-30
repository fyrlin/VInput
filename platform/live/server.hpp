// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "kbm/context_rules.hpp"
#include "kbm/input.hpp"
#include "kbm/native_aim.hpp"
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kbm::live {
struct Device { std::string name; bool keyboard, mouse; };
struct Devices { std::vector<Device> devices; double report_hz = 0; };
// Copy both values from the same game update. The preference lives in Config.
struct AimState {
    AimStatus status = AimStatus::Unavailable;
    AimRoute in_use = AimRoute::Stick;
};
enum class ContextFrom { Player, Simulated, Game };
struct ContextState {
    ContextFrom from;
    NoContext why = NoContext::None;
    bool assumed = false;
};

struct Options {
    std::uint16_t port = 8714;
    std::filesystem::path root;
    std::string config_path;
    std::function<Time()> now;
    std::function<std::optional<Devices>()> devices;
    // Called on the server thread. Read a synchronized snapshot, never drive the adapter here.
    std::function<AimState()> aim{};
    // Omit when the host only supports manual selection. Same thread as aim.
    std::function<ContextState()> context{};
    bool simulated = false;
};

// The input and anything used by the callbacks must outlive the server.
// A failed start leaves url() empty and does not change the input.
class Server {
public:
    Server(Input& input, Options options);
    ~Server();
    [[nodiscard]] std::string url() const;
    [[nodiscard]] std::string error() const;
private:
    struct Loop;
    std::unique_ptr<Loop> loop_;
    std::string url_, error_;
};
}  // namespace kbm::live
