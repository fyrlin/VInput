// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/output.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace kbm {
bool may_drive(const Snapshot& s, const std::optional<GameState>& game, Time now) {
    return s.focused && s.device == Device::KeyboardMouse && !s.capture.waiting && is_fresh(game, now) &&
           game->context == s.context;  // unknown counts as different
}

std::uint8_t stick_byte(double value) {
    return static_cast<std::uint8_t>(std::clamp(std::lround(127.5 + 127.5 * value), 0L, 255L));
}

namespace {
Vec2 stick(const std::bitset<pad_output_count>& on, PadOutput up) {
    const auto i = index(up);  // up, down, left, right follow each other
    Vec2 v{static_cast<double>(on[i + 3]) - static_cast<double>(on[i + 2]),
           static_cast<double>(on[i]) - static_cast<double>(on[i + 1])};
    if (const auto length = std::hypot(v.x, v.y); length > 1) v = {v.x / length, v.y / length};
    return v;
}
PadState to_pad(const ActionSet& down, const PadLayout::Row& row, const Snapshot& s, bool let_go) {
    PadState out;
    for (std::size_t i = 0; i < action_count; ++i) {
        if (!down[i] || row[i].empty()) continue;
        const bool scaled = follows_pressure(static_cast<Action>(i));
        for (std::size_t o = 0; o < pad_output_count; ++o) {
            if (!row[i].set[o]) continue;
            const auto trigger = [&](double& target, double level) {
                target = std::max(target, scaled ? (let_go ? 0 : level) : 1);
            };
            if (o == index(PadOutput::L2)) trigger(out.l2, s.pressure.left);
            else if (o == index(PadOutput::R2)) trigger(out.r2, s.pressure.right);
            else out.buttons.set(o);
        }
    }
    out.buttons[index(PadOutput::L2)] = out.l2 > 0;
    out.buttons[index(PadOutput::R2)] = out.r2 > 0;
    out.left = stick(out.buttons, PadOutput::LeftStickUp);
    out.right = stick(out.buttons, PadOutput::RightStickUp);
    if (s.held[index(Action::Precise)])
        for (auto* v : {&out.left, &out.right}) *v = {v->x * s.analog.precise, v->y * s.analog.precise};
    for (auto i = index(PadOutput::LeftStickUp); i < pad_output_count; ++i) out.buttons.reset(i);
    // As on the sticks, opposite directions cancel out: no real directional pad can send both.
    for (const auto& [a, b] : {std::pair{PadOutput::Up, PadOutput::Down}, std::pair{PadOutput::Left, PadOutput::Right}})
        if (out.buttons[index(a)] && out.buttons[index(b)]) { out.buttons.reset(index(a)); out.buttons.reset(index(b)); }
    return out;
}
}  // namespace

