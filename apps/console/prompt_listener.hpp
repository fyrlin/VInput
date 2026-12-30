// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The other end of prompt_link.hpp: which key each button has, as the mod on this console says.
#include "../../src/json.hpp"
#include "prompt_link.hpp"
#include "scheme_keys.hpp"
#include "tab_keys.hpp"
#include <array>

namespace kbm::diag {
class PromptListener {
public:
    using Keys = std::array<std::optional<Binding>, pad_output_count>;
    bool listen(std::uint16_t port = prompt_port) { return listens_ = link_.listen_on(port); }
    // The mod has spoken. From then on only it counts.
    [[nodiscard]] bool linked() const { return heard_.has_value(); }
    // It said so, or has been silent for too long.
    [[nodiscard]] bool stopped() const { return stopped_; }
    [[nodiscard]] const Keys& keys() const { return now_.keys; }
    // For the page of the map in the pause menu; empty: the same.
    [[nodiscard]] const std::optional<Keys>& map_keys() const { return now_.map; }
    [[nodiscard]] std::optional<PadLayout::Stick> mouse() const { return now_.mouse; }
    [[nodiscard]] std::optional<PadLayout::Stick> wheel() const { return now_.wheel; }
    [[nodiscard]] std::optional<std::array<Key, 2>> zoom() const { return now_.zoom; }
    [[nodiscard]] std::optional<Key> pair() const { return now_.pair; }  // for L3 and R3 at once
    [[nodiscard]] bool soon() const { return now_.soon; }  // it is for what is about to open
    // What the mod uses; empty: it has not said so.
    struct Used { Sensitivity is; unsigned times = 0; };  // times: how often it said so
    [[nodiscard]] const std::optional<Used>& sensitivity() const { return sensitivity_; }
    // The names for the keys in the tab, and how far choosing one is.
    [[nodiscard]] const std::optional<TabKeyState>& tab() const { return tab_; }
    // The texts beside the controller on the game's page for it; empty: the mod has not said so.
    [[nodiscard]] const std::optional<std::vector<SchemeText>>& scheme() const { return scheme_; }
    void ask(const std::string& message) { if (linked()) link_.answer(message); }
    // Empty: the player is in no menu, or the mod has not said so lately.
    [[nodiscard]] std::optional<MenuPointer> pointer(Time now) const { return pointer_ && now - pointer_heard_ < pointer_silence ? pointer_ : std::nullopt; }
    // Reads what is there and does not wait. True: the keys are others now.
    bool read(Time now) {
        bool changed = false;
        std::string message;
        for (int i = 0; listens_ && i < 32 && !stopped_ && !(message = link_.read()).empty(); ++i) changed |= take(message, now);
        if (heard_ && now - *heard_ >= prompt_silence) stopped_ = true;
        return changed;
    }
    // Tells the mod whether the game shows its map: at once when that changes, and again and again.
    void tell_map(bool open, Time now) { tell(map_, open ? prompt_map_open : prompt_map_closed, now); }
    void tell_phone(bool open, bool scrolls, Time now) { tell(phone_, !open ? prompt_phone_closed : scrolls ? prompt_phone_scrolls : prompt_phone_open, now); }
    void tell_scope(bool there, Time now) { tell(scope_, there ? prompt_scope_there : prompt_scope_gone, now); }
    void tell_triggers(bool both, Time now) { tell(triggers_, both ? prompt_triggers_both : prompt_triggers_gone, now); }
    void tell_shop(bool open, bool tabs, Time now) { tell(shop_, !open ? prompt_shop_closed : tabs ? prompt_shop_tabs : prompt_shop_open, now); }
    void tell_list(bool open, Time now) { tell(list_, open ? prompt_list_open : prompt_list_closed, now); }
    void tell_pointer(bool drawn, Time now) { tell(drawn_, drawn ? prompt_pointer_drawn : prompt_pointer_away, now); }
    void tell_row(const RowAnswer& answer) { if (linked()) link_.answer(prompt_row(answer)); }  // it is asked for until it arrives
    bool take(const std::string& message, Time now) {
        using T = Json::Type;
        const auto j = parse_json(message.substr(0, message.find('\n')));
        const auto* version = j ? j->find("prompts") : nullptr;
        const auto* op = j ? j->find("op") : nullptr;
        if (!version || !version->is(T::Number) || version->number != 1 || !op || !op->is(T::String)) return false;
        if (op->text == "stop") {
            pointer_.reset();
            stopped_ = linked();  // before its first word, it is the end of an earlier run
            return false;
        }
        if (op->text == "pointer") {
            take_pointer(*j, now);
            return false;
        }
        if (op->text == "sensitivity") {
            if (const auto s = read_sensitivity(message); s && s->normal && s->aim) sensitivity_ = {{*s->normal, *s->aim}, sensitivity_ ? sensitivity_->times + 1 : 1};
            return false;
        }
        if (op->text == "scheme") {
            if (auto s = read_scheme(*j)) scheme_ = std::move(s);
            return false;
        }
        if (op->text == "names") {
            if (auto s = read_tab_state(*j)) tab_ = std::move(s);
            return false;
        }
        const auto* list = j->find("keys");
        if (op->text != "show" || !list || !list->is(T::Object)) return false;
        const auto read_keys = [](const Json& from) {
            Keys keys;
            for (std::size_t i = 0; i < keys.size(); ++i) {
                const auto* key = from.find(pad_output_id(static_cast<PadOutput>(i)));
                if (const auto k = key && key->is(T::String) ? parse_key(key->text) : std::nullopt) keys[i] = Binding(*k);
            }
            return keys;
        };
        Shown is{read_keys(*list), {}, {}, {}, false};
        if (const auto* map = j->find("map"); map && map->is(T::Object)) is.map = read_keys(*map);
        const auto stick = [&](const char* name) -> std::optional<PadLayout::Stick> {
            const auto* which = j->find(name);
            if (!which || !which->is(T::String) || (which->text != "left" && which->text != "right")) return {};
            return which->text == "left" ? PadLayout::Stick::Left : PadLayout::Stick::Right;
        };
        is.mouse = stick("mouse");
        is.wheel = stick("wheel");
        if (const auto* zoom = j->find("zoom"); zoom && zoom->is(T::Array) && zoom->items.size() == 2 && zoom->items[0].is(T::String) && zoom->items[1].is(T::String))
            if (const auto in = parse_key(zoom->items[0].text), out = parse_key(zoom->items[1].text); in && out) is.zoom = {*in, *out};
        if (const auto* pair = j->find("pair"); pair && pair->is(T::String)) is.pair = parse_key(pair->text);
        if (const auto* soon = j->find("soon"); soon && soon->is(T::Boolean)) is.soon = soon->boolean;
        const bool changed = !linked() || is != now_;
        heard_ = now;
        now_ = is;
        return changed;
    }
private:
    void take_pointer(const Json& j, Time now) {
        using T = Json::Type;
        const auto number = [&](const char* name, int below) -> std::optional<int> {
            const auto* n = j.find(name);
            if (!n || !n->is(T::Number) || !(n->number >= 0 && n->number < below) || n->number != std::floor(n->number)) return {};
            return static_cast<int>(n->number);
        };
        const auto x = number("x", pointer_width), y = number("y", pointer_height), layer = number("layer", 1 << 20);
        const auto* shown = j.find("shown");
        pointer_.reset();
        if (!x || !y || !layer || !shown || !shown->is(T::Boolean)) return;
        pointer_ = {*x, *y, shown->boolean, static_cast<unsigned>(*layer), {}};
        if (const auto* click = j.find("click"); click && click->is(T::Array) && click->items.size() == 4) {
            std::array<int, 4> is{};
            constexpr std::array<int, 4> below{most_clicks, most_clicks, pointer_width, pointer_height};
            bool good = true;
            for (std::size_t i = 0; i < is.size(); ++i) {
                const auto& n = click->items[i];
                good = good && n.is(T::Number) && n.number >= 0 && n.number < below[i] && n.number == std::floor(n.number);
                if (good) is[i] = static_cast<int>(n.number);
            }
            if (good) pointer_->click = {static_cast<unsigned>(is[0]), static_cast<unsigned>(is[1]), is[2], is[3]};
        }
        pointer_heard_ = now;
    }
    std::optional<MenuPointer> pointer_;
    std::optional<Used> sensitivity_;
    std::optional<TabKeyState> tab_;
    std::optional<std::vector<SchemeText>> scheme_;
    Time pointer_heard_{0};
    struct Shown { Keys keys; std::optional<Keys> map; std::optional<PadLayout::Stick> mouse, wheel; bool soon = false; std::optional<std::array<Key, 2>> zoom{}; std::optional<Key> pair{}; bool operator==(const Shown&) const = default; };
    PromptLink link_;
    bool listens_ = false, stopped_ = false;
    std::optional<Time> heard_;
    struct Told { std::string_view last; Time repeat{0}; } map_, phone_, scope_, triggers_, shop_, list_, drawn_;
    void tell(Told& told, const char* message, Time now) {
        if (!linked() || (told.last == message && now < told.repeat) || !link_.answer(message)) return;
        told = {message, now + prompt_every};
    }
    Shown now_;
};
}  // namespace kbm::diag
