// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The input engine: physical events in, coherent snapshots out.
#include "kbm/config.hpp"
#include "kbm/snapshot.hpp"
#include "kbm/truekeys/phone_navigation.hpp"
#include "kbm/truekeys/pressure.hpp"
#include "kbm/ui.hpp"
#include <algorithm>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace kbm {

// Every public method is thread-safe and applies atomically: a snapshot shows all of
// an event or none of it. Timestamps come from the caller. One that runs backwards
// (two producer threads racing) is treated as "now".
// The configuration is shared, not copied, and never changes: set_config makes a new one.
struct InputView { Snapshot snapshot; std::shared_ptr<const Config> config; };

// What only the game knows. Empty means unknown, never "no".
struct Facts {
    std::optional<bool> gun_in_hand;  // false: hands, a melee weapon or something to throw
    std::optional<bool> radio_open, wheel_open;
    std::optional<bool> split_triggers;  // true: this minigame reads each trigger on its own
    std::optional<bool> triggers{};      // false: nothing here follows the pressure meter, so it stays shut
    bool operator==(const Facts&) const = default;
};

// The devices behind something Input started, one bit each, and those holding the first key of
// a combination. Without either of them it ends.
struct PressSource {
    std::uint32_t by = 0, with = 0;
    bool combined = false;
    [[nodiscard]] bool lost() const { return by == 0 || (combined && with == 0); }
    void lose(std::uint32_t devices) { by &= ~devices; with &= ~devices; }
    bool operator==(const PressSource&) const = default;
};

class Input {
public:
    Input() : Input(default_config()) {}
    explicit Input(Config config);  // an invalid config is replaced by the defaults
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;

    // --- Device adapter: physical events ------------------------------------------
    // Repeated downs are ignored, so OS auto-repeat is harmless. Wheel keys are
    // rejected here; use wheel(). A key is down while any device holds it. With several
    // keyboards or mice, say which one it was (DeviceHub does).
    void key(Key key, bool down, Time t) { this->key(key, down, t, default_slot(key)); }
    void key(Key key, bool down, Time t, DeviceSlot from);
    void mouse(MouseCounts delta, Time t, DeviceSlot from = mouse_slot);
    void wheel(double notches, Time t, DeviceSlot from = mouse_slot);  // fractions accumulate to whole notches
    void controller_button(Time t);      // any deliberate pad press
    void controller_stick(double magnitude, Time t);  // 0..1; call for every pad report
    // Input stops arriving: everything is released and ignored until focus_gained().
    void focus_lost(Time t);
    // `down` lists the keys physically held right now, if the adapter can tell.
    void focus_gained(Time t, const KeySet& down = {});
    struct Holding { DeviceSlot device; KeySet down; };
    void focus_gained(Time t, std::span<const Holding> down);
    // Unplugged: everything the device holds or has started ends and fires nothing, and what
    // nobody has read yet never happened. Other devices are not affected.
    void device_disconnected(DeviceSlot device, Time t);
    void keyboard_disconnected(Time t) { device_disconnected(keyboard_slot, t); }
    void mouse_disconnected(Time t) { device_disconnected(mouse_slot, t); }

    // --- Game adapter: what the game is doing -------------------------------------
    // Also clears prompts. `by_hand`: the player chose it, and the game may not have changed at
    // all. Then keys held now do nothing, not even walk on, until they are pressed again.
    void set_context(Context context, Time t, bool by_hand = false);
    // nullopt: follow the held Aim action. Set it when the game knows better, e.g.
    // with toggle-aim or a scripted aim.
    void set_ads(std::optional<bool> active, Time t);
    // In a vehicle, gun_in_hand says whether the weapon is drawn. If unknown, every tap of
    // draw_weapon changes it, starting holstered.
    // Layers that depend on an unknown fact stay as the keys say, or closed. Right after the
    // player opens a menu, "closed" is not believed yet: the game needs a moment.
    void set_facts(const Facts& facts, Time t);
    static constexpr Time fact_delay = std::chrono::milliseconds(500);
    // Extra sensitivity factor, e.g. tan(fov/2) / tan(reference_fov/2). Finite, > 0.
    bool set_aim_scale(double scale, Time t);
    // While a pointer is drawn in a menu, a left click there is for what is under it. The keys then do nothing with it, up to its release.
    // `still`: the mouse is used for something else, so the cursor of the menu stays where it is.
    void menu_pointer(bool shown, bool still);
    bool set_viewport(double width, double height, Time t);  // keeps the relative cursor position
    // Offer or update an interaction. A key that was already down when the prompt
    // appeared does not count; it must be pressed again. Returns false if the action
    // is not available in this context or max_prompts are shown.
    bool show_prompt(Action action, Time hold, bool enabled, Time t);
    void hide_prompt(Action action, Time t);

