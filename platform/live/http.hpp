// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>

namespace kbm::live {
struct Fd {
    explicit Fd(int value = -1) : fd(value) {}
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    ~Fd();
    int fd;
};

std::string random_hex();
std::string access_token();
constexpr std::size_t max_headers = 8192, max_waiting = 1024 * 1024;

struct Request {
    enum class Route { File, Stream, Message };
    Route route = Route::File;
    std::string path;
    std::uint64_t client = 0;
    std::size_t length = 0;
    // The complete header block, including its terminating blank line.
    int parse(std::string_view headers, std::string_view port, std::string_view token);
};
std::string response(int status, std::string_view body = {}, std::string_view type = "text/plain");
std::string serve(int root, std::string_view path);
}  // namespace kbm::live