// A controller button means something else in each layer, so an action of a layer must reach
// the game while that layer is open there.
PadDriver::Late PadDriver::layer_presses(const Frame& frame, const Snapshot& s, const PadLayout& layout, const PadLayout::Row& row) const {
    Late late;
    late.needs.fill(Action::Count);
    late.within.fill(Action::Count);
    // Opening a layer gives buttons another meaning, for example from shooting to the next
    // station. So a key from before it does not press them, and in a menu neither does a key
    // that belongs to what is behind the menu.
    for (std::size_t l = 0; l < layer_count; ++l) {
        const auto open = static_cast<Layer>(l);
        const auto it = s.layers[l] ? layout.layers.find({s.context, open}) : layout.layers.end();
        if (it == layout.layers.end()) continue;
        std::bitset<pad_output_count> used;
        for (std::size_t a = 0; a < action_count; ++a) if (!is_raw(static_cast<Action>(a))) used |= it->second[a].set;  // the buttons themselves mean nothing new
        const bool menu = open == Layer::Radio || open == Layer::RadioCategories || open == Layer::WeaponWheel;
        const auto opener = layer_opener(open);
        for (std::size_t a = 0; a < action_count; ++a) {
            const auto action = static_cast<Action>(a);
            if ((!frame.held[a] && !frame.presses[a] && !pulses_.waiting(action) && !pulses_.down(action)) || action_resumes(action, s.context) || opener == action) continue;
            const bool before = opener && frame.last_press[index(*opener)] > frame.last_press[a];
            if (it->second[a].empty() ? (row[a].set & used).any() && (menu || before) : before) {
                late.ignore.set(a);
                late.stale[a] = frame.held[a];
            }
        }
    }
    for (std::size_t a = 0; a < action_count; ++a) {
        const auto action = static_cast<Action>(a);
        const bool waits = frame.presses[a] || pulses_.waiting(action);
        if (late.ignore[a] || (!waits && !frame.held[a] && !pulses_.down(action))) continue;
        const bool everywhere = action_available(action, s.context);
        std::optional<Layer> layer;
        for (std::size_t l = 0; l < layer_count; ++l) {
            const auto open = static_cast<Layer>(l);
            if (s.layers[l] && (layout.in_layer(s.context, open, action) || (!everywhere && action_available(action, open)))) layer = open;
        }
        if (layer) {
            // Open here, but the game sees its button only with the next frame, or it is up
            // for a moment between two presses: wait. Not if the game opened it by itself.
            const auto opener = layer_opener(*layer);
            if (!opener || *opener == action || !s.held[index(*opener)] || row[index(*opener)].empty()) continue;
            const auto o = index(*opener);
            late.within[a] = *opener;
            if (waits) late.needs[a] = *opener;
            // Its key is down, but the game does not get it: held since before an interruption.
            if (stale_[o] || (!frame.presses[o] && !pulses_.waiting(*opener) && !pulses_.down(*opener))) {
                late.ignore.set(a);
                late.stale[a] = frame.held[a];
            }
            continue;
        }
        if (!waits) continue;
        if (everywhere) continue;
        // Closed again: "equip" would now be a shot. Sent only if its button does nothing else.
        for (std::size_t b = 0; b < action_count && !late.ignore[a]; ++b) {
            const auto other = static_cast<Action>(b);
            if ((row[a].set & row[b].set).none() || is_raw(other)) continue;
            bool here = action_available(other, s.context);
            for (std::size_t l = 0; l < layer_count; ++l) here = here || (s.layers[l] && action_available(other, static_cast<Layer>(l)));
            late.ignore[a] = here;
        }
    }
    return late;
}

// The mouse holds the stick: each movement in its order, so that the edge stops it at once and
// turning back counts at once.
void PadDriver::follow(const Snapshot& s, const Frame& frame, double counts) {
    auto first = steps_seen_ + 1;
    if (s.step_number >= first + recent_steps) {
        // More than the list holds. Where the edge or the key stopped the rest is not known, so
        // the stick starts from the centre.
        first = s.step_number - recent_steps + 1;
        motion_.position = {};
        motion_.moved_by = 0;
    }
    for (auto n = first; n <= s.step_number; ++n) {
        const auto& step = s.steps[n % recent_steps];
        const MouseCounts moved{step.x, step.y};
        // Whose movement is in it: also if in total it did not move, and nobody's from the centre.
        if (step.centred) motion_.moved_by = 0;
        else if (moved != MouseCounts{}) motion_.moved_by |= std::uint32_t{1} << step.device;
        if (step.centred) motion_.position = {};
        else motion_.position.update(moved, counts);
    }
    const auto centre = index(Action::MinigameRecentre);
    if (frame.held[centre] && !blocked_[centre]) motion_.position = {};
}
void PadDriver::add_motion(PadState& state, const Snapshot& s, const Frame& frame, const MinigameMotion& motion,
                           const PadLayout& layout, Time now) {
    // Keys go first: where they already push the stick, the mouse does not.
    const auto push = [&](PadLayout::Stick which, Vec2 v) {
        auto& target = which == PadLayout::Stick::Left ? state.left : state.right;
        if (target == Vec2{}) target = v;
    };
    if (s.context == Context::Map) {
        // While dragging the map follows the mouse, so the view goes the other way.
        const bool steers = layout.map_follows_mouse && !frame.held[index(Action::DragMap)];
        const auto v = motion_.map.update(steers ? frame.motion : frame.game_motion, s.analog.stick_counts, now);
        if (layout.map_stick) push(*layout.map_stick, steers ? v : Vec2{-v.x, -v.y});
        return;
    }
    if (s.context == Context::Menu) {
        if (layout.menu_stick) push(*layout.menu_stick, motion_.map.update(frame.motion, s.analog.stick_counts, now));
        return;
    }
    if (layout.camera && stick_camera_ && has_aim(s.context))
        push(layout.camera->stick, motion_.camera.update(frame.look, s.ads, s.stick_aim, now));
    if (s.context != Context::Minigame) return;
    const auto counts = s.analog.stick_counts / s.analog.stick_sensitivity;
    if (motion.mouse == MinigameMotion::Mouse::StickPosition) {
        follow(s, frame, counts);
        held_ = motion_.position.at();
        push(motion.mouse_stick, *held_);
    }
    if (motion.mouse == MinigameMotion::Mouse::StickSpeed) push(motion.mouse_stick, motion_.speed.update(frame.game_motion, counts, now));
    if (motion.wheel_turns) {
        if (const auto v = motion_.wheel.update(now, frame.wheel, motion.turn_faster)) push(*motion.wheel_turns, *v);
        else motion_.turned_by = 0;
    }
}

