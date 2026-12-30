// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Immutable state published by Input, and per-consumer helpers to read it.
//
// Everything that happens "since last time" is published as a running total, never
// as a value that reading clears. Any number of consumers, at any rate, can read
// without stealing events or motion from each other.
#include "kbm/config.hpp"
#include <span>
#include <optional>

namespace kbm {

inline constexpr std::size_t max_prompts = 8;

enum class PromptState : std::uint8_t { Idle, Holding, Completed, Disabled };

struct Prompt {
    Action action = Action::Count;
    PromptState state = PromptState::Idle;
    Time hold{0};         // zero: completes on press
    double progress = 0;  // 0..1
    bool operator==(const Prompt&) const = default;
};

struct Cursor {
    Vec2 position{960, 540};  // viewport pixels, origin top left
    Vec2 viewport{1920, 1080};
    bool visible = false;
    bool operator==(const Cursor&) const = default;
};

// Mouse-driven direction for weapon wheels and similar menus. Unlike a stick it stays
// where it was pushed. While open, mouse motion moves it instead of the camera.
struct Radial {
    bool open = false;
    int slots = 0;
    Vec2 direction;              // x right, y up, length <= 1
    int selected = -1;           // slot 0 is at the top, clockwise; -1 is none
    std::uint32_t confirmed = 0; // total
    int confirmed_slot = -1;     // the most recent choice; survives reopening the menu
    bool operator==(const Radial&) const = default;
};

// "Press a key to bind". Running total, so a capture is never missed.
enum class CaptureEnd : std::uint8_t { None, Captured, Cancelled, Controller, Unfocused, Timeout };
std::string_view capture_end_id(CaptureEnd end);
struct Capture {
    bool waiting = false;
    std::uint32_t captured = 0;  // unchanged when waiting ends: it was cancelled
    Key key = Key::Count;        // the last key captured
    std::uint32_t started = 0;   // total; identifies the latest capture
    CaptureEnd end = CaptureEnd::None;  // how the latest capture ended
    bool operator==(const Capture&) const = default;
};

// Aircraft axes, each -1, 0 or 1: throttle up, yaw right, roll right, nose up.
struct Flight {
    double throttle = 0, yaw = 0, roll = 0, pitch = 0;
    bool operator==(const Flight&) const = default;
};

// How far the triggers go for actions that follow the pressure meter. While it is open the
// mouse sets it, and does nothing else.
struct Pressure {
    bool open = false;
    bool split = false;          // left and right are set apart
    double left = 1, right = 1;  // 0..1
    bool operator==(const Pressure&) const = default;
};

// Devices are told apart by a small number. Events without one come from the last two.
using DeviceSlot = std::uint8_t;
inline constexpr std::size_t max_devices = 16;
inline constexpr DeviceSlot keyboard_slot = 14, mouse_slot = 15;

// One press, or one wheel turn of several notches. Numbered from 1 in the order they were made.
struct Press {
    std::uint64_t number = 0;
    Action action = Action::Count;
    bool cancelled = false;  // it never happened, for anyone who has not acted on it
    std::uint32_t count = 0;
    Time pressed{0};
    std::optional<Time> released{};  // not yet: still held
};
inline constexpr std::size_t recent_presses = 64;

// All movement made with one device, as totals.
struct Movement {
    Angles aim;           // what it turned the camera by
    Angles direct;        // the same without what was made while a wheel was open: there the
    MouseCounts direct_counts;  // stick points, and a camera turned directly must stay. Its counts
    MouseCounts motion, game_motion;
    std::int64_t wheel = 0;
};

// Mouse movement in a minigame, step by step: for a stick that stops at its edge, and that a key
// centres, the order matters. Numbered from 1. A cancelled step has no movement.
struct MotionStep {
    std::int32_t x = 0, y = 0;
    DeviceSlot device = 0;
    bool centred = false;  // the stick was put in the centre, or held there
};
// A mouse with 8000 reports a second fills this in 128 ms; after 100 ms without a frame the
// controller starts afresh anyway.
inline constexpr std::size_t recent_steps = 1024;

// What interruptions cancelled. Totals never go back; instead, a consumer that had not read
// the cancelled part yet leaves it out. FrameReader and presses_since() do so.
struct Cancelled {
    std::uint64_t all = 0;    // every press up to this number (focus, controller, key capture)
    ActionCounts presses{};   // Snapshot::presses at that moment
    std::uint64_t some = 0;   // the number reached when single presses were last cancelled
    struct Moved { std::uint64_t at = 0; Movement until; };  // at: Snapshot::revision; 0 is never
    std::array<Moved, max_devices> moved{};
};

struct Snapshot {
    std::uint64_t revision = 0;         // grows with every state change or snapshot
    std::uint64_t config_revision = 0;  // grows when a new config is applied
    Time time{0};
    Context context = Context::Gameplay;
    std::uint32_t context_changes = 0;  // total: tells a quick visit elsewhere from none
    Device device = Device::Controller;
    bool focused = true;
    bool ads = false;  // aim-down-sights sensitivity is in effect
    std::optional<bool> game_ads;  // what the game says about it, if it does
    bool weapon_out = false;       // in a vehicle: Aim is held because of it, not because of a key
    KeySet keys;       // physically down, whatever they do; none while not listening
    LayerSet layers;   // open now
    ActionSet toggled; // on because of a toggle, without a key held

    ActionSet held;
    ActionCounts presses{}, releases{};  // totals; wrap safely
    std::uint64_t press_number = 0;      // of the latest press
    std::array<Press, recent_presses> recent{};  // press N is at N % recent_presses
    std::array<std::uint64_t, action_count> last_press{};  // of each action; 0 is never
    ActionCounts completions{};          // prompts completed, totals
    std::array<Time, action_count> pressed_at{}, released_at{};  // the latest of each

