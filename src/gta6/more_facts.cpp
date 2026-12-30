// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gta6/more_facts.hpp"
#include <algorithm>
#include <cstring>
#include <vector>

namespace kbm::gta6 {
namespace {
namespace at {
constexpr std::uint64_t camera_director = 0x0adb8a30, director_vehicle = 0x0298, controls = 0x0d7b30ec;
constexpr std::uint64_t what_it_is = 0x30, vehicle_kind = 0xfa;
constexpr std::uint8_t a_vehicle = 2;
constexpr std::uint64_t control_size = 0x160, control_hash = 0x128, control_state = 0x158;
constexpr std::uint32_t listens = 2;
}
bool plausible(std::uint64_t p) { return p >= 0x400000 && p < (std::uint64_t{1} << 47) && p % 8 == 0; }
constexpr std::uint32_t hash_of(std::string_view name) {  // the game's own, of the name in small letters
    std::uint32_t h = 0;
    const auto take = [&](std::string_view part) {
        for (const char c : part) {
            h += static_cast<std::uint8_t>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            h += h << 10;
            h ^= h >> 6;
        }
    };
    take("INPUT_");
    take(name);
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
static_assert(hash_of("JUMP") == 0xd9d0e1c0 && hash_of("PARACHUTE_TURN_LR") == 0x8ec920bf);  // both are in the game's list
constexpr auto hashes = [] {
    std::array<std::uint32_t, MoreFacts::names.size()> all{};
    for (std::size_t i = 0; i < all.size(); ++i) all[i] = hash_of(MoreFacts::names[i]);
    return all;
}();
constexpr std::size_t jump = 0, parachute_turns = 1;
static_assert(MoreFacts::names[jump] == "JUMP" && MoreFacts::names[parachute_turns] == "PARACHUTE_TURN_LR");
}  // namespace

std::optional<GameFacts> MoreFacts::read(Time now) {
    auto facts = from_.read(now);
    if (!facts) {
        run_.reset();
        kind_.reset();
        return facts;
    }
    if (facts->time != seen_) {  // the others have looked at the game again
        seen_ = facts->time;
        const auto run = game_.identity();
        if (run != run_) {
            run_ = run;
            at_ = {};
            on_ = {};
            searched_ = 0;
            all_searched_ = false;
            begun_.reset();
            looked_.reset();
            kind_.reset();
        }
        if (facts->in_vehicle != true) kind_.reset();
        if (run_ && run_->title == "PPSA38500" && run_->version == "01.002.001" && run_->base) {
            // At once after getting in; then it stays the same one for a while.
            if (facts->in_vehicle == true && (!kind_ || !vehicle_at_ || now < *vehicle_at_ || now - *vehicle_at_ >= look_every)) {
                vehicle_at_ = now;
                look_at_vehicle(*run_);
            }
            if (!looked_ || now < *looked_ || now - *looked_ >= look_every) look_at_controls(*run_, now);
        } else {
            run_.reset();
            kind_.reset();
        }
    }
    if (!run_) return facts;
    if (facts->in_vehicle == true && kind_ && !facts->vehicle) facts->vehicle = keys_for(*kind_);
    // Both, so that a game that always listens to everything, or to nothing, never has a parachute.
    if (facts->in_vehicle == false && !facts->parachuting)
        if (const auto turns = on(parachute_turns), jumps = on(jump); turns && jumps) facts->parachuting = *turns && !*jumps;
    return facts;
}
// Unless all of it fits, nothing is known, and it counts as a car.
void MoreFacts::look_at_vehicle(const Identity& run) {
    kind_.reset();
    std::uint64_t director = 0, vehicle = 0;
    std::uint8_t what = 0, kind = 0;
    if (get(run, run.base + at::camera_director, director) && plausible(director) && get(run, director + at::director_vehicle, vehicle) && plausible(vehicle) &&
        get(run, vehicle + at::what_it_is, what) && what == at::a_vehicle && get(run, vehicle + at::vehicle_kind, kind) && kind < static_cast<std::uint8_t>(Kind::Count))
        kind_ = static_cast<Kind>(kind);
}
void MoreFacts::look_at_controls(const Identity& run, Time now) {
    looked_ = now;
    std::array<std::byte, 12> head{};  // how many, and right behind it where
    if (!game_.read(run, run.base + at::controls, head)) {
        on_ = {};  // nothing is known then, also not what was true a moment ago
        return;
    }
    std::uint32_t count = 0;
    std::uint64_t table = 0;
    std::memcpy(&count, head.data(), sizeof count);
    std::memcpy(&table, head.data() + sizeof count, sizeof table);
    if (!count || count > 5000 || !plausible(table)) {
        on_ = {};
        return;
    }
    if (!all_searched_) {
        if (!begun_) begun_ = now;
        constexpr std::uint32_t at_once = 32;
        const auto n = std::min(at_once, count - std::min(count, searched_));
        std::vector<std::byte> records(n * at::control_size);
        if (n && !game_.read(run, table + searched_ * at::control_size, records)) return;
        for (std::uint32_t i = 0; i < n; ++i) {
            std::uint32_t hash = 0;
            std::memcpy(&hash, records.data() + i * at::control_size + at::control_hash, sizeof hash);
            if (const auto it = std::find(hashes.begin(), hashes.end(), hash); it != hashes.end()) at_[static_cast<std::size_t>(it - hashes.begin())] = searched_ + i;
        }
        searched_ += n;
        all_searched_ = searched_ >= count;
        if (!all_searched_) return;
    }
    // Every read costs time that the mouse needs. So the two that decide something each time, and of the others, which are
    // only for the log, one after the other.
    next_ = next_ + 1 < names.size() ? next_ + 1 : parachute_turns + 1;
    for (const auto i : {jump, parachute_turns, next_}) {
        if (!at_[i]) continue;
        std::array<std::byte, at::control_state + 4 - at::control_hash> both{};
        std::uint32_t hash = 0, state = 0;
        const bool there = *at_[i] < count && game_.read(run, table + *at_[i] * at::control_size + at::control_hash, both);
        std::memcpy(&hash, both.data(), sizeof hash);
        std::memcpy(&state, both.data() + at::control_state - at::control_hash, sizeof state);
        if (!there || hash != hashes[i]) {
            at_ = {};  // the table has moved: from the start
            on_ = {};
            searched_ = 0;
            all_searched_ = false;
            return;
        }
        on_[i] = state & at::listens;
    }
    // Some were not there: perhaps the game was still loading.
    if (now - *begun_ >= look_again && std::any_of(at_.begin(), at_.end(), [](const auto& a) { return !a; })) {
        searched_ = 0;
        all_searched_ = false;
        begun_ = now;
    }
}
std::string MoreFacts::news(Time now) {
    if (told_at_ && now >= *told_at_ && now - *told_at_ < tell_every) return {};
    std::string text = ",\"kind\":" + (kind_ ? std::to_string(static_cast<int>(*kind_)) : "null") + ",\"listens\":[";
    bool first = true;
    for (std::size_t i = 0; i < names.size(); ++i) if (at_[i] && on_[i]) {
        text += (first ? "\"" : ",\"") + std::string(names[i]) + "\"";
        first = false;
    }
    text += "],\"known\":" + std::to_string(std::count_if(at_.begin(), at_.end(), [](const auto& a) { return a.has_value(); }));
    if (text == told_) return {};
    told_at_ = now;
    return told_ = text;
}
}  // namespace kbm::gta6
