// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/snapshot.hpp"
#include <algorithm>

namespace kbm {
std::string_view capture_end_id(CaptureEnd end) {
    switch (end) {
        case CaptureEnd::None: return "none";
        case CaptureEnd::Captured: return "captured";
        case CaptureEnd::Cancelled: return "cancelled";
        case CaptureEnd::Controller: return "controller";
        case CaptureEnd::Unfocused: return "unfocused";
        case CaptureEnd::Timeout: return "timeout";
    }
    return "none";
}
namespace {
// For a snapshot or a frame: what became of a press that may no longer be listed. If some were
// cancelled since, it counts as cancelled, unless it is the one an action is held by.
template <class T> bool is_cancelled(const T& now, std::uint64_t all, std::uint64_t some, std::uint64_t number) {
    if (number <= all) return true;
    const auto& p = now.recent[number % recent_presses];
    if (p.number == number) return p.cancelled;
    if (number > some) return false;
    for (std::size_t a = 0; a < action_count; ++a) if (now.held[a] && now.last_press[a] == number) return false;
    return true;
}
// The press an action is held by, if it is newer than `after` and no longer listed; or 0.
template <class T> std::uint64_t unlisted_hold(const T& now, std::size_t a, std::uint64_t after) {
    const auto number = now.last_press[a];
    return now.held[a] && number > after && now.recent[number % recent_presses].number != number ? number : 0;
}
}  // namespace
bool Frame::cancelled(std::uint64_t press) const { return is_cancelled(*this, cancelled_all, cancelled_some, press); }
bool press_cancelled(const Snapshot& now, std::uint64_t number) {
    return is_cancelled(now, now.cancelled.all, now.cancelled.some, number);
}

Frame FrameReader::read(const Snapshot& now) {
    Frame f;
    f.context = now.context;
    f.device = now.device;
    f.held = now.held;
    f.move = now.move;
    f.steer = now.steer;
    f.lean = now.lean;
    f.flight = now.flight;
    f.radial = now.radial;
    f.cursor = now.cursor;
    if (now.revision < last_.revision) return f;
    const auto& c = now.cancelled;
    f.cancelled_all = c.all;
    f.cancelled_some = c.some;
    f.after = std::max(last_.press_number, c.all);
    f.latest = now.press_number;
    f.recent = now.recent;
    f.last_press = now.last_press;
    ActionCounts listed{}, gone{};
    for (const auto& p : now.recent)
        if (p.number > f.after) {
            listed[index(p.action)] += p.count;
            if (p.cancelled) gone[index(p.action)] += p.count;
        }
    for (std::size_t i = 0; i < action_count; ++i) {
        const auto made = now.presses[i] - (c.all > last_.press_number ? c.presses : last_.presses)[i];
        // More than the list holds: those are only trusted if none were cancelled meanwhile.
        f.presses[i] = (c.some > f.after ? listed[i] + (unlisted_hold(now, i, f.after) ? 1 : 0) : made) - gone[i];
        // The release belongs to a press this consumer knows about, so it is never cancelled.
        f.releases[i] = now.releases[i] - last_.releases[i];
        f.completions[i] = now.completions[i] - last_.completions[i];
    }
    for (std::size_t d = 0; d < max_devices; ++d) {
        const auto& m = now.moved[d];
        const auto& from = c.moved[d].at > last_.revision ? c.moved[d].until : last_.moved[d];
        f.look.yaw += m.aim.yaw - from.aim.yaw;
        f.look.pitch += m.aim.pitch - from.aim.pitch;
        f.direct.yaw += m.direct.yaw - from.direct.yaw;
        f.direct.pitch += m.direct.pitch - from.direct.pitch;
        f.direct_counts.x += m.direct_counts.x - from.direct_counts.x;
        f.direct_counts.y += m.direct_counts.y - from.direct_counts.y;
        f.motion.x += m.motion.x - from.motion.x;
        f.motion.y += m.motion.y - from.motion.y;
        f.game_motion.x += m.game_motion.x - from.game_motion.x;
        f.game_motion.y += m.game_motion.y - from.game_motion.y;
        f.wheel += m.wheel - from.wheel;
        const auto bit = std::uint32_t{1} << d;
        if (m.game_motion != from.game_motion) f.motion_by |= bit;
        if (m.aim != from.aim) f.look_by |= bit;
        if (m.direct != from.direct) f.direct_by |= bit;
        if (m.wheel != from.wheel) f.wheel_by |= bit;
        if (c.moved[d].at > last_.revision) f.movement_cancelled |= bit;
    }
    last_ = now;
    return f;
}

ActionSet PulsedButtons::update(const Frame& frame, const ActionSet& ignore, const std::array<Action, action_count>* needs, Time now, Time least,
                                const ActionSet* ready, std::span<const Opposite> opposite) {
    auto fresh = frame.presses;
    const auto add = [&](std::size_t a, std::uint64_t number, std::uint32_t count) {
        auto& q = waiting_[a];
        for (; count > 0 && q.count < max_backlog; --count) q.press[q.count++] = number;
    };
    for (std::size_t i = 0; i < action_count; ++i) {
        auto& q = waiting_[i];
        const auto end = std::remove_if(q.press.begin(), q.press.begin() + static_cast<std::ptrdiff_t>(q.count),
                                        [&](auto n) { return ignore[i] || frame.cancelled(n); });
        q.count = static_cast<std::size_t>(end - q.press.begin());
        if (ignore[i]) fresh[i] = 0;
    }
    const auto first = std::max(frame.after, frame.latest - std::min<std::uint64_t>(frame.latest, recent_presses)) + 1;
    for (auto n = first; n <= frame.latest; ++n) {
        const auto& p = frame.recent[n % recent_presses];
        if (p.number != n || p.cancelled) continue;
        const auto a = index(p.action);
        const auto count = std::min(p.count, fresh[a]);
        add(a, n, count);
        fresh[a] -= count;
    }
    for (std::size_t i = 0; i < action_count; ++i) {  // more than the list holds
        if (!fresh[i]) continue;
        const auto hold = unlisted_hold(frame, i, frame.after);
        add(i, frame.after + 1, fresh[i] - (hold ? 1 : 0));
        if (hold) add(i, hold, 1);
    }

    const auto before = down_;
    const auto settled = [&](std::size_t i) { return !changed_[i] || now - *changed_[i] >= least; };
    // Two taps one after the other are two presses. Both held at once is for the caller to settle.
    const auto wait_for_opposite = [&](std::size_t i) {
        for (const auto& pair : opposite) {
            const auto& against = pair.one[i] ? pair.other : pair.one;
            if (!pair.one[i] && !pair.other[i]) continue;
            for (std::size_t j = 0; j < action_count; ++j) {
                if (!against[j] || j == i) continue;
                const auto& q = waiting_[j];
                // Its key may be down again by now, for a later press.
                const auto over = [&](std::uint64_t press) { return !frame.held[j] || (press && press != frame.last_press[j]); };
                if (down_[j] && over(press_[j])) return true;
                if (q.count && q.press[0] < waiting_[i].press[0] && over(q.press[0])) return true;
            }
        }
        return false;
    };
    ActionSet done;
    const auto step = [&](std::size_t i, bool may) {
        auto& q = waiting_[i];
        done.set(i);
        const bool over = ignore[i] || cut_[i] || frame.cancelled(press_[i]);
        if (down_[i] ? !settled(i) && !over : q.count > 0 && !settled(i)) return;
        if (q.count == 0 || !may) {
            // A press that waits is a new one, so whatever was down before it has been let go.
            down_[i] = q.count == 0 && down_[i] && frame.held[i];
            if (before[i] && !down_[i]) changed_[i] = now;
            return;
        }
        if (!down_[i] && wait_for_opposite(i)) return;
        // A new press needs a visible rising edge: go up first if still down.
        down_[i] = !down_[i];
        changed_[i] = now;
        if (!down_[i]) return;
        press_[i] = q.press[0];
        std::shift_left(q.press.begin(), q.press.end(), 1);
        --q.count;
    };
    const auto need = [&](std::size_t i) { return needs ? index((*needs)[i]) : action_count; };
    for (std::size_t i = 0; i < action_count; ++i) if (need(i) >= action_count) step(i, true);
    // An opener may itself be opened: the radio, then its categories.
    for (std::size_t round = 0; needs && round < layer_count; ++round)
        for (std::size_t i = 0; i < action_count; ++i)
            if (!done[i] && done[need(i)]) step(i, before[need(i)] && down_[need(i)] && (ready ? (*ready)[need(i)] : settled(need(i))));
    cut_.reset();
    return down_;
}

void PulsedButtons::drop(Action a, Time now) {
    waiting_[index(a)] = {};
    end(a, now);
}
void PulsedButtons::end(Action a, Time now) {
    if (down_[index(a)]) changed_[index(a)] = now;
    down_.reset(index(a));
}

PressMark mark_presses(const Snapshot& now, Action action) { return {now.press_number, now.presses[index(action)]}; }
NewPresses presses_since(const Snapshot& now, Action action, const PressMark& last) {
    const auto& c = now.cancelled;
    const auto after = std::max(last.number, c.all);
    const auto made = now.presses[index(action)] - (c.all > last.number ? c.presses[index(action)] : last.presses);
    std::uint32_t listed = 0, gone = 0;
    NewPresses out;
    for (const auto& p : now.recent) {
        if (p.number <= after || p.action != action) continue;
        listed += p.count;
        if (p.cancelled) gone += p.count;
        else out.latest = std::max(out.latest, p.number);
    }
    const auto hold = unlisted_hold(now, index(action), after);
    out.count = (c.some > after ? listed + (hold ? 1 : 0) : made) - gone;
    if (out.count && !out.latest) out.latest = now.last_press[index(action)];
    return out;
}
}  // namespace kbm