void PadDriver::camera_on_stick(bool on) {
    if (std::exchange(stick_camera_, on) != on) motion_.camera = {};
}
void PadDriver::context_changed(const Snapshot& s) {
    if (!last_ || last_->context_changes == s.context_changes) return;
    if (reader_) reader_->resync(s);
    steps_seen_ = s.step_number;
    read_from_ = s.context_changes;
}

void PadDriver::shape_raw(ActionSet& down, const PadLayout::Row& row, Time now) {
    ActionSet extended;  // held on although the key is up
    for (std::size_t a = 0; a < action_count; ++a) {
        const auto kind = raw_press(static_cast<Action>(a));
        if (kind == RawPress::No) continue;
        auto& raw = raw_[a];
        if (row[a].empty()) { raw = {}; continue; }
        const bool was = std::exchange(raw.before, down[a]), pressed = down[a] && !was;
        if (kind == RawPress::Hold) {
            if (pressed) raw.since = now;
            if (!down[a] && raw.since && now - *raw.since >= hold_lasts) raw.since.reset();
            extended[a] = !down[a] && raw.since;
            down[a] = down[a] || raw.since;
            continue;
        }
        if (pressed) raw.waiting = std::min(raw.waiting + 1, 2u);
        if (raw.since && now - *raw.since >= tap_lasts) raw.ended = now, raw.since.reset();
        if (!raw.since && raw.waiting && (!raw.ended || now - *raw.ended >= tap_rests)) raw.since = now, --raw.waiting;
        down[a] = raw.since.has_value();
    }
    // Both ways of the directional pad at once are none. A key that is down goes before a hold whose key is up.
    if (extended.none()) return;
    const auto wanted = down & ~extended;
    using enum PadOutput;
    for (const auto& [one, other] : {std::pair{Up, Down}, {Down, Up}, {Left, Right}, {Right, Left}})
        for (std::size_t a = 0; a < action_count; ++a) {
            if (!extended[a] || !row[a].has(one)) continue;
            for (std::size_t b = 0; b < action_count; ++b)
                if (wanted[b] && row[b].has(other)) { down.reset(a); raw_[a].since.reset(); break; }
        }
}
bool PadDriver::update(const Snapshot& s, const PadLayout& layout, const std::optional<GameState>& game, Time now) {
    held_.reset();
    interrupted_ = false;
    const bool in_place = std::exchange(read_from_, std::nullopt) == s.context_changes;  // the reader stands at the change
    const bool drive = may_drive(s, game, now);
    // Presses made while the game was unknown are dropped. A press that takes over from
    // the controller is not: Input reports it together with the change of device.
    const bool known = is_fresh(game, now) && game->context == s.context;
    const bool regained = known && !known_;
    known_ = known;
    // Input carries held keys over a change of context, but cannot see one minigame follow
    // another. The same key may press a different button there, so it needs a fresh press.
    const Last current{s.context, s.context_changes, game ? game->minigame.value_or("") : "", s.config_revision};
    const bool other_minigame = last_ && last_->context_changes == current.context_changes && last_->minigame != current.minigame;
    if (!drive || !clean_ || regained || other_minigame) {
        blocked_ = s.held;
        for (std::size_t a = 0; a < action_count; ++a)
            if (action_resumes(static_cast<Action>(a), s.context)) blocked_.reset(a);
    }
    if (s.weapon_out) blocked_.reset(index(Action::Aim));  // no key is held that could be pressed again
    if (!reader_) reader_.emplace(s);
    if (!drive) {
        reader_->resync(s);
        steps_seen_ = s.step_number;
        pulses_.reset();
        motion_ = {};
        last_.reset();
        row_.reset();
        stale_.reset();
        sent_since_.fill({});
        raw_.fill({});
        clean_ = sink_.send({}, now);
        interrupted_ = !clean_;
        return clean_;
    }

    interrupted_ = regained || other_minigame;
    if (!clean_ || regained || (last_ && *last_ != current)) {
        // One neutral frame separates the old meaning of each button from the new one.
        // Input has already decided which held keys survive the change.
        const bool at_change = in_place && clean_ && !regained;
        if (!at_change) {
            reader_->resync(s);
            steps_seen_ = s.step_number;
        }
        motion_ = {};
        blocked_ &= s.held;
        row_.reset();
        stale_.reset();
        sent_since_.fill({});
        raw_.fill({});
        clean_ = sink_.send({}, now);
        if (clean_) {
            // Standing at the change, the reader still has the press of everything held.
            pulses_.resume(at_change ? ActionSet{} : s.held & ~blocked_);
            last_ = current;
        } else {
            interrupted_ = true;
        }
        return clean_;
    }

    auto frame = reader_->read(s);
    // Back at the centre with nothing saved up: nothing of anyone is left.
    if (motion_.position.empty() && motion_.speed.empty() && motion_.map.empty() && motion_.camera.empty()) motion_.moved_by = 0;
    // Movements of several mice blend, so what is left of them ends if one of them goes.
    if (motion_.moved_by & frame.movement_cancelled) {
        motion_.position = {};
        motion_.speed = motion_.map = {};
        motion_.camera = {};
        motion_.moved_by = 0;
    }
    if (motion_.turned_by & frame.movement_cancelled) {
        motion_.wheel = {};
        motion_.zoom = motion_.scroll = {};
        motion_.turned_by = 0;
    }
    motion_.moved_by |= frame.motion_by | (layout.camera && stick_camera_ ? frame.look_by : 0);
    motion_.turned_by |= frame.wheel_by;
    ActionSet continuing;
    for (std::size_t a = 0; a < action_count; ++a) {
        if (!frame.held[a] || frame.presses[a]) blocked_.reset(a);
        continuing[a] = frame.held[a] && !frame.presses[a] && !blocked_[a];
    }
    if (!last_) pulses_.resume(continuing);
    last_ = current;
    const auto motion = layout.motion(s.context, current.minigame);
    // Someone lifting both triggers together works with the lower one.
    const bool let_go = motion.new_press_each_repetition && motion_.repress.step(std::min(s.pressure.left, s.pressure.right), now);
    const auto row = layout.row(s.context, current.minigame, s.layers);
    for (std::size_t a = 0; a < action_count; ++a) {
        // A press that only lasts longer for the game must not reach another button.
        if (row_ && (*row_)[a].set != row[a].set) pulses_.cut(static_cast<Action>(a));
        if (!frame.held[a] || frame.presses[a]) stale_.reset(a);
        else if (row_ && (*row_)[a].set != row[a].set && !action_resumes(static_cast<Action>(a), s.context)) stale_.set(a);
    }
    row_ = row;
    // Nor may it outlive the menu it was for: "equip" would become a shot.
    for (std::size_t a = 0; a < action_count; ++a) {
        const auto action = static_cast<Action>(a);
        bool here = action_available(action, s.context);
        for (std::size_t l = 0; l < layer_count; ++l) here = here || (s.layers[l] && action_available(action, static_cast<Layer>(l)));
        if (!here) pulses_.cut(action);
    }
    auto late = layer_presses(frame, s, layout, row);
    stale_ |= late.stale;
    // On the map the wheel pulls the triggers, and through a scope it holds the D-pad. A key that is held for it is an ordinary press.
    double zoom = 0;
    const auto in = index(Action::ZoomIn), out = index(Action::ZoomOut);
    const bool scope = row[in].has(PadOutput::Up) && row[out].has(PadOutput::Down);
    if (scope || (s.context == Context::Map && row[in].has(PadOutput::R2) && row[out].has(PadOutput::L2))) {
        std::int64_t notches = 0;
        for (const auto a : {in, out}) {
            if (frame.held[a] || pulses_.down(static_cast<Action>(a)) || pulses_.waiting(static_cast<Action>(a))) continue;
            notches += (a == in ? 1 : -1) * static_cast<std::int64_t>(std::min<std::uint64_t>(frame.presses[a], 100));
            late.ignore.set(a);
        }
        if (frame.held[in] || frame.held[out]) motion_.zoom = {};
        else zoom = motion_.zoom.update(notches, now);
        if (motion_.zoom.empty()) motion_.turned_by = 0;  // nothing of anyone is left
    } else motion_.zoom = {};
    // The phone in the hand, while everything else goes on as in play. Not while a held button means something else.
    double scroll = 0;
    LayerSet others = s.layers;
    others.reset(index(Layer::NoGun));
    if (layout.wheel_scrolls && s.context != Context::Map && s.context != Context::Menu && s.context != Context::Minigame && others.none()) {
        scroll = motion_.scroll.update(std::clamp<std::int64_t>(frame.wheel, -100, 100), now);
        if (motion_.scroll.empty()) motion_.turned_by = 0;
    } else motion_.scroll = {};
    const bool phone = (layout.wheel_steps || layout.wheel_scrolls) && s.context != Context::Map && s.context != Context::Menu && s.context != Context::Minigame && others.none();
    if (phone && layout.wheel_steps) {
        const auto turned = std::clamp<std::int64_t>(frame.wheel, -static_cast<std::int64_t>(PulsedButtons::max_backlog), PulsedButtons::max_backlog);
        // Not if the player has put the D-pad on the wheel: then that notch is a press already.
        const auto pressed = [&](Action a) { return frame.presses[index(a)] != 0; };
        if (turned && !pressed(Action::PadUp) && !pressed(Action::PadDown) && !pressed(Action::HoldUp) && !pressed(Action::HoldDown))
            frame.presses[index(turned > 0 ? Action::PadUp : Action::PadDown)] = static_cast<std::uint32_t>(std::abs(turned));
    }
    // Up would take the phone out again, and what was meant for the list must not go on elsewhere.
    const bool steps = phone && layout.wheel_steps, listed = std::exchange(stepping_, steps), open = std::exchange(phone_, phone);
    if (listed && !steps) for (const auto a : {Action::PadUp, Action::PadDown}) pulses_.drop(a, now);
    if (open && !phone) for (const auto a : {Action::PadUp, Action::PadDown, Action::HoldUp, Action::HoldDown}) {
        pulses_.drop(a, now);
        if (raw_press(a) != RawPress::No) raw_[index(a)] = {}, raw_[index(a)].before = frame.held[index(a)];
    }
    ActionSet ready;
    std::array<PulsedButtons::Opposite, 2> opposite;
    for (std::size_t a = 0; a < action_count; ++a) {
        ready[a] = sent_since_[a] && now - *sent_since_[a] >= layout.shortest_press;
        opposite[0].one[a] = row[a].has(PadOutput::Up);
        opposite[0].other[a] = row[a].has(PadOutput::Down);
        opposite[1].one[a] = row[a].has(PadOutput::Left);
        opposite[1].other[a] = row[a].has(PadOutput::Right);
    }
    if (std::exchange(raw_layers_, s.layers) != s.layers)  // the button means something else now: nothing goes on without its key
        for (std::size_t a = 0; a < action_count; ++a) if (raw_press(static_cast<Action>(a)) != RawPress::No) {
            pulses_.cut(static_cast<Action>(a));
            if (!frame.held[a]) raw_[a] = {};
        }
    auto down = pulses_.update(frame, late.ignore, &late.needs, now, layout.shortest_press, &ready, opposite) & ~stale_;
    shape_raw(down, row, now);
    auto state = to_pad(down, row, s, let_go);
    // What belongs to a layer is only in a frame together with the button that opens it. Another
    // layer may have ended that button, the other side of the directional pad may have cancelled
    // it, or it is up for a moment between two presses. Only in the last case, with its next
    // press on the way, do new presses of the layer go on waiting.
    const auto arrives = [&](std::size_t a) -> bool {
        for (const auto o : {PadOutput::Up, PadOutput::Down, PadOutput::Left, PadOutput::Right})
            if (row[a].has(o) && !state.buttons[index(o)]) return false;
        return down[a];
    };
    for (bool again = true; again;) {
        again = false;
        for (std::size_t a = 0; a < action_count; ++a) {
            const auto action = static_cast<Action>(a);
            const auto opener = index(late.within[a]);
            if (opener >= action_count || arrives(opener)) continue;
            const bool waits = pulses_.waiting(action);
            if (!down[a] && !waits) continue;
            again = again || down[a];
            down.reset(a);
            if (waits && !down[opener] && pulses_.waiting(late.within[a])) {
                pulses_.end(action, now);
                continue;
            }
            pulses_.drop(action, now);
            if (raw_press(action) != RawPress::No) raw_[a] = {};
            stale_[a] = frame.held[a];
        }
        if (again) state = to_pad(down, row, s, let_go);
    }
    for (std::size_t l = 0; l < layer_count; ++l)
        if (const auto opener = layer_opener(static_cast<Layer>(l))) {
            auto& since = sent_since_[index(*opener)];
            if (!arrives(index(*opener))) since.reset();
            else if (!since) since = now;
        }
    if (zoom != 0 && scope) {
        if (!state.buttons[index(PadOutput::Up)] && !state.buttons[index(PadOutput::Down)]) state.buttons.set(index(zoom > 0 ? PadOutput::Up : PadOutput::Down));
    } else if (zoom != 0 && state.l2 == 0 && state.r2 == 0) {
        (zoom > 0 ? state.r2 : state.l2) = std::abs(zoom);
        state.buttons.set(index(zoom > 0 ? PadOutput::R2 : PadOutput::L2));
    }
    if (scroll != 0)
        if (auto& stick = *layout.wheel_scrolls == PadLayout::Stick::Left ? state.left : state.right; stick == Vec2{}) stick.y = scroll;
    add_motion(state, s, frame, motion, layout, now);
    steps_seen_ = s.step_number;
    if (s.radial.open && layout.radial_stick)
        (*layout.radial_stick == PadLayout::Stick::Left ? state.left : state.right) = s.radial.direction;
    auto layers = s.layers;
    layers.reset(index(Layer::Aim));  // the others give the triggers another meaning
    // The keys themselves, as a short press is made longer for the game.
    const auto holds = [&](PadOutput o) {
        for (std::size_t a = 0; a < action_count; ++a) if (frame.held[a] && row[a].has(o)) return true;
        return false;
    };
    slow_down(state, slow_ && s.context == Context::Gameplay && layers.none() && !s.radial.open && !frame.movement_cancelled, holds(PadOutput::L2), holds(PadOutput::R2), now);
    clean_ = sink_.send(state, now);
    if (!clean_) {
        held_.reset();  // it was not shown to the game
        interrupted_ = true;
    }
    return clean_;
}

