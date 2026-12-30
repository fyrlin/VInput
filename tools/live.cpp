// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// Window-free host for the real server. All input comes from standard input.
#include "server.hpp"
#include "kbm/replay.hpp"
#include <atomic>
#include <charconv>
#include <iostream>
#include <map>
#include <sstream>

using namespace kbm;
namespace {
int usage() {
    std::cerr << "usage: kbm_live --config FILE [--root DIRECTORY] [--port PORT]\n";
    return 2;
}
}  // namespace

int main(int argc, char** argv) {
    live::Options options;
    options.simulated = true;
    options.root = KBM_SOURCE_DIR;
    for (int i = 1; i < argc; ++i) {
        const std::string_view flag(argv[i]);
        if (++i == argc) return usage();
        const std::string_view value(argv[i]);
        if (flag == "--root") options.root = value;
        else if (flag == "--config") options.config_path = value;
        else if (flag == "--port") {
            const auto* end = value.data() + value.size();
            const auto [p, ec] = std::from_chars(value.data(), end, options.port);
            if (ec != std::errc{} || p != end) return usage();
        } else return usage();
    }
    if (options.config_path.empty()) return usage();
    auto config = default_config();
    if (config_file_exists(options.config_path)) {
        auto loaded = load_config_file(options.config_path);
        if (!loaded.ok()) { std::cerr << "Cannot read settings\n"; return 1; }
        config = std::move(loaded.config);
    }
    Input input(std::move(config));
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    std::atomic<Time> advance{Time{}};
    options.now = [&] { return std::chrono::duration_cast<Time>(Clock::now() - start) + advance.load(); };
    live::Server server(input, options);
    if (server.url().empty()) { std::cerr << server.error() << '\n'; return 1; }
    std::cout << server.url() << std::endl;
    // Keep the most recent fact values when parsing one replay line at a time.
    std::map<std::string, std::string> facts;
    for (std::string line; std::getline(std::cin, line);) {
        if (line == "reload") {
            auto file = load_config_file(options.config_path);
            if (file.ok()) input.set_config(std::move(file.config), options.now());
            continue;
        }
        std::istringstream words(line);
        std::string command, name, value;
        if (!(words >> command) || command.starts_with('#')) continue;
        if (command.starts_with('@')) words >> command;
        else line = "@" + std::to_string(options.now().count() / 1000) + " " + line;
        std::string prefix;
        if (command == "fact") {
            words >> name >> value;
            for (const auto& [key, state] : facts) prefix += "fact " + key + " " + state + "\n";
        }
        auto replay = parse_replay(prefix + line);
        if (!replay.error.empty()) { std::cerr << "Invalid replay line\n"; continue; }
        if (replay.events.empty()) continue;
        const auto& event = replay.events.back();
        if (const auto current = options.now(); event.time > current)
            advance.store(advance.load() + event.time - current);
        if (event.frame) {
            const auto v = input.view(options.now());
            std::cout << to_json(make_ui_state(v.snapshot, *v.config)) << std::endl;
        } else if (event.apply) {
            event.apply(input);
            if (command == "fact") facts[name] = value;
        }
    }
}
