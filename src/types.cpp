// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/types.hpp"
#include <algorithm>

namespace kbm {
namespace {
struct KeyInfo { std::string_view name, glyph; };
struct ActionInfo { std::string_view id, label; ScopeMask scopes; bool resumes; };

constexpr std::array<KeyInfo, key_count> keys{{
#define X(id, name, glyph) {name, glyph},
    KBM_KEYS(X)
#undef X
}};
constexpr std::array<ActionInfo, action_count> actions{{
#define X(id, name, label, contexts, resumes) {name, label, static_cast<ScopeMask>(contexts), resumes},
    KBM_ACTIONS(X)
#undef X
}};
struct Named { std::string_view id, label; };
constexpr std::array<Named, scope_count> scopes{{
    {"gameplay", "On foot"}, {"vehicle", "Car"}, {"menu", "Menu"}, {"map", "Map"}, {"minigame", "Minigame"},
    {"motorcycle", "Motorcycle"}, {"boat", "Boat"}, {"helicopter", "Helicopter"}, {"plane", "Plane"}, {"bicycle", "Bicycle"},
    {"passenger", "Passenger"}, {"parachute", "Parachute"}, {"phone", "Phone"},
    {"no_gun", "No gun in hand"}, {"aiming", "Aiming"}, {"talking", "Talking from a vehicle"}, {"radio", "Radio menu"},
    {"radio_categories", "Radio categories"}, {"weapon_wheel", "Weapon wheel"}}};
constexpr std::array<Named, trigger_count> triggers{{
    {"press", "Press"}, {"short", "Short press"}, {"hold", "Hold"}, {"toggle", "Toggle"}, {"click", "Click"}, {"drag", "Drag"}}};
static_assert(std::none_of(scopes.begin(), scopes.end(), [](const Named& n) { return n.id.empty(); }));
static_assert(std::none_of(triggers.begin(), triggers.end(), [](const Named& n) { return n.id.empty(); }));
}  // namespace

std::string_view key_name(Key k) { return index(k) < key_count ? keys[index(k)].name : "Unbound"; }
std::string_view key_glyph(Key k) { return index(k) < key_count ? keys[index(k)].glyph : "unbound"; }
std::string_view action_id(Action a) { return index(a) < action_count ? actions[index(a)].id : "unknown"; }
std::string_view action_label(Action a) { return index(a) < action_count ? actions[index(a)].label : "Unknown"; }
std::string_view context_id(Context c) { return index(c) < context_count ? scopes[index(c)].id : "unknown"; }
std::string_view scope_id(Scope s) { return index(s) < scope_count ? scopes[index(s)].id : "unknown"; }
std::string_view scope_label(Scope s) { return index(s) < scope_count ? scopes[index(s)].label : "Unknown"; }
std::string_view trigger_id(Trigger t) { return index(t) < trigger_count ? triggers[index(t)].id : "unknown"; }
std::string_view trigger_label(Trigger t) { return index(t) < trigger_count ? triggers[index(t)].label : "Unknown"; }
std::string binding_text(const Binding& b) {
    std::string out;
    if (b.with != Key::Count) out = std::string(key_name(b.with)) + "+";
    out += key_name(b.key);
    if (b.trigger != Trigger::Press) out += ":" + std::string(trigger_id(b.trigger));
    return out;
}
std::string_view device_id(Device d) { return d == Device::Controller ? "controller" : "keyboard_mouse"; }

std::optional<Key> parse_key(std::string_view name) {
    if (name == "Shift") return Key::LShift;
    if (name == "Ctrl") return Key::LCtrl;
    if (name == "Alt") return Key::LAlt;
    for (std::size_t i = 0; i < key_count; ++i)
        if (keys[i].name == name) return static_cast<Key>(i);
    return std::nullopt;
}
std::optional<Action> parse_action(std::string_view id) {
    for (std::size_t i = 0; i < action_count; ++i)
        if (actions[i].id == id) return static_cast<Action>(i);
    return std::nullopt;
}
std::optional<Scope> parse_scope(std::string_view id) {
    for (std::size_t i = 0; i < scope_count; ++i)
        if (scopes[i].id == id) return Scope::at(i);
    return std::nullopt;
}
std::optional<Context> parse_context(std::string_view id) {
    const auto scope = parse_scope(id);
    if (!scope || scope->is_layer()) return std::nullopt;
    return scope->context();
}
std::optional<Trigger> parse_trigger(std::string_view id) {
    for (std::size_t i = 0; i < trigger_count; ++i)
        if (triggers[i].id == id) return static_cast<Trigger>(i);
    return std::nullopt;
}
std::optional<Binding> parse_binding(std::string_view text) {
    Binding out;
    if (const auto colon = text.find(':'); colon != std::string_view::npos) {
        const auto trigger = parse_trigger(text.substr(colon + 1));
        if (!trigger) return std::nullopt;
        out.trigger = *trigger;
        text = text.substr(0, colon);
    }
    if (const auto plus = text.find('+'); plus != std::string_view::npos) {
        const auto with = parse_key(text.substr(0, plus));
        if (!with) return std::nullopt;
        out.with = *with;
        text = text.substr(plus + 1);
    }
    const auto key = parse_key(text);
    if (!key) return std::nullopt;
    out.key = *key;
    return out;
}
bool action_available(Action a, Scope s) {
    return index(a) < action_count && index(s) < scope_count && (actions[index(a)].scopes & in(s)) != 0;
}
bool action_performable(Action a, Context c) {
    if (index(c) >= context_count) return false;
    if (action_available(a, c)) return true;
    for (std::size_t l = 0; l < layer_count; ++l)
        if ((layer_contexts(static_cast<Layer>(l)) & in(c)) && action_available(a, static_cast<Layer>(l))) return true;
    return false;
}
bool action_resumes(Action a) { return index(a) < action_count && actions[index(a)].resumes; }
}  // namespace kbm
