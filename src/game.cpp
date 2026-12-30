// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/game.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace kbm {
PadLayout::Row PadLayout::row(Context context, std::string_view minigame, const LayerSet& open) const {
    if (context == Context::Minigame)
        if (const auto it = minigames.find(minigame); it != minigames.end()) return it->second;
    auto out = contexts.at(index(context));
    for (std::size_t l = 0; l < layer_count; ++l) {
        const auto it = open[l] ? layers.find({context, static_cast<Layer>(l)}) : layers.end();
        if (it == layers.end()) continue;
        for (std::size_t a = 0; a < action_count; ++a)
            if (!it->second[a].empty()) out[a] = it->second[a];
    }
    return out;
}
bool PadLayout::in_layer(Context context, Layer layer, Action action) const {
    const auto it = layers.find({context, layer});
    return it != layers.end() && !it->second.at(index(action)).empty();
}
bool PadLayout::covered(Context context, const Row& row, const LayerSet& open, Action action) const {
    if (action_resumes(action)) return false;
    for (const auto menu : {Layer::Radio, Layer::RadioCategories, Layer::WeaponWheel}) {
        const auto it = open[index(menu)] ? layers.find({context, menu}) : layers.end();
        if (it == layers.end() || layer_opener(menu) == action || !it->second[index(action)].empty()) continue;
        // The buttons themselves are there in every menu, and say nothing about what it uses.
        for (std::size_t a = 0; a < action_count; ++a)
            if (!is_raw(static_cast<Action>(a)) && (it->second[a].set & row[index(action)].set).any()) return true;
    }
    return false;
}

std::vector<SharedButton> shared_buttons(const PadLayout& layout, Context context, std::string_view minigame) {
    const auto row = layout.row(context, minigame);
    std::vector<SharedButton> out;
    for (std::size_t o = 0; o < pad_output_count; ++o) {
        SharedButton shared{static_cast<PadOutput>(o), {}};
        for (std::size_t a = 0; a < action_count; ++a)
            if (action_performable(static_cast<Action>(a), context) && row[a].has(shared.button)) shared.actions.push_back(static_cast<Action>(a));
        if (shared.actions.size() > 1) out.push_back(std::move(shared));
    }
    return out;
}

