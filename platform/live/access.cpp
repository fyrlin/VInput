// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "http.hpp"
#include <array>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>

namespace kbm::live {
Fd::~Fd() { if (fd >= 0) ::close(fd); }

namespace {
constexpr std::size_t bytes = 24;
bool fill(int fd, char* target, std::size_t left) {
    while (left) {
        const auto n = ::read(fd, target, left);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        target += n;
        left -= static_cast<std::size_t>(n);
    }
    return true;
}
bool private_node(int fd, mode_t mode) {
    struct stat s{};
    return ::fstat(fd, &s) == 0 && s.st_uid == ::geteuid() && (s.st_mode & (S_IFMT | 07777)) == mode;
}
}  // namespace

std::string random_hex() {
    Fd source(::open("/dev/urandom", O_RDONLY | O_CLOEXEC));
    std::array<unsigned char, bytes> raw{};
    if (source.fd < 0 || !fill(source.fd, reinterpret_cast<char*>(raw.data()), raw.size()))
        throw std::runtime_error("no random source for live settings");
    constexpr char digits[] = "0123456789abcdef";
    std::string s;
    for (auto c : raw) { s += digits[c >> 4]; s += digits[c & 15]; }
    return s;
}

std::string access_token() {
    // If the runtime directory is missing or unsafe, use only a process-local secret.
    auto fresh = random_hex();
    const auto* path = std::getenv("XDG_RUNTIME_DIR");
    if (!path || *path != '/') return fresh;
    constexpr int dir = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
    Fd base(::open(path, dir));
    if (!private_node(base.fd, S_IFDIR | 0700)) return fresh;
    constexpr auto folder = "kbm-workbench", name = "live-token";
    if (::mkdirat(base.fd, folder, 0700) && errno != EEXIST) return fresh;
    Fd home(::openat(base.fd, folder, dir));
    if (!private_node(home.fd, S_IFDIR | 0700) || ::flock(home.fd, LOCK_EX | LOCK_NB)) return fresh;
    constexpr int flags = O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK;
    Fd file(::openat(home.fd, name, O_RDONLY | flags));
    if (file.fd >= 0) {
        std::string saved(fresh.size(), ' ');
        char extra;
        if (private_node(file.fd, S_IFREG | 0600) && fill(file.fd, saved.data(), saved.size()) &&
            ::read(file.fd, &extra, 1) == 0 && saved.find_first_not_of("0123456789abcdef") == std::string::npos)
            return saved;
        return fresh;
    }
    if (errno != ENOENT) return fresh;
    Fd out(::openat(home.fd, name, flags | O_WRONLY | O_CREAT | O_EXCL, 0600));
    if (out.fd >= 0 && ::write(out.fd, fresh.data(), fresh.size()) != static_cast<ssize_t>(fresh.size()))
        ::unlinkat(home.fd, name, 0);
    return fresh;
}
}  // namespace kbm::live
