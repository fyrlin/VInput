// Copyright (C) 2026 fyrlin
// Copyright (C) 2026 soldsawn, coru182 and contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// GTA VI, PPSA38500 01.002.001: what the player is doing, and angles for the camera.
//
// Addresses, the meaning of the fields and the data block for the camera come from
// ps5-gta6-rawaim v1.2.4 (f81c4a2, PS5-KBM-Bridge/src/kbm_gta6_rawaim.c) and PS5-Control-Hub v0.27 (ba8ac62,
// src/kbm_gta6.c, tools/gta6/cave.s), both GPL-3.0-or-later. Written anew in C++ on 2026-12-26:
// - Reads and writes data only. The camera follows only with the hook in place, which is separate:
//   camera_hook.hpp. Without it status() is Unavailable and the stick aims.
// - The version comes with the identity of the game and is checked here.
// - Totals start again only while the mouse rests and the game confirms every step.
#include "kbm/context_rules.hpp"
#include "kbm/gta6/process.hpp"
#include "kbm/output.hpp"

namespace kbm::gta6 {

// Relative to Identity::base.
namespace v01_002_001 {
inline constexpr std::uint64_t mailbox = 0x0e7c2100, camera_director = 0x0adb8a30, controls = 0x0d7b30ec;
inline constexpr std::uint64_t director_in_vehicle = 0x0c1c;
inline constexpr std::uint64_t control_size = 0x160, control_hash = 0x128, control_enabled = 0x158;
inline constexpr std::uint32_t enabled_bit = 2;
inline constexpr std::uint32_t lockpick_two_sticks = 0xbd2044f6, lockpick_one_stick = 0x8ca2e22a;
}

// Shared with the hook in the game, which calls this "RawAimState".
struct Mailbox {
    std::uint32_t magic, enabled;     // enabled: 0 no, 1 yes, 2 yes and the game shall not turn the camera back
    float total_yaw, total_pitch;     // ours, in radians. Positive is left and up
    float last_yaw, last_pitch;       // the game's: up to where it has turned
    std::uint32_t hits;               // the game's: grows with every camera update
    std::uint32_t reset_request, last_reset, last_time;
    float frame_yaw, frame_pitch;
};
static_assert(sizeof(Mailbox) == 48 && offsetof(Mailbox, total_yaw) == 8 && offsetof(Mailbox, hits) == 24);
inline constexpr std::uint32_t mailbox_magic = 0x52415736;

class Adapter : public FactSource, public AimSink {
public:
    explicit Adapter(GameProcess& game) : game_(game) {}
    // Looks at the game, at most every `look_every`. Also called by read().
    void poll(Time now);
    std::optional<GameFacts> read(Time now) override;
    [[nodiscard]] AimStatus status() const override;
    bool publish(Angles total, std::uint32_t epoch) override;
    bool release() override;
    [[nodiscard]] AimDelivery delivery() const override;

    static constexpr Time look_every = std::chrono::milliseconds(16);
    static constexpr Time camera_stopped = std::chrono::milliseconds(350);   // without an update for so long
    static constexpr Time minigame_ends = std::chrono::milliseconds(450);    // short gaps do not end it
    static constexpr Time vehicle_hold = std::chrono::milliseconds(2500);    // after the mouse moved
    static constexpr Time rest = std::chrono::milliseconds(100);
    static constexpr double restart_after = 8;  // radians: a float still tells 0.00003 degrees apart
private:
    enum class Step : std::uint8_t { Off, Enabling, On, Disabling };
    void detach();
    bool look_at_mailbox(Time now);
    void look_at_controls(Time now);
    bool find_controls(std::uint64_t table, std::uint32_t count);
    bool write_enabled(std::uint32_t value);
    bool write_totals(float yaw, float pitch);
    bool wait_for_next_call(Step step);
    bool advance(bool moves);
    [[nodiscard]] bool holds() const;
    template <class T> bool get(std::uint64_t address, T& into);
    template <class T> bool put(std::uint64_t address, const T& from);

    GameProcess& game_;
    std::optional<Identity> attached_;
    std::optional<Time> looked_;
    bool lost_ = false;  // the next read() must say so, even if the new run looks the same
    Time now_{0};
    GameFacts facts_;
    // The mailbox
    bool has_mailbox_ = false;
    Mailbox seen_{};
    std::optional<Time> hit_at_, followed_at_;  // followed: the camera took our latest totals
    Time found_at_{0};
    std::uint32_t enabled_ = 0;
    float written_yaw_ = 0, written_pitch_ = 0;
    // What to add to our totals to get theirs: a new epoch must not turn the camera.
    double from_yaw_ = 0, from_pitch_ = 0;
    std::optional<std::uint32_t> epoch_;
    std::optional<Time> moved_;
    Step step_ = Step::Off;
    std::uint32_t step_hits_ = 0;
    bool failed_ = false;
    // The two controls that a lockpick uses
    std::array<std::optional<std::uint32_t>, 2> control_{};
    std::optional<Time> searched_;
    std::string minigame_;
    Time minigame_seen_{0};
};

}  // namespace kbm::gta6
