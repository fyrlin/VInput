// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/input.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <tuple>
#include <utility>

namespace kbm {
namespace {
constexpr std::int64_t max_event_counts = 1'000'000;  // far beyond any real report
constexpr double max_event_notches = 100;
constexpr double reference_height = 1080;
constexpr double radial_select = 0.35;  // deflection that starts selecting a slot

KeySet mouse_buttons() {
    KeySet out;
    for (std::size_t i = 0; i < key_count; ++i) out[i] = is_mouse_button(static_cast<Key>(i));
    return out;
}
}  // namespace

Input::Input(Config config) : active_(std::make_shared<const Active>(has_errors(validate(config)) ? default_config() : std::move(config))) {
    use_settings();
    prompts_.reserve(max_prompts);
}

void Input::begin(Time t) {
    ++state_.revision;
    // Everything timed that ended before this event happens first, at its own time. So nothing
    // depends on how often someone takes a snapshot.
    run_timers(std::max(state_.time, t));
    if (state_.capture.waiting && capture_deadline_ && state_.time >= *capture_deadline_)
        finish_capture(std::nullopt, CaptureEnd::Timeout);
}
void Input::run_timers(Time until) {
    const std::chrono::milliseconds hold(active_->config.gestures.hold_ms);
    for (;;) {
        auto next = until;
        auto key = Key::Count;  // whose hold begins
        const Pulse* ending = nullptr;
        bool expired = false;
        if (state_.device == Device::KeyboardMouse)
            for (std::size_t k = 0; k < key_count; ++k) {
                const auto& g = grips_[k];
                if (!g.live || g.holding || g.pressed + hold > next) continue;
                next = g.pressed + hold;
                key = static_cast<Key>(k);
            }
        for (const auto& p : pulses_)
            if (p.end <= next) { next = p.end; ending = &p; key = Key::Count; }
        // A menu the player asked for, but the game says is closed, is given up after a moment.
        for (const auto& [layer, opener, open] : {std::tuple{Layer::Radio, Action::RadioMenu, facts_.radio_open},
                                                  std::tuple{Layer::WeaponWheel, Action::Inventory, facts_.wheel_open}}) {
            if (open != false || !state_.layers[index(layer)] || opened_by_game_[index(layer)]) continue;
            if (const auto end = state_.pressed_at[index(opener)] + fact_delay; end <= next) { next = end; ending = nullptr; key = Key::Count; expired = true; }
        }
        std::optional<Time> step;
        DeviceSlot stepping = 0;
        for (std::size_t d = 0; state_.context == Context::Phone && d < max_devices; ++d)
            if (const auto due = phone_[d].due(active_->config.mouse.cursor_speed); due && (!step || *due < *step)) {
                step = due;
                stepping = static_cast<DeviceSlot>(d);
            }
        if (facts_.gun_in_hand && *facts_.gun_in_hand != drawn_ && drawn_at_)
            if (const auto end = *drawn_at_ + fact_delay; end <= next) { next = end; ending = nullptr; key = Key::Count; expired = true; }
        const bool phone = step && *step <= next && listening();
        if (phone) next = *step;
        state_.time = std::max(state_.time, next);
        advance_prompts();
        if (phone) { step_phone({}, stepping); continue; }
        if (ending) {
            const auto action = ending->action;
            pulses_.erase(pulses_.begin() + (ending - pulses_.data()));
            refresh(index(action));
        } else if (key != Key::Count) {
            auto& g = grips_[index(key)];
            g.holding = true;
            for (const auto& j : g.all())
                if (j.binding.trigger == Trigger::Hold) drive(j.action, key, true, g.source(j));
        } else if (!expired) {
            return;
        }
        settle();
    }
}

void Input::advance_prompts() {
    for (auto& p : prompts_)
        if (p.engaged && !p.done && state_.time - p.start >= p.hold) complete(p);
}
void Input::complete(ActivePrompt& p) {
    p.done = true;
    ++state_.completions[index(p.action)];
}

bool Input::listening() const {
    return state_.focused && state_.device == Device::KeyboardMouse && !state_.capture.waiting;
}

// The frontmost open scope that uses the key decides. Within it, combinations whose other key
// is down come before the plain key.
Input::Grip Input::find(Key key) const {
    Grip g;
    if (!listening() || swallowed_[index(key)]) return g;
    const auto look = [&](Scope scope) {
        const auto& all = active_->keys.at(scope, key);
        bool used = false;
        for (const bool combined : {true, false}) {
            for (const auto& e : all) {
                const auto with = e.binding.with;
                if (combined != (with != Key::Count)) continue;
                if (combined && (!physical_[index(with)] || swallowed_[index(with)])) continue;
                used = true;
                // Nobody shoots or picks up with the weapon wheel open, whichever key it is.
                if (state_.layers[index(Layer::WeaponWheel)] && ended_by_wheel(e.action)) continue;
                if (g.count < max_actions_per_key) g.jobs[g.count++] = {e.action, e.binding, combined ? holders_[index(with)] : 0};
            }
            if (used) break;
        }
        g.live = g.count > 0;
        g.scope = scope;
        return used;
    };
    for (std::size_t l = layer_count; l-- > 0;)
        if (state_.layers[l] && look(static_cast<Layer>(l))) return g;
    look(state_.context);
    return g;
}

void Input::drive(Action action, Key key, bool on, Source by) {
    driving_[index(action)][index(key)] = on;
    refresh(index(action), by);
}
void Input::refresh(std::size_t a, Source by) {
    const bool now = driving_[a].any() || state_.toggled[a] || (a == index(Action::Aim) && state_.weapon_out) ||
                     std::any_of(pulses_.begin(), pulses_.end(), [&](const auto& p) { return index(p.action) == a; });
    if (now == state_.held[a]) return;
    state_.held[a] = now;
    if (now) return press(a, by);
    ++state_.releases[a];
    released(a);
    for (auto& p : prompts_)
        if (index(p.action) == a) p.engaged = p.done = false;
}
void Input::released(std::size_t a) {
    state_.released_at[a] = state_.time;
    const auto number = state_.last_press[a];
    if (auto& p = state_.recent[number % recent_presses]; number && p.number == number) p.released = state_.time;
}
void Input::pulse(Action action, Source by, Scope scope, Time length) {
    // A second short press while the first still acts is a press of its own.
    if (std::erase_if(pulses_, [&](const auto& p) { return p.action == action; })) refresh(index(action));
    pulses_.push_back({action, state_.time + length, by, scope});
    refresh(index(action), by);
}
void Input::toggle(Action action, Source by, Scope scope) {
    state_.toggled.flip(index(action));
    toggled_in_[index(action)] = scope;
    toggled_by_[index(action)] = by;
    refresh(index(action), by);
}
void Input::untoggle(std::size_t action) {
    state_.toggled.reset(action);
    refresh(action);
}

void Input::press_key(Key key, Devices by) {
    auto g = find(key);
    if (!g.live) return;
    g.by = by;
    g.pressed = state_.time;
    // With a mouse button down, the talk key does its own job but opens no layer: in a taxi,
    // RMB shows the driver's options and E then skips the ride.
    if ((physical_ & mouse_buttons()).any())
        for (const auto& j : g.all())
            if (j.action == Action::Talk && !is_mouse_button(key)) refused_.set(index(Layer::Talk));
    const bool timed = std::any_of(g.jobs.begin(), g.jobs.begin() + static_cast<std::ptrdiff_t>(g.count),
                                   [](const auto& j) { return j.binding.trigger == Trigger::Hold; });
    g.holding = !timed;  // nothing will begin later
    grips_[index(key)] = g;
    for (const auto& j : g.all()) {
        if (j.binding.trigger == Trigger::Press) drive(j.action, key, true, g.source(j));
        else if (j.binding.trigger == Trigger::Toggle) toggle(j.action, g.source(j), g.scope);
    }
}
// `by`: whoever let go last. What a short press starts is theirs.
void Input::release_key(Key key, Devices by) {
    auto g = std::exchange(grips_[index(key)], {});
    if (!g.live) return;
    g.by = by;
    const bool quick = state_.time - g.pressed < std::chrono::milliseconds(active_->config.gestures.hold_ms);
    for (const auto& e : g.all()) {
        const auto t = e.binding.trigger;
        if ((t == Trigger::Short && quick) || (t == Trigger::Click && !g.dragging)) pulse(e.action, g.source(e), g.scope, std::chrono::milliseconds(active_->config.gestures.pulse_ms));
        else if (t != Trigger::Toggle) drive(e.action, key, false);
    }
}
void Input::drop_grip(Key key) {
    const auto g = std::exchange(grips_[index(key)], {});
    if (g.live) for (const auto& j : g.all()) drive(j.action, key, false);
}
// A key already down after a change: only actions that resume by themselves go on, and those
// this very key was already performing.
void Input::resume_key(Key key, const std::array<KeySet, n>* carried) {
    if (!physical_[index(key)]) return;
    auto g = find(key);
    g.remove_if([&](const Job& j) {
        return j.binding.trigger != Trigger::Press ||
               !(action_resumes(j.action, state_.context) || (carried && (*carried)[index(j.action)][index(key)]));
    });
    if (!g.live) return;
    g.by = holders_[index(key)];
    g.pressed = state_.time;
    g.holding = true;
    grips_[index(key)] = g;
    for (const auto& j : g.all()) driving_[index(j.action)].set(index(key));
}

// Returns whether a layer opened or closed.
bool Input::update_layers() {
    LayerSet open;
    const auto set = [&](Layer l, bool on) { open[index(l)] = on && (layer_contexts(l) & in(state_.context)) && listening(); };
    const auto held = [&](Action a) { return state_.held[index(a)]; };
    // The game's word counts, except that it may not have opened yet what was just asked for.
    const auto menu = [&](Layer l, Action opener, const std::optional<bool>& fact) {
        const bool wanted = held(opener) && !refused_[index(l)];
        if (!fact) return wanted;
        if (*fact) return true;
        if (!wanted) return false;
        if (state_.time - state_.pressed_at[index(opener)] < fact_delay && !opened_by_game_[index(l)]) return true;
        if (state_.toggled[index(opener)]) untoggle(index(opener));  // the next press opens it again
        return false;
    };
    if (!held(Action::Talk)) refused_.reset(index(Layer::Talk));
    // On foot and aiming, that button changes the shoulder. The radio would end the aiming.
    if (!held(Action::RadioMenu)) refused_.reset(index(Layer::Radio));
    else if (state_.context == Context::Gameplay && state_.ads && !state_.layers[index(Layer::Radio)]) refused_.set(index(Layer::Radio));
    set(Layer::WeaponWheel, menu(Layer::WeaponWheel, Action::Inventory, facts_.wheel_open));
    set(Layer::Radio, menu(Layer::Radio, Action::RadioMenu, facts_.radio_open));
    set(Layer::RadioCategories, open[index(Layer::Radio)] && held(Action::RadioCategory));
    set(Layer::Talk, held(Action::Talk) && !refused_[index(Layer::Talk)]);
    set(Layer::Aim, state_.ads && !open[index(Layer::WeaponWheel)]);
    set(Layer::NoGun, facts_.gun_in_hand == false);
    opened_by_game_[index(Layer::WeaponWheel)] = open[index(Layer::WeaponWheel)] && (facts_.wheel_open == true || opened_by_game_[index(Layer::WeaponWheel)]);
    opened_by_game_[index(Layer::Radio)] = open[index(Layer::Radio)] && (facts_.radio_open == true || opened_by_game_[index(Layer::Radio)]);

    const auto opened = open & ~state_.layers, closed = state_.layers & ~open;
    if (opened.none() && closed.none()) return false;
    state_.layers = open;
    for (std::size_t k = 0; k < key_count; ++k) {
        const auto key = static_cast<Key>(k);
        auto& g = grips_[k];
        if (g.live && g.scope.is_layer() && closed[index(g.scope.layer())]) {
            drop_grip(key);
            resume_key(key, nullptr);
            if (g.live) for (const auto& j : g.all()) refresh(index(j.action), g.source(j));
        }
    }
    // Neither what the layer toggled nor its last short press goes on without it.
    if (std::erase_if(pulses_, [&](const auto& p) { return p.scope.is_layer() && closed[index(p.scope.layer())]; }))
        for (std::size_t a = 0; a < n; ++a) refresh(a);
    for (std::size_t a = 0; a < n; ++a)
        if (state_.toggled[a] && toggled_in_[a].is_layer() && closed[index(toggled_in_[a].layer())]) untoggle(a);
    // No shooting, aiming or picking up with the wheel open. Those keys need a fresh press.
    if (opened[index(Layer::WeaponWheel)])
        for (std::size_t a = 0; a < n; ++a) {
            const auto action = static_cast<Action>(a);
            if (!ended_by_wheel(action)) continue;
            // A key may have a second job, such as opening the wheel.
            for (auto& g : grips_) g.remove_if([&](const Job& j) { return j.action == action; });
            driving_[index(action)].reset();
            std::erase_if(pulses_, [&](const auto& p) { return p.action == action; });
            untoggle(a);
            // Nor what was pressed just before, and not sent yet.
            cancel_presses(a);
        }
    // A button already down when the radio opens starts working there: RMB for the categories.
    if (opened[index(Layer::Radio)])
        for (std::size_t k = index(Key::MouseLeft); k <= index(Key::Mouse5); ++k) {
            const auto key = static_cast<Key>(k);
            if (!physical_[k] || driving_[index(Action::RadioMenu)][k]) continue;
            // Only if pressing it now would do that: not behind the weapon wheel, nor half a combination.
            const auto now = find(key);
            if (now.scope != Scope(Layer::Radio) || std::none_of(now.jobs.begin(), now.jobs.begin() + static_cast<std::ptrdiff_t>(now.count), [](const auto& e) {
                    return e.action == Action::RadioCategory && e.binding.trigger == Trigger::Press; })) continue;
            const auto before = grips_[k];
            drop_grip(key);
            if (before.live)
                for (const auto& j : before.all()) if (const auto a = index(j.action); !state_.held[a]) cancel_presses(a);
            press_key(key, holders_[k]);
        }
    return true;
}
// Drawing and holstering are one key, so without the game's word we count.
void Input::draw_weapon(Source by) {
    drawn_ = !drawn_;
    drawn_by_ = by;
    drawn_at_ = state_.time;
}
void Input::update_weapon() {
    if (const auto fact = facts_.gun_in_hand) {
        if (*fact == drawn_) drawn_at_.reset();  // confirmed: from now on its word counts at once
        else if (!drawn_at_ || state_.time - *drawn_at_ >= fact_delay) forget_weapon();
    } else if (drawn_ && drawn_by_ == by_game) {
        drawn_ = false;  // only the game said so, and it no longer does
    }
    const bool out = drawn_ && (in(state_.context) & ctx::Draw) && listening() && !state_.layers[index(Layer::WeaponWheel)];
    if (out == state_.weapon_out) return;
    state_.weapon_out = out;
    refresh(index(Action::Aim), drawn_by_);
}
void Input::settle() {
    const auto held = [&](Action a) { return state_.held[index(a)]; };
    // Each round opens or closes a layer that the previous one made possible.
    for (std::size_t i = 0; i <= 2 * layer_count; ++i) {
        update_weapon();
        state_.ads = has_aim(state_.context) && state_.game_ads.value_or(held(Action::Aim));
        if (!update_layers()) break;
    }
    step_pressure({});
    const auto axis = [&](Action positive, Action negative) {
        return static_cast<double>(held(positive)) - static_cast<double>(held(negative));
    };
    state_.move = {axis(Action::MoveRight, Action::MoveLeft), axis(Action::MoveForward, Action::MoveBack)};
    if (const auto length = std::hypot(state_.move.x, state_.move.y); length > 1)
        state_.move = {state_.move.x / length, state_.move.y / length};
    state_.steer = axis(Action::SteerRight, Action::SteerLeft);
    state_.lean = axis(Action::LeanForward, Action::LeanBack);
    state_.flight = {axis(Action::ThrottleUp, Action::ThrottleDown), axis(Action::YawRight, Action::YawLeft),
                     axis(Action::RollRight, Action::RollLeft), axis(Action::PitchUp, Action::PitchDown)};
    if (held(Action::Precise)) {
        const auto slow = active_->config.analog.precise;
        state_.move = {state_.move.x * slow, state_.move.y * slow};
        state_.steer *= slow;
    }
    state_.cursor.visible = state_.focused && state_.device == Device::KeyboardMouse && has_cursor(state_.context);
}

// Runs a change of context, device, focus or bindings. Gestures, toggles and layers end and
// fire nothing. Of the keys held across it, only actions that resume go on, and the ones the
// same key keeps performing (firing while entering a car).
template <class Change> void Input::transition(Change change, bool carry) {
    const auto before = driving_;
    grips_.fill({});
    for (auto& keys : driving_) keys.reset();
    pulses_.clear();
    state_.toggled.reset();
    state_.layers.reset();
    refused_.reset();
    opened_by_game_.reset();
    clear_phone();
    if (state_.radial.open) centre_radial();  // it stays open, but starts afresh
    meter_ = {};
    change();
    for (std::size_t k = 0; k < key_count; ++k) resume_key(static_cast<Key>(k), carry ? &before : nullptr);
    for (std::size_t a = 0; a < n; ++a) refresh(a, holder(a).value_or(Source{}));
    settle();
}

std::optional<Input::Source> Input::holder(std::size_t a) const {
    if (driving_[a].any())
        for (std::size_t k = 0; k < key_count; ++k)
            if (driving_[a][k])
                for (const auto& j : grips_[k].all()) if (index(j.action) == a) return grips_[k].source(j);
    if (state_.toggled[a]) return toggled_by_[a];
    if (a == index(Action::Aim) && state_.weapon_out) return drawn_by_;
    for (const auto& p : pulses_) if (index(p.action) == a) return p.by;
    return {};
}

void Input::cancel_presses(std::size_t a) {
    for (auto& p : state_.recent) if (p.number && index(p.action) == a) p.cancelled = true;
    state_.cancelled.some = state_.press_number;
}
void Input::cancel_unread() {
    state_.cancelled.all = state_.press_number;
    state_.cancelled.presses = state_.presses;
    for (std::size_t d = 0; d < max_devices; ++d) cancel_movement(d);
}
void Input::cancel_movement(std::size_t d) {
    state_.cancelled.moved[d] = {state_.revision, state_.moved[d]};
    for (auto& s : state_.steps) if (s.device == d) s.x = s.y = 0;
}
void Input::add_step(MouseCounts moved, DeviceSlot from) {
    if (state_.context != Context::Minigame) return;
    state_.steps[++state_.step_number % recent_steps] = {static_cast<std::int32_t>(moved.x), static_cast<std::int32_t>(moved.y), from, state_.held[index(Action::MinigameRecentre)]};
}

void Input::centre_radial() {
    state_.radial.direction = {};
    state_.radial.selected = -1;
    pointed_ = 0;
}

void Input::press(std::size_t a, Source by, std::uint32_t count) {
    const auto number = ++state_.press_number;
    if (const auto& old = state_.recent[number % recent_presses]; old.number && !old.cancelled) {
        const auto& from = press_by_[number % recent_presses];
        for (std::size_t d = 0; d < max_devices; ++d) if (((from.by | from.with) >> d) & 1) forgotten_[d] = old.number;
    }
    state_.recent[number % recent_presses] = {number, static_cast<Action>(a), false, count, state_.time, {}};
    press_by_[number % recent_presses] = by;
    state_.last_press[a] = number;
    if (a == index(Action::Pressure)) meter_by_ = by;
    if (a == index(Action::MinigameRecentre) && state_.context == Context::Minigame) state_.steps[++state_.step_number % recent_steps] = {0, 0, 0, true};
    if (a == index(Action::DrawWeapon) && count % 2) draw_weapon(by);
    state_.presses[a] += count;
    state_.pressed_at[a] = state_.time;
    for (auto& p : prompts_) {
        if (index(p.action) != a || !p.enabled) continue;
        p.engaged = true;
        p.done = false;
        p.start = state_.time;
        if (p.hold > Time{0}) continue;
        p.done = true;
        state_.completions[a] += count;
    }
}

bool Input::cooling_down() const {
    return last_switch_ && state_.time - *last_switch_ < std::chrono::milliseconds(active_->config.device.cooldown_ms);
}
void Input::use(Device device) {
    // The controller cancels a capture even if it was already the active device. One
    // transition for both, or a held key would be pressed and released in between.
    const bool cancel = device == Device::Controller && state_.capture.waiting;
    if (state_.device == device && !cancel) return;
    const bool switched = state_.device != device;
    transition([&] {
        state_.device = device;
        forget_weapon();
        if (!cancel) return;
        state_.capture.waiting = false;
        state_.capture.end = CaptureEnd::Controller;
    });
    if (cancel) drop_partial_input();
    if (device == Device::Controller) {
        cancel_unread();
        wheel_fraction_.fill(0);
    }
    if (!switched) return;
    last_switch_ = state_.time;
    pending_.fill({});
}

void Input::key(Key key, bool down, Time t, DeviceSlot from) {
    if (index(key) >= key_count || is_wheel(key) || from >= max_devices) return;
    const std::scoped_lock lock(mutex_);
    begin(t);
    const auto k = index(key);
    const Devices bit = Devices{1} << from;
    if (!state_.focused || ((holders_[k] & bit) != 0) == down) return;
    if (!down) {
        holders_[k] &= ~bit;
        physical_[k] = holders_[k] != 0;
        if (!physical_[k]) swallowed_[k] = false;
        auto& g = grips_[k];
        if (!g.live || !(g.by & bit)) return;
        g.by &= ~bit;
        if (!g.by) release_key(key, bit);
        return settle();
    }
    // Switch first: keys already held go stale, but this fresh press counts.
    use(Device::KeyboardMouse);
    holders_[k] |= bit;
    physical_[k] = true;
    swallowed_[k] = false;
    if (state_.capture.waiting) return finish_capture(key);
    if (key == Key::MouseLeft && pointer_shown_ && state_.context == Context::Menu && !grips_[k].live) {
        swallowed_[k] = true;
        return settle();
    }
    // Held on another device as well: they hold it together. If it does nothing there any
    // more, this is a fresh press.
    if (grips_[k].live) grips_[k].by |= bit;
    else press_key(key, bit);
    settle();
}

void Input::mouse(MouseCounts delta, Time t, DeviceSlot from) {
    delta.x = std::clamp(delta.x, -max_event_counts, max_event_counts);
    delta.y = std::clamp(delta.y, -max_event_counts, max_event_counts);
    if (delta == MouseCounts{} || from >= max_devices) return;
    const std::scoped_lock lock(mutex_);
    begin(t);
    if (!state_.focused) return;
    if (state_.device == Device::Controller) {
        if (cooling_down()) return;
        const auto& d = active_->config.device;
        auto& pending = pending_[from];
        if (!pending || state_.time - pending->since > std::chrono::milliseconds(d.mouse_window_ms)) pending = Takeover{{}, state_.time};
        auto& waiting = pending->moved;
        waiting.x += delta.x;
        waiting.y += delta.y;
        // Net displacement, so sensor jitter around one spot never adds up.
        if (std::hypot(static_cast<double>(waiting.x), static_cast<double>(waiting.y)) < d.mouse_threshold_counts) return;
        delta = waiting;  // deliver the motion that proved the intent
        use(Device::KeyboardMouse);
    }
    route_motion(delta, from);
}

void Input::route_motion(MouseCounts delta, DeviceSlot from) {
    const auto& m = active_->config.mouse;
    const auto x = static_cast<double>(delta.x), y = static_cast<double>(delta.y);
    // While waiting for a key to bind, only a cursor may move. Raw counts stop too,
    // because minigames play with them.
    if (state_.capture.waiting && !has_cursor(state_.context)) return;
    auto& moved = state_.moved[from];
    state_.motion.x += delta.x;
    state_.motion.y += delta.y;
    moved.motion.x += delta.x;
    moved.motion.y += delta.y;
    const auto to_game = [&] {
        state_.game_motion.x += delta.x;
        state_.game_motion.y += delta.y;
        moved.game_motion.x += delta.x;
        moved.game_motion.y += delta.y;
        add_step(delta, from);
    };
    bool changed = false;
    for (std::size_t k = index(Key::MouseLeft); k <= index(Key::Mouse5); ++k) {
        auto& g = grips_[k];
        if (!g.live || g.dragging) continue;
        g.travel += std::abs(delta.x) + std::abs(delta.y);
        if (g.travel <= active_->config.gestures.drag_counts) continue;
        g.dragging = true;
        for (const auto& j : g.all())
            if (j.binding.trigger == Trigger::Drag) { drive(j.action, static_cast<Key>(k), true, g.source(j)); changed = true; }
    }
    if (changed) settle();
    if (state_.context == Context::Phone) return step_phone(delta, from);
    if (state_.held[index(Action::DragMap)]) return to_game();
    if (state_.pressure.open && !state_.radial.open) return step_pressure(delta);
    if (auto& r = state_.radial; r.open) {
        pointed_ |= Devices{1} << from;
        r.direction.x += x / m.radial_counts;
        r.direction.y -= y / m.radial_counts;
        const auto length = std::hypot(r.direction.x, r.direction.y);
        if (length > 1) r.direction = {r.direction.x / length, r.direction.y / length};
        if (length >= radial_select) {
            const auto turn = std::atan2(r.direction.x, r.direction.y) / (2 * std::numbers::pi);  // clockwise from the top
            r.selected = (static_cast<int>(std::lround(turn * r.slots)) + r.slots) % r.slots;
        }
    } else if (has_aim(state_.context)) {
        const auto scale = m.degrees_per_count * std::numbers::pi / 180. * m.sensitivity * aim_scale_ *
                           (is_vehicle(state_.context) ? m.vehicle_sensitivity : 1.) *
                           (state_.ads ? m.ads_sensitivity : 1.);
        const Angles turn{x * scale * (m.invert_x ? -1. : 1.), -y * scale * m.vertical_scale * (m.invert_y ? -1. : 1.)};
        for (auto* aim : {&state_.aim, &moved.aim}) *aim = {aim->yaw + turn.yaw, aim->pitch + turn.pitch};
        const auto& open = state_.layers;
        if (!open[index(Layer::WeaponWheel)] && !open[index(Layer::Radio)] && !open[index(Layer::RadioCategories)]) {
            moved.direct = {moved.direct.yaw + turn.yaw, moved.direct.pitch + turn.pitch};
            moved.direct_counts.x += delta.x;
            moved.direct_counts.y += delta.y;
        }
    } else if (has_cursor(state_.context)) {
        if (pointer_still_ && state_.context == Context::Menu) return;
        auto& c = state_.cursor;
        const auto scale = m.cursor_speed * c.viewport.y / reference_height;
        c.position.x = std::clamp(c.position.x + x * scale, 0., c.viewport.x - 1);
        c.position.y = std::clamp(c.position.y + y * scale, 0., c.viewport.y - 1);
    } else {
        to_game();
    }
}

void Input::step_phone(MouseCounts delta, DeviceSlot from) {
    using Step = truekeys::PhoneNavigation::Step;
    const auto held = [&](Action a) { return state_.held[index(a)]; };
    if (held(Action::Select) || held(Action::MoveForward) || held(Action::MoveBack) || held(Action::MoveLeft) || held(Action::MoveRight))
        return clear_phone();
    const auto step = phone_[from].update(state_.time, delta, active_->config.mouse.cursor_speed);
    if (!step) return;
    pulse(*step == Step::Up ? Action::NavUp : *step == Step::Down ? Action::NavDown : *step == Step::Left ? Action::NavLeft : Action::NavRight,
          {Devices{1} << from}, state_.context, truekeys::PhoneNavigation::pulse);
}
// Up is more. Called for every movement while the meter is open, and when anything it
// depends on may have changed.
void Input::step_pressure(MouseCounts delta) {
    const auto held = [&](Action a) { return state_.held[index(a)]; };
    const bool exists = action_available(Action::Pressure, state_.context) && facts_.triggers != false;
    if (!exists || state_.device == Device::Controller) {
        meter_ = {};
        split_ = {};
        level_ = 1;
        state_.pressure = {};
        return;
    }
    const double counts = active_->config.analog.pressure_counts;
    const bool open = meter_.step(held(Action::Pressure), listening(), state_.time, delta.y);
    split_.step({open, state_.context == Context::Minigame && facts_.split_triggers == true,
                 {held(Action::MinigameSecondary), held(Action::MinigamePrimary)}, delta, level_, counts, state_.time - meter_at_});
    meter_at_ = state_.time;
    const auto& levels = split_.levels();
    if (open && !levels) level_ = std::clamp(level_ - static_cast<double>(delta.y) / counts, 0., 1.);
    state_.pressure = {open, levels.has_value(), levels ? (*levels)[0] : level_, levels ? (*levels)[1] : level_};
}

void Input::wheel(double notches, Time t, DeviceSlot from) {
    if (!std::isfinite(notches) || notches == 0 || from >= max_devices) return;
    const std::scoped_lock lock(mutex_);
    begin(t);
    if (!state_.focused) return;
    notches = std::clamp(notches, -max_event_notches, max_event_notches);
    auto& part = wheel_fraction_[from];
    if (notches * part < 0) part = 0;  // reversing starts afresh
    part += notches;
    // Tolerate rounding, e.g. ten steps of 0.1.
    const auto whole = std::trunc(part + std::copysign(1e-9, part));
    if (whole == 0) return;
    part -= whole;
    if (std::abs(part) < 1e-6) part = 0;
    use(Device::KeyboardMouse);
    const Key key = whole > 0 ? Key::WheelUp : Key::WheelDown;
    if (state_.capture.waiting) return finish_capture(key);
    state_.wheel += static_cast<std::int64_t>(whole);
    state_.moved[from].wheel += static_cast<std::int64_t>(whole);
    clear_phone();
    for (auto left = static_cast<std::uint32_t>(std::abs(whole)); left > 0;) {
        auto g = find(key);
        g.by = Devices{1} << from;
        // Notches count together, except where one may change what the next one does.
        const bool one_by_one = std::any_of(g.all().begin(), g.all().end(), [](const auto& j) { return j.binding.trigger == Trigger::Toggle; });
        const auto count = one_by_one ? 1 : left;
        left -= count;
        for (const auto& j : g.all()) {
            const auto a = index(j.action);
            if (j.binding.trigger == Trigger::Toggle) { toggle(j.action, g.source(j), g.scope); continue; }
            if (state_.held[a]) continue;
            press(a, g.source(j), count);
            state_.releases[a] += count;
            released(a);
            for (auto& p : prompts_)
                if (index(p.action) == a) p.engaged = p.done = false;
        }
        settle();
    }
}

void Input::controller_button(Time t) {
    const std::scoped_lock lock(mutex_);
    begin(t);
    use(Device::Controller);
}
void Input::controller_stick(double magnitude, Time t) {
    if (!std::isfinite(magnitude)) return;
    const std::scoped_lock lock(mutex_);
    begin(t);
    magnitude = std::abs(magnitude);
    if (magnitude <= active_->config.device.stick_release) stick_armed_ = true;
    if (!stick_armed_ || magnitude < active_->config.device.stick_enter) return;
    if (state_.device == Device::KeyboardMouse && cooling_down()) return;  // stay armed, retry later
    stick_armed_ = false;
    use(Device::Controller);
}

void Input::use_settings() {
    const auto& c = active_->config;
    state_.analog = c.analog;
    state_.stick_aim = c.stick_aim;
    state_.aim_choice = c.aim;
    state_.native_aim = c.native_aim;
}
void Input::interrupt(Time t) {
    const std::scoped_lock lock(mutex_);
    begin(t);
    for (auto& g : grips_)
        if (g.live) {
            g.remove_if([&](const Job& j) {
                const auto trigger = j.binding.trigger;
                return trigger == Trigger::Short || trigger == Trigger::Click || (trigger == Trigger::Hold && !g.holding) ||
                       (trigger == Trigger::Drag && !g.dragging);
            });
            g.holding = true;  // nothing will begin later
        }
    for (auto& p : prompts_)
        if (p.engaged && !p.done && !action_resumes(p.action, state_.context)) p.engaged = false;
    clear_phone();
    wheel_fraction_.fill(0);
    settle();
}
void Input::focus_lost(Time t) {
    const std::scoped_lock lock(mutex_);
    begin(t);
    if (!state_.focused) return;
    transition([&] {
        state_.focused = false;
        forget_weapon();
        if (state_.capture.waiting) state_.capture.end = CaptureEnd::Unfocused;
        state_.capture.waiting = state_.radial.open = false;
        holders_.fill(0);
        physical_.reset();
        swallowed_.reset();
    });
    cancel_unread();
    pending_.fill({});
    wheel_fraction_.fill(0);
}
void Input::focus_gained(Time t, const KeySet& down) {
    const std::array<Holding, 2> both{{{keyboard_slot, down & ~mouse_buttons()}, {mouse_slot, down & mouse_buttons()}}};
    focus_gained(t, both);
}
void Input::focus_gained(Time t, std::span<const Holding> down) {
    const std::scoped_lock lock(mutex_);
    begin(t);
    if (state_.focused) return;
    transition([&] {
        state_.focused = true;
        for (const auto& h : down)
            for (std::size_t k = 0; k < key_count && h.device < max_devices; ++k)
                if (h.down[k] && !is_wheel(static_cast<Key>(k))) {
                    holders_[k] |= Devices{1} << h.device;
                    physical_.set(k);
                }
    });
}

void Input::device_disconnected(DeviceSlot device, Time t) {
    if (device >= max_devices) return;
    const std::scoped_lock lock(mutex_);
    begin(t);
    const Devices bit = Devices{1} << device;
    for (std::size_t k = 0; k < key_count; ++k) {
        holders_[k] &= ~bit;
        physical_[k] = holders_[k] != 0;
        auto& g = grips_[k];
        if (!g.live) continue;
        g.by &= ~bit;
        for (auto& j : g.jobs) j.with &= ~bit;
        g.remove_if([&](const Job& j) {
            if (!g.source(j).lost()) return false;
            driving_[index(j.action)].reset(k);
            return true;
        });
    }
    swallowed_ &= physical_;
    const auto gone = [&](Source& by) { by.lose(bit); return by.lost(); };
    if (gone(drawn_by_)) {
        forget_weapon();
        update_weapon();  // before the presses below: nothing holds this aim any more
    }
    std::erase_if(pulses_, [&](auto& p) { return gone(p.by); });
    for (std::size_t a = 0; a < n; ++a) {
        if (state_.toggled[a] && gone(toggled_by_[a])) state_.toggled.reset(a);
        refresh(a);
    }
    for (std::size_t i = 0; i < recent_presses; ++i) {
        auto& p = state_.recent[i];
        if (!p.number || p.cancelled || !gone(press_by_[i])) continue;
        const auto a = index(p.action);
        // Someone else holds the action as well, so this press now stands for theirs.
        if (state_.held[a] && state_.last_press[a] == p.number) { press_by_[i] = holder(a).value_or(Source{}); continue; }
        p.cancelled = true;
        state_.cancelled.some = state_.press_number;
    }
    if (gone(meter_by_)) {
        if (const auto other = holder(index(Action::Pressure))) meter_by_ = *other;
        else meter_ = {};
    }
    cancel_movement(device);
    wheel_fraction_[device] = 0;
    // Movements of several mice blend there, so it starts afresh if one of them goes.
    if (state_.radial.open && (pointed_ & bit)) centre_radial();
    phone_[device].clear();
    pending_[device].reset();
    if (forgotten_[device]) state_.cancelled.some = state_.press_number;
    forgotten_[device] = 0;
    settle();
}

void Input::set_context(Context context, Time t, bool by_hand) {
    if (index(context) >= context_count) return;
    const std::scoped_lock lock(mutex_);
    begin(t);
    if (context == state_.context) return;
    if (by_hand) swallowed_ |= physical_;
    const bool opening = has_cursor(context) && !has_cursor(state_.context);
    // On a bicycle the key for running pedals.
    if (is_vehicle(context) && !is_vehicle(state_.context)) swallowed_ |= driving_[index(Action::Sprint)];
    transition([&] {
        state_.context = context;
        ++state_.context_changes;
        forget_weapon();
        split_ = {};
        level_ = 1;
        state_.radial.open = false;
        prompts_.clear();
    });
    if (opening) state_.cursor.position = {state_.cursor.viewport.x / 2, state_.cursor.viewport.y / 2};
}
void Input::set_ads(std::optional<bool> active, Time t) {
    const std::scoped_lock lock(mutex_);
    begin(t);
    state_.game_ads = active;
    settle();
}
void Input::set_facts(const Facts& facts, Time t) {
    const std::scoped_lock lock(mutex_);
    begin(t);
    facts_ = facts;
    settle();
}
bool Input::set_aim_scale(double scale, Time t) {
    if (!std::isfinite(scale) || scale <= 0 || scale > 100) return false;
    const std::scoped_lock lock(mutex_);
    begin(t);
    aim_scale_ = scale;
    return true;
}
void Input::menu_pointer(bool shown, bool still) {
    const std::scoped_lock lock(mutex_);
    pointer_shown_ = shown;
    pointer_still_ = still;
}
bool Input::set_viewport(double width, double height, Time t) {
    if (!std::isfinite(width) || !std::isfinite(height) || width < 1 || height < 1) return false;
    const std::scoped_lock lock(mutex_);
    begin(t);
    auto& c = state_.cursor;
    c.position = {std::clamp(c.position.x / c.viewport.x * width, 0., width - 1),
                  std::clamp(c.position.y / c.viewport.y * height, 0., height - 1)};
    c.viewport = {width, height};
    return true;
}

bool Input::show_prompt(Action action, Time hold, bool enabled, Time t) {
    const std::scoped_lock lock(mutex_);
    begin(t);
    if (!action_performable(action, state_.context)) return false;
    hold = std::max(hold, Time{0});
    const auto it = std::find_if(prompts_.begin(), prompts_.end(), [&](const auto& p) { return p.action == action; });
    if (it == prompts_.end()) {
        if (prompts_.size() >= max_prompts) return false;
        prompts_.push_back({action, hold, enabled});
        return true;
    }
    it->hold = hold;
    it->enabled = enabled;
    if (!enabled) it->engaged = it->done = false;
    advance_prompts();  // a shortened hold may already be over
    return true;
}
void Input::hide_prompt(Action action, Time t) {
    const std::scoped_lock lock(mutex_);
    begin(t);
    std::erase_if(prompts_, [&](const auto& p) { return p.action == action; });
}

std::vector<Issue> Input::set_config(Config config, Time t) { return replace_config(std::move(config), {}, t).issues; }
std::vector<Issue> Input::set_sensitivity(double normal, double aiming_factor, Time t) {
    auto changed = config();
    changed.mouse.sensitivity = normal;
    changed.mouse.ads_sensitivity = aiming_factor;
    auto issues = validate(changed);
    if (has_errors(issues)) return issues;
    auto next = std::make_shared<const Active>(std::move(changed));
    const std::scoped_lock lock(mutex_);
    begin(t);
    active_.swap(next);
    return issues;
}
Input::Replaced Input::replace_config(Config config, std::optional<std::uint64_t> seen, Time t) {
    Replaced out{validate(config), {}};
    if (has_errors(out.issues)) return out;
    auto next = std::make_shared<const Active>(std::move(config));
    const std::scoped_lock lock(mutex_);
    if (seen && *seen != state_.config_revision) return out;
    begin(t);
    // Even if a held key keeps its action, only actions that resume go on: new settings
    // must not go on firing.
    transition([&] { active_.swap(next); use_settings(); wheel_fraction_.fill(0); }, false);  // the old one is freed after unlocking
    out.revision = ++state_.config_revision;
    return out;
}
std::uint32_t Input::start_capture(Time t, std::optional<Time> limit) {
    const std::scoped_lock lock(mutex_);
    begin(t);
    if (!state_.focused || state_.capture.waiting) return 0;
    transition([&] { state_.capture.waiting = true; });
    cancel_unread();
    drop_partial_input();
    state_.capture.end = CaptureEnd::None;
    capture_deadline_.reset();
    if (limit) capture_deadline_ = state_.time + *limit;
    if (++state_.capture.started == 0) ++state_.capture.started;
    return state_.capture.started;
}
bool Input::cancel_capture(Time t, std::uint32_t number) {
    const std::scoped_lock lock(mutex_);
    begin(t);
    if (!state_.capture.waiting || (number && number != state_.capture.started)) return false;
    finish_capture(std::nullopt);
    return true;
}
void Input::drop_partial_input() {
    pending_.fill({});
    wheel_fraction_.fill(0);
}
void Input::finish_capture(std::optional<Key> key, CaptureEnd without_key) {
    transition([&] {
        state_.capture.waiting = false;
        if (!key || is_wheel(*key)) return;
        swallowed_.set(index(*key));
        if (*key == Key::Escape) key.reset();
    });
    drop_partial_input();
    state_.capture.end = key ? CaptureEnd::Captured : without_key;
    if (!key) return;
    state_.capture.key = *key;
    ++state_.capture.captured;
}

bool Input::open_radial(int slots, Time t) {
    if (slots < 2 || slots > 16) return false;
    const std::scoped_lock lock(mutex_);
    begin(t);
    if (!has_aim(state_.context) || !state_.focused) return false;
    state_.radial = {true, slots, {}, -1, state_.radial.confirmed, state_.radial.confirmed_slot};
    pointed_ = 0;
    return true;
}
void Input::close_radial(bool confirm, Time t) {
    const std::scoped_lock lock(mutex_);
    begin(t);
    auto& r = state_.radial;
    if (!r.open) return;
    r.open = false;
    if (confirm && r.selected >= 0) {
        r.confirmed_slot = r.selected;
        ++r.confirmed;
    }
}

Config Input::config() const {
    std::shared_ptr<const Active> current;
    {
        const std::scoped_lock lock(mutex_);
        current = active_;
    }
    return current->config;
}

Snapshot Input::publish() {
    Snapshot out = state_;
    if (listening()) out.keys = physical_ & ~swallowed_;
    out.prompt_count = prompts_.size();
    for (std::size_t i = 0; i < prompts_.size(); ++i) {
        const auto& p = prompts_[i];
        Prompt q{p.action, PromptState::Idle, p.hold, 0};
        if (!p.enabled) q.state = PromptState::Disabled;
        else if (p.done) { q.state = PromptState::Completed; q.progress = 1; }
        else if (p.engaged) {
            q.state = PromptState::Holding;
            q.progress = static_cast<double>((state_.time - p.start).count()) / static_cast<double>(p.hold.count());
        }
        out.prompts[i] = q;
    }
    return out;
}
Snapshot Input::snapshot(Time now) {
    const std::scoped_lock lock(mutex_);
    begin(now);
    return publish();
}
InputView Input::view(Time now) {
    const std::scoped_lock lock(mutex_);
    begin(now);
    return {publish(), {active_, &active_->config}};
}
UiState Input::ui_state(Time now) {
    const std::scoped_lock lock(mutex_);
    begin(now);
    return make_ui_state(publish(), active_->config);
}
}  // namespace kbm
