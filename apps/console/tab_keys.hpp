// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The keys in our tab of the game's Settings: which rows there are, and what the mod and the program that shows them
// (keys_tab.hpp) say to each other about them. Both are built from this, so an action is just its place in the list.
#include "../../src/json.hpp"
#include "kbm/config.hpp"
#include "kbm/layouts.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace kbm::diag {
// `also`: another place with the same key, for a page that counts in two wheels.
struct TabKey { Scope scope; Action action; std::optional<Scope> also{}; };
// One page of actions. No page may have more lines than the game loads at once: 14 actions, with the title and the last two rows.
struct TabKeys { const char* group; const char* title; const char* about; std::vector<TabKey> keys; const char* brief = nullptr; };  // brief: of the group, above its pages
inline constexpr std::size_t tab_most_actions = 12;
// Only what a button is known for, and the buttons themselves. Not the menu: whoever takes Select away there cannot get it back in the game.
inline const std::vector<TabKeys>& tab_keys() {
    using enum Action;
    static const std::vector<TabKeys> all = [] {
        constexpr Scope foot = Context::Gameplay, car = Context::Vehicle, bike = Context::Motorcycle, cycle = Context::Bicycle, plane = Context::Plane, chute = Context::Parachute,
                        wheel = Layer::WeaponWheel, radio = Layer::Radio, aim = Layer::Aim;
        const auto of = [](Scope scope, std::vector<Action> actions, std::optional<Scope> also = {}) {
            std::vector<TabKey> keys;
            for (const auto a : actions) keys.push_back({scope, a, also});
            return keys;
        };
        const auto run = [&](Scope scope, std::vector<Action> first, Action from, Action to, std::optional<Scope> also = {}) {
            for (auto a = index(from); a <= index(to); ++a) first.push_back(static_cast<Action>(a));
            return of(scope, std::move(first), also);
        };
        // The groups in the order of the tab, each in one piece. A key that means the same on a motorcycle and on a bicycle, or on foot
        // and on a parachute, is set for both.
        static constexpr const char *cars = "Cars and boats", *bikes = "Motorcycles and bicycles", *planes = "Planes and helicopters";
        std::vector<TabKeys> pages{
            {"On foot", "Movement", "Walk, sprint, jump, crouch and look behind.", of(foot, {MoveForward, MoveBack, MoveLeft, MoveRight, Sprint, Precise, Jump, Crouch})},
            {"On foot", "Combat", "Aim, fire, reload, take cover and use weapons.", of(foot, {Fire, Aim, Reload, TakeCover, FocusMode, Holster, PickUp})},
            {"On foot", "Interaction and menus", "Interact, enter vehicles and open menus.", of(foot, {Interact, EnterVehicle})},
            {"On foot", "Parachute", "Open, steer, brake and detach.", of(chute, {ChuteForward, ChuteBack, ChuteLeft, ChuteRight, ChuteBrakeLeft, ChuteBrakeRight, ChuteDeploy, ChuteDetach, Fire})},
            {cars, "Vehicle controls", "Steer, brake, accelerate and exit.",
             of(car, {Accelerate, Brake, SteerLeft, SteerRight, Handbrake, Precise, Pressure, ExitVehicle, LookBehind, Horn, Headlights})},
            {cars, "Combat", "Draw, fire, strike and duck while driving.", of(car, {Fire, VehicleMelee, Duck, FocusMode, DrawWeapon, Inventory})},
            {cars, "Items and menus", "Use items, the phone, radio and map.", of(car, {Consume, RadioMenu, Phone, ClosePhone, Map, Pause})},
            {bikes, "Motorcycle controls", "Steer, brake, lean and get off.",
             of(bike, {Accelerate, Brake, SteerLeft, SteerRight, LeanForward, LeanBack, Handbrake, Horn, Headlights, Precise, Pressure, ExitVehicle})},
            {bikes, "Bicycle controls", "Pedal, sprint, hop and ring the bell.",
             of(cycle, {Accelerate, Brake, SteerLeft, SteerRight, LeanForward, LeanBack, Sprint, BicycleHop, BicycleBell, Precise, ExitVehicle})},
            {bikes, "Combat", "Draw, fire, strike and look behind while riding.", of(bike, {Fire, VehicleMelee, DrawWeapon, Inventory, LookBehind}, cycle)},
            {bikes, "Items and menus", "Use items, the phone, radio and map.", of(bike, {Phone, ClosePhone, Map, Pause}, cycle)},
            {planes, "Flight controls", "Control the nose, roll, yaw and throttle.",
             of(plane, {PitchDown, PitchUp, RollLeft, RollRight, YawLeft, YawRight, ThrottleUp, ThrottleDown, LandingGear, ExitVehicle, LookBehind})},
            {planes, "Combat and menus", "Use weapons, the radio, phone and map.", of(plane, {Fire, DrawWeapon, Inventory, RadioMenu, Phone, ClosePhone, Map, Pause})},
            {"Wheels", "Weapon wheel", "Choose, equip and drop items.",
             of(wheel, {WheelPreviousItem, WheelNextItem, WheelTrayLeft, WheelTrayRight, WheelVariantUp, WheelVariantDown, WheelEquip, WheelPills, WheelAdrenaline, WheelNextView, WheelDrop})},
            {"Wheels", "Radio menu", "Change stations or turn the radio on or off.", of(radio, {PreviousRadio, NextRadio, RadioPower, RadioEpisodes})},
        };
        pages[0].keys.push_back({foot, LookBehind, chute});
        pages[1].keys.push_back({foot, Inventory, chute});
        for (const auto a : {ZoomIn, ZoomOut, AimDownSight, SwitchShoulder}) pages[1].keys.push_back({aim, a});
        for (const auto a : {Phone, RadioMenu, Map, Pause}) pages[2].keys.push_back({foot, a, chute});
        pages[9].keys.push_back({bike, FocusMode});
        for (const auto a : {Consume, RadioMenu}) pages[10].keys.push_back({bike, a});
        const auto buttons = [&](std::size_t behind, const char* group, Scope scope, std::optional<Scope> also) {
            const bool wheels = scope.is_layer();
            const std::vector<Action> ways = wheels ? std::vector<Action>{} : std::vector<Action>{PadUp, PadDown, PadLeft, PadRight};
            pages.insert(pages.begin() + static_cast<std::ptrdiff_t>(behind), {
                {group, "Tap a controller button", "Each key press sends one short tap.", run(scope, {}, TapCross, TapOptions, also)},
                {group, "Hold a controller button", "Held as long as the key, at least about half a second.", run(scope, {}, HoldCross, HoldOptions, also)},
                {group, "D-pad", wheels ? "Held as long as the key, at least about half a second." : "The first four follow your key. Hold lasts at least about half a second.", run(scope, ways, HoldUp, HoldRight, also)},
                {group, "Sticks", "Assign a key to each direction.", run(scope, {}, LeftStickUp, RightStickRight, also)}});
        };
        buttons(15, "Wheels", wheel, radio);
        buttons(13, planes, plane, {});
        buttons(11, bikes, bike, cycle);
        buttons(7, cars, car, {});
        buttons(4, "On foot", foot, {});
        for (auto& p : pages) p.brief = p.group == bikes ? "Two wheels" : p.group == planes ? "Aircraft" : p.group;
        return pages;
    }();
    return all;
}
inline std::optional<TabKey> tab_key(std::size_t row) {
    for (const auto& g : tab_keys()) {
        if (row < g.keys.size()) return g.keys[row];
        row -= g.keys.size();
    }
    return {};
}
inline std::size_t tab_key_count() { std::size_t n = 0; for (const auto& g : tab_keys()) n += g.keys.size(); return n; }
inline std::size_t tab_first_key(std::size_t page) { std::size_t n = 0; for (std::size_t i = 0; i < page && i < tab_keys().size(); ++i) n += tab_keys()[i].keys.size(); return n; }