std::array<std::optional<Binding>, pad_output_count> button_keys(const Config& config, const PadLayout& layout, Context context,
                                                                 std::optional<Layer> open) {
    std::array<std::optional<Binding>, pad_output_count> out;
    LayerSet layers;
    if (open) {
        if (!(layer_contexts(*open) & in(context))) return out;
        layers.set(index(*open));
    }
    const auto row = layout.row(context, "", layers);
    struct Use { Action action; Binding binding; };
    std::array<std::vector<Use>, key_count> uses;
    const auto collect = [&](Scope scope, const std::array<bool, key_count>& taken) {
        for (std::size_t a = 0; a < action_count; ++a) {
            const auto action = static_cast<Action>(a);
            if (!action_available(action, scope)) continue;
            for (const auto& b : config.keys(scope, action))
                if (index(b.key) < key_count && !taken[index(b.key)]) uses[index(b.key)].push_back({action, b});
        }
    };
    std::array<bool, key_count> taken{};
    if (open) {
        collect(*open, taken);
        for (std::size_t k = 0; k < key_count; ++k) taken[k] = !uses[k].empty();
    }
    collect(context, taken);

    // The keys of an action, in the player's order: those of the open menu first.
    const auto in_order = [&](Action action) {
        std::vector<std::pair<Key, const std::vector<Use>*>> keys;
        const auto add = [&](Scope scope, bool below) {
            if (action_available(action, scope))
                for (const auto& b : config.keys(scope, action))
                    if (index(b.key) < key_count && !(below && taken[index(b.key)])) keys.emplace_back(b.key, &uses[index(b.key)]);
        };
        if (open) add(*open, false);
        add(context, true);
        return keys;
    };
    std::array<std::size_t, pad_output_count> best{};
    for (std::size_t a = 0; a < action_count; ++a)  // the first action wins between equals
        for (const auto& [key, meanings] : in_order(static_cast<Action>(a))) {
            const auto& all = *meanings;
            // A notch of the wheel cannot be held, and two buttons at once are no picture of one.
            if (is_wheel(key) || row[a].set.count() != 1) continue;
            std::size_t o = 0;
            while (!row[a].set[o]) ++o;
            // Down for as long as the key is: a plain press, or a tap and a hold that both press it.
            bool press = false, tap = false, hold = false, clean = true;
            for (const auto& u : all) {
                if (u.binding.with != Key::Count) { clean = false; continue; }
                if (layout.covered(context, row, layers, u.action)) continue;
                const auto& sends = row[index(u.action)];
                if (sends.empty()) continue;
                if (sends.set != row[a].set) { clean = false; continue; }
                press |= u.binding.trigger == Trigger::Press;
                tap |= u.binding.trigger == Trigger::Short;
                hold |= u.binding.trigger == Trigger::Hold;
            }
            if (!clean || !(press || (tap && hold)) || all.size() <= best[o]) continue;
            best[o] = all.size();  // the key with the most of the button's meanings
            out[o] = Binding{key};
        }
    // What keeps the menu open stays down, and opposite directions cancel each other.
    if (const auto opener = open ? layer_opener(*open) : std::nullopt)
        for (const auto& [one, other] : {std::pair{PadOutput::Left, PadOutput::Right}, {PadOutput::Up, PadOutput::Down}}) {
            if (row[index(*opener)].has(one)) out[index(other)].reset();
            if (row[index(*opener)].has(other)) out[index(one)].reset();
        }
    return out;
}

std::optional<PadLayout::Stick> PadLayout::mouse_on(Context context, std::string_view minigame) const {
    if (context == Context::Map) return map_stick;
    if (context == Context::Menu) return menu_stick;
    if (context == Context::Minigame) {
        const auto moves = motion(context, minigame);
        return moves.mouse == MinigameMotion::Mouse::Nothing ? std::nullopt : std::optional(moves.mouse_stick);
    }
    return camera && has_aim(context) ? std::optional(camera->stick) : std::nullopt;
}

MinigameMotion PadLayout::motion(Context context, std::string_view minigame) const {
    if (context == Context::Minigame)
        if (const auto it = motions.find(minigame); it != motions.end()) return it->second;
    return {};
}
const std::map<std::string, MinigameMotion, std::less<>>& minigame_motions() {
    using M = MinigameMotion;
    static const std::map<std::string, M, std::less<>> all = [] {
        std::map<std::string, M, std::less<>> m;
        m["cable"] = {.mouse = M::Mouse::StickSpeed};
        m["fishing"] = {.wheel_turns = M::Stick::Right};
        m["fishing_fight"] = {.wheel_turns = M::Stick::Right, .turn_faster = true};
        m["gym"] = {.new_press_each_repetition = true};
        m["hotwire"] = {.mouse = M::Mouse::StickPosition};
        m["lockpicking"] = {.mouse = M::Mouse::StickPosition};
        m["pool"] = {.mouse = M::Mouse::StickSpeed};
        m["safe_drill"] = {.split_triggers = true};
        return m;
    }();
    return all;
}

std::optional<GameState> AssumableSource::poll(Time now) {
    auto state = observed_ ? observed_->poll(now) : std::nullopt;
    if (assumed_ && lasts_ == Lasts::UntilCleared) state.reset();  // facts about another context would mislead
    if (is_fresh(state, now) && state->context) assumed_.reset();
    const bool ended = std::exchange(ended_, false) && !assumed_;
    if (!assumed_ && !(ended && !is_fresh(state, now))) {
        if (back_ && is_fresh(state, now) && state->context) {
            state->by_hand = true;
            back_ = false;
        }
        return state;
    }
    if (!is_fresh(state, now)) state.emplace();
    state->time = now;
    state->context = assumed_;
    state->origin = Origin::Assumed;
    state->minigame.reset();
    if (assumed_ == Context::Minigame && !minigame_.empty()) state->minigame = minigame_;
    return state;
}

