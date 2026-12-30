// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// USB devices through FreeBSD's /dev/ugen files. Written from FreeBSD's ugen(4) and stable/11
// sources; how to find, take and give back devices on a PS5 follows kbm_bridge.c of
// https://github.com/coru182/PS5-Control-Hub, commit ba8ac62. Raises no rights of its own.
#include "bus.hpp"

namespace kbm::diag {
class UgenBus : public Bus {
public:
    std::vector<std::string> paths() override;
    std::unique_ptr<Port> open(const std::string& path, bool take) override;
};
}  // namespace kbm::diag