void PadDriver::slow_down(PadState& state, bool on, bool left, bool right, Time now) {
    auto& m = motion_;
    const auto passed = m.triggers_at ? std::clamp(now - *m.triggers_at, Time{0}, pad_silence) : Time{0};
    m.triggers_at = now;
    // First what has passed until now, then what is held now.
    if (!on || (m.one_trigger && now - *m.one_trigger >= triggers_together)) m.both_triggers = false;
    if (left == right) m.one_trigger.reset();
    else if (!m.one_trigger) m.one_trigger = now;
    if (!on || !left || !right) m.together_since.reset();
    else if (!m.together_since) m.together_since = now;
    else if (now - *m.together_since >= triggers_held) m.both_triggers = true;
    if (m.both_triggers) {
        const auto part = [&](Time whole) { return std::chrono::duration<double>(passed) / std::chrono::duration<double>(whole); };
        const auto toward = [&](double level, double wanted) {
            const auto next = wanted > level ? std::min(wanted, level + part(trigger_rises)) : std::max(wanted, level - part(trigger_falls));
            return next < 1. / 512 ? 0 : next;  // less than the controller can say
        };
        state.l2 = toward(m.l2, state.l2);
        state.r2 = toward(m.r2, state.r2);
        state.buttons[index(PadOutput::L2)] = state.l2 > 0;
        state.buttons[index(PadOutput::R2)] = state.r2 > 0;
        if (!left && !right && state.l2 == 0 && state.r2 == 0) m.both_triggers = false;
    }
    m.l2 = state.l2;
    m.r2 = state.r2;
}

