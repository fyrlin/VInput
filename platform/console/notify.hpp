// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A message at the corner of the PS5's screen, as in the SDK's sample `notify`.
#include <cstddef>
#include <cstdio>

extern "C" int sceKernelSendNotificationRequest(int, void*, std::size_t, int);

namespace kbm::console {
inline void notify(const char* text) {
    static struct { char head[45]; char text[3075]; } request;  // not on the stack, which is small
    request = {};
    std::snprintf(request.text, sizeof request.text, "%s", text);
    sceKernelSendNotificationRequest(0, &request, sizeof request, 0);
}
}  // namespace kbm::console
