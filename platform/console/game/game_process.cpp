// Copyright (C) 2026 fyrlin
// Copyright (C) 2026 soldsawn and contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_process.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <ps5/kernel.h>

extern "C" int sceKernelGetAppInfo(pid_t pid, void* info);

namespace kbm::console {
namespace {
constexpr const char* title = "PPSA38500";
constexpr std::uint64_t frame = 0x000ffffffffff000;

Time clock_now() { return std::chrono::duration_cast<Time>(std::chrono::steady_clock::now().time_since_epoch()); }

bool is_the_game(pid_t pid) {
    char info[0x100]{};
    if (sceKernelGetAppInfo(pid, info) != 0) return false;
    return std::string_view(info, sizeof info).find(title) != std::string_view::npos;
}
pid_t find_pid() {
    int what[] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    std::size_t size = 0;
    if (sysctl(what, 4, nullptr, &size, nullptr, 0) != 0 || !size) return -1;
    std::vector<char> all(size + size / 4);  // some may start in between
    size = all.size();
    if (sysctl(what, 4, all.data(), &size, nullptr, 0) != 0) return -1;
    for (std::size_t at = 0; at + sizeof(kinfo_proc) <= size;) {
        kinfo_proc p;
        std::memcpy(&p, all.data() + at, sizeof p);
        if (p.ki_structsize <= 0) break;
        at += static_cast<std::size_t>(p.ki_structsize);
        if (p.ki_pid > 0 && std::strncmp(p.ki_comm, "eboot.bin", 9) == 0 && is_the_game(p.ki_pid)) return p.ki_pid;
    }
    return -1;
}
// "contentVersion": "01.002.001". Empty: no file could be read, or it does not say.
std::string installed_version() {
    for (const char* path : {"/user/appmeta/PPSA38500/param.json", "/system_data/priv/appmeta/PPSA38500/param.json"}) {
        std::FILE* f = std::fopen(path, "rb");
        if (!f) continue;
        std::string text(256 * 1024, '\0');
        text.resize(std::fread(text.data(), 1, text.size(), f));
        std::fclose(f);
        constexpr std::string_view name = "\"contentVersion\"";
        const auto at = text.find(name);
        if (at == std::string::npos) continue;
        const auto begin = text.find('"', at + name.size());
        const auto end = begin == std::string::npos ? begin : text.find('"', begin + 1);
        if (end == std::string::npos || end - begin - 1 > 16) continue;
        const auto version = text.substr(begin + 1, end - begin - 1);
        if (!version.empty() && version.find_first_not_of("0123456789.") == std::string::npos) return version;
    }
    return {};
}
}  // namespace

bool Ps5Game::alive() const {
    // An ending process loses its memory first, and its place may later belong to another one.
    return process_ && static_cast<std::uint64_t>(kernel_getlong(process_ + KERNEL_OFFSET_PROC_P_VMSPACE)) == space_ &&
           kernel_getint(process_ + KERNEL_OFFSET_PROC_P_PID) == static_cast<std::uint32_t>(run_->process);
}

bool Ps5Game::find() {
    version_from_ = "unknown";
    const auto pid = find_pid();
    if (pid <= 0 || !KERNEL_OFFSET_VMSPACE_VM_PMAP) return false;
    std::uint32_t handle = 0;
    if (kernel_dynlib_handle(pid, "eboot.bin", &handle) != 0) return false;
    const auto base = kernel_dynlib_mapbase_addr(pid, handle);
    process_ = kernel_get_proc(pid);
    if (base <= 0 || !process_) return false;
    space_ = static_cast<std::uint64_t>(kernel_getlong(process_ + KERNEL_OFFSET_PROC_P_VMSPACE));
    std::uint64_t top[2]{};  // the first page table: where the kernel sees it, and its physical address
    if (!space_ || kernel_copyout(static_cast<intptr_t>(space_) + KERNEL_OFFSET_VMSPACE_VM_PMAP + 32, top, sizeof top) != 0 || !top[1]) return false;
    map_ = top[0] - top[1];
    tables_ = top[1];
    run_ = gta6::Identity{title, installed_version(), static_cast<std::uint64_t>(base), static_cast<std::uint64_t>(pid)};
    if (!run_->version.empty()) version_from_ = "system";
    else if (gta6::CameraHook::recognises(*this, *run_)) {
        run_->version = "01.002.001";
        version_from_ = "code";
    } else {  // perhaps it is still loading
        run_.reset();
        return false;
    }
    return true;
}

std::optional<gta6::Identity> Ps5Game::identity() {
    if (run_ && alive()) return run_;
    if (run_) {
        run_.reset();
        searched_.reset();
    }
    const auto now = clock_now();
    if (searched_ && now - *searched_ < std::chrono::seconds(1)) return {};  // looking takes a while
    searched_ = now;
    find();
    return run_;
}

std::optional<std::uint64_t> Ps5Game::physical(std::uint64_t address, std::uint64_t& left) const {
    auto table = tables_ & frame;
    for (int shift = 39; shift >= 12; shift -= 9) {
        const auto entry = static_cast<std::uint64_t>(kernel_getlong(static_cast<intptr_t>(map_ + table + ((address >> shift) & 0x1ff) * 8)));
        if (!(entry & 1)) return {};
        if (shift == 12 || (shift < 39 && (entry & 0x80))) {  // a page of 4 KB, 2 MB or 1 GB
            const auto inside = (std::uint64_t{1} << shift) - 1;
            left = inside + 1 - (address & inside);
            return (entry & frame & ~inside) | (address & inside);
        }
        table = entry & frame;
    }
    return {};
}
template <class Copy> bool Ps5Game::each_page(const gta6::Identity& run, std::uint64_t address, std::size_t size, Copy copy) {
    if (!run_ || *run_ != run || !alive()) return false;
    for (std::size_t done = 0; done < size;) {
        std::uint64_t left = 0;
        const auto at = physical(address + done, left);
        if (!at) return false;
        const auto now = std::min<std::size_t>(size - done, left);
        if (!copy(done, static_cast<intptr_t>(map_ + *at), now)) return false;
        done += now;
    }
    return true;
}
bool Ps5Game::read(const gta6::Identity& run, std::uint64_t address, std::span<std::byte> into) {
    return each_page(run, address, into.size(), [&](std::size_t done, intptr_t at, std::size_t n) { return kernel_copyout(at, into.data() + done, n) == 0; });
}
bool Ps5Game::write_code(const gta6::Identity& run, std::uint64_t address, std::span<const std::byte> from) {
    return each_page(run, address, from.size(), [&](std::size_t done, intptr_t at, std::size_t n) { return kernel_copyin(from.data() + done, at, n) == 0; });
}
bool Ps5Game::write_data(const gta6::Identity& run, std::uint64_t address, std::span<const std::byte> from) { return write_code(run, address, from); }

}  // namespace kbm::console
