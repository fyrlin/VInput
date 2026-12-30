// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// USB HID keyboard usages (page 0x07), shared by every platform that reports them.
#include "kbm/types.hpp"
namespace kbm {
std::optional<Key> key_from_hid_usage(unsigned usage);
}