bool PadDriver::stop(Time now) {
    held_.reset();
    reader_.reset();
    pulses_.reset();
    motion_ = {};
    last_.reset();
    row_.reset();
    sent_since_.fill({});
        raw_.fill({});
    known_ = false;  // so that the next update() blocks what is held
    return clean_ = sink_.send({}, now);
}

bool AimDriver::stop() {
    reader_.reset();
    filter_.reset();
    active_ = false;
    last_.reset();
    failures_ = 0;
    return released_ = sink_.release();
}
bool AimDriver::update(const Snapshot& s, const std::optional<GameState>& game, Time now, bool wanted) {
    if (!reader_) reader_.emplace(s);
    const auto frame = reader_->read(s);
    if (last_ && now - *last_ > pad_silence) active_ = false;  // the player has not seen what moved since
    last_ = now;
    if (sink_.status() != AimStatus::Available) failures_ = 0;  // when it is back, it may try again
    if (!wanted || !may_drive(s, game, now) || !has_aim(s.context)) {
        active_ = false;
        filter_.reset();
        if (!released_) released_ = sink_.release();
        return released_;
    }
    released_ = false;
    if (filter_.empty()) turned_by_ = 0;
    if (!active_ || (turned_by_ & frame.movement_cancelled)) {  // its mouse is gone, or the focus
        filter_.reset();
        turned_by_ = 0;
    }
    if (s.native_aim.smoothing_ms > 0) turned_by_ |= frame.direct_by;
    // Movement from before an epoch is not made up for, so it must not wait in the filter either.
    const auto look = filter_.update(active_ ? frame.direct : Angles{}, active_ ? frame.direct_counts : MouseCounts{}, now, s.native_aim);
    if (active_) {
        total_ = {total_.yaw + look.yaw, total_.pitch + look.pitch};
    } else {
        total_ = {};
        ++epoch_;
    }
    const bool counted = active_;
    active_ = sink_.publish(total_, epoch_);
    if (counted && active_) sent_ = {sent_.x + frame.direct_counts.x, sent_.y + frame.direct_counts.y};
    failures_ = active_ ? 0 : std::min(failures_ + 1, most_failures);
    return active_;
}

