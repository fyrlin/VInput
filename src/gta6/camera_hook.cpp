// Copyright (C) 2026 fyrlin
// Copyright (C) 2026 soldsawn and contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/gta6/camera_hook.hpp"
#include <algorithm>
#include <array>
#include <cstring>

namespace kbm::gta6 {
namespace {
using Bytes = std::span<const std::uint8_t>;
struct Link { std::size_t at; std::uint64_t target; };  // a rel32 field, and where it points

// camLookAroundHelper::Update: scales this frame's turn. Afterwards the added code adds ours.
constexpr std::uint8_t camera_original[] = {0xc5, 0xf8, 0x10, 0x43, 0x30, 0xc5, 0xf8, 0x59, 0x03, 0xc5, 0xf8, 0x11, 0x03};
constexpr std::uint8_t camera_code[] = {  // as assembled for 0x8f6b400
    0xc5, 0xf8, 0x10, 0x43, 0x30, 0xc5, 0xf8, 0x59, 0x03, 0xc5, 0xf8, 0x11, 0x03, 0x50, 0x48, 0x8d,
    0x05, 0xeb, 0x6c, 0x85, 0x05, 0xff, 0x40, 0x18, 0x81, 0x38, 0x36, 0x57, 0x41, 0x52, 0x0f, 0x85,
    0x8e, 0x00, 0x00, 0x00, 0x83, 0x78, 0x04, 0x00, 0x74, 0x22, 0x51, 0x8b, 0x48, 0x1c, 0x3b, 0x48,
    0x20, 0x74, 0x2e, 0x89, 0x48, 0x20, 0xc5, 0xfa, 0x7e, 0x40, 0x08, 0xc5, 0xf9, 0xd6, 0x40, 0x10,
    0xc5, 0xf8, 0x57, 0xc0, 0xc5, 0xf9, 0xd6, 0x40, 0x28, 0x59, 0xeb, 0x66, 0xc5, 0xfa, 0x7e, 0x40,
    0x08, 0xc5, 0xf9, 0xd6, 0x40, 0x10, 0xc5, 0xf8, 0x57, 0xc0, 0xc5, 0xf9, 0xd6, 0x40, 0x28, 0xeb,
    0x51, 0x8b, 0x0d, 0xa9, 0xe1, 0x82, 0x05, 0x3b, 0x48, 0x24, 0x74, 0x1d, 0x89, 0x48, 0x24, 0xc5,
    0xfa, 0x7e, 0x40, 0x08, 0xc5, 0xfa, 0x7e, 0x48, 0x10, 0xc5, 0xf8, 0x5c, 0xd1, 0xc5, 0xf9, 0xd6,
    0x40, 0x10, 0xc5, 0xf9, 0xd6, 0x50, 0x28, 0xeb, 0x05, 0xc5, 0xfa, 0x7e, 0x50, 0x28, 0xc5, 0xf8,
    0x10, 0x03, 0xc5, 0xf8, 0x58, 0xc2, 0xc5, 0xf8, 0x11, 0x03, 0x83, 0x78, 0x04, 0x02, 0x74, 0x07,
    0xc4, 0xe2, 0x79, 0x17, 0xd2, 0x74, 0x0a, 0xc7, 0x83, 0xc0, 0x03, 0x00, 0x00, 0x00, 0x00, 0x80,
    0x3f, 0x59, 0x58, 0xe9, 0xd8, 0xbf, 0xc2, 0xfb,
};
static_assert(sizeof camera_code == 184);
constexpr Link camera_links[] = {{17, v01_002_001::mailbox}, {99, v01_002_001::camera_time}, {180, v01_002_001::camera_hook + sizeof camera_original}};

// camFollowAutoCenter::Update: turns the camera back behind the vehicle. Rests while `enabled` is 2.
constexpr std::uint8_t follow_original[] = {0x8b, 0x4b, 0x0c, 0x85, 0xc9, 0x0f, 0x84, 0xbd, 0x07, 0x00, 0x00};
constexpr std::uint8_t follow_code[] = {  // as assembled for 0x8f6b640
    0x48, 0x8d, 0x05, 0xb9, 0x6a, 0x85, 0x05, 0x81, 0x38, 0x36, 0x57, 0x41, 0x52, 0x0f, 0x85, 0x80,
    0x00, 0x00, 0x00, 0x83, 0x78, 0x04, 0x02, 0x75, 0x7a, 0x48, 0x8b, 0x8b, 0xd8, 0x00, 0x00, 0x00,
    0x8b, 0x11, 0x48, 0x8b, 0x8b, 0xe0, 0x00, 0x00, 0x00, 0x8b, 0x31, 0x31, 0xc9, 0xb8, 0x00, 0x00,
    0x80, 0x3f, 0x48, 0x89, 0x4b, 0x48, 0x89, 0x4b, 0x58, 0x89, 0x43, 0x60, 0x48, 0x89, 0x4b, 0x64,
    0x89, 0x4b, 0x74, 0x89, 0x43, 0x7c, 0x89, 0x93, 0x80, 0x00, 0x00, 0x00, 0x89, 0x8b, 0x84, 0x00,
    0x00, 0x00, 0x89, 0x93, 0x90, 0x00, 0x00, 0x00, 0x89, 0x83, 0x98, 0x00, 0x00, 0x00, 0x89, 0xb3,
    0x9c, 0x00, 0x00, 0x00, 0x89, 0x8b, 0xa0, 0x00, 0x00, 0x00, 0x89, 0xb3, 0xac, 0x00, 0x00, 0x00,
    0x89, 0x83, 0xb4, 0x00, 0x00, 0x00, 0x89, 0x8b, 0x78, 0x01, 0x00, 0x00, 0x89, 0x83, 0x7c, 0x01,
    0x00, 0x00, 0x8b, 0x05, 0x88, 0xd1, 0x7f, 0x05, 0x89, 0x83, 0x80, 0x01, 0x00, 0x00, 0xe9, 0x7f,
    0x60, 0x1d, 0xf8, 0x8b, 0x4b, 0x0c, 0x85, 0xc9, 0x0f, 0x84, 0x74, 0x60, 0x1d, 0xf8, 0xe9, 0xb2,
    0x58, 0x1d, 0xf8,
};
static_assert(sizeof follow_code == 163);
constexpr Link follow_links[] = {{3, v01_002_001::mailbox}, {132, v01_002_001::game_time}, {143, v01_002_001::follow_skip},
                                 {154, v01_002_001::follow_skip}, {159, v01_002_001::follow_hook + sizeof follow_original}};

// 0x8f6b400 and 0x8f6b640 are free with VI-Patch; 0x8f6a000 was used by RawAim v1.2.1.
constexpr std::uint64_t camera_places[] = {0x08f6b400, 0x08f6a000}, follow_places[] = {0x08f6b640};

struct Patch {
    std::uint64_t at;
    Bytes original, code;
    std::span<const Link> links;
    std::span<const std::uint64_t> places;
};
constexpr Patch camera{v01_002_001::camera_hook, camera_original, camera_code, camera_links, camera_places};
constexpr Patch follow{v01_002_001::follow_hook, follow_original, follow_code, follow_links, follow_places};

constexpr std::size_t jump_size = 5;
// The jump replaces whole instructions and lies within 8 aligned bytes, so one write changes it.
static_assert(v01_002_001::camera_hook % 8 + jump_size <= 8 && v01_002_001::follow_hook % 8 + jump_size <= 8);
constexpr std::uint64_t room_begin = 0x08f692e0, room_end = 0x08f6c000;  // unused end of the code
constexpr std::uint64_t guard = 16;  // zero bytes left free on both sides

void link(std::vector<std::uint8_t>& code, std::uint64_t rva, Link l) {
    const auto distance = static_cast<std::int32_t>(static_cast<std::int64_t>(l.target) - static_cast<std::int64_t>(rva + l.at + 4));
    std::memcpy(code.data() + l.at, &distance, sizeof distance);
}
std::vector<std::uint8_t> code_for(const Patch& p, std::uint64_t rva) {
    std::vector<std::uint8_t> out(p.code.begin(), p.code.end());
    for (const auto& l : p.links) link(out, rva, l);
    return out;
}
std::vector<std::uint8_t> jump_to(const Patch& p, std::uint64_t rva) {
    std::vector<std::uint8_t> out(jump_size, 0xe9);
    link(out, p.at, {1, rva});
    return out;
}
bool same(Bytes a, Bytes b) { return std::ranges::equal(a, b); }

// Where the jump at `p` leads, if it is one of ours or RawAim's and its code is complete.
std::optional<std::uint64_t> ours(const Patch& p, Bytes now, Bytes room) {
    if (now[0] != 0xe9) return {};
    // RawAim fills the rest with nops, we leave it as it was. Neither is ever reached.
    const auto rest = now.subspan(jump_size);
    if (!same(rest, p.original.subspan(jump_size)) && !std::ranges::all_of(rest, [](auto b) { return b == 0x90; })) return {};
    std::int32_t distance = 0;
    std::memcpy(&distance, now.data() + 1, sizeof distance);
    const auto rva = p.at + jump_size + static_cast<std::uint64_t>(std::int64_t{distance});
    if (rva < room_begin || rva + p.code.size() > room_end) return {};
    if (!same(room.subspan(rva - room_begin, p.code.size()), code_for(p, rva))) return {};
    return rva;
}
// Other mods use the same room: only take bytes that are zero with a margin, or hold this code already.
std::optional<std::uint64_t> place_for(const Patch& p, Bytes room) {
    const auto size = p.code.size();
    const auto first = (room_begin + guard + 15) & ~std::uint64_t{15}, last = room_end - guard - size;
    const auto fits = [&](std::uint64_t rva) {
        if (same(room.subspan(rva - room_begin, size), code_for(p, rva))) return true;
        return std::ranges::all_of(room.subspan(rva - guard - room_begin, size + 2 * guard), [](auto b) { return b == 0; });
    };
    for (const auto rva : p.places) if (fits(rva)) return rva;
    for (auto rva = first; rva <= last; rva += 16) if (fits(rva)) return rva;
    return {};
}
}  // namespace

std::string_view hook_state_id(HookState state) {
    switch (state) {
        case HookState::None: return "none";
        case HookState::Installed: return "installed";
        case HookState::Adopted: return "adopted";
        case HookState::Unreadable: return "unreadable";
        case HookState::OtherCode: return "other_code";
        case HookState::MailboxInUse: return "mailbox_in_use";
        case HookState::NoRoom: return "no_room";
        case HookState::WriteFailed: return "write_failed";
    }
    return "none";
}

bool CameraHook::get(const Identity& run, std::uint64_t rva, std::span<std::uint8_t> into) {
    return game_.read(run, run.base + rva, std::as_writable_bytes(into));
}
// In aligned steps of 8 bytes, the last first: the start of a patch, its jump, changes at the end.
bool CameraHook::replace(const Identity& run, std::uint64_t rva, Bytes with) {
    const auto end = rva + with.size();
    for (auto word = (end - 1) & ~std::uint64_t{7};; word -= 8) {
        std::array<std::uint8_t, 8> now{};
        if (!get(run, word, now)) return false;
        const auto before = now;
        for (std::uint64_t i = 0; i < 8; ++i)
            if (word + i >= rva && word + i < end) now[i] = with[word + i - rva];
        if (now != before && !game_.write_code(run, run.base + word, std::as_bytes(std::span(now)))) return false;
        if (word <= rva) break;
    }
    std::vector<std::uint8_t> check(with.size());
    return get(run, rva, check) && same(check, with);
}

bool CameraHook::recognises(GameProcess& game, const Identity& run) {
    std::vector<std::uint8_t> room(room_end - room_begin);
    const auto read = [&](std::uint64_t rva, std::span<std::uint8_t> into) { return game.read(run, run.base + rva, std::as_writable_bytes(into)); };
    if (!read(room_begin, room)) return false;
    return std::ranges::all_of(std::array{&camera, &follow}, [&](const Patch* p) {
        std::vector<std::uint8_t> now(p->original.size());
        return read(p->at, now) && (same(now, p->original) || ours(*p, now, room));
    });
}

HookState CameraHook::install(const Identity& run) {
    follow_held_ = false;
    std::vector<std::uint8_t> room(room_end - room_begin), now(camera.original.size()), box(sizeof(Mailbox));
    if (!get(run, camera.at, now) || !get(run, room_begin, room) || !get(run, v01_002_001::mailbox, box)) return HookState::Unreadable;
    Mailbox m;
    std::memcpy(&m, box.data(), sizeof m);
    auto state = HookState::Adopted;
    if (!ours(camera, now, room)) {
        state = HookState::Installed;
        if (!same(now, camera.original)) return HookState::OtherCode;
        if (m.magic != mailbox_magic && !std::ranges::all_of(box, [](auto b) { return b == 0; })) return HookState::MailboxInUse;
        const auto rva = place_for(camera, room);
        if (!rva) return HookState::NoRoom;
        const auto code = code_for(camera, *rva);
        // Nothing runs any of this until the jump is in place, which comes last.
        m = {};
        m.magic = mailbox_magic;
        std::vector<std::uint8_t> check(sizeof m);
        std::memcpy(box.data(), &m, sizeof m);
        if (!replace(run, *rva, code) || !game_.write_data(run, run.base + v01_002_001::mailbox, std::as_bytes(std::span(box))) ||
            !get(run, v01_002_001::mailbox, check) || !same(check, box)) return HookState::WriteFailed;
        if (!replace(run, camera.at, jump_to(camera, *rva))) {
            replace(run, camera.at, camera.original);
            return HookState::WriteFailed;
        }
        std::ranges::copy(code, room.begin() + static_cast<std::ptrdiff_t>(*rva - room_begin));  // taken now
    } else if (m.magic != mailbox_magic) return HookState::MailboxInUse;

    // Without this one the mouse still aims, but the camera may turn back behind some vehicles.
    now.resize(follow.original.size());
    if (!get(run, follow.at, now)) return state;
    if (ours(follow, now, room)) follow_held_ = true;
    else if (same(now, follow.original)) {
        if (const auto rva = place_for(follow, room); rva && replace(run, *rva, code_for(follow, *rva))) {
            follow_held_ = replace(run, follow.at, jump_to(follow, *rva));
            if (!follow_held_) replace(run, follow.at, follow.original);
        }
    }
    return state;
}

// The added code stays where it is: the game may be in the middle of it. Nothing leads there any more.
bool CameraHook::remove(const Identity& run) {
    follow_held_ = false;
    std::vector<std::uint8_t> room(room_end - room_begin);
    if (!get(run, room_begin, room)) return false;
    bool ok = true;
    for (const auto* p : {&camera, &follow}) {
        std::vector<std::uint8_t> now(p->original.size());
        if (!get(run, p->at, now)) ok = false;
        else if (ours(*p, now, room)) ok = replace(run, p->at, p->original) && ok;
    }
    return ok;
}

void HookedGame::keep(Time now) {
    const auto id = game_.identity();
    if (id != run_) {
        run_ = id;
        state_ = HookState::None;
        tried_.reset();
        failed_ = 0;
    }
    if (!id || id->title != "PPSA38500" || id->version != "01.002.001" || !id->base || removed_) return;
    if (installed() || failed_ >= most_failures) return;
    if (tried_ && now >= *tried_ && now - *tried_ < try_every) return;
    tried_ = now;
    state_ = hook_.install(*id);
    if (state_ == HookState::WriteFailed) ++failed_;
}
std::optional<GameFacts> HookedGame::read(Time now) {
    keep(now);
    return adapter_.read(now);
}
bool HookedGame::uninstall() {
    const bool released = adapter_.release();
    removed_ = true;
    if (!run_ || !(installed() || failed_)) return true;
    state_ = HookState::None;
    if (game_.identity() != run_) return true;  // it ended, and the change with it
    return hook_.remove(*run_) && released;
}
}  // namespace kbm::gta6