bool is_fresh(const std::optional<GameState>& game, Time now) {
    return game && game->time <= now && now - game->time <= game_state_lifetime;
}

void apply_game_state(Input& input, const std::optional<GameState>& game, Time now) {
    if (!is_fresh(game, now)) {
        input.set_ads(std::nullopt, now);
        input.set_facts({}, now);
        input.set_aim_scale(1, now);
        return;
    }
    if (game->context) input.set_context(*game->context, now, game->origin == Origin::Assumed || game->by_hand);
    input.set_ads(game->ads, now);
    input.set_facts(game->facts, now);
    if (!input.set_aim_scale(game->aim_scale.value_or(1), now)) input.set_aim_scale(1, now);
    if (game->viewport) input.set_viewport(game->viewport->x, game->viewport->y, now);
}

std::string_view original_reason_id(OriginalReason reason) {
    switch (reason) {
        case OriginalReason::None: return "none";
        case OriginalReason::ControllerActive: return "controller_active";
        case OriginalReason::Unfocused: return "unfocused";
        case OriginalReason::CaptureWaiting: return "capture_waiting";
        case OriginalReason::NoGameState: return "no_game_state";
        case OriginalReason::ContextUnknown: return "context_unknown";
        case OriginalReason::ContextMismatch: return "context_mismatch";
        case OriginalReason::ActionUnknown: return "action_unknown";
        case OriginalReason::ActionUnavailable: return "action_unavailable";
        case OriginalReason::ButtonMismatch: return "button_mismatch";
        case OriginalReason::DuplicateId: return "duplicate_id";
        case OriginalReason::Unbound: return "unbound";
        case OriginalReason::PathTooLong: return "path_too_long";
        case OriginalReason::StateAssumed: return "state_assumed";
    }
    return "none";
}

