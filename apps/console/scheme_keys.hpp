// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The page "Control Scheme" of the game: what each button does there, and the key it has with us. The text only says what it does, and
// the picture beside it is that of the key. The mod knows the keys and sends both, the program for the prompts puts them into
// the game. docs/INGAME-SETTINGS.md
#include "tab_keys.hpp"
#include <span>

namespace kbm::diag {
// `keys`: one; or two that are held together; for the left stick those for up, down, left and right, where Key::Count is none.
// None: the button keeps the game's picture. Without words the button keeps the game's own text, and only its picture is ours.
struct SchemeText { std::uint32_t situation = 0, place = 0; bool held = false; std::string words; std::vector<Key> keys{}; bool operator==(const SchemeText&) const = default; };
// The situations one can look at there, as the game counts them, in the order of its list: 0, 7, 1, 4, 5, 6, 2, 3.
enum class Scheme : std::uint32_t { OnFoot = 0, Melee = 1, Swimming = 2, Parachute = 3, Vehicle = 4, Aircraft = 5, Bicycle = 6, Aiming = 7 };
inline constexpr std::size_t scheme_situations = 8, scheme_places = 18, scheme_most = 5, scheme_longest = 25;
// The order in which the game fills the page. Known from its own texts there: their numbers are made from names like MAP, AIM, DUCK
// and LOOK_BEHIND (log 52). 14 is the left stick, 16 the right one.
inline constexpr std::uint32_t scheme_left_stick = 14, scheme_right_stick = 16;
inline std::optional<std::uint32_t> scheme_place(PadOutput o) {
    using enum PadOutput;
    static constexpr std::pair<PadOutput, std::uint32_t> all[]{{Touchpad, 0}, {Options, 1}, {L2, 2}, {R2, 3}, {L1, 4}, {R1, 5}, {Up, 6}, {Down, 7}, {Left, 8}, {Right, 9},
                                                               {Triangle, 10}, {Cross, 11}, {Square, 12}, {Circle, 13}, {L3, 15}, {R3, 17}};
    for (const auto& [output, place] : all) if (output == o) return place;
    return {};
}
// In capitals, as all texts there.
inline std::string scheme_words(std::string label, bool has_key) {
    if (!has_key) label += ": No key";
    for (auto& c : label) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return label;
}
constexpr Context scheme_context(Scheme s) {
    switch (s) {
        case Scheme::Vehicle: return Context::Vehicle;
        case Scheme::Aircraft: return Context::Plane;
        case Scheme::Bicycle: return Context::Bicycle;
        case Scheme::Parachute: return Context::Parachute;
        default: return Context::Gameplay;
    }
}
// What a button is for comes from the names of the game's own texts (log 54); which key it is, from the buttons the mod really sends
// there. A button whose use is not known, or that has none, keeps the game's text.
inline std::vector<SchemeText> scheme_texts(const Config& config) {
    using enum Action;
    using S = Scheme;
    constexpr auto in = [](auto... s) { return ((1u << static_cast<std::uint32_t>(s)) | ...); };
    constexpr unsigned foot = in(S::OnFoot), aiming = in(S::Aiming), melee = in(S::Melee), swim = in(S::Swimming), chute = in(S::Parachute), car = in(S::Vehicle), air = in(S::Aircraft), cycle = in(S::Bicycle);
    constexpr unsigned drives = car | air | cycle, walks = foot | aiming | melee | swim | chute;
    struct Use { unsigned where; PadOutput button; const char* label; Action action, other = Count; bool held = false, aim = false; };  // aim: a key of the layer for it
    using P = PadOutput;
    static constexpr Use uses[]{
        {walks | drives, P::Touchpad, "Map", Map}, {walks | drives, P::Options, "Pause", Pause},
        {foot | aiming, P::L2, "Aim", Aim}, {melee, P::L2, "Lock on", Aim}, {swim, P::L2, "Strafe", Aim}, {chute, P::L2, "Turn left", ChuteBrakeLeft},
        {car | cycle, P::L2, "Brake", Brake}, {air, P::L2, "Throttle down", ThrottleDown},
        {foot | aiming, P::R2, "Fire", Fire}, {melee, P::R2, "Grapple", Fire}, {swim, P::R2, "Attack", Fire}, {chute, P::R2, "Turn right", ChuteBrakeRight},
        {car, P::R2, "Accelerate", Accelerate}, {air, P::R2, "Throttle up", ThrottleUp}, {cycle, P::R2, "Pedal", Accelerate},
        {foot, P::L1, "Pick up weapon", PickUp}, {walks & ~melee, P::L1, "Holster", Holster}, {drives, P::L1, "Draw weapon", DrawWeapon},
        {(walks & ~melee) | drives, P::L1, "Weapon wheel", Inventory, Count, true},
        {foot | aiming, P::R1, "Take cover", TakeCover}, {aiming, P::R1, "Quick throw", QuickThrow}, {swim, P::R1, "Dive", TakeCover},
        {chute | drives, P::R1, "Attack", Fire}, {car, P::R1, "Eat / drink", Consume},
        {foot | chute | drives, P::Up, "Phone", Phone}, {chute, P::Up, "Scanner", Phone, Count, true},
        {aiming, P::Up, "Zoom in", ZoomIn, Count, false, true}, {aiming, P::Down, "Zoom out", ZoomOut, Count, false, true},
        {foot | swim | chute | drives, P::Down, "HUD", PadDown},
        {car, P::Left, "Left indicator", IndicatorLeft}, {air, P::Left, "Vehicle menu", PadLeft}, {aiming, P::Left, "Switch shoulder", SwitchShoulder, Count, false, true},
        {foot | swim | chute | car | air, P::Left, "Radio", RadioMenu, Count, true},
        {foot | aiming, P::Right, "Detonate", PadRight}, {car, P::Right, "Right indicator", IndicatorRight}, {foot | swim | chute | drives, P::Right, "Switch character", PadRight, Count, true},
        {foot, P::Triangle, "Interact", Interact}, {foot, P::Triangle, "Enter vehicle", EnterVehicle}, {aiming, P::Triangle, "Quick swap", Interact, EnterVehicle},
        {chute, P::Triangle, "Detach", ChuteDetach}, {car | air, P::Triangle, "Exit", ExitVehicle}, {cycle, P::Triangle, "Get off", ExitVehicle},
        {foot, P::Cross, "Jump", Jump}, {melee, P::Cross, "Dodge", Jump}, {swim, P::Cross, "Surface", Jump}, {chute, P::Cross, "Open parachute", ChuteDeploy},
        {car, P::Cross, "Handbrake", Handbrake}, {cycle, P::Cross, "Sprint", Sprint},
        {foot | aiming, P::Square, "Reload / melee", Reload}, {melee, P::Square, "Attack", Reload}, {swim, P::Square, "Melee", Reload},
        {car | cycle, P::Square, "Melee", VehicleMelee}, {air, P::Square, "Yaw left", YawLeft},
        {foot | aiming, P::Circle, "Crouch", Crouch}, {car, P::Circle, "Headlights", Headlights}, {car, P::Circle, "Duck", Duck, Count, true},
        {air, P::Circle, "Yaw right", YawRight}, {cycle, P::Circle, "Hop", BicycleHop},
        {foot | aiming, P::L3, "Sprint", Sprint}, {swim, P::L3, "Swim faster", Sprint}, {car, P::L3, "Horn", Horn}, {cycle, P::L3, "Bell", BicycleBell},
        {foot | swim | chute | drives, P::R3, "Look behind", LookBehind}, {aiming, P::R3, "Accurate aim", AimDownSight, Count, false, true},
        {foot | car, P::L3, "Focus (L3+R3)", FocusMode}, {foot | car, P::R3, "Focus (L3+R3)", FocusMode},
    };
    static const auto layout = candidate_layout();
    std::vector<SchemeText> out;
    for (std::uint32_t s = 0; s < scheme_situations; ++s) {
        const auto context = scheme_context(static_cast<Scheme>(s));
        const auto& buttons = layout.contexts[index(context)];
        const auto here = 1u << s;
        const bool aims = here == aiming;
        // While aiming, a key of that layer does that instead.
        const auto taken = [&](Key key) {
            for (std::size_t a = 0; aims && a < action_count; ++a)
                if (const auto action = static_cast<Action>(a); action_available(action, Layer::Aim))
                    for (const auto& b : config.keys(Layer::Aim, action)) if (b.key == key) return true;
            return false;
        };
        const auto together = [](const Binding& b) { return b.with == Key::Count ? std::vector<Key>{b.key} : std::vector<Key>{b.with, b.key}; };
        std::array<std::size_t, scheme_places> many{};
        for (const auto& use : uses) {
            const auto place = scheme_place(use.button);
            if (!(use.where >> s & 1) || !place || many[*place] == scheme_most) continue;
            std::vector<Binding> keys;
            const auto add = [&](const Binding& b) { if (std::find(keys.begin(), keys.end(), b) == keys.end()) keys.push_back(b); };
            for (const auto action : {use.action, use.other}) {
                if (action == Count) continue;
                if (use.aim) for (const auto& b : config.keys(Layer::Aim, action)) add(b);
                else for (const auto& b : config.keys(context, action)) if (!taken(b.key)) add(b);
            }
            // Without a key of its own: one that presses this button and does nothing else. Not for a hold, which a tap would not be,
            // and not for two buttons at once. A key that always holds the button is no tap, and one that only taps it does not keep it down.
            const bool stays = use.button == PadOutput::L2 || use.button == PadOutput::R2 || use.button == PadOutput::L3 || use.button == PadOutput::R3 || use.action == Fire || use.action == Handbrake || use.action == Sprint;
            const auto does_only_this = [&](const Binding& b) {
                if (b.with != Key::Count || b.trigger != Trigger::Press || taken(b.key)) return false;
                for (std::size_t a = 0; a < action_count; ++a) {
                    const auto action = static_cast<Action>(a);
                    if (!action_available(action, context) || buttons[a].empty() || (buttons[a].set.count() == 1 && buttons[a].has(use.button))) continue;
                    for (const auto& other : config.keys(context, action)) if (other.key == b.key) return false;
                }
                return true;
            };
            if (keys.empty() && !use.held && !use.aim && use.action != FocusMode) for (std::size_t a = 0; a < action_count; ++a)
                if (const auto action = static_cast<Action>(a); action_available(action, context) && buttons[a].set.count() == 1 && buttons[a].has(use.button) && raw_press(action) != (stays ? RawPress::Tap : RawPress::Hold))
                    for (const auto& b : config.keys(context, action)) if (does_only_this(b)) add(b);
            if (keys.empty() && aims) continue;  // its key does something else there: the game's text
            ++many[*place];
            // One key, the first without another to hold; for a hold rather one that can hold.
            const auto taps = [](const Binding& b) { return b.trigger == Trigger::Short || (is_wheel(b.key) && b.trigger != Trigger::Toggle); };
            if (use.held) std::stable_partition(keys.begin(), keys.end(), [&](const Binding& b) { return !taps(b); });
            const auto alone = std::find_if(keys.begin(), keys.end(), [&](const Binding& b) { return b.with == Key::Count && (!use.held || taps(b) == taps(keys.front())); });
            const auto one = alone != keys.end() ? alone : keys.begin();
            if (one == keys.end()) { out.push_back({s, *place, use.held, scheme_words(use.label, false)}); continue; }
            // A key that is pressed once to begin and once to end is not held, also if the button is.
            const bool toggles = one->trigger == Trigger::Toggle;
            const auto label = std::string(use.label) + (toggles && std::string_view(use.label).size() + 9 <= scheme_longest ? " (toggle)" : "");
            out.push_back({s, *place, !toggles && ((use.held && !taps(*one)) || one->trigger == Trigger::Hold), scheme_words(label, true), together(*one)});
        }
        // The game's own texts are for what nobody could name yet, or while aiming for what has no key then. The button still has one.
        const auto others = button_keys(config, layout, context, aims ? std::optional(Layer::Aim) : std::nullopt);
        for (std::size_t o = 0; o < pad_output_count; ++o)
            if (const auto place = scheme_place(static_cast<PadOutput>(o)); place && !many[*place] && others[o]) out.push_back({s, *place, false, "", together(*others[o])});
        // The first key of each direction, also one that only moves the stick. Two keys at once are too much for that picture: then it
        // is the game's.
        const auto directions = [&](const char* label, std::array<Action, 4> ways) {
            static constexpr std::array<Action, 4> stick{LeftStickUp, LeftStickDown, LeftStickLeft, LeftStickRight};
            std::vector<Key> keys;
            bool any = false, drawn = false;
            for (std::size_t w = 0; w < ways.size(); ++w) {
                auto key = Key::Count;
                if (ways[w] != Count) for (const auto way : {ways[w], stick[w]}) if (action_available(way, context))
                    for (const auto& b : config.keys(context, way)) {
                        if (taken(b.key)) continue;
                        any = true;
                        if (key == Key::Count && b.with == Key::Count) key = b.key, drawn = true;
                    }
                keys.push_back(key);
            }
            out.push_back({s, scheme_left_stick, false, scheme_words(label, any), drawn ? keys : std::vector<Key>{}});
        };
        if (here & air) directions("Pitch / roll", {PitchDown, PitchUp, RollLeft, RollRight});
        else if (here & drives) directions("Steer", {Count, Count, SteerLeft, SteerRight});
        else if (here & chute) directions("Steer", {ChuteForward, ChuteBack, ChuteLeft, ChuteRight});
        else directions("Move", {MoveForward, MoveBack, MoveLeft, MoveRight});
        out.push_back({s, scheme_right_stick, false, "LOOK", {}});  // always the mouse
    }
    return out;
}

// Keys go as their numbers, one more than in Key, and 0 for none: with their names and unusual keys it was more than the 8192 bytes
// of one message (Vito). Both programs are built and sent together.
inline std::string scheme_message(const std::vector<SchemeText>& texts) {
    std::string list;
    for (const auto& t : texts) {
        list += std::string(list.empty() ? "[" : ",[") + std::to_string(t.situation) + "," + std::to_string(t.place) + "," + (t.held ? "true" : "false") + ",\"";
        for (const char c : t.words) list += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
        list += '"';
        for (const auto k : t.keys) list += "," + std::to_string(k == Key::Count ? 0 : index(k) + 1);
        list += ']';
    }
    return "{\"prompts\":1,\"op\":\"scheme\",\"texts\":[" + list + "]}\n";
}
inline std::optional<std::vector<SchemeText>> read_scheme(const Json& j) {
    using T = Json::Type;
    const auto* list = j.find("texts");
    if (!list || !list->is(T::Array) || list->items.size() > scheme_situations * scheme_places * scheme_most) return {};
    std::array<std::array<std::size_t, scheme_places>, scheme_situations> many{};
    std::vector<SchemeText> out;
    const auto whole = [](const Json& n, std::size_t below) { return n.is(T::Number) && n.number >= 0 && n.number < static_cast<double>(below) && n.number == std::floor(n.number); };
    for (const auto& t : list->items) {
        if (!t.is(T::Array) || t.items.size() < 4 || t.items.size() > 8 || !whole(t.items[0], scheme_situations) || !whole(t.items[1], scheme_places) || !t.items[2].is(T::Boolean) || !t.items[3].is(T::String)) return {};
        const auto situation = static_cast<std::uint32_t>(t.items[0].number), place = static_cast<std::uint32_t>(t.items[1].number);
        const auto& words = t.items[3].text;
        std::vector<Key> keys;
        for (std::size_t i = 4; i < t.items.size(); ++i) {
            if (!whole(t.items[i], key_count + 1)) return {};
            const auto n = static_cast<std::size_t>(t.items[i].number);
            keys.push_back(n ? static_cast<Key>(n - 1) : Key::Count);
        }
        const bool stick = place == scheme_left_stick;
        if (!keys.empty() && (stick ? keys.size() != 4 : keys.size() > 2 || std::find(keys.begin(), keys.end(), Key::Count) != keys.end())) return {};
        if ((words.empty() && keys.empty()) || words.size() > scheme_longest || ++many[situation][place] > scheme_most) return {};
        out.push_back({situation, place, t.items[2].boolean, words, keys});
    }
    return out;
}
}  // namespace kbm::diag