    // Route the mouse to a radial menu of 2..16 slots. Only where the mouse aims.
    // A change of context or loss of focus closes it without confirming.
    bool open_radial(int slots, Time t);
    void close_radial(bool confirm, Time t);

    // --- Configuration ------------------------------------------------------------
    // Applies the config unless it has errors. Returns all issues either way.
    std::vector<Issue> set_config(Config config, Time t);
    // Only the two mouse sensitivities (MouseSettings). What is held goes on, as nothing else depends on them.
    // So config_revision stays: whoever watches it lets go of everything, because keys may mean something else.
    std::vector<Issue> set_sensitivity(double normal, double aiming_factor, Time t);
    // Only if nothing was applied since config_revision `seen`. No revision: not applied.
    struct Replaced { std::vector<Issue> issues; std::optional<std::uint64_t> revision; };
    Replaced replace_config(Config config, std::optional<std::uint64_t> seen, Time t);
    [[nodiscard]] Config config() const;
    // Capture the next key, mouse button or wheel notch for rebinding. Until then no
    // action is active. Esc cancels, as do the controller and focus loss, so Esc itself
    // can only be bound in the configuration file. The captured press triggers nothing.
    // Returns its number (Capture::started), or 0 if unfocused or already waiting.
    // With a limit, it ends by itself after that time; a later key is not captured.
    std::uint32_t start_capture(Time t, std::optional<Time> limit = {});
    // With a number, only that capture. Returns whether it ended one.
    bool cancel_capture(Time t, std::uint32_t number = 0);

    // --- Consumers ----------------------------------------------------------------
    // Advances hold timers to `now`. Does not consume anything.
    Snapshot snapshot(Time now);
    UiState ui_state(Time now);
    // Both from the same instant, so bindings always match the state.
    InputView view(Time now);

    // The game did not get what was sent for a moment. What is held stays held, but a gesture that
    // has yet to decide (a short press, a hold, a click, a drag) comes to nothing: its key needs a new press.
    void interrupt(Time t);

private:
    struct ActivePrompt {
        Action action;
        Time hold;
        bool enabled;
        bool engaged = false, done = false;
        Time start{0};
    };
    static constexpr std::size_t n = action_count;

    using Devices = std::uint32_t;  // one bit each
    static DeviceSlot default_slot(Key key) { return index(key) < index(Key::MouseLeft) ? keyboard_slot : mouse_slot; }

    using Source = PressSource;
    static constexpr Source by_game{Devices{1} << 31, 0, false};  // no device: never unplugged
    struct Job { Action action; Binding binding; Devices with = 0; };
    // What a key that is down was pressed for. It keeps this until release, unless its layer
    // closes or an exception in update_layers() applies. A key without a grip does nothing
    // until it is pressed again.
    struct Grip {
        bool live = false;
        Devices by = 0;  // pressed it, and still hold it
        Scope scope{};
        std::array<Job, max_actions_per_key> jobs{};
        std::size_t count = 0;
        Time pressed{0};
        std::int64_t travel = 0;
        bool holding = false, dragging = false;  // that phase has begun
        [[nodiscard]] std::span<const Job> all() const { return {jobs.data(), count}; }
        [[nodiscard]] Source source(const Job& j) const { return {by, j.with, j.binding.with != Key::Count}; }
        template <class F> void remove_if(F f) {
            count = static_cast<std::size_t>(std::remove_if(jobs.begin(), jobs.begin() + static_cast<std::ptrdiff_t>(count), f) - jobs.begin());
            live = live && count > 0;
        }
    };
    struct Pulse { Action action; Time end; Source by; Scope scope; };
    struct Active { Config config; KeyMap keys; explicit Active(Config c) : config(std::move(c)), keys(config) {} };

