// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A virtual controller outlives its program, with whatever was pressed last. So a timer makes
// it neutral when the program hangs, and a crash removes it. No guarantee: SIGKILL cannot be
// caught, the system may refuse, and that ioctl is safe in a handler is known for FreeBSD's
// system call, not promised by POSIX or tried on a PS5. After a crash the USB devices stay
// detached until they are plugged in again.
#include "hid_pad.hpp"
#include <cerrno>
#include <csignal>
#include <sys/time.h>

namespace kbm::console {
inline HidPad* volatile guarded = nullptr;

// False: no timer, so no controller may be made.
inline bool guard(HidPad& pad) {
    guarded = &pad;
    struct sigaction a{};
    a.sa_flags = SA_RESTART;
    a.sa_handler = [](int) {
        const int e = errno;
        if (auto* p = guarded) p->watch();
        errno = e;
    };
    if (sigaction(SIGALRM, &a, nullptr) != 0) return false;
    a.sa_flags = static_cast<int>(SA_RESETHAND) | SA_NODEFER;  // the second time it ends the program
    a.sa_handler = [](int s) {
        if (auto* p = guarded) p->remove();
        std::raise(s);
    };
    for (const int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGSYS, SIGTRAP, SIGQUIT})
        if (sigaction(s, &a, nullptr) != 0) return false;
    const itimerval every{{0, 20'000}, {0, 20'000}};
    return setitimer(ITIMER_REAL, &every, nullptr) == 0;
}
inline void unguard() {
    const itimerval never{};
    setitimer(ITIMER_REAL, &never, nullptr);
    guarded = nullptr;
}
}  // namespace kbm::console
