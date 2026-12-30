// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// File access lives apart from the parser so a target without <filesystem> can drop it.
#include "kbm/config.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <fcntl.h>
#include <unistd.h>
#include <atomic>
#include <cerrno>

namespace kbm {
namespace {
// Creates a file nobody else has, and returns once the text is on the disk.
std::error_code write_new_file(const std::string& path, std::string& temporary, std::string_view text) {
    const auto failure = [] { return std::error_code(errno, std::generic_category()); };
    static std::atomic<unsigned> counter{0};
    int fd = -1;
    for (int tries = 0; fd < 0 && tries < 100; ++tries) {
        temporary = path + '.' + std::to_string(::getpid()) + '-' + std::to_string(counter++) + ".tmp";
        fd = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
        if (fd < 0 && errno != EEXIST) break;
    }
    if (fd < 0) { const auto error = failure(); temporary.clear(); return error; }
    std::error_code error;
    while (!error && !text.empty()) {
        const auto n = ::write(fd, text.data(), text.size());
        if (n > 0) text.remove_prefix(static_cast<std::size_t>(n));
        else if (n == 0 || errno != EINTR) error = n == 0 ? std::make_error_code(std::errc::io_error) : failure();
    }
    if (!error && ::fsync(fd) != 0) error = failure();
    if (::close(fd) != 0 && !error) error = failure();
    return error;
}
// Makes the rename itself survive a power cut. Not every file system can; that is no error.
void sync_directory(const std::string& path) {
    const auto parent = std::filesystem::path(path).parent_path();
    const int fd = ::open(parent.empty() ? "." : parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return;
    ::fsync(fd);
    ::close(fd);
}
bool same_content(const std::string& a, const std::string& b) {
    std::error_code error;
    // Not a link: that may lead to the very file about to be replaced.
    if (std::filesystem::symlink_status(b, error).type() != std::filesystem::file_type::regular) return false;
    std::ifstream x(a, std::ios::binary), y(b, std::ios::binary);
    if (!x || !y) return false;
    using It = std::istreambuf_iterator<char>;
    return std::equal(It(x), It(), It(y), It()) && !x.bad() && !y.bad();
}
// As PATH.v1, or PATH.v1.2 and so on if that name holds something else. Never replaces a file.
std::error_code keep_copy(const std::string& path) {
    for (int i = 1; i < 1000; ++i) {
        const auto copy = path + ".v1" + (i == 1 ? "" : '.' + std::to_string(i));
        std::error_code error;
        std::filesystem::copy_file(path, copy, std::filesystem::copy_options::none, error);
        if (!error) {
            // The original is about to go, so the copy must be on the disk and complete.
            const int fd = ::open(copy.c_str(), O_RDONLY | O_CLOEXEC);
            if (fd < 0 || ::fsync(fd) != 0) error = std::error_code(errno, std::generic_category());
            if (fd >= 0) ::close(fd);
            if (!error && !same_content(path, copy)) error = std::make_error_code(std::errc::io_error);
            return error;
        }
        std::error_code ignored;
        if (std::filesystem::symlink_status(copy, ignored).type() == std::filesystem::file_type::not_found) return error;
        if (same_content(path, copy)) return {};
    }
    return std::make_error_code(std::errc::file_exists);
}
}  // namespace

ParseResult load_config_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::string text;
    if (in) {
        text.resize(max_config_file + 1);
        in.read(text.data(), static_cast<std::streamsize>(text.size()));
        text.resize(static_cast<std::size_t>(in.gcount()));
        if (text.size() > max_config_file)
            return {default_config(), {{Severity::Error, IssueCode::Io, path + " is too large to be a configuration", 0}}};
    }
    if (!in.is_open() || in.bad())
        return {default_config(), {{Severity::Error, IssueCode::Io, "cannot read " + path, 0}}};
    return parse_config(text);
}
bool config_file_exists(const std::string& path) {
    std::error_code error;
    const auto status = std::filesystem::status(path, error);
    return status.type() != std::filesystem::file_type::not_found;  // unsure counts as existing
}
std::vector<Issue> save_config_file(const Config& config, const std::string& path) {
    auto issues = validate(config);
    if (has_errors(issues)) return issues;
    // A version 1 file is kept: older programs cannot read the new one.
    if (load_config_file(path).version == 1) {
        if (const auto failed = keep_copy(path)) {
            issues.push_back({Severity::Error, IssueCode::Io, "cannot keep a copy of the old file: " + failed.message(), 0});
            return issues;
        }
    }
    std::string temporary;
    auto error = write_new_file(path, temporary, serialize_config(config));
    if (!error) std::filesystem::rename(temporary, path, error);
    if (!error) sync_directory(path);
    else {
        std::error_code ignored;
        if (!temporary.empty()) std::filesystem::remove(temporary, ignored);
        issues.push_back({Severity::Error, IssueCode::Io, "cannot write " + path + ": " + error.message(), 0});
    }
    return issues;
}
}  // namespace kbm
