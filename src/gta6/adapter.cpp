// Copyright (C) 2026 fyrlin
// Copyright (C) 2026 soldsawn, coru182 and contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gta6/adapter.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

namespace kbm::gta6 {
namespace at = v01_002_001;
namespace {
constexpr bool plausible(std::uint64_t pointer) {
    return pointer >= 0x400000 && pointer < (std::uint64_t{1} << 47) && (pointer & 7) == 0;
}
}  // namespace

template <class T> bool Adapter::get(std::uint64_t address, T& into) {
    return game_.read(*attached_, address, std::as_writable_bytes(std::span(&into, 1)));
}
template <class T> bool Adapter::put(std::uint64_t address, const T& from) {
    return game_.write_data(*attached_, address, std::as_bytes(std::span(&from, 1)));
}

void Adapter::detach() {
    lost_ = lost_ || attached_;  // what was held belongs to the old run
    attached_.reset();
    facts_ = {};
    has_mailbox_ = false;
    seen_ = {};
    hit_at_.reset();
    followed_at_.reset();
    enabled_ = 0;
    epoch_.reset();
    moved_.reset();
    step_ = Step::Off;
    failed_ = false;
    control_ = {};
    searched_.reset();
    minigame_.clear();
}

void Adapter::poll(Time now) {
    now_ = now;
    const bool soon = step_ != Step::On && epoch_;  // a step waits for the game
    if (looked_ && now >= *looked_ && now - *looked_ < look_every && !soon) return;
    looked_ = now;
    const auto id = game_.identity();
    // Never touch a game that is not exactly the one these addresses are for.
    if (!id || id->title != "PPSA38500" || id->version != "01.002.001" || !id->base) return detach();
    if (attached_ != id) {
        detach();
        attached_ = id;
    }
    facts_ = {};
    facts_.time = now;
    std::uint64_t director = 0;
    std::uint8_t in_vehicle = 0;
    if (get(id->base + at::camera_director, director) && plausible(director) && get(director + at::director_in_vehicle, in_vehicle) && in_vehicle <= 1)
        facts_.in_vehicle = in_vehicle == 1;
    look_at_controls(now);
    has_mailbox_ = look_at_mailbox(now);
    // Right after finding it nobody knows yet whether the camera runs.
    if (has_mailbox_ && (hit_at_ || now - found_at_ >= camera_stopped)) facts_.gameplay_camera = hit_at_ && now - *hit_at_ < camera_stopped;
}

std::optional<GameFacts> Adapter::read(Time now) {
    poll(now);
    if (std::exchange(lost_, false) || !attached_) return {};
    return facts_;
}

bool Adapter::look_at_mailbox(Time now) {
    Mailbox m;
    if (!get(attached_->base + at::mailbox, m) || m.magic != mailbox_magic) {
        hit_at_.reset();
        return false;
    }
    if (!has_mailbox_) {  // it may have been in use before
        written_yaw_ = m.total_yaw;
        written_pitch_ = m.total_pitch;
        enabled_ = m.enabled;
        epoch_.reset();
        found_at_ = now;
        step_ = Step::Off;
        if (!std::isfinite(m.total_yaw) || !std::isfinite(m.total_pitch)) return false;
    } else if (m.hits != seen_.hits) {
        hit_at_ = now;
        const bool took_some = m.last_yaw != seen_.last_yaw || m.last_pitch != seen_.last_pitch;
        const bool took_all = m.last_yaw == written_yaw_ && m.last_pitch == written_pitch_;
        if (step_ == Step::On && epoch_ && (took_some || took_all)) followed_at_ = now;
    }
    seen_ = m;
    return true;
}

bool Adapter::find_controls(std::uint64_t table, std::uint32_t count) {
    control_ = {};
    constexpr std::uint32_t at_once = 32;
    std::vector<std::byte> records(at_once * at::control_size);
    for (std::uint32_t i = 0; i < count; i += at_once) {
        const auto n = std::min(at_once, count - i);
        if (!game_.read(*attached_, table + i * at::control_size, std::span(records).first(n * at::control_size))) return false;
        for (std::uint32_t j = 0; j < n; ++j) {
            std::uint32_t hash = 0;
            std::memcpy(&hash, records.data() + j * at::control_size + at::control_hash, sizeof(hash));
            if (hash == at::lockpick_two_sticks) control_[0] = i + j;
            if (hash == at::lockpick_one_stick) control_[1] = i + j;
        }
    }
    return control_[0] && control_[1];
}

void Adapter::look_at_controls(Time now) {
    std::array<std::byte, 12> head{};  // a count, and right after it a pointer
    std::uint32_t count = 0;
    std::uint64_t table = 0;
    if (!game_.read(*attached_, attached_->base + at::controls, head)) return;
    std::memcpy(&count, head.data(), sizeof(count));
    std::memcpy(&table, head.data() + sizeof(count), sizeof(table));
    if (count == 0 || count > 5000 || !plausible(table)) return;
    if (!control_[0] || !control_[1]) {
        if (searched_ && now - *searched_ < std::chrono::seconds(10)) return;
        searched_ = now;
        if (!find_controls(table, count)) { control_ = {}; return; }
    }
    std::array<bool, 2> on{};
    for (std::size_t i = 0; i < 2; ++i) {
        std::uint32_t hash = 0, state = 0;
        const auto record = table + *control_[i] * at::control_size;
        if (*control_[i] >= count || !get(record + at::control_hash, hash) || !get(record + at::control_enabled, state) ||
            hash != (i ? at::lockpick_one_stick : at::lockpick_two_sticks)) {
            control_ = {};  // moved: search again
            return;
        }
        on[i] = state & at::enabled_bit;
    }
    if (on[0] || on[1]) {
        minigame_ = on[0] ? "hotwire" : "lockpicking";
        minigame_seen_ = now;
    } else if (now - minigame_seen_ >= minigame_ends) minigame_.clear();
    facts_.minigame = minigame_;
}

AimStatus Adapter::status() const {
    if (failed_) return AimStatus::Failed;
    const bool runs = attached_ && has_mailbox_ && hit_at_ && now_ - *hit_at_ < camera_stopped;
    return runs ? AimStatus::Available : AimStatus::Unavailable;
}

AimDelivery Adapter::delivery() const {
    if (!attached_ || !has_mailbox_) return AimDelivery::NoInterface;
    return status() == AimStatus::Available && epoch_ && followed_at_ && now_ - *followed_at_ < camera_stopped ? AimDelivery::Yes : AimDelivery::No;
}

// A game that cannot be written to is left alone until it starts again. Its facts still count.
bool Adapter::write_enabled(std::uint32_t value) {
    if (enabled_ == value) return true;
    if (failed_ || !put(attached_->base + at::mailbox + offsetof(Mailbox, enabled), value)) { failed_ = true; return false; }
    enabled_ = value;
    return true;
}
bool Adapter::write_totals(float yaw, float pitch) {
    const std::array<float, 2> both{yaw, pitch};  // in one piece: the game reads them in one piece
    if (failed_ || !put(attached_->base + at::mailbox + offsetof(Mailbox, total_yaw), both)) { failed_ = true; return false; }
    written_yaw_ = yaw;
    written_pitch_ = pitch;
    return true;
}
// After a write: the game's call number `hits` may have begun before it, the next one has not.
bool Adapter::wait_for_next_call(Step step) {
    step_ = step;
    if (get(attached_->base + at::mailbox + offsetof(Mailbox, hits), step_hits_)) return true;
    failed_ = true;
    return false;
}

// The steps between off and on, and those that bring the totals back to zero: large floats lose
// small movements. The game turns by any difference that it sees while enabled, and forgets any
// difference that it sees while disabled, so each step waits until the game has surely noticed.
// Movement meanwhile waits for the end: about one picture after switching on.
bool Adapter::advance(bool moves) {
    const bool next_call = seen_.hits != step_hits_;
    const bool followed = seen_.last_yaw == written_yaw_ && seen_.last_pitch == written_pitch_;
    switch (step_) {
        case Step::Off:  // the game takes over our totals without turning
            return !followed || (write_enabled(1) && wait_for_next_call(Step::Enabling));
        case Step::Enabling:
            if (next_call) step_ = Step::On;
            return true;
        case Step::On:
            if (moves || !followed || (moved_ && now_ - *moved_ < rest) ||
                std::max(std::abs(written_yaw_), std::abs(written_pitch_)) < restart_after) return true;
            return write_enabled(0) && wait_for_next_call(Step::Disabling);
        case Step::Disabling: {
            if (moves) return write_enabled(1) && wait_for_next_call(Step::Enabling);  // another time
            if (!next_call) return true;
            const double yaw = written_yaw_, pitch = written_pitch_;
            if (!write_totals(0, 0)) return false;
            from_yaw_ -= yaw;
            from_pitch_ -= pitch;
            step_ = Step::Off;
            return true;
        }
    }
    return false;
}

bool Adapter::publish(Angles total, std::uint32_t epoch) {
    if (status() != AimStatus::Available) return false;
    if (epoch_ != epoch) {
        epoch_ = epoch;
        from_yaw_ = written_yaw_ + total.yaw;  // theirs is positive to the left
        from_pitch_ = written_pitch_ - total.pitch;
        moved_.reset();
    }
    const auto yaw = [&] { return static_cast<float>(from_yaw_ - total.yaw); };
    const auto pitch = [&] { return static_cast<float>(from_pitch_ + total.pitch); };
    const bool moves = yaw() != written_yaw_ || pitch() != written_pitch_;
    if (!advance(moves)) return false;
    if (step_ != Step::On || !moves) {
        if (step_ == Step::On) return write_enabled(holds() ? 2 : 1);
        return true;
    }
    moved_ = now_;
    return write_totals(yaw(), pitch()) && write_enabled(holds() ? 2 : 1);
}
bool Adapter::holds() const { return facts_.in_vehicle == true && moved_ && now_ - *moved_ < vehicle_hold; }

bool Adapter::release() {
    epoch_.reset();
    step_ = Step::Off;
    return !attached_ || !has_mailbox_ || write_enabled(0);
}
}  // namespace kbm::gta6