    Angles aim;           // total camera rotation, scaled and inverted per config
    MouseCounts motion;   // total accepted raw motion; paused while waiting for a key
    // The part of `motion` that moved no camera, pointer or meter: in a minigame it may play,
    // on the map it drags.
    MouseCounts game_motion;
    std::int64_t wheel = 0;  // total whole notches, + is away from the user
    std::array<MotionStep, recent_steps> steps{};  // step N is at N % recent_steps
    std::uint64_t step_number = 0;                 // of the latest step
    std::array<Movement, max_devices> moved{};  // aim, motion, game_motion and wheel again, by device
    Pressure pressure;
    AnalogSettings analog;   // of the configuration in use
    StickAimSettings stick_aim;
    AimSettings aim_choice;
    NativeAimSettings native_aim;

    Vec2 move;         // on foot: x right, y forward, length <= 1
    double steer = 0;  // in a vehicle: -1 left .. +1 right
    double lean = 0;   // on a motorcycle: -1 back .. +1 forward
    Flight flight;     // in an aircraft
    Radial radial;
    Capture capture;
    Cursor cursor;
    std::array<Prompt, max_prompts> prompts{};
    std::size_t prompt_count = 0;
    Cancelled cancelled;
};

// What changed for one consumer between two of its reads.
struct Frame {
    Context context = Context::Gameplay;
    Device device = Device::Controller;
    ActionSet held;
    ActionCounts presses{}, releases{}, completions{};
    // For consumers that keep presses waiting: the new ones are numbered after `after`, and
    // any may be cancelled later.
    std::uint64_t after = 0, latest = 0, cancelled_all = 0, cancelled_some = 0;
    std::array<Press, recent_presses> recent{};
    std::array<std::uint64_t, action_count> last_press{};
    [[nodiscard]] bool cancelled(std::uint64_t press) const;
    // Devices, one bit each: whose game_motion, look and wheel are in this frame, and whose earlier
    // movement is cancelled, for consumers that have not finished sending it.
    std::uint32_t motion_by = 0, look_by = 0, direct_by = 0, wheel_by = 0, movement_cancelled = 0;
    Angles look, direct;  // direct: look without what was made in a wheel
    MouseCounts motion, direct_counts, game_motion;
    std::int64_t wheel = 0;
    Vec2 move;
    double steer = 0, lean = 0;
    Flight flight;
    Radial radial;
    Cursor cursor;

    [[nodiscard]] bool pressed(Action a) const { return presses.at(index(a)) > 0; }
    [[nodiscard]] bool released(Action a) const { return releases.at(index(a)) > 0; }
    [[nodiscard]] bool holding(Action a) const { return held.test(index(a)); }
};

// How far a consumer has read one action's presses.
struct PressMark { std::uint64_t number = 0; std::uint32_t presses = 0; };
PressMark mark_presses(const Snapshot& now, Action action);
struct NewPresses { std::uint32_t count = 0; std::uint64_t latest = 0; };  // without cancelled ones
NewPresses presses_since(const Snapshot& now, Action action, const PressMark& last);
// Whether a press read earlier has been cancelled since.
bool press_cancelled(const Snapshot& now, std::uint64_t number);

// One per consumer. Not thread-safe itself; each consumer owns its own.
class FrameReader {
public:
    explicit FrameReader(const Snapshot& baseline) : last_(baseline) {}
    // A snapshot older than the last one read yields current levels and no deltas.
    Frame read(const Snapshot& now);
    // Drop everything accumulated so far, e.g. when a paused consumer resumes.
    void resync(const Snapshot& now) { last_ = now; }
private:
    Snapshot last_;
};

// For consumers that sample button levels once per frame and would miss a tap that
// started and ended between two frames. Each press becomes at least one "down" frame
// with an "up" frame between presses, and both last at least `least`: the game may look at the
// controller less often than we send.
class PulsedButtons {
public:
    static constexpr std::size_t max_backlog = 3;  // presses kept waiting per action
    // `ignore`: forget these presses. `needs`: an action that must be down in the frame before
    // and in this one, or the press waits; Count for none. `ready`: those needed that have been
    // down for long enough in what was really sent. `opposite`: pairs that cancel each other out;
    // a press waits for the end of an earlier tap of the other side.
    struct Opposite { ActionSet one, other; };
    ActionSet update(const Frame& frame, const ActionSet& ignore = {}, const std::array<Action, action_count>* needs = nullptr,
                     Time now = {}, Time least = {}, const ActionSet* ready = nullptr, std::span<const Opposite> opposite = {});
    void end(Action a, Time now);   // at once; what waits goes on waiting
    void drop(Action a, Time now);  // with everything of it that waits
    void cut(Action a) { cut_.set(index(a)); }  // with the next update a press that is over ends at once
    [[nodiscard]] bool waiting(Action a) const { return waiting_[index(a)].count > 0; }
    [[nodiscard]] bool down(Action a) const { return down_[index(a)]; }  // in the last update
    void reset() { *this = {}; }
    // Start with these already down, so that a held button continues without a new press.
    void resume(const ActionSet& down) { reset(); down_ = down; }
private:
    struct Queue { std::array<std::uint64_t, max_backlog> press{}; std::size_t count = 0; };
    std::array<Queue, action_count> waiting_{};
    ActionSet down_, cut_;
    std::array<std::optional<Time>, action_count> changed_{};  // by a press, not by resume()
    std::array<std::uint64_t, action_count> press_{};          // the one that is down
};

}  // namespace kbm
