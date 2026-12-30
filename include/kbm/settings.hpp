// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Answers settings messages. See docs/SETTINGS-API.md. It knows nothing about networks:
// a transport passes in text with a client number and delivers what comes back.
#include "kbm/input.hpp"
#include <map>
#include <string>
#include <vector>

namespace kbm {

struct SettingsMessage { std::uint64_t client; std::string json; };

// Belongs to one thread. That must not be an input or game thread: it reads and writes
// the file. Others may call Input::set_config meanwhile: revisions tell.
class SettingsService {
public:
    static constexpr std::size_t max_request = 64 * 1024;
    static constexpr Time capture_timeout = std::chrono::seconds(15);

    SettingsService(Input& input, std::string path) : input_(input), path_(std::move(path)) {}
    // Replies in the order they must be delivered. `client` identifies one connection;
    // never reuse a number for another connection.
    std::vector<SettingsMessage> handle(std::uint64_t client, std::string_view request, Time now);
    // Call regularly: a capture ends when a key is pressed, not when a request arrives.
    std::vector<SettingsMessage> poll(Time now);
    void disconnected(std::uint64_t client, Time now);

private:
    struct Waiting { std::uint64_t client; std::string id; std::uint32_t capture; std::uint64_t revision; };
    struct Saved { std::uint64_t revision; Config config; };
    Input& input_;
    std::string path_;
    std::optional<Waiting> waiting_;
    std::optional<Saved> saved_;
    // Per client, the valid file it last read, and the one we last asked it about.
    std::map<std::uint64_t, Config> seen_, asked_;
};

}  // namespace kbm