    // All private members require mutex_.
    void use_settings();  // the snapshot carries those the outputs need
    void begin(Time t);
    void run_timers(Time until);
    void advance_prompts();
    [[nodiscard]] bool listening() const;
    [[nodiscard]] Grip find(Key key) const;  // what the key would do if pressed now
    void press_key(Key key, Devices by);
    void release_key(Key key, Devices by);
    void drop_grip(Key key);     // ends its actions and fires nothing
    void resume_key(Key key, const std::array<KeySet, n>* carried);
    void drive(Action action, Key key, bool on, Source by = {});
    void pulse(Action action, Source by, Scope scope, Time length);
    void step_phone(MouseCounts delta, DeviceSlot from);
    void step_pressure(MouseCounts delta);
    // Brings `held` in line and counts edges. `by` caused it, if that can be a press.
    void refresh(std::size_t action, Source by = {});
    void toggle(Action action, Source by, Scope scope);
    void untoggle(std::size_t action);
    void settle();               // layers, then the derived axes
    bool update_layers();
    template <class Change> void transition(Change change, bool carry = true);
    void press(std::size_t action, Source by, std::uint32_t count = 1);
    [[nodiscard]] std::optional<Source> holder(std::size_t action) const;  // someone who holds it now
    void complete(ActivePrompt& prompt);
    void use(Device device);
    [[nodiscard]] bool cooling_down() const;
    void add_step(MouseCounts moved, DeviceSlot from);
    void route_motion(MouseCounts delta, DeviceSlot from);
    void finish_capture(std::optional<Key> key, CaptureEnd without_key = CaptureEnd::Cancelled);
    void drop_partial_input();
    // Presses and mouse motion that no consumer has read yet never happened.
    void cancel_unread();
    void cancel_presses(std::size_t action);
    void cancel_movement(std::size_t device);
    void clear_phone() { for (auto& p : phone_) p.clear(); }
    void centre_radial();
    void draw_weapon(Source by);
    void update_weapon();
    void forget_weapon() { drawn_ = facts_.gun_in_hand.value_or(false); drawn_at_.reset(); drawn_by_ = by_game; }
    void released(std::size_t action);
    Snapshot publish();

    mutable std::mutex mutex_;
    std::shared_ptr<const Active> active_;

    // Physical: what the hardware is doing, regardless of context or device.
    std::array<Devices, key_count> holders_{};
    KeySet physical_;   // held by any device
    bool pointer_shown_ = false, pointer_still_ = false;
    KeySet swallowed_;  // inert until released: captured for rebinding, or held while the player changed the context
    std::optional<Time> capture_deadline_;

    // Logical: what the keys were pressed for.
    std::array<Grip, key_count> grips_{};
    std::array<KeySet, n> driving_{};  // keys holding each action
    std::vector<Pulse> pulses_;
    std::array<Scope, n> toggled_in_{};
    std::array<Source, n> toggled_by_{};
    std::array<Source, recent_presses> press_by_{};  // for Snapshot::recent
    // The latest press of each device that Snapshot::recent no longer lists.
    std::array<std::uint64_t, max_devices> forgotten_{};
    Source meter_by_;
    Devices pointed_ = 0;  // whose movement is in the open radial menu
    LayerSet refused_;                 // the opening key is down, but the layer stays closed
    Facts facts_;
    // The weapon in a vehicle, as far as we know, and who drew it. Since a tap the game has
    // not confirmed, its word waits a moment.
    bool drawn_ = false;
    Source drawn_by_;
    std::optional<Time> drawn_at_;
    LayerSet opened_by_game_;          // the game has confirmed it since it opened

    Snapshot state_;  // running totals and levels; prompts are filled on publish
    std::vector<ActivePrompt> prompts_;
    double aim_scale_ = 1.0;
    truekeys::Toggle meter_;
    truekeys::Split split_;
    double level_ = 1;                 // of the meter while not split
    Time meter_at_{0};
    std::array<truekeys::PhoneNavigation, max_devices> phone_{};  // each mouse steps for itself
    std::array<double, max_devices> wheel_fraction_{};

    // Device arbitration.
    std::optional<Time> last_switch_;
    // Movement while the controller is in use. Each mouse has its own time to prove it is meant.
    struct Takeover { MouseCounts moved; Time since{0}; };
    std::array<std::optional<Takeover>, max_devices> pending_{};
    bool stick_armed_ = true;
};

}  // namespace kbm
