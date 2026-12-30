// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The running game, as far as an adapter may touch it: its data. Changing code
// needs PatchableGame in camera_hook.hpp. For the console: platform/console/game/. docs/NATIVE-AIM.md
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace kbm::gta6 {

struct Identity {
    std::string title, version;  // as the system reports them, or recognised by the code, "PPSA38500" and "01.002.001"
    std::uint64_t base = 0;      // where the program was loaded, different at every start
    std::uint64_t process = 0;   // changes with every start
    bool operator==(const Identity&) const = default;
};

class GameProcess {
public:
    virtual ~GameProcess() = default;
    virtual std::optional<Identity> identity() = 0;  // empty: the game does not run
    // All or nothing. False: not readable, not writable, or `run` is no longer the running game.
    // The check and the access must be one step: the game can end or start again at any time, also
    // between identity() and this. A write must never reach another run.
    virtual bool read(const Identity& run, std::uint64_t address, std::span<std::byte> into) = 0;
    virtual bool write_data(const Identity& run, std::uint64_t address, std::span<const std::byte> from) = 0;
};

}  // namespace kbm::gta6
