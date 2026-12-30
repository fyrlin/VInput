// Copyright (C) 2026 fyrlin
// Copyright (C) 2026 soldsawn and contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_memory.hpp"
#include <cstring>
#include <string_view>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <ps5/kernel.h>

extern "C" int sceKernelGetAppInfo(pid_t pid, void* info);

namespace kbm::console {
namespace {
pid_t find_pid() {
    int what[] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    std::size_t size = 0;
    if (sysctl(what, 4, nullptr, &size, nullptr, 0) != 0 || !size) return -1;
    std::vector<char> all(size + size / 4);
    size = all.size();
    if (sysctl(what, 4, all.data(), &size, nullptr, 0) != 0) return -1;
    for (std::size_t at = 0; at + sizeof(kinfo_proc) <= size;) {
        kinfo_proc p;
        std::memcpy(&p, all.data() + at, sizeof p);
        if (p.ki_structsize <= 0) break;
        at += static_cast<std::size_t>(p.ki_structsize);
        if (p.ki_pid <= 0 || std::strncmp(p.ki_comm, "eboot.bin", 9) != 0) continue;
        char info[0x100]{};
        if (sceKernelGetAppInfo(p.ki_pid, info) == 0 && std::string_view(info, sizeof info).find("PPSA38500") != std::string_view::npos) return p.ki_pid;
    }
    return -1;
}
}  // namespace

std::optional<GameMemory> GameMemory::find() {
    GameMemory g;
    g.pid_ = find_pid();
    if (g.pid_ <= 0 || !KERNEL_OFFSET_VMSPACE_VM_PMAP) return {};
    g.process_ = kernel_get_proc(g.pid_);
    if (!g.process_) return {};
    g.space_ = static_cast<std::uint64_t>(kernel_getlong(g.process_ + KERNEL_OFFSET_PROC_P_VMSPACE));
    std::uint64_t top[2]{};  // the first page table: where the kernel sees it, and its physical address
    if (!g.space_ || kernel_copyout(static_cast<intptr_t>(g.space_) + KERNEL_OFFSET_VMSPACE_VM_PMAP + 32, top, sizeof top) != 0 || !top[1]) return {};
    g.map_ = top[0] - top[1];
    g.top_ = top[1];
    if (!g.alive()) return {};
    return g;
}
bool GameMemory::alive() const {
    return static_cast<std::uint64_t>(kernel_getlong(process_ + KERNEL_OFFSET_PROC_P_VMSPACE)) == space_ &&
           kernel_getint(process_ + KERNEL_OFFSET_PROC_P_PID) == static_cast<std::uint32_t>(pid_);
}
std::uint64_t GameMemory::image() const {
    std::uint32_t handle = 0;
    if (kernel_dynlib_handle(pid_, "eboot.bin", &handle) != 0) return 0;
    const auto base = kernel_dynlib_mapbase_addr(pid_, handle);
    return base > 0 ? static_cast<std::uint64_t>(base) : 0;
}
std::uint64_t GameMemory::function(const char* name) const {
    for (const char* library : {"libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx", "libSceLibcInternal.sprx", "libc.prx"}) {
        std::uint32_t handle = 0;
        if (kernel_dynlib_handle(pid_, library, &handle) != 0) continue;
        if (const auto at = kernel_dynlib_dlsym(pid_, handle, name); at > 0) return static_cast<std::uint64_t>(at);
    }
    return 0;
}
bool GameMemory::read(std::uint64_t physical, std::span<std::uint8_t> into) const {
    return kernel_copyout(static_cast<intptr_t>(map_ + physical), into.data(), into.size()) == 0;
}
}  // namespace kbm::console