// With two places, the keys of both, as the web page can set them apart. At most as many as one action can have.
inline std::vector<Binding> tab_bindings(const Config& config, TabKey row) {
    auto keys = config.keys(row.scope, row.action);
    if (row.also)
        for (const auto& b : config.keys(*row.also, row.action))
            if (keys.size() < max_bindings_per_action && std::none_of(keys.begin(), keys.end(), [&](const Binding& k) { return k.key == b.key && k.with == b.with; })) keys.push_back(b);
    return keys;
}

// What the row is called. Some say more here than the action's own label, which counts for every situation.
inline std::string tab_key_label(TabKey row) {
    using enum Action;
    const bool drives = !row.scope.is_layer() && is_vehicle(row.scope.context());
    const bool cycles = row.scope == Scope{Context::Bicycle}, rides = row.scope == Scope{Context::Motorcycle}, flies = row.scope == Scope{Context::Plane};
    // On a page for both, what only one of them has.
    const std::string engine = rides && !row.also ? " (motorcycle)" : "";
    switch (row.action) {
        case Precise: return drives ? "Steer gently" : "Move slowly";
        case Accelerate: return cycles ? "Pedal" : "Accelerate";
        case Brake: return cycles ? "Brake" : "Brake / reverse";
        case ExitVehicle: return cycles || rides ? "Get off" : flies ? "Exit aircraft" : "Exit vehicle";
        case PitchDown: return "Nose down";
        case PitchUp: return "Nose up";
        case YawLeft: return "Turn left (yaw)";
        case YawRight: return "Turn right (yaw)";
        case ChuteBrakeLeft: return "Sharp turn left";
        case ChuteBrakeRight: return "Sharp turn right";
        case FocusMode: return "Focus mode" + engine;
        case Consume: return "Eat, drink or use" + engine;
        case Pressure: return "Adjust throttle";
        case PickUp: return "Pick up weapon";
        case Inventory: return "Open weapon wheel";
        case RadioMenu: return "Open radio menu" + engine;
        case Phone: return "Open phone";
        case ClosePhone: return "Close phone";
        case ZoomIn: return "Zoom in (scope)";
        case ZoomOut: return "Zoom out (scope)";
        case PadUp: return "D-pad up";
        case PadDown: return "D-pad down";
        case PadLeft: return "D-pad left";
        case PadRight: return "D-pad right";
        default: return std::string(action_label(row.action));
    }
}

