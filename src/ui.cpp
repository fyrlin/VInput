// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/ui.hpp"
#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>

namespace kbm {
namespace {
// Works out what the keys would do, without pressing any. Follows Input: see its find(),
// press_key() and update_layers().
struct Walk {
    const Config* config;
    Context context;
    LayerSet open;
    KeySet now;   // down already
    KeySet down;  // kept down on the way
    std::vector<PromptStep> steps;
    bool aim_refused = false;  // the game says it does not aim, whatever is held

    [[nodiscard]] bool is_open(Layer l) const { return open[index(l)]; }
    // Calls f(action, binding) for what this key does in this scope with these keys down.
    template <class F> bool each_use(Scope scope, Key key, const KeySet& held, F f) const {
        const auto& actions = config->bindings[index(scope)];
        bool found = false;
        std::size_t uses = 0;
        for (const bool combined : {true, false}) {
            for (std::size_t a = 0; a < action_count; ++a)
                for (const auto& b : actions[a])
                    if (b.key == key && (b.with != Key::Count) == combined && (!combined || held[index(b.with)])) {
                        found = true;
                        if (is_open(Layer::WeaponWheel) && ended_by_wheel(static_cast<Action>(a))) continue;
                        if (uses++ < max_actions_per_key) f(static_cast<Action>(a), b);
                    }
            if (found) break;
        }
        return found;
    }
    // The same in the frontmost scope that uses the key.
    template <class F> void each_effect(Key key, F f) const {
        const auto held = down | now;
        for (std::size_t l = layer_count; l-- > 0;)
            if (open[l] && each_use(static_cast<Layer>(l), key, held, [&](Action a, const Binding& b) { f(Scope(static_cast<Layer>(l)), a, b); })) return;
        each_use(context, key, held, [&](Action a, const Binding& b) { f(Scope(context), a, b); });
    }
    [[nodiscard]] bool reaches(Scope scope, Action action, const Binding& binding) const {
        if (index(binding.key) >= key_count || down[index(binding.key)]) return false;
        bool found = false, wheel = false;
        each_effect(binding.key, [&](Scope s, Action a, const Binding& b) {
            found = found || (s == scope && a == action && b == binding);
            // A tap ends before a hold begins.
            const bool tap = binding.trigger == Trigger::Short || binding.trigger == Trigger::Click;
            wheel = wheel || (a == Action::Inventory && !(tap && b.trigger == Trigger::Hold));
        });
        return found && !(wheel && ended_by_wheel(action));
    }
    void open_layer(Layer l) {
        const auto mouse_down = [&](auto also) {
            for (std::size_t k = index(Key::MouseLeft); k <= index(Key::Mouse5); ++k)
                if ((now | down)[k] && also(static_cast<Key>(k))) return true;
            return false;
        };
        if (!(layer_contexts(l) & in(context))) return;
        if (l == Layer::Aim && (aim_refused || is_open(Layer::WeaponWheel))) return;
        if (l == Layer::RadioCategories && !is_open(Layer::Radio)) return;
        if (l == Layer::Radio && context == Context::Gameplay && is_open(Layer::Aim)) return;  // see Input::update_layers
        if (l == Layer::Talk && mouse_down([](Key) { return true; })) return;
        open.set(index(l));
        if (l == Layer::WeaponWheel) open.reset(index(Layer::Aim));
        if (l == Layer::Radio && mouse_down([&](Key k) {
                bool taken = false;
                each_effect(k, [&](Scope s, Action a, const Binding& b) {
                    taken = taken || (s == Scope(Layer::Radio) && a == Action::RadioCategory && b.trigger == Trigger::Press); });
                return taken; }))
            open.set(index(Layer::RadioCategories));
    }
    // Presses the key and keeps it down, or releases it again. False: what follows would
    // depend on how long the player takes, so nobody can be told to do it.
    bool press(Key key, bool keep, bool waits) {
        bool certain = true;
        std::vector<std::pair<Layer, bool>> changes;  // a toggle, or while the key is down
        each_effect(key, [&](Scope, Action a, const Binding& b) {
            for (std::size_t l = 0; l < layer_count; ++l) {
                const auto layer = static_cast<Layer>(l);
                if (layer_opener(layer) != a || !(layer_contexts(layer) & in(context))) continue;
                const bool toggles = b.trigger == Trigger::Toggle;
                if (!toggles && (!keep || b.trigger == Trigger::Short || b.trigger == Trigger::Click || b.trigger == Trigger::Drag ||
                                 (b.trigger == Trigger::Hold && !waits))) certain = false;
                changes.emplace_back(layer, toggles);
            }
        });
        if (!certain) return false;
        if (keep) down.set(index(key));
        for (const auto& [layer, toggles] : changes) {
            if (!toggles || !is_open(layer)) { open_layer(layer); continue; }
            open.reset(index(layer));
            if (layer == Layer::Radio) open.reset(index(Layer::RadioCategories));
        }
        return true;
    }
};
bool can_hold(const Binding& b) {
    if (b.trigger == Trigger::Toggle) return true;
    return !is_wheel(b.key) && b.trigger != Trigger::Short && b.trigger != Trigger::Click;
}
bool take_step(Walk& w, Scope scope, Action action, bool hold, bool opens) {
    for (const auto& b : w.config->keys(scope, action)) {
        if (hold && !can_hold(b)) continue;
        auto next = w;
        if (b.with != Key::Count && !next.down[index(b.with)] && !next.now[index(b.with)] && !next.press(b.with, true, false)) continue;
        if (!next.reaches(scope, action, b)) continue;
        const bool keep = opens && b.trigger != Trigger::Toggle;
        next.steps.push_back({b, keep});
        if (opens && !next.press(b.key, keep, b.trigger == Trigger::Hold)) continue;
        w = std::move(next);
        return true;
    }
    return false;
}
std::optional<Walk> walk(const Walk& from, Action action, bool hold, bool opens, int depth) {
    for (std::size_t s = scope_count; s-- > 0;) {
        const auto scope = Scope::at(s);
        if (scope.is_layer() ? !from.is_open(scope.layer()) : scope != Scope(from.context)) continue;
        auto w = from;
        if (take_step(w, scope, action, hold, opens)) return w;
    }
    std::optional<Walk> best;
    for (std::size_t l = layer_count; depth > 0 && l-- > 0;) {
        const auto layer = static_cast<Layer>(l);
        const auto opener = layer_opener(layer);
        if (from.open[l] || !opener || !action_available(action, layer) || !(layer_contexts(layer) & in(from.context))) continue;
        if (layer == Layer::Aim && from.is_open(Layer::WeaponWheel)) continue;
        if (*opener == action) continue;
        auto w = walk(from, *opener, true, true, depth - 1);
        if (!w || !w->is_open(layer) || !take_step(*w, layer, action, hold, opens)) continue;
        if (!best || w->steps.size() < best->steps.size()) best = std::move(w);
    }
    return best;
}
}  // namespace

std::vector<PromptStep> prompt_path(const Config& config, const Snapshot& now, Action action, Time hold) {
    if (index(action) >= action_count) return {};
    const auto found = walk({&config, now.context, now.layers, now.keys, {}, {}, now.game_ads == false}, action, hold > Time{0}, false, 2);
    return found ? found->steps : std::vector<PromptStep>{};
}
std::size_t keys_in(const std::vector<PromptStep>& path) {
    std::size_t n = 0;
    for (const auto& s : path) n += s.binding.with == Key::Count ? 1 : 2;
    return n;
}
std::optional<Key> single_key(const std::vector<PromptStep>& path) {
    if (keys_in(path) != 1) return {};
    const auto& b = path.front().binding;
    if (b.trigger == Trigger::Hold || b.trigger == Trigger::Drag) return {};
    return b.key;
}

UiState make_ui_state(const Snapshot& s, const Config& config) {
    UiState ui;
    ui.revision = s.revision;
    ui.config_revision = s.config_revision;
    ui.time = s.time;
    ui.device = s.device;
    ui.context = s.context;
    ui.focused = s.focused;
    ui.ads = s.ads;
    ui.layers = s.layers;
    ui.pressure = s.pressure;
    ui.move = s.move;
    ui.steer = s.steer;
    ui.cursor = s.cursor;
    ui.radial = s.radial;
    ui.capture = s.capture;
    const Walk now{&config, s.context, s.layers, s.keys, {}, {}, s.game_ads == false};
    for (std::size_t i = 0; i < scope_count; ++i) {
        const auto scope = Scope::at(i);
        if (scope.is_layer() ? !s.layers[index(scope.layer())] : scope != Scope(s.context)) continue;
        for (std::size_t a = 0; a < action_count; ++a) {
            const auto action = static_cast<Action>(a);
            if (!action_available(action, scope)) continue;
            const auto& keys = config.keys(scope, action);
            ui.bindings.push_back({scope, action, keys, s.held[a], s.toggled[a],
                                   std::any_of(keys.begin(), keys.end(), [&](const Binding& b) { return now.reaches(scope, action, b); })});
        }
    }
    for (std::size_t i = 0; i < s.prompt_count; ++i) {
        const auto& p = s.prompts[i];
        auto path = prompt_path(config, s, p.action, p.hold);
        ui.prompts.push_back({p.action, single_key(path), path, s.focused && s.device == Device::KeyboardMouse, p.state, p.hold,
                              p.progress, s.completions[index(p.action)]});
    }
    return ui;
}

std::string_view prompt_state_id(PromptState state) {
    switch (state) {
        case PromptState::Idle: return "idle";
        case PromptState::Holding: return "holding";
        case PromptState::Completed: return "completed";
        case PromptState::Disabled: return "disabled";
    }
    return "idle";
}

// Every string below comes from the fixed tables in types.hpp, which contain no
// characters that need JSON escaping. A test enforces that.
std::string to_json(const UiState& ui) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision(10);
    const auto flag = [](bool b) { return b ? "true" : "false"; };
    const auto key = [&](Key k) {
        if (index(k) >= key_count) out << "null";
        else out << "{\"name\":\"" << key_name(k) << "\",\"glyph\":\"" << key_glyph(k) << "\"}";
    };
    const auto binding = [&](const Binding& b) {
        out << "\"name\":\"" << key_name(b.key) << "\",\"glyph\":\"" << key_glyph(b.key) << "\",\"on\":\"" << trigger_id(b.trigger)
            << "\",\"with\":";
        key(b.with);
    };
    const auto action = [&](Action a) {
        out << "{\"action\":\"" << action_id(a) << "\",\"label\":\"" << action_label(a) << "\",";
    };
    out << "{\"schema\":" << ui_schema_version << ",\"revision\":" << ui.revision
        << ",\"config_revision\":" << ui.config_revision << ",\"time_us\":" << ui.time.count()
        << ",\"device\":\"" << device_id(ui.device) << "\",\"context\":\"" << context_id(ui.context)
        << "\",\"focused\":" << flag(ui.focused) << ",\"ads\":" << flag(ui.ads) << ",\"layers\":[";
    bool first = true;
    for (std::size_t l = 0; l < layer_count; ++l)
        if (ui.layers[l]) { out << (first ? "\"" : ",\"") << scope_id(static_cast<Layer>(l)) << '"'; first = false; }
    out << "],\"pressure\":{\"open\":" << flag(ui.pressure.open) << ",\"split\":" << flag(ui.pressure.split)
        << ",\"left\":" << ui.pressure.left << ",\"right\":" << ui.pressure.right << "},\"move\":{\"x\":" << ui.move.x
        << ",\"y\":" << ui.move.y << "},\"steer\":" << ui.steer
        << ",\"cursor\":{\"x\":" << ui.cursor.position.x << ",\"y\":" << ui.cursor.position.y
        << ",\"viewport_width\":" << ui.cursor.viewport.x << ",\"viewport_height\":" << ui.cursor.viewport.y
        << ",\"visible\":" << flag(ui.cursor.visible) << "},\"radial\":{\"open\":" << flag(ui.radial.open)
        << ",\"slots\":" << ui.radial.slots << ",\"x\":" << ui.radial.direction.x << ",\"y\":" << ui.radial.direction.y
        << ",\"selected\":" << ui.radial.selected << ",\"confirmed\":" << ui.radial.confirmed
        << ",\"confirmed_slot\":" << ui.radial.confirmed_slot
        << "},\"capture\":{\"waiting\":" << flag(ui.capture.waiting) << ",\"captured\":" << ui.capture.captured << ",\"key\":";
    key(ui.capture.key);
    out << "},\"bindings\":[";
    for (std::size_t i = 0; i < ui.bindings.size(); ++i) {
        const auto& b = ui.bindings[i];
        if (i) out << ',';
        action(b.action);
        out << "\"scope\":\"" << scope_id(b.scope) << "\",\"keys\":[";
        for (std::size_t k = 0; k < b.keys.size(); ++k) {
            out << (k ? ",{" : "{");
            binding(b.keys[k]);
            out << '}';
        }
        out << "],\"held\":" << flag(b.held) << ",\"toggled\":" << flag(b.toggled) << ",\"usable\":" << flag(b.usable) << '}';
    }
    out << "],\"prompts\":[";
    for (std::size_t i = 0; i < ui.prompts.size(); ++i) {
        const auto& p = ui.prompts[i];
        if (i) out << ',';
        action(p.action);
        out << "\"key\":";
        key(p.key.value_or(Key::Count));
        out << ",\"path\":[";
        for (std::size_t k = 0; k < p.path.size(); ++k) {
            out << (k ? ",{" : "{");
            binding(p.path[k].binding);
            out << ",\"keep\":" << flag(p.path[k].keep) << '}';
        }
        out << ']';
        out << ",\"visible\":" << flag(p.visible) << ",\"state\":\"" << prompt_state_id(p.state)
            << "\",\"hold_ms\":" << static_cast<double>(p.hold.count()) / 1000. << ",\"progress\":" << p.progress
            << ",\"completions\":" << p.completions << '}';
    }
    out << "]}";
    return out.str();
}
}  // namespace kbm
