// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// From input state to a virtual controller and to raw camera aim. The sinks are
// interfaces: a console adapter implements them, and tests use fakes.
#include "kbm/analog.hpp"
#include "kbm/game.hpp"
#include "kbm/mnk/look_stick.hpp"
#include "kbm/native_aim.hpp"
#include "kbm/truekeys/fishing_wheel.hpp"
#include "kbm/truekeys/pressure.hpp"
#include <utility>

namespace kbm {

struct PadState {
    std::bitset<pad_output_count> buttons;  // stick directions are never set here
    Vec2 left, right;                       // x right, y up, length <= 1 before rounding to bytes
    double l2 = 0, r2 = 0;                  // 0..1; above 0 exactly while the button is set
    bool operator==(const PadState&) const = default;  // the default value is neutral
};
// The controller's own steps, 0..255 with 128 for the centre. Its y goes down, so pass -y.
std::uint8_t stick_byte(double value);
inline constexpr Time pad_silence = std::chrono::milliseconds(100);
class PadSink {
public:
    virtual ~PadSink() = default;
    // False: it did not arrive. An adapter must make the controller neutral by itself when it
    // has had no frame for `pad_silence`: a program that has crashed cannot let go of anything.
    virtual bool send(const PadState& state, Time now) = 0;
};

// Whether keyboard and mouse may drive the game now: focused, in use, not waiting for a
// key to bind, and the game state is recent and confirms our context.
bool may_drive(const Snapshot& snapshot, const std::optional<GameState>& game, Time now);

// Turns snapshots into controller frames. While it may not drive, after a failed send
// and for one frame after a change of context, minigame or configuration it sends
// neutral, so no button can stay down and no old press can arrive late.
// After anything but a change of context, only actions that resume continue by themselves.
class PadDriver {
public:
    explicit PadDriver(PadSink& sink) : sink_(sink) {}
    // Call once per controller frame, also while nothing happens. Returns whether it arrived.
    bool update(const Snapshot& snapshot, const PadLayout& layout, const std::optional<GameState>& game, Time now);
    void layout_changed() { clean_ = false; }
    // Whether the mouse turns the camera with the stick, if the layout says how. Off while the
    // camera is turned directly. Nothing saved up is carried across a change.
    void camera_on_stick(bool on);
    // Optional, right after a change of context: what comes after `s` counts there, even if the
    // neutral frame in between has yet to be sent. Without it only what comes after that frame.
    void context_changed(const Snapshot& s);
    // On foot, a minigame that wants both triggers let go slowly, as lifting weights does. A key is either down or up, so after it
    // the trigger goes back by itself, and up again from where it is if the key is pressed again. Only after both were held together for a while,
    // and if they are let go at about the same time: a shot ends with its key, also if this is on by mistake.
    void slow_triggers(bool on) { slow_ = on; }
    static constexpr Time trigger_falls = std::chrono::milliseconds(1500), trigger_rises = std::chrono::milliseconds(150), triggers_held = std::chrono::milliseconds(250), triggers_together = std::chrono::milliseconds(300);
    // The game state was unknown for a moment that no update() has seen.
    void game_lost() { known_ = false; }
    // Lets go of everything, for the end or a pause. Returns whether that arrived; if not, call
    // it again. Afterwards update() starts afresh, as after any interruption: walking and
    // steering go on while their key is held, everything else needs a new press.
    bool stop(Time now);
    // The last update() broke off what was going on: a frame did not arrive, or the game state was
    // unknown before. Gestures begun until then must not finish (Input::interrupt).
    [[nodiscard]] bool interrupted() const { return interrupted_; }
    // Where the mouse holds a stick, in a minigame that is played that way. Empty: nowhere.
    [[nodiscard]] std::optional<Vec2> held_stick() const { return held_; }
private:
    // Presses to forget, presses that wait for another button, and held keys that need a new press.
    struct Late { ActionSet ignore, stale; std::array<Action, action_count> needs, within; };  // within: the opener of its layer
    Late layer_presses(const Frame& frame, const Snapshot& s, const PadLayout& layout, const PadLayout::Row& row) const;
    void follow(const Snapshot& s, const Frame& frame, double counts);
    void add_motion(PadState& state, const Snapshot& s, const Frame& frame, const MinigameMotion& motion, const PadLayout& layout, Time now);
    struct Last { Context context; std::uint32_t context_changes; std::string minigame; std::uint64_t config_revision; bool operator==(const Last&) const = default; };
    PadSink& sink_;
    std::optional<FrameReader> reader_;
    PulsedButtons pulses_;
    std::optional<PadLayout::Row> row_;  // the buttons in use in the last frame
    ActionSet stale_;           // held while a layer gave them another button: the same
    ActionSet blocked_;         // held through an interruption: these need a fresh press
    bool known_ = false;        // the game state was recent and matched
    bool interrupted_ = false;
    bool clean_ = false;        // the game has our last frame; if not, neutral must arrive first
    std::optional<Last> last_;  // empty while it may not drive
    // Start afresh with every neutral frame.
    struct Motion {
        StickPosition position;
        StickSpeed speed, map;
        mnk::LookStick camera;
        truekeys::FishingWheel wheel;
        truekeys::Repress repress;
        WheelPull zoom;  // of the map, and of a scope
        WheelPull scroll;  // of the phone
        std::optional<Time> triggers_at;  // when the two levels were sent
        std::optional<Time> one_trigger, together_since;  // since when only one of the two is held, and both
        bool both_triggers = false;       // they were held together, and are not yet back
        double l2 = 0, r2 = 0;
        // The devices whose movement is still in the sticks, and in the wheel.
        std::uint32_t moved_by = 0, turned_by = 0;
    } motion_;
    std::optional<Vec2> held_;
    bool stick_camera_ = true;
    bool slow_ = false;
    void slow_down(PadState& state, bool on, bool left, bool right, Time now);  // left, right: a key for it is held
    bool stepping_ = false, phone_ = false;  // the wheel presses the D-pad; the phone is open
    // Of the buttons themselves: since when each is down for the game. For a tap that is over before the key is up, and the next one
    // waits until the game can have seen it up; a hold may go on after the key.
    static constexpr Time tap_lasts = std::chrono::milliseconds(60), tap_rests = std::chrono::milliseconds(40), hold_lasts = std::chrono::milliseconds(550);
    struct Raw { std::optional<Time> since, ended; unsigned waiting = 0; bool before = false; };
    std::array<Raw, action_count> raw_{};
    LayerSet raw_layers_;
    void shape_raw(ActionSet& down, const PadLayout::Row& row, Time now);
    std::uint64_t steps_seen_ = 0;  // of Snapshot::steps
    std::optional<std::uint32_t> read_from_;  // Snapshot::context_changes, see context_changed()
    std::array<std::optional<Time>, action_count> sent_since_{};  // openers of layers, as the game sees them
};

class AimSink {
public:
    virtual ~AimSink() = default;
    // Total rotation since `epoch` began. A new epoch must not move the camera: it only
    // sets a new starting point. The adapter owns the sign, number range and rebasing.
    virtual bool publish(Angles total, std::uint32_t epoch) = 0;
    virtual bool release() = 0;  // give the camera back to the game
    // Whether publish() can work now. An adapter that has not found its game, or not the version
    // it knows, says Unavailable.
    [[nodiscard]] virtual AimStatus status() const { return AimStatus::Available; }
    [[nodiscard]] virtual AimDelivery delivery() const { return AimDelivery::Unknown; }
};

// Publishes raw aim only while it may drive and the mouse aims. Motion made in between,
// or during a failed call, is dropped, never delivered as a jump.
class AimDriver {
public:
    explicit AimDriver(AimSink& sink) : sink_(sink) {}
    // Not `wanted`: the camera is the game's, and movement in this frame is not for us.
    bool update(const Snapshot& snapshot, const std::optional<GameState>& game, Time now, bool wanted = true);
    // Failed in a row for so long that something else should aim, until the adapter has said
    // anything but Available, or the program stops.
    [[nodiscard]] bool given_up() const { return failures_ >= most_failures; }
    [[nodiscard]] AimStatus status() const { return given_up() ? AimStatus::Failed : sink_.status(); }
    static constexpr int most_failures = 25;  // 0.2 seconds
    bool stop();  // gives the camera back; false: it did not arrive, call it again
    // The counts behind everything handed over so far, also if smoothing still holds some back.
    [[nodiscard]] MouseCounts sent() const { return sent_; }
    [[nodiscard]] AimDelivery delivery() const { return sink_.delivery(); }
private:
    AimSink& sink_;
    MouseCounts sent_;
    std::optional<FrameReader> reader_;
    NativeAimFilter filter_;
    std::uint32_t turned_by_ = 0;  // the devices whose movement may still wait in it
    Angles total_;  // since the epoch began
    std::optional<Time> last_;
    int failures_ = 0;
    std::uint32_t epoch_ = 0;
    bool active_ = false, released_ = false;
};

// One step from the game to the game: ask it, pass on what it says, and send input and aim.
// An adapter needs only a source and two sinks. If the game gives no answer, the last one
// counts until it is too old.
class GameLink {
public:
    GameLink(Input& input, GameStateSource& source, PadSink& pad, AimSink& aim, PadLayout layout)
        : input_(input), source_(source), layout_(std::move(layout)), pad_(pad), aim_(std::in_place, aim) {}
    // Without native aim: the camera turns only if layout.camera says how, with a stick.
    GameLink(Input& input, GameStateSource& source, PadSink& pad, PadLayout layout)
        : input_(input), source_(source), layout_(std::move(layout)), pad_(pad) {}
    // Asks the game and tells the input side, without a frame. For a change that must count
    // before the next keys and movements do.
    void refresh(Time now);
    void wheel_scrolls(std::optional<PadLayout::Stick> stick) { layout_.wheel_scrolls = stick; }
    void wheel_steps(bool yes) { layout_.wheel_steps = yes; }
    void scope(bool yes) { layout_.scope(yes); }
    void slow_triggers(bool on) { pad_.slow_triggers(on); }
    void mouse_turns_in_menus(bool yes) { layout_.menu_stick = yes ? menu_stick_ : std::nullopt; }  // false: the mouse moves a pointer there
    // Call once per controller frame. Returns what each prompt in the game should show.
    std::vector<PromptView> update(Time now);
    // Before the program ends or pauses: a neutral controller, and the camera is the game's.
    // False: something did not arrive, so call it again. update() may follow later.
    bool stop(Time now);
    [[nodiscard]] std::optional<Vec2> held_stick() const { return pad_.held_stick(); }
    // For settings pages: what the adapter can do, and what turned the camera in the last frame.
    [[nodiscard]] AimStatus aim_status() const { return aim_ ? aim_->status() : AimStatus::Unavailable; }
    [[nodiscard]] AimRoute aim_in_use() const { return route_; }
    [[nodiscard]] AimDelivery aim_delivery() const { return aim_ ? aim_->delivery() : AimDelivery::NoInterface; }
    // From now on `recorder` gets what a native camera would, whatever turns the real one.
    void measure(AimSink& recorder) { measured_.emplace(recorder); }
    [[nodiscard]] MouseCounts measured_counts() const { return measured_ ? measured_->sent() : MouseCounts{}; }
    [[nodiscard]] MouseCounts game_counts() const { return aim_ ? aim_->sent() : MouseCounts{}; }  // handed to the adapter
private:
    [[nodiscard]] bool mouse_aims(const Snapshot& s, Time now) const;  // and points at no wheel
    [[nodiscard]] AimRoute route(const Snapshot& s, Time now) const;
    void ask(Time now);
    Input& input_;
    GameStateSource& source_;
    PadLayout layout_;
    std::optional<PadLayout::Stick> menu_stick_ = layout_.menu_stick;
    std::optional<GameState> game_;
    PadDriver pad_;
    std::optional<AimDriver> aim_, measured_;
    AimRoute route_ = AimRoute::None;
    PromptResolver prompts_;
};

}  // namespace kbm