// In plain letters, and so that nobody takes one for another.
inline std::string key_words(Key key) {
    static constexpr std::pair<Key, const char*> names[]{
        {Key::MouseLeft, "Left mouse"}, {Key::MouseRight, "Right mouse"}, {Key::MouseMiddle, "Middle mouse"}, {Key::Mouse4, "Mouse 4"}, {Key::Mouse5, "Mouse 5"},
        {Key::WheelUp, "Wheel up"}, {Key::WheelDown, "Wheel down"}};
    for (const auto& [k, name] : names) if (k == key) return name;
    std::string name(key_name(key));
    static constexpr std::pair<const char*, const char*> others[]{
        {"Grave", "Backtick"}, {"Minus", "-"}, {"Equals", "="}, {"LeftBracket", "["}, {"RightBracket", "]"}, {"Backslash", "\\"}, {"Semicolon", ";"}, {"Apostrophe", "'"}, {"Comma", ","},
        {"Period", "."}, {"Slash", "Slash"}, {"LShift", "Left Shift"}, {"RShift", "Right Shift"}, {"LCtrl", "Left Ctrl"}, {"RCtrl", "Right Ctrl"}, {"LAlt", "Left Alt"}, {"RAlt", "Right Alt"}, {"CapsLock", "Caps Lock"},
        {"PageUp", "Page Up"}, {"PageDown", "Page Down"}, {"Up", "Up arrow"}, {"Down", "Down arrow"}, {"Left", "Left arrow"}, {"Right", "Right arrow"},
        {"KpPlus", "Num +"}, {"KpMinus", "Num -"}, {"KpMultiply", "Num *"}, {"KpDivide", "Num /"}, {"KpPeriod", "Num ."}, {"KpEnter", "Num Enter"}};
    for (const auto& [k, words] : others) if (name == k) return words;
    if (name.starts_with("Kp")) name.replace(0, 2, "Num ");
    return name;
}
inline std::string binding_words(const Binding& b) {
    const auto key = (b.with != Key::Count ? key_words(b.with) + " + " : "") + key_words(b.key);
    return b.trigger == Trigger::Hold ? "Hold " + key : b.trigger == Trigger::Short ? "Tap " + key : b.trigger == Trigger::Toggle ? "Toggle " + key : key;
}
// The place for a text in the game is short.
inline constexpr std::size_t tab_longest = 47;
// A key of a row for two situations that only one of them has says so, and one that has to be pressed in another way there, too.
inline std::string tab_binding_words(const Config& config, TabKey row, const Binding& b) {
    if (!row.also) return binding_words(b);
    const auto in = [&](Scope scope) -> const Binding* {
        const auto& keys = config.keys(scope, row.action);
        const auto it = std::find_if(keys.begin(), keys.end(), [&](const Binding& k) { return k.key == b.key && k.with == b.with; });
        return it == keys.end() ? nullptr : &*it;
    };
    const auto *here = in(row.scope), *there = in(*row.also);
    auto words = binding_words(b);
    std::string note;
    if (here && there) {
        if (here->trigger == there->trigger) return words;
        words = binding_words({b.key, Trigger::Press, b.with}), note = " (varies)";
    } else if (here || there) {
        const auto where = here ? row.scope : *row.also;
        std::string name(where == Scope{Layer::WeaponWheel} ? "wheel" : scope_label(where));
        if (!name.empty() && name[0] >= 'A' && name[0] <= 'Z') name[0] = static_cast<char>(name[0] - 'A' + 'a');
        note = " (" + name + ")";
    }
    return words.size() + note.size() <= tab_longest ? words + note : words;
}
inline std::string tab_key_words(const std::vector<std::string>& keys, std::size_t longest) {
    if (keys.empty()) return "No key";
    std::string all;
    for (const auto& key : keys) all += (all.empty() ? "" : " / ") + key;
    if (all.size() <= longest) return all;
    const auto more = " +" + std::to_string(keys.size() - 1);
    if (keys.size() > 1 && keys.front().size() + more.size() <= longest) return keys.front() + more;
    return std::to_string(keys.size()) + (keys.size() == 1 ? " key" : " keys");  // the page of the action has the names
}
inline std::string tab_key_words(const std::vector<Binding>& keys, std::size_t longest) {
    std::vector<std::string> names;
    for (const auto& b : keys) names.push_back(binding_words(b));
    return tab_key_words(names, longest);
}
inline std::string tab_key_words(const Config& config, TabKey row, std::size_t longest) {
    std::vector<std::string> names;
    for (const auto& b : tab_bindings(config, row)) names.push_back(tab_binding_words(config, row, b));
    return tab_key_words(names, longest);
}

