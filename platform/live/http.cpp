// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "http.hpp"
#include "kbm/settings.hpp"
#include <algorithm>
#include <charconv>
#include <cctype>
#include <fcntl.h>
#include <map>
#include <sys/stat.h>
#include <unistd.h>

namespace kbm::live {
namespace {
template<class T> bool decimal(std::string_view text, T& value) {
    if (text.empty()) return false;
    const auto* end = text.data() + text.size();
    auto [p, ec] = std::from_chars(text.data(), end, value);
    return ec == std::errc{} && p == end;
}

bool matches(std::string_view supplied, std::string_view secret) {
    if (supplied.size() != secret.size()) return false;
    // The length is public. Read every byte, including after any mismatch.
    volatile unsigned diff = 0;
    for (std::size_t i = 0; i < secret.size(); ++i)
        diff = diff | static_cast<unsigned>(supplied[i] ^ secret[i]);
    return diff == 0;
}

std::string_view mime(std::string_view path) {
    if (path.ends_with(".html")) return "text/html; charset=utf-8";
    if (path.ends_with(".css")) return "text/css";
    if (path.ends_with(".js")) return "text/javascript";
    if (path.ends_with(".json")) return "application/json";
    if (path.ends_with(".svg")) return "image/svg+xml";
    if (path.ends_with(".png")) return "image/png";
    return {};
}
}  // namespace

int Request::parse(std::string_view headers, std::string_view port, std::string_view token) {
    const auto line = [&] {
        const auto n = headers.find("\r\n");
        auto text = headers.substr(0, n);
        headers.remove_prefix(n + 2);
        return text;
    };
    auto start = line();
    if (!start.ends_with(" HTTP/1.1")) return 400;
    start.remove_suffix(9);
    const bool post = start.starts_with("POST ");
    if (!post && !start.starts_with("GET ")) return 405;
    start.remove_prefix(post ? 5 : 4);
    if (!start.starts_with('/') || start.find_first_of(" \t\r\n") != start.npos) return 400;
    path = start;
    std::map<std::string, std::string_view> fields;
    while (!headers.empty()) {
        auto row = line();
        if (row.empty()) break;
        const auto colon = row.find(':');
        if (colon == 0 || colon == row.npos) return 400;
        std::string name(row.substr(0, colon));
        for (auto& ch : name) {
            auto c = static_cast<unsigned char>(ch);
            if (!std::isalnum(c) && ch != '-') return 400;
            ch = static_cast<char>(std::tolower(c));
        }
        row.remove_prefix(colon + 1);
        while (!row.empty() && (row.front() == ' ' || row.front() == '\t')) row.remove_prefix(1);
        while (!row.empty() && (row.back() == ' ' || row.back() == '\t')) row.remove_suffix(1);
        if (std::any_of(row.begin(), row.end(), [](unsigned char c) { return c < 32 || c == 127; })) return 400;
        if (!fields.emplace(name, row).second) return 400;
    }
    const std::string host(fields["host"]);
    const auto suffix = ":" + std::string(port);
    if (host != "127.0.0.1" + suffix && host != "localhost" + suffix) return 403;
    if (fields.contains("origin") && fields["origin"] != "http://" + host) return 403;
    if (path.starts_with("/api/") && !matches(fields["x-kbm-token"], token)) return 403;
    if (fields.contains("transfer-encoding") || fields.contains("expect")) return 400;
    if (fields.contains("content-length") && !decimal(fields["content-length"], length)) return 400;
    if (length > SettingsService::max_request) return 413;
    if (post) {
        if (path != "/api/request") return 404;
        if (!fields.contains("content-length")) return 411;
        if (!decimal(fields["x-kbm-client"], client) || !client) return 409;
        route = Route::Message;
    } else {
        if (length != 0) return 400;
        if (path == "/api/stream") route = Route::Stream;
    }
    return 0;
}

std::string response(int status, std::string_view body, std::string_view type) {
    const bool stream = type == "application/x-ndjson";
    std::string text = "HTTP/1.1 " + std::to_string(status) + (status < 400 ? " OK\r\n" : " Error\r\n");
    text += "Connection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
            "X-Frame-Options: DENY\r\nReferrer-Policy: same-origin\r\nCross-Origin-Resource-Policy: same-origin\r\nContent-Type: ";
    text += type;
    if (status == 302) text += "\r\nLocation: /ui/web/index.html";
    // The stream is close-delimited. There is never a second request on the socket.
    if (!stream) text += "\r\nContent-Length: " + std::to_string(body.size());
    text += "\r\n\r\n";
    text += body;
    return text;
}

std::string serve(int root, std::string_view path) {
    if (path == "/") return response(302);
    if (!path.starts_with("/ui/web/") && path != "/ui/keyglyph-map.json" && !path.starts_with("/assets/KeyGlyph/"))
        return response(404);
    const auto type = mime(path);
    if (type.empty() || path.find_first_of("%\\?#") != path.npos || path.find('\0') != path.npos)
        return response(404);
    // Walk from an already-open directory. No path component may be a symlink.
    Fd file;
    path.remove_prefix(1);
    while (!path.empty()) {
        auto end = path.find('/');
        const auto part = path.substr(0, end);
        if (part.empty() || part.front() == '.') return response(404);
        const auto flags = O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK | (end == path.npos ? 0 : O_DIRECTORY);
        const int next = ::openat(file.fd < 0 ? root : file.fd, std::string(part).c_str(), flags);
        if (next < 0) return response(404);
        if (file.fd >= 0) ::close(file.fd);
        file.fd = next;
        if (end == path.npos) break;
        path.remove_prefix(end + 1);
    }
    struct stat s{};
    if (::fstat(file.fd, &s) || !S_ISREG(s.st_mode) || s.st_size < 0 ||
        s.st_size > static_cast<off_t>(max_waiting - 1024)) return response(404);
    std::string body(static_cast<std::size_t>(s.st_size), '\0');
    for (std::size_t pos = 0; pos < body.size();) {
        const auto n = ::read(file.fd, body.data() + pos, body.size() - pos);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return response(500);
        pos += static_cast<std::size_t>(n);
    }
    return response(200, body, type);
}
}  // namespace kbm::live
