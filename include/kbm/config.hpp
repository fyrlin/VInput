// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Versioned user configuration: settings, bindings, validation and text format.
#include "kbm/types.hpp"
#include <string>
#include <vector>

namespace kbm {

inline constexpr int config_version = 2;  // version 1 is still read
inline constexpr std::size_t max_bindings_per_action = 4;

struct MouseSettings {
    double degrees_per_count = 0.022;  // camera degrees per mouse count at sensitivity 1
    double sensitivity = 1.0;          // multiplier
    double ads_sensitivity = 1.0;      // extra multiplier while aiming down sights
    double vertical_scale = 1.0;       // pitch relative to yaw
    bool invert_x = false;
    bool invert_y = false;
    double vehicle_sensitivity = 1.0;  // extra multiplier in vehicles
    double cursor_speed = 1.0;  // pixels per count on a 1080-line viewport; scales with height
    double radial_counts = 150;  // counts from the centre to the edge of a radial menu
    bool operator==(const MouseSettings&) const = default;
};

struct DeviceSettings {
    // Net mouse travel, within one window, needed to take over from the controller.
    int mouse_threshold_counts = 12;
    int mouse_window_ms = 100;
    // After any switch, mouse motion and sticks cannot switch back for this long.
    // Deliberate presses (keys, mouse buttons, wheel, pad buttons) always can.
    int cooldown_ms = 250;
    // The stick claims at `enter`, and must drop below `release` before it can claim again.
    double stick_enter = 0.35;
    double stick_release = 0.20;
    bool operator==(const DeviceSettings&) const = default;
};

struct GestureSettings {
    int hold_ms = 220;     // a press this long is a hold, a shorter one is short
    int pulse_ms = 120;    // how long a short press or a click acts
    int drag_counts = 30;  // mouse travel (|x| + |y|) above which a click is a drag
    bool operator==(const GestureSettings&) const = default;
};
struct AnalogSettings {
    int pressure_counts = 500;     // mouse travel from an empty to a full trigger
    double precise = 0.35;         // how far "Move slowly" pushes the stick
    int stick_counts = 400;        // mouse travel from the centre to the edge of a stick
    double stick_sensitivity = 1;  // for minigames where the mouse turns or bends something
    bool operator==(const AnalogSettings&) const = default;
};

enum class AimBackend : std::uint8_t { Auto, Stick, Native };
std::string_view aim_backend_id(AimBackend backend);
std::optional<AimBackend> parse_aim_backend(std::string_view id);

struct AimSettings {
    AimBackend backend = AimBackend::Auto;  // preference, independent of adapter availability
    bool operator==(const AimSettings&) const = default;
};

struct NativeAimSettings {
    double smoothing_ms = 0;  // exponential time constant, zero passes movement through
    double acceleration = 0;  // extra gain per 1000 counts/s, total gain capped at 4
    bool operator==(const NativeAimSettings&) const = default;
};

// The mouse on the right stick: how the game answers it. The defaults were measured by others
// on 01.002.001, with these settings in the game: deadzone 0, sensitivities at their maximum,
// free aim, standard response curve. docs/MOUSE-TO-STICK.md
struct StickAimSettings {
    double turn_speed = 210, vertical_speed = 134;  // degrees per second with the stick at its edge
    double aim_turn_speed = 214, aim_vertical_speed = 137;  // while aiming
    double deadzone = 0.01;       // of the game, as part of the stick's way
    bool game_curve = true;       // the measured curves; otherwise the next two
    double curve = 3, aim_curve = 2.25;  // the turn grows with this power of the stick
    bool undo_snapping = true;    // the game bends directions close to horizontal and vertical
    double speed_ramp = 8.4;      // how fast the game lets a turn grow, per second; 0: at once
    double smoothing_ms = 33.4;   // average over this time; best is one frame of the game, or a little more
    double carry_ms = 100;        // how much of a turn faster than the stick allows may follow
    bool operator==(const StickAimSettings&) const = default;
};

// Which default keys the player starts from. Compact needs no number pad.
enum class KeyboardLayout : std::uint8_t { Standard, Compact, Count };
inline constexpr std::size_t layout_count = static_cast<std::size_t>(KeyboardLayout::Count);
std::string_view layout_id(KeyboardLayout layout);
std::string_view layout_label(KeyboardLayout layout);
std::optional<KeyboardLayout> parse_layout(std::string_view id);

struct Config {
    KeyboardLayout layout = KeyboardLayout::Standard;
    MouseSettings mouse;
    DeviceSettings device;
    GestureSettings gestures;
    AnalogSettings analog;
    AimSettings aim;
    NativeAimSettings native_aim;
    StickAimSettings stick_aim;
    std::array<std::array<std::vector<Binding>, action_count>, scope_count> bindings;
    // What the player set. Everything else follows the defaults, also when those change.
    std::array<ActionSet, scope_count> own;

