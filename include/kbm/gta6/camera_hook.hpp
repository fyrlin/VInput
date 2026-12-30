// Copyright (C) 2026 fyrlin
// Copyright (C) 2026 soldsawn and contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Makes the camera of GTA VI, PPSA38500 01.002.001, take the angles that Adapter writes.
//
// The machine code, the places and the search for free room come from ps5-gta6-rawaim,
// PS5-KBM-Bridge/src/kbm_gta6_rawaim.c (third_party/rawaim), GPL-3.0-or-later. Rewritten in C++
// on 2026-12-26:
// - Only the 5 bytes of each jump change, in one aligned write. RawAim replaces 13 and 11 bytes.
//   A thread that is just behind the jump so goes on with the original code.
// - Everything written is read back, and the jump comes last.
// - The mailbox must be empty or ours before it is used.
// - A change by RawAim is recognised, used and in the end taken back completely.
// This writes to the code of the running game. docs/NATIVE-AIM.md
#include "kbm/gta6/adapter.hpp"

namespace kbm::gta6 {

namespace v01_002_001 {
inline constexpr std::uint64_t camera_hook = 0x04b97483, camera_time = 0x0e799610;
inline constexpr std::uint64_t follow_hook = 0x01140f8a, follow_skip = 0x01141752, game_time = 0x0e768850;
}

class PatchableGame : public GameProcess {
public:
    // Like write_data(), also where the game itself may not write. 8 aligned bytes in one step.
    virtual bool write_code(const Identity& run, std::uint64_t address, std::span<const std::byte> from) = 0;
};

enum class HookState : std::uint8_t {
    None,
    Installed, Adopted,  // works; adopted: it was there already
    Unreadable,
    OtherCode,           // another version, or another mod changed the same place
    MailboxInUse, NoRoom, WriteFailed,
};
std::string_view hook_state_id(HookState state);

class CameraHook {
public:
    explicit CameraHook(PatchableGame& game) : game_(game) {}
    // Changes nothing unless everything is as expected.
    HookState install(const Identity& run);
    // Puts the original code back. True also if there was nothing to do.
    bool remove(const Identity& run);
    // Whether the camera is kept from turning back behind vehicles while the mouse moves.
    [[nodiscard]] bool follow_held() const { return follow_held_; }
    // Both places hold the code of 01.002.001, changed by us or not. Only reads.
    static bool recognises(GameProcess& game, const Identity& run);
private:
    bool get(const Identity& run, std::uint64_t rva, std::span<std::uint8_t> into);
    bool replace(const Identity& run, std::uint64_t rva, std::span<const std::uint8_t> with);
    PatchableGame& game_;
    bool follow_held_ = false;
};

// Adapter, with the hook put in place whenever the right game runs.
class HookedGame : public FactSource, public AimSink {
public:
    explicit HookedGame(PatchableGame& game) : game_(game), hook_(game), adapter_(game) {}
    std::optional<GameFacts> read(Time now) override;
    [[nodiscard]] AimStatus status() const override { return adapter_.status(); }
    bool publish(Angles total, std::uint32_t epoch) override { return adapter_.publish(total, epoch); }
    bool release() override { return adapter_.release(); }
    [[nodiscard]] AimDelivery delivery() const override { return adapter_.delivery(); }
    // At the end of the program, and final. False: the game may still have the change.
    bool uninstall();
    [[nodiscard]] HookState hook() const { return state_; }
    [[nodiscard]] bool follow_held() const { return hook_.follow_held(); }
    [[nodiscard]] const std::optional<Identity>& run() const { return run_; }
    static constexpr Time try_every = std::chrono::seconds(2);  // the game may still be loading
    static constexpr int most_failures = 3;                     // writes, for each run of the game
private:
    [[nodiscard]] bool installed() const { return state_ == HookState::Installed || state_ == HookState::Adopted; }
    void keep(Time now);
    PatchableGame& game_;
    CameraHook hook_;
    Adapter adapter_;
    std::optional<Identity> run_;
    HookState state_ = HookState::None;
    std::optional<Time> tried_;
    int failed_ = 0;
    bool removed_ = false;
};

}  // namespace kbm::gta6