// Keys that press the same button for another action, so this one happens too: Left Ctrl closes the phone in a car, and without
// the phone it ducks. Only those that press it in the way this action needs. Not for the buttons themselves.
struct OtherKey { Binding key; Action action; };
inline std::vector<OtherKey> other_keys(const Config& config, TabKey row) {
    using enum Action;
    if (row.also) {  // only what is true for both
        auto here = other_keys(config, {row.scope, row.action});
        const auto there = other_keys(config, {*row.also, row.action});
        std::erase_if(here, [&](const OtherKey& o) { return std::none_of(there.begin(), there.end(), [&](const OtherKey& t) { return t.key == o.key; }); });
        return here;
    }
    if (row.scope.is_layer() || is_raw(row.action)) return {};
    static const auto layout = candidate_layout();
    const auto& buttons = layout.contexts[index(row.scope)];
    const auto& own = buttons[index(row.action)];
    if (own.empty()) return {};
    const bool held = row.action == Duck || row.action == Inventory, tapped = row.action == Headlights || row.action == PickUp || row.action == DrawWeapon || row.action == Consume;
    std::vector<OtherKey> out;
    const auto known = [&](const Binding& b) {
        const auto same = [&](const Binding& o) { return o.key == b.key && o.with == b.with; };
        const auto& mine = config.keys(row.scope, row.action);
        return std::any_of(mine.begin(), mine.end(), same) || std::any_of(out.begin(), out.end(), [&](const OtherKey& o) { return same(o.key); });
    };
    for (std::size_t a = 0; a < action_count; ++a) {
        const auto other = static_cast<Action>(a);
        if (other == row.action || buttons[a].set != own.set || !action_available(other, row.scope)) continue;
        for (const auto& b : config.keys(row.scope, other)) {
            const bool taps = b.trigger != Trigger::Hold && raw_press(other) != RawPress::Hold;
            const bool holds = b.trigger != Trigger::Short && b.trigger != Trigger::Click && raw_press(other) != RawPress::Tap;
            if ((held && !holds) || (tapped && !taps) || known(b)) continue;
            out.push_back({b, other});
        }
    }
    return out;
}
inline constexpr std::size_t tab_most_others = 4;
inline std::string other_words(const OtherKey& o, TabKey row) {
    const auto key = binding_words(o.key), from = " (from " + tab_key_label({row.scope, o.action}) + ")";
    return key.size() + from.size() <= tab_longest ? key + from : key.substr(0, tab_longest);
}

