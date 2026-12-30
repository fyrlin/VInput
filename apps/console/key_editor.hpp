// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Changing the keys of one action from the game's Settings: what the new settings are, or why there are none.
#include "tab_keys.hpp"

namespace kbm::diag {
// `slot`: the key it was about, or where the player goes on afterwards.
struct KeyChange { const char* how = ""; std::uint32_t slot = tab_no_slot; std::optional<Config> config; };

// One key instead of another, or in addition, or none instead. With two wheels in each of them: where they have different keys,
// because of the web page, everything else stays what it is, also what the row had no room for.
inline void swap_key(Config& config, TabKey row, const std::optional<Binding>& old, const std::optional<Binding>& now) {
    const auto same = [](const Binding& a) { return [a](const Binding& b) { return a.key == b.key && a.with == b.with; }; };
    std::vector<Scope> scopes{row.scope};
    if (row.also) scopes.push_back(*row.also);
    for (const auto scope : scopes) {
        const auto& there = config.keys(scope, row.action);
        if (old && std::none_of(there.begin(), there.end(), same(*old))) continue;  // before edit(), which makes it the player's own
        auto& keys = config.edit(scope, row.action);
        const auto at = old ? std::find_if(keys.begin(), keys.end(), same(*old)) : keys.end();
        if (now && std::none_of(keys.begin(), keys.end(), same(*now))) {
            if (old) *at = *now;
            else if (keys.size() < max_bindings_per_action) keys.push_back(*now);
        } else if (old) keys.erase(at);
    }
}
// The mod itself uses these, everywhere.
inline bool reserved_key(Key key) { return (index(key) >= index(Key::F1) && index(key) <= index(Key::F6)) || key == Key::F10; }
// Keys from before a key was reserved, or from a file written by hand, would do both. An action that had no other gets its usual ones.
inline Config without_reserved(Config config) {
    const auto usual = default_config(config.layout);
    for (std::size_t c = 0; c < scope_count; ++c) for (std::size_t a = 0; a < action_count; ++a) {
        auto& keys = config.bindings[c][a];
        const auto gone = std::remove_if(keys.begin(), keys.end(), [](const Binding& b) { return reserved_key(b.key) || reserved_key(b.with); });
        if (gone == keys.end()) continue;
        keys.erase(gone, keys.end());
        if (!keys.empty()) continue;
        auto with_usual = config;
        with_usual.bindings[c][a] = usual.bindings[c][a];
        with_usual.own[c][a] = false;
        if (!has_errors(validate(with_usual))) config = std::move(with_usual);
    }
    return config;
}
// The key in place of the one at `slot`, or behind the last one.
inline KeyChange put_key(const Config& config, TabKey row, std::uint32_t slot, Key key) {
    const auto keys = tab_bindings(config, row);
    const bool adds = slot >= keys.size();
    if (reserved_key(key)) return {"reserved", slot, {}};
    if (adds && keys.size() >= max_bindings_per_action) return {"full", slot, {}};
    if (std::any_of(keys.begin(), keys.end(), [&](const Binding& b) { return b.key == key && b.with == Key::Count; })) return {"same", slot, {}};
    // No more than the mod can do with one key at once
    for (const auto scope : {row.scope, row.also.value_or(row.scope)}) {
        std::size_t uses = 0;
        for (std::size_t a = 0; a < action_count; ++a) for (const auto& b : config.keys(scope, static_cast<Action>(a))) uses += b.key == key;
        if (uses >= max_actions_per_key) return {"crowded", slot, {}};
    }
    KeyChange change{adds ? "added" : "replaced", adds ? static_cast<std::uint32_t>(keys.size()) : slot, config};
    swap_key(*change.config, row, adds ? std::nullopt : std::optional(keys[slot]), Binding(key));
    const auto now = tab_bindings(*change.config, row);  // the two wheels may not have the same ones
    if (const auto at = std::find_if(now.begin(), now.end(), [&](const Binding& b) { return b.key == key && b.with == Key::Count; }); at != now.end())
        change.slot = static_cast<std::uint32_t>(at - now.begin());
    return change;
}
inline KeyChange remove_key(const Config& config, TabKey row, std::uint32_t slot) {
    const auto keys = tab_bindings(config, row);
    if (slot >= keys.size()) return {"changed", slot, {}};
    KeyChange change{"removed", keys.size() == 1 ? tab_no_slot : std::min(slot, static_cast<std::uint32_t>(keys.size() - 2)), config};
    swap_key(*change.config, row, keys[slot], {});
    if (row.action == Action::Pause) for (const auto scope : {row.scope, row.also.value_or(row.scope)})
        if (change.config->keys(scope, row.action).empty()) return {"needed", slot, {}};  // the way to this very tab
    if (const auto left = tab_bindings(*change.config, row).size(); left && change.slot != tab_no_slot) change.slot = std::min(change.slot, static_cast<std::uint32_t>(left - 1));
    return change;
}
inline bool usual_keys(const Config& config, TabKey row) {
    const auto usual = default_config(config.layout);
    const auto same = [&](Scope scope) { return config.keys(scope, row.action) == usual.keys(scope, row.action); };
    return same(row.scope) && same(row.also.value_or(row.scope));
}
inline void make_usual(Config& config, const Config& usual, TabKey row) {
    for (const auto scope : {row.scope, row.also.value_or(row.scope)}) {
        config.edit(scope, row.action) = usual.keys(scope, row.action);
        config.own[index(scope)].reset(index(row.action));  // not a choice of the player any more
    }
}
inline KeyChange reset_keys(const Config& config, TabKey row) {
    KeyChange change{"default", 0, config};
    make_usual(*change.config, default_config(config.layout), row);
    return change;
}
// Of a whole page, or of all pages of its group.
inline Config reset_page(const Config& config, std::size_t page, bool group) {
    auto out = config;
    const auto usual = default_config(config.layout);
    const auto& pages = tab_keys();
    for (std::size_t p = 0; p < pages.size(); ++p)
        if (p == page || (group && std::string_view(pages[p].group) == pages.at(page).group)) for (const auto& row : pages[p].keys) make_usual(out, usual, row);
    return out;
}
}  // namespace kbm::diag
