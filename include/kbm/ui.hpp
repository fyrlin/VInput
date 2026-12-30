// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The one structure a UI needs. See docs/UI-CONTRACT.md.
#include "kbm/config.hpp"
#include "kbm/snapshot.hpp"
#include <optional>
#include <string>
#include <vector>

namespace kbm {

inline constexpr int ui_schema_version = 2;

// One key to press on the way to an action.
struct PromptStep {
    Binding binding;    // with `with`: that key first, then this one
    bool keep = false;  // hold it down during the steps that follow
    bool operator==(const PromptStep&) const = default;
};

struct UiBinding {
    Scope scope;
    Action action;
    std::vector<Binding> keys;  // in order of preference; empty means unbound
    bool held = false;
    bool toggled = false;  // on until pressed again
    bool usable = false;   // one of the keys does it now; false: a layer in front took them
};
struct UiPrompt {
    Action action;
    std::optional<Key> key;        // if one key does it with a press
    std::vector<PromptStep> path;  // how to do it now; empty: impossible
    bool visible = false;  // false: keep it off screen (controller active or unfocused)
    PromptState state = PromptState::Idle;
    Time hold{0};
    double progress = 0;
    std::uint32_t completions = 0;  // running total; a change means "just completed"
};
struct UiState {
    std::uint64_t revision = 0;
    std::uint64_t config_revision = 0;
    Time time{0};
    Device device = Device::Controller;
    Context context = Context::Gameplay;
    bool focused = true;
    bool ads = false;
    LayerSet layers;  // open now
    Pressure pressure;
    Vec2 move;
    double steer = 0;
    Cursor cursor;
    std::vector<UiBinding> bindings;  // of the context, then of each open layer
    std::vector<UiPrompt> prompts;    // in the order they were shown
    Radial radial;
    Capture capture;
};

// The keys to press now for an action, layers included, in order. Empty: no way. Every
// prompt display uses this, so that none can disagree. A hold needs a key that can be held.
std::vector<PromptStep> prompt_path(const Config& config, const Snapshot& now, Action action, Time hold);
std::size_t keys_in(const std::vector<PromptStep>& path);
std::optional<Key> single_key(const std::vector<PromptStep>& path);
UiState make_ui_state(const Snapshot& snapshot, const Config& config);
std::string_view prompt_state_id(PromptState state);
// One line of JSON, for prototypes and logs.
std::string to_json(const UiState& state);

}  // namespace kbm