// The game's own words for its buttons within a text: it puts the picture there. Whether it also does so in Settings is being tried,
// on the pages for a tap, with the name behind it.
inline std::string button_picture(Action a) {
    static constexpr std::array<std::string_view, 12> names{"SCRIPT_RDOWN", "SCRIPT_RRIGHT", "SCRIPT_RLEFT", "SCRIPT_RUP", "SCRIPT_LB", "SCRIPT_RB",
                                                            "SCRIPT_LT", "SCRIPT_RT", "SCRIPT_LS", "SCRIPT_RS", "SCRIPT_SELECT", "FRONTEND_PAUSE"};  // as TapCross to TapOptions
    static constexpr std::array<std::string_view, 4> ways{"PAD_UP", "PAD_DOWN", "PAD_LEFT", "PAD_RIGHT"};
    const auto from = [&](Action first, std::size_t count) { return index(a) >= index(first) && index(a) < index(first) + count ? std::optional(index(a) - index(first)) : std::nullopt; };
    const auto word = [](std::string_view name) { return "~INPUT_" + std::string(name) + "~"; };
    for (const auto first : {Action::TapCross, Action::HoldCross}) if (const auto i = from(first, names.size())) return word(names[*i]);
    for (const auto first : {Action::PadUp, Action::HoldUp}) if (const auto i = from(first, ways.size())) return word("SCRIPT_" + std::string(ways[*i]));
    return "";
}
inline bool has_pictures(const TabKeys& page) { return !page.keys.empty() && !button_picture(page.keys.front().action).empty(); }

// A whole row of a page of actions.
inline std::string tab_row_words(const Config& config, TabKey row) {
    const auto picture = button_picture(row.action);
    const auto label = picture.empty() ? tab_key_label(row) + ": " : (raw_press(row.action) == RawPress::Hold ? "Hold " : "Press ") + picture + ": ";
    const auto space = tab_longest - label.size();
    const auto others = other_keys(config, row);
    if (others.empty()) return label + tab_key_words(config, row, space);
    std::string also;
    for (const auto& o : others) also += (also.empty() ? " (also " : " / ") + binding_words(o.key);
    for (const auto& more : {also + ")", " (+" + std::to_string(others.size()) + " more)"})
        if (more.size() < space) if (const auto own = tab_key_words(config, row, tab_longest); own.size() + more.size() <= space) return label + own + more;
    return label + tab_key_words(config, row, space);
}