void GameLink::ask(Time now) {
    if (auto next = source_.poll(now)) game_ = std::move(next);
    if (game_ && game_->context) {
        const auto motion = layout_.motion(*game_->context, game_->minigame.value_or(""));
        if (motion.split_triggers) game_->facts.split_triggers = true;
        if (motion.mouse != MinigameMotion::Mouse::Nothing) {
            const auto row = layout_.row(*game_->context, game_->minigame.value_or(""));
            game_->facts.triggers = std::any_of(row.begin(), row.end(), [](const auto& b) { return b.has(PadOutput::L2) || b.has(PadOutput::R2); });
        }
    }
    apply_game_state(input_, game_, now);
}
void GameLink::refresh(Time now) {
    ask(now);
    if (!is_fresh(game_, now) || !game_->context) pad_.game_lost();
    pad_.context_changed(input_.snapshot(now));
}
// Each movement goes one way only. Wheels are pointed at with the stick, whatever turns the camera.
bool GameLink::mouse_aims(const Snapshot& s, Time now) const {
    const bool wheel = s.radial.open || s.layers[index(Layer::WeaponWheel)] || s.layers[index(Layer::Radio)] || s.layers[index(Layer::RadioCategories)];
    return has_aim(s.context) && may_drive(s, game_, now) && !wheel;
}
AimRoute GameLink::route(const Snapshot& s, Time now) const {
    if (!has_aim(s.context) || !may_drive(s, game_, now)) return AimRoute::None;
    if (mouse_aims(s, now)) {
        if (aim_ && s.aim_choice.backend != AimBackend::Stick && aim_->status() == AimStatus::Available) return AimRoute::Native;
        // Who asks for native aiming must not get the stick without knowing. Auto may fall back.
        if (s.aim_choice.backend == AimBackend::Native) return AimRoute::None;
    }
    return layout_.camera ? AimRoute::Stick : AimRoute::None;
}
std::vector<PromptView> GameLink::update(Time now) {
    ask(now);
    const auto view = input_.view(now);
    route_ = route(view.snapshot, now);
    pad_.camera_on_stick(route_ == AimRoute::Stick || !mouse_aims(view.snapshot, now));
    pad_.update(view.snapshot, layout_, game_, now);
    if (pad_.interrupted()) input_.interrupt(now);
    if (aim_) aim_->update(view.snapshot, game_, now, route_ == AimRoute::Native);
    if (measured_) measured_->update(view.snapshot, game_, now, mouse_aims(view.snapshot, now));
    return prompts_.update(view, layout_, game_, now);
}
bool GameLink::stop(Time now) {
    const bool let_go = pad_.stop(now);
    const bool given_back = !aim_ || aim_->stop();
    game_.reset();
    route_ = AimRoute::None;
    return let_go && given_back;
}
}  // namespace kbm
