// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The system's side of a virtual controller, in memory. As described by mkb-global; a real
// console may behave differently.
#include "hid_pad.hpp"
#include <cerrno>
#include <cstring>

namespace kbm::console {
struct SimulatedHid {
    static inline std::int32_t handle = -1;  // there while it is not negative, also after its program
    static inline std::uint32_t user = 0;
    static inline HidReport report;          // what a game would see
    static inline int added = 0, removed = 0, inserted = 0, refuse_add = 0, refuse_insert = 0, refuse_remove = 0;  // errno
    static inline int interrupted = 0;       // so many calls fail with EINTR first
    static inline bool removed_neutral = true;
    static inline Time now{0};
    static Time clock() { return now; }
    static void reset() {
        handle = -1; user = 0; report = {};
        added = removed = inserted = refuse_add = refuse_insert = refuse_remove = interrupted = 0;
        removed_neutral = true; now = Time{0};
    }
    static bool neutral() { return is_neutral(report); }
    static bool is_neutral(const HidReport& r) { const HidReport n; return std::memcmp(&r, &n, sizeof n) == 0; }
    static int fail(int e) { errno = e; return -1; }
    static int call(unsigned long request, void* argument) {
        if (request == hid_add) {
            if (refuse_add) return fail(refuse_add);
            const auto& r = *static_cast<HidRequest*>(argument);
            const auto* d = static_cast<const std::uint8_t*>(r.data);
            if (r.command != 3 || d[0] != 3 || d[0x20] != 1) return fail(EINVAL);
            std::memcpy(&user, d + 0x1c, sizeof user);
            handle = 7;
            *static_cast<volatile std::int32_t*>(r.out) = handle;
            ++added;
            return 0;
        }
        if (request == hid_insert) {
            if (interrupted > 0) { --interrupted; return fail(EINTR); }
            if (refuse_insert) return fail(refuse_insert);
            const auto& r = *static_cast<HidRequest*>(argument);
            if (handle < 0 || r.command != static_cast<std::uint32_t>(handle)) return fail(ENODEV);
            std::memcpy(&report, r.data, sizeof report);
            ++inserted;
            return 0;
        }
        if (request == hid_remove) {
            if (refuse_remove) return fail(refuse_remove);
            const auto& r = *static_cast<HidRemove*>(argument);
            if (handle < 0 || r.command != 5 || r.handle != static_cast<std::uint32_t>(handle)) return fail(ENODEV);
            removed_neutral = removed_neutral && neutral();
            handle = -1;
            ++removed;
            return 0;
        }
        return fail(ENOTTY);
    }
};
}  // namespace kbm::console