// What the mod says: the rows of one page, and about the action whose keys are on the screen.
struct TabKeyState {
    std::uint32_t page = 0;           // of tab_keys()
    std::vector<std::string> names;   // its rows
    std::uint32_t reset = 0;          // the number of the last wish to have the usual keys on whole pages again (TabPageAsk), and what came of it:
    std::string reset_how;            // done, changed, no_menu, refused
    std::uint32_t asked = 0;          // number of the last question; 0: none yet
    std::optional<std::uint32_t> row; // the action
    std::vector<std::string> keys;    // each of its keys
    std::vector<std::string> others;  // and those of other actions that do the same
    bool own = false;                 // they are not the usual ones
    std::uint64_t revision = 0;       // grows with every change of the settings
    bool waiting = false;             // the next key is for it
    // How many keys were typed for this page: the one waited for, or Backspace. The mod keeps the last one, and the keyboard,
    // until the tab says what it was for, as only that sees where the player is. Not calm: a button before it may not show yet.
    std::uint32_t typed = 0;
    bool calm = true;
    // What happened last, how often anything did, and which key it was about (one more than there are: none).
    // added, replaced, removed, default, cancelled, timeout, reserved, same, crowded, full, needed, changed, refused, busy, no_menu
    std::string how;
    std::uint32_t events = 0, slot = 0;
    bool operator==(const TabKeyState&) const = default;
};
// And what it is asked for. The number makes a repeated question count once. It is repeated for as long as the page is
// shown; when it no longer is, the mod gives up by itself.
struct TabAsk {
    // The page is shown, and nothing is wanted; wait for a key; the typed one is for this slot; the usual keys again; the page is gone
    enum class What { At, Key, Take, Default, Leave } what = What::At;
    std::uint32_t number = 0, row = 0, slot = 0;
    std::uint64_t seen = 0;   // the revision that was on the screen
    std::uint32_t typed = 0;  // Take: which one, by TabKeyState::typed
};
// Which page the tab shows or is about to show, as often as it likes. With a number it wants the usual keys again, for the
// page or for all pages of its group. The number makes that happen once.
struct TabPageAsk { std::uint32_t page = 0, reset = 0; bool group = false; std::uint64_t seen = 0; };
inline constexpr std::array<const char*, 5> tab_asks{"at", "key", "take", "default", "leave"};
inline constexpr Time tab_settles = std::chrono::milliseconds(150);  // from a button of the mod to the row the game then has selected, with room to spare
inline constexpr std::uint32_t tab_no_slot = max_bindings_per_action;  // at none of the keys, or a new one