    [[nodiscard]] const std::vector<Binding>& keys(Scope s, Action a) const { return bindings.at(index(s)).at(index(a)); }
    // To change them. Marks the action as set by the player, even if the keys equal the default.
    std::vector<Binding>& edit(Scope s, Action a) {
        own.at(index(s)).set(index(a));
        return bindings.at(index(s)).at(index(a));
    }
    bool operator==(const Config&) const = default;
};

Config default_config(KeyboardLayout layout = KeyboardLayout::Standard);
// Everything the player did not set gets the default keys of that layout.
Config switch_layout(const Config& config, KeyboardLayout layout);
// Back to the default keys: one action, or without one everything in that scope.
Config reset_bindings(const Config& config, Scope scope, std::optional<Action> action = {});

enum class Severity : std::uint8_t { Warning, Error };
enum class IssueCode : std::uint8_t {
    Io, Syntax, Version, UnknownName, Duplicate, OutOfRange,
    NotAvailable,    // action does not exist in that context
    BadTrigger,      // the key cannot be used that way there
    TooManyKeys,
    Conflict,        // one key drives several actions at the same time in one context (warning)
    NeedsNumpad,     // compact layout, but the preferred key is on the number pad (warning)
    WheelCannotHold, // wheel bound to an action that must be held (warning)
    LayerUnreachable,// the action that opens a layer has no key there (warning)
    EssentialUnbound // no way to pause, select or go back
};
struct Issue {
    Severity severity;
    IssueCode code;
    std::string message;
    int line = 0;  // 1-based; 0 when the issue is not tied to a line
    // Where it is, as far as that applies.
    std::string setting{};  // such as "mouse.sensitivity"
    std::optional<Scope> context{};  // or a layer
    std::optional<Action> action{};
    std::optional<Key> key{};
    std::vector<Action> actions{};  // the actions sharing a key
};
bool has_errors(const std::vector<Issue>& issues);

std::vector<Issue> validate(const Config& config);

bool action_essential(Action action, Scope scope);  // must keep at least one key

// Conflicts are always warnings: sharing a key is the player's choice.
// Short with hold and click with drag exclude each other, so they share a key without conflict.
// So do a few pairs that belong to one key because the game decides, such as throw and greet.
struct Conflict { Scope context; Key key; std::vector<Action> actions; };
std::vector<Conflict> find_conflicts(const Config& config);

// Edits one binding on a copy. `slot` replaces that key, or appends when it equals the
// number of keys. No key removes the slot. A key the action already has moves to `slot`,
// whatever its trigger was.
struct RebindResult {
    Config config;                    // unchanged when !ok()
    std::vector<Issue> issues;        // from validating the edited config
    std::vector<Conflict> conflicts;  // only those involving the new key in this context
    [[nodiscard]] bool ok() const { return !has_errors(issues); }
};
RebindResult rebind(const Config& config, Scope context, Action action, std::size_t slot,
                    std::optional<Binding> key);

struct ParseResult {
    Config config;  // the defaults whenever ok() is false
    std::vector<Issue> issues;
    int version = 0;  // what the text says it is; 0 if it does not say
    [[nodiscard]] bool ok() const { return !has_errors(issues); }
};
// Settings missing from the text keep their default value, and actions the default keys of
// the file's layout (standard if it names none). In a version 1 file, an action that has the
// default keys of that version counts as not set by the player; anything else is the player's.
ParseResult parse_config(std::string_view text);
// Writes the settings and the bindings the player set. With `all`, the others follow as
// comments, for reading.
std::string serialize_config(const Config& config, bool all = false);

// The bindings of one configuration by key, for fast lookup.
// In one context or layer. Any more are ignored; nobody can want that many.
inline constexpr std::size_t max_actions_per_key = 16;
struct KeyMap {
    struct Entry { Action action; Binding binding; };
    std::array<std::array<std::vector<Entry>, key_count>, scope_count> entries;
    explicit KeyMap(const Config& config);
    [[nodiscard]] const std::vector<Entry>& at(Scope s, Key k) const { return entries[index(s)][index(k)]; }
};

inline constexpr std::size_t max_config_file = 256 * 1024;
ParseResult load_config_file(const std::string& path);  // refuses anything larger
bool config_file_exists(const std::string& path);
// Writes a sibling temporary file of its own, then renames it, so neither a crash nor a
// power cut leaves half a configuration. Refuses to save a config that has errors.
// Replacing a version 1 file keeps that as PATH.v1, or PATH.v1.2 and so on if there is a
// different one already. If it cannot be kept, nothing is written.
std::vector<Issue> save_config_file(const Config& config, const std::string& path);

}  // namespace kbm