std::vector<PromptView> PromptResolver::update(const InputView& view, const PadLayout& layout,
                                               const std::optional<GameState>& game, Time now) {
    std::vector<PromptView> out;
    if (!game || !game->prompts) { tracked_.clear(); return out; }
    const auto& s = view.snapshot;
    const auto common = [&] {
        if (!is_fresh(game, now)) return OriginalReason::NoGameState;
        if (!s.focused) return OriginalReason::Unfocused;
        if (s.device != Device::KeyboardMouse) return OriginalReason::ControllerActive;
        if (s.capture.waiting) return OriginalReason::CaptureWaiting;
        if (!game->context) return OriginalReason::ContextUnknown;
        if (*game->context != s.context) return OriginalReason::ContextMismatch;
        if (game->origin != Origin::Observed) return OriginalReason::StateAssumed;
        return OriginalReason::None;
    }();
    const auto& prompts = *game->prompts;
    const auto row = layout.row(s.context, game->minigame.value_or(""), s.layers);

    if (std::pair scene{s.context_changes, game->minigame.value_or("")}; scene_ != scene) {
        scene_ = std::move(scene);
        tracked_.clear();
    }
    if (config_revision_ != s.config_revision) {  // a press before new bindings is not a press of them
        config_revision_ = s.config_revision;
        for (auto& [id, t] : tracked_) {
            t.seen = mark_presses(s, t.action);
            t.start.reset();
        }
    }

    std::map<std::uint32_t, Tracked> seen;
    for (const auto& p : prompts) {
        PromptView v{.id = p.id, .key = {}, .path = {}, .reason = common, .action = p.action, .state = PromptState::Idle,
                     .hold = std::max(p.hold, Time{0})};
        const auto refuse = [&](OriginalReason why) { if (v.reason == OriginalReason::None) v.reason = why; };
        if (std::count_if(prompts.begin(), prompts.end(), [&](const auto& q) { return q.id == p.id; }) > 1)
            refuse(OriginalReason::DuplicateId);
        if (!p.action || index(*p.action) >= action_count) {
            refuse(OriginalReason::ActionUnknown);
        } else if (!action_performable(*p.action, s.context)) {
            refuse(OriginalReason::ActionUnavailable);
        } else if (!row[index(*p.action)].has(p.button) || layout.covered(s.context, row, s.layers, *p.action)) {
            refuse(OriginalReason::ButtonMismatch);  // pressing our key would not press this button
        } else {
            v.path = prompt_path(*view.config, s, *p.action, v.hold);
            if (v.path.empty()) refuse(OriginalReason::Unbound);
            else if (keys_in(v.path) > 2) refuse(OriginalReason::PathTooLong);
            v.key = single_key(v.path);
        }
        if (v.reason != OriginalReason::None) {
            v.key.reset();
            v.path.clear();
            out.push_back(v);
            continue;
        }

        const auto a = index(*p.action);
        auto it = tracked_.find(p.id);
        // A press made before this prompt appeared, or for another action, does not count.
        Tracked t = it != tracked_.end() && it->second.action == *p.action
                        ? it->second : Tracked{*p.action, mark_presses(s, *p.action)};
        const auto fresh = presses_since(s, *p.action, t.seen);
        const auto pressed = fresh.count;
        // An interruption: a hold that ended there does not count.
        if (t.start && press_cancelled(s, t.press)) t.start.reset();
        const auto seen_before = t.seen.number;
        t.seen = mark_presses(s, *p.action);
        const bool shared = std::count_if(prompts.begin(), prompts.end(), [&](const auto& q) { return q.action == p.action; }) > 1;
        if (!p.enabled || shared) {
            t.start.reset();
            if (!p.enabled) v.state = PromptState::Disabled;
        } else {
            // Each press is measured by itself, also when several came and went since last time.
            const auto listed = [&](std::uint64_t number) -> const Press* {
                const auto& r = s.recent[number % recent_presses];
                return r.number == number ? &r : nullptr;
            };
            const auto measure = [&] {
                const bool down = s.held[a] && s.last_press[a] == t.press;
                const auto* r = listed(t.press);
                // Long gone and followed by others: when it ended is not known, so it does not count.
                const auto end = down ? s.time : r && r->released ? *r->released : s.last_press[a] == t.press ? s.released_at[a] : *t.start;
                const auto elapsed = end - *t.start;
                if (!t.counted && elapsed >= v.hold) { t.counted = true; ++t.completions; }
                return std::pair{down, elapsed};
            };
            if (t.start) measure();  // a newer press may replace it below
            if (pressed) {
                if (v.hold == Time{0}) t.completions += pressed;
                else for (const auto& r : s.recent)
                    if (r.number > seen_before && r.number != fresh.latest && r.action == *p.action && !r.cancelled &&
                        r.number > s.cancelled.all && r.released && *r.released - r.pressed >= v.hold) t.completions += r.count;
                t.press = fresh.latest;
                t.start = listed(t.press) ? listed(t.press)->pressed : s.pressed_at[a];
                t.counted = v.hold == Time{0};
            }
            if (t.start) {
                const auto [down, elapsed] = measure();
                if (down) {
                    // Once finished it stays so until release, even if the game then changes the time.
                    v.progress = t.counted || v.hold == Time{0} ? 1. : std::min(1., static_cast<double>(elapsed.count()) / static_cast<double>(v.hold.count()));
                    v.state = v.progress >= 1 ? PromptState::Completed : PromptState::Holding;
                } else {
                    t.start.reset();
                }
            }
        }
        v.completions = t.completions;
        seen.emplace(p.id, t);
        out.push_back(v);
    }
    tracked_ = std::move(seen);
    return out;
}
}  // namespace kbm