inline std::string tab_state(const TabKeyState& s) {
    const auto quoted = [](const std::string& words) {
        std::string out = "\"";
        for (const char c : words) out += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
        return out + '"';
    };
    const auto list = [&](const std::vector<std::string>& all) {
        std::string text = "[";
        for (std::size_t i = 0; i < all.size(); ++i) text += (i ? "," : "") + quoted(all[i]);
        return text + "]";
    };
    return "{\"prompts\":1,\"op\":\"names\",\"asked\":" + std::to_string(s.asked) + (s.row ? ",\"row\":" + std::to_string(*s.row) : "") + ",\"keys\":" + list(s.keys) + ",\"others\":" + list(s.others) + ",\"page\":" + std::to_string(s.page) + ",\"reset\":" + std::to_string(s.reset) + ",\"reset_how\":" + quoted(s.reset_how) + ",\"own\":" + (s.own ? "true" : "false") +
           ",\"revision\":" + std::to_string(s.revision) + ",\"waiting\":" + (s.waiting ? "true" : "false") + ",\"typed\":" + std::to_string(s.typed) + ",\"calm\":" + (s.calm ? "true" : "false") + ",\"how\":" + quoted(s.how) + ",\"events\":" + std::to_string(s.events) +
           ",\"slot\":" + std::to_string(s.slot) + ",\"names\":" + list(s.names) + "}\n";
}
inline std::optional<std::uint32_t> tab_number(const Json& j, const char* name) {
    const auto* n = j.find(name);
    if (!n || !n->is(Json::Type::Number) || !(n->number >= 0 && n->number < 4294967296.) || n->number != std::floor(n->number)) return {};
    return static_cast<std::uint32_t>(n->number);
}
inline std::optional<TabKeyState> read_tab_state(const Json& j) {
    using T = Json::Type;
    const auto asked = tab_number(j, "asked"), row = tab_number(j, "row"), revision = tab_number(j, "revision"), events = tab_number(j, "events"), slot = tab_number(j, "slot"), typed = tab_number(j, "typed"), page = tab_number(j, "page"), reset = tab_number(j, "reset");
    const auto *own = j.find("own"), *waiting = j.find("waiting"), *calm = j.find("calm"), *how = j.find("how"), *names = j.find("names"), *keys = j.find("keys"), *others = j.find("others"), *reset_how = j.find("reset_how");
    const auto texts = [](const Json* list, std::size_t least, std::size_t most) -> std::optional<std::vector<std::string>> {
        if (!list || !list->is(T::Array) || list->items.size() < least || list->items.size() > most) return {};
        std::vector<std::string> all;
        for (const auto& n : list->items) {
            if (!n.is(T::String) || n.text.empty() || n.text.size() > tab_longest) return {};
            all.push_back(n.text);
        }
        return all;
    };
    if (!page || *page >= tab_keys().size()) return {};
    const auto actions = tab_keys()[*page].keys.size();
    auto rows = texts(names, actions, actions), bound = texts(keys, 0, max_bindings_per_action), more = texts(others, 0, tab_most_others);
    if (!more || !reset || !reset_how || !reset_how->is(T::String) || !asked || !revision || !events || !slot || *slot > tab_no_slot || !own || !own->is(T::Boolean) || !waiting || !waiting->is(T::Boolean) || !typed || !calm || !calm->is(T::Boolean) || !how || !how->is(T::String) || !rows || !bound ||
        (j.find("row") && (!row || *row >= tab_key_count())) || (!row && (!bound->empty() || waiting->boolean))) return {};
    return TabKeyState{*page, std::move(*rows), *reset, reset_how->text, *asked, row, std::move(*bound), std::move(*more), own->boolean, *revision, waiting->boolean, *typed, calm->boolean, how->text, *events, *slot};
}
inline std::string tab_ask(const TabAsk& a) {
    return "{\"prompts\":1,\"op\":\"tab\",\"number\":" + std::to_string(a.number) + ",\"do\":\"" + tab_asks[static_cast<std::size_t>(a.what)] + "\",\"row\":" + std::to_string(a.row) +
           ",\"slot\":" + std::to_string(a.slot) + ",\"seen\":" + std::to_string(a.seen) + ",\"typed\":" + std::to_string(a.typed) + "}\n";
}
inline std::optional<TabAsk> read_tab_ask(const std::string& message) {
    if (!message.starts_with("{\"prompts\":1,\"op\":\"tab\"")) return {};
    const auto j = parse_json(message.substr(0, message.find('\n')));
    if (!j) return {};
    const auto number = tab_number(*j, "number"), row = tab_number(*j, "row"), slot = tab_number(*j, "slot"), seen = tab_number(*j, "seen"), typed = tab_number(*j, "typed");
    const auto* what = j->find("do");
    if (!number || !*number || !row || *row >= tab_key_count() || !slot || *slot > tab_no_slot || !seen || !typed || !what || !what->is(Json::Type::String)) return {};
    const auto it = std::find(tab_asks.begin(), tab_asks.end(), what->text);
    if (it == tab_asks.end()) return {};
    return TabAsk{static_cast<TabAsk::What>(it - tab_asks.begin()), *number, *row, *slot, *seen, *typed};
}
inline std::string tab_page_ask(const TabPageAsk& a) {
    return "{\"prompts\":1,\"op\":\"tab_page\",\"page\":" + std::to_string(a.page) + ",\"reset\":" + std::to_string(a.reset) + ",\"group\":" + (a.group ? "true" : "false") + ",\"seen\":" + std::to_string(a.seen) + "}\n";
}
inline std::optional<TabPageAsk> read_tab_page_ask(const std::string& message) {
    if (!message.starts_with("{\"prompts\":1,\"op\":\"tab_page\"")) return {};
    const auto j = parse_json(message.substr(0, message.find('\n')));
    if (!j) return {};
    const auto page = tab_number(*j, "page"), reset = tab_number(*j, "reset"), seen = tab_number(*j, "seen");
    const auto* group = j->find("group");
    if (!page || *page >= tab_keys().size() || !reset || !seen || !group || !group->is(Json::Type::Boolean)) return {};
    return TabPageAsk{*page, *reset, group->boolean, *seen};
}
}  // namespace kbm::diag
