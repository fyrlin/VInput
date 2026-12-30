// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
// A simulated adapter only. Guesses in the worksheet must never become a default PadLayout.
#include "../src/json.hpp"
#include "kbm/gfx/key_shapes.hpp"
#include "kbm/gfx/menu_agent.hpp"
#include "kbm/layouts.hpp"
#include "kbm/output.hpp"
#include "prompt_listener.hpp"
#include "test.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <thread>

using namespace kbm;
using namespace std::chrono_literals;

namespace {
Json read_json(const char* file) {
    std::ifstream in(file);
    CHECK(in);
    auto value = parse_json(std::string(std::istreambuf_iterator<char>(in), {}));
    CHECK(value);
    return *value;
}
const Json& field(const Json& value, std::string_view name) {
    const auto* f = value.find(name);
    CHECK(f);
    return *f;
}
std::string asset(Key key) {
    static const auto map = read_json(KBM_SOURCE_DIR "/ui/keyglyph-map.json");
    return field(field(map, "glyphs"), key_glyph(key)).text;
}
struct Row {
    Context context;
    Scope scope;
    Action action;
    std::vector<PadOutput> buttons;
};

const std::vector<Row>& worksheet() {
    static const auto rows = [] {
        constexpr std::string_view names[] = {
            "Cross", "Circle", "Square", "Triangle", "L1", "R1", "L2", "R2", "L3", "R3",
            "Up", "Down", "Left", "Right", "Options", "Create", "Touchpad",
            "LeftStickUp", "LeftStickDown", "LeftStickLeft", "LeftStickRight",
            "RightStickUp", "RightStickDown", "RightStickLeft", "RightStickRight"
        };
        static_assert(std::size(names) == pad_output_count);
        std::vector<Row> entries;
        const auto data = read_json(KBM_SOURCE_DIR "/data/prompt-map.json");
        for (const auto& item : field(data, "rows").items) {
            const auto context = parse_context(field(item, "context").text).value();
            const auto& layer = field(item, "layer");
            const auto scope = layer.is(Json::Type::Null) ? Scope(context) : parse_scope(layer.text).value();
            const auto action = parse_action(field(item, "action").text).value();
            CHECK(action_available(action, scope));
            Row row{context, scope, action, {}};
            std::istringstream combo(field(item, "button").text);
            for (std::string name; std::getline(combo, name, '+');) {
                const auto button = std::find(std::begin(names), std::end(names), name);
                CHECK(button != std::end(names));
                row.buttons.push_back(static_cast<PadOutput>(button - std::begin(names)));
            }
            CHECK(row.buttons.empty() == (field(item, "status").text == "unknown"));
            entries.push_back(row);
        }
        CHECK(!entries.empty());
        return entries;
    }();
    return rows;
}

// The fake game can identify an action. A button alone is never enough.
// Select just the tested situation because PadLayout has one row per context.
struct Scene {
    Input input;
    PromptResolver resolver;
    GameState game;
    PadLayout layout;
    Time now{};
    explicit Scene(Context context = Context::Gameplay) {
        game.context = context;
        input.set_context(context, now);
        input.key(Key::F12, true, now);
        input.key(Key::F12, false, now);
        game.prompts.emplace();
    }
    void add(Action action, PadOutput button) {
        layout.at(*game.context, action).add(button);
        game.prompts->push_back({static_cast<std::uint32_t>(game.prompts->size() + 1), action, button});
    }
    void show(Action action, Scope scope, PadOutput fallback) {
        for (const auto& row : worksheet())
            if (row.context == game.context && row.scope == scope && row.action == action) {
                // Keep the synthetic test usable if an owner later withdraws an assumption.
                add(action, row.buttons.empty() ? fallback : row.buttons.front());
                return;
            }
        CHECK(false);
    }
    std::vector<PromptView> update(Time elapsed = 1ms) {
        game.time = now += elapsed;
        return resolver.update(input.view(now), layout, game, now);
    }
    void bind(Action action, std::optional<Binding> value) {
        const auto result = rebind(input.config(), *game.context, action, 0, value);
        CHECK(result.ok());
        CHECK(!has_errors(input.set_config(result.config, now)));
    }
};

void original(const PromptView& view, OriginalReason reason) {
    CHECK(view.reason == reason && !view.key && view.path.empty());
}
}  // namespace

TEST(prompt_map_all_rows_respect_scope_and_missing_button_evidence) {
    for (auto layout : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        const auto config = default_config(layout);
        Input input(config);
        input.key(Key::F12, true, 0ms);
        input.key(Key::F12, false, 1ms);
        PadLayout fake;
        for (const auto& row : worksheet()) {
            input.set_context(row.context, 2ms);
            auto view = input.view(2ms);
            if (row.scope.is_layer()) {
                const auto layer = row.scope.layer();
                view.snapshot.layers.set(index(layer));
                if (layer == Layer::RadioCategories) view.snapshot.layers.set(index(Layer::Radio));
            }
            auto& outputs = fake.at(row.context, row.action);
            outputs = {};
            GameState game;
            game.time = 2ms;
            game.context = row.context;
            game.prompts.emplace();
            for (auto button : row.buttons) {
                outputs.add(button);
                game.prompts->push_back({static_cast<std::uint32_t>(game.prompts->size() + 1), row.action, button});
            }
            if (row.buttons.empty()) game.prompts->push_back({1, row.action, PadOutput::Cross});
            const auto prompts = PromptResolver{}.update(view, fake, game, 2ms);
            CHECK(prompts.size() == game.prompts->size());
            const auto& bindings = config.keys(row.scope, row.action);
            for (const auto& prompt : prompts) {
                if (row.buttons.empty()) original(prompt, OriginalReason::ButtonMismatch);
                else if (bindings.empty()) original(prompt, OriginalReason::Unbound);
                else {
                    CHECK(prompt.reason == OriginalReason::None);
                    CHECK(prompt.path.size() == 1 && prompt.path.front().binding == bindings.front());
                    CHECK(!asset(prompt.path.front().binding.key).empty());
                }
            }
        }
    }
}

TEST(prompt_map_shared_button_follows_rebind_chord_unbind_and_device_handoff) {
    Scene s;
    s.show(Action::Interact, Context::Gameplay, PadOutput::Triangle);
    // Force the shared-button case even if a future observation separates the two.
    s.add(Action::EnterVehicle, s.game.prompts->front().button);
    CHECK(s.game.prompts->size() == 2);
    CHECK(s.game.prompts->front().button == s.game.prompts->back().button);
    const auto pair = s.update();
    CHECK(asset(pair[0].key.value()) == "E" && asset(pair[1].key.value()) == "F");
    s.bind(Action::Interact, Key::Mouse4);
    CHECK(asset(s.update().at(0).key.value()) == "mouse_side_1");
    s.input.controller_button(s.now);
    for (const auto& v : s.update()) original(v, OriginalReason::ControllerActive);
    s.input.key(Key::F12, true, s.now);
    CHECK(asset(s.update().at(0).key.value()) == "mouse_side_1");
    s.bind(Action::Interact, Binding{Key::J, Trigger::Hold, Key::LCtrl});
    const auto combo = s.update().at(0);
    CHECK(!combo.key && combo.path.size() == 1);
    const auto b = combo.path.front().binding;
    CHECK(asset(b.with) == "ctrl" && asset(b.key) == "J" && b.trigger == Trigger::Hold);
    s.bind(Action::Interact, std::nullopt);
    const auto unbound = s.update();
    original(unbound[0], OriginalReason::Unbound);
    CHECK(asset(unbound[1].key.value()) == "F");
    s.game.prompts->back().action.reset();
    original(s.update().at(1), OriginalReason::ActionUnknown);
}

TEST(prompt_map_layout_switch_requires_a_known_button_and_respects_overrides) {
    Scene s(Context::Helicopter);
    // A fake button isolates the layout change. Initially the adapter has no match.
    s.game.prompts->push_back({1, Action::RollLeft, PadOutput::Cross});
    original(s.update().at(0), OriginalReason::ButtonMismatch);
    s.game.prompts->clear();
    s.show(Action::RollLeft, Context::Helicopter, PadOutput::Cross);
    CHECK(asset(s.update().at(0).key.value()) == "A");  // the pad is now the second key
    s.input.set_config(switch_layout(s.input.config(), KeyboardLayout::Compact), s.now);
    CHECK(asset(s.update().at(0).key.value()) == "A");
    s.bind(Action::RollLeft, Key::Mouse5);
    s.input.set_config(switch_layout(s.input.config(), KeyboardLayout::Standard), s.now);
    CHECK(asset(s.update().at(0).key.value()) == "mouse_side_2");
}

TEST(prompt_map_tab_on_foot_separates_pick_up_from_inventory) {
    Scene s;
    s.show(Action::PickUp, Context::Gameplay, PadOutput::L1);
    s.show(Action::Inventory, Context::Gameplay, PadOutput::L1);
    const auto pair = s.update();
    CHECK(pair.size() == 2);
    CHECK(pair[0].path.at(0).binding == Binding(Key::Tab, Trigger::Short));
    CHECK(pair[1].path.at(0).binding == Binding(Key::Tab, Trigger::Hold));
    CHECK(asset(pair[0].path[0].binding.key) == "tab" && asset(pair[1].path[0].binding.key) == "tab");
    CHECK(!pair[1].key);  // a display without a hold cue must keep the original
    const auto threshold = std::chrono::milliseconds(s.input.config().gestures.hold_ms);
    s.input.key(Key::Tab, true, s.now);
    s.now += threshold - 1ms;
    s.input.key(Key::Tab, false, s.now);
    const auto tap = s.update();
    CHECK(tap[0].completions == 1 && tap[1].completions == 0);
    s.input.key(Key::Tab, true, s.now);
    const auto hold = s.update(threshold);
    CHECK(hold[1].completions == 1);
    // When the wheel blocks pickup the resolver drops that prompt's history.
    // Check lifetime counts at Input instead, across both sides of the layer change.
    if (ended_by_wheel(Action::PickUp)) original(hold[0], OriginalReason::Unbound);
    CHECK(s.input.snapshot(s.now).layers[index(Layer::WeaponWheel)]);
    s.input.key(Key::Tab, false, s.now);
    const auto restored = s.update();
    CHECK(restored[0].path.at(0).binding == Binding(Key::Tab, Trigger::Short));
    const auto snapshot = s.input.snapshot(s.now);
    CHECK(snapshot.presses[index(Action::PickUp)] == 1);
    CHECK(snapshot.presses[index(Action::Inventory)] == 1);
}

TEST(button_pictures_match_the_keys_for_the_current_context_and_layer) {
    const auto layout = candidate_layout();
    for (const auto keyboard : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        const auto config = default_config(keyboard);
        const auto check = [&](Context context, std::optional<Layer> layer, unsigned number, PadOutput button, bool shown = true) {
            const auto key = button_keys(config, layout, context, layer)[index(button)];
            const auto pictures = gfx::button_pictures(config, layout, context, layer);
            const auto picture = std::find_if(pictures.begin(), pictures.end(), [number](const auto& p) { return p.number == number; });
            CHECK(key.has_value() == shown);
            CHECK((picture != pictures.end()) == shown);
            if (key) {
                CHECK(picture->key == key_name(key->key));
                CHECK(!picture->shape.empty() && std::ranges::equal(picture->shape, gfx::key_shape(key_glyph(key->key))));
            }
        };
        check(Context::Vehicle, {}, 36, PadOutput::R1);
        check(Context::Vehicle, {}, 37, PadOutput::R2);
        check(Context::Gameplay, Layer::WeaponWheel, 33, PadOutput::Triangle);
        check(Context::Vehicle, Layer::WeaponWheel, 36, PadOutput::R1);
        check(Context::Vehicle, Layer::WeaponWheel, 30, PadOutput::Cross);  // the helmet on the item page
        check(Context::Vehicle, Layer::Radio, 30, PadOutput::Cross);
        check(Context::Vehicle, Layer::Radio, 36, PadOutput::R1);
        check(Context::Menu, {}, 30, PadOutput::Cross);
        check(Context::Menu, {}, 31, PadOutput::Circle);
        check(Context::Map, {}, 30, PadOutput::Cross);
        check(Context::Map, {}, 12, PadOutput::LeftStickUp);
    }
}

TEST(every_icon_menu_directions_stick_clicks_and_mouse_arrows_follow_the_players_keys) {
    struct Icon { unsigned number; const char* standard; const char* changed; };
    constexpr Icon keys[]{
        {4, "Up", "I"}, {5, "Down", "K"}, {6, "Left", "J"}, {7, "Right", "L"},
        {8, "Up+Down+Left+Right", "I+K+J+L"}, {9, "Up+Down+Left+Right", "I+K+J+L"},
        {10, "Left+Right", "J+L"}, {11, "Up/Down", "I/K"},
        {12, "Up", "I"}, {13, "Down", "K"}, {14, "Left", "J"}, {15, "Right", "L"}, {16, "C", "B"},
        {17, "Up+Down+Left+Right", "I+K+J+L"}, {18, "Up/Down", "I/K"}, {19, "Left+Right", "J+L"},
        {20, "Up+Down+Left+Right", "I+K+J+L"}, {25, "V", "N"}, {58, "Up+Down+Left+Right", "I+K+J+L"},
    };
    struct Motion { unsigned number; const char* label; unsigned arrows; };
    constexpr Motion mouse[]{
        {21, "Mouse up", 1}, {22, "Mouse down", 2}, {23, "Mouse left", 4}, {24, "Mouse right", 8},
        {26, "Mouse up down left right", 15}, {27, "Mouse up down", 3}, {28, "Mouse left right", 12},
        {29, "Mouse up down left right", 15}, {59, "Mouse up down left right", 15},
    };
    static_assert(std::size(keys) + std::size(mouse) == 28);
    for (auto keyboard : {KeyboardLayout::Standard, KeyboardLayout::Compact}) for (bool changed : {false, true}) {
        auto config = default_config(keyboard);
        if (changed) {
            config.edit(Context::Menu, Action::NavUp) = {Key::I};
            config.edit(Context::Menu, Action::NavDown) = {Key::K};
            config.edit(Context::Menu, Action::NavLeft) = {Key::J};
            config.edit(Context::Menu, Action::NavRight) = {Key::L};
            config.edit(Context::Menu, Action::MapRecentre) = {Key::B};
            config.edit(Context::Menu, Action::MapFlatView) = {Key::N};
        }
        const auto pictures = gfx::button_pictures(config, candidate_layout(), Context::Menu);
        const auto drawing = [&](unsigned number, std::string_view label) {
            CHECK(std::ranges::count(pictures, number, &gfx::ButtonPicture::number) == 1);
            const auto icon = std::ranges::find(pictures, number, &gfx::ButtonPicture::number);
            CHECK(icon->key == label && !icon->shape.empty());
            return icon->shape;
        };
        for (const auto& k : keys) {
            const std::string_view label = changed ? k.changed : k.standard;
            const auto shape = drawing(k.number, label);
            if (const auto single = parse_key(label)) CHECK(std::ranges::equal(shape, gfx::key_shape(key_glyph(*single))));
            else {
                std::size_t words = 0;
                for (auto rest = label; !rest.empty();) {
                    const auto end = rest.find_first_of("+/");
                    words += gfx::key_shape(key_glyph(parse_key(rest.substr(0, end)).value())).size();
                    if (end == rest.npos) break;
                    rest.remove_prefix(end + 1);
                }
                CHECK(shape.size() == words);
            }
        }
        for (const auto& motion : mouse) {
            const auto shape = drawing(motion.number, motion.label);
            // Each arrow has two filled triangles. Check its outer tip in 1/16 pixels on a 64 px square.
            constexpr int tips[][2]{{512, 0}, {512, 1024}, {0, 512}, {1024, 512}};
            auto at = gfx::key_shape("mouse").size();
            for (unsigned i = 0; i < 4; ++i) if (motion.arrows & (1u << i)) {
                CHECK(at + 18 <= shape.size() && shape[at + 2] == 3);
                CHECK(shape[at + 3] == tips[i][0] && shape[at + 4] == tips[i][1]);
                at += 18;
            }
            CHECK(at == shape.size());
        }
    }
}

TEST(menu_option_pictures_follow_the_worksheet_and_only_the_menu_bindings) {
    struct Row { Action action; PadOutput output; unsigned number; Key original, changed; };
    constexpr Row rows[]{
        {Action::MenuOption, PadOutput::Square, 32, Key::R, Key::H},
        {Action::MenuExtra, PadOutput::Triangle, 33, Key::Y, Key::Tab},
        {Action::SubTabLeft, PadOutput::L2, 35, Key::PageUp, Key::K},
        {Action::SubTabRight, PadOutput::R2, 37, Key::PageDown, Key::L},
    };
    const auto layout = candidate_layout();
    for (auto keyboard : {KeyboardLayout::Standard, KeyboardLayout::Compact}) {
        const auto defaults = default_config(keyboard);
        auto changed = defaults;
        for (const auto& row : rows) {
            const auto entry = std::ranges::find_if(worksheet(), [&](const auto& item) {
                return item.context == Context::Menu && !item.scope.is_layer() && item.action == row.action;
            });
            CHECK(entry != worksheet().end() && entry->buttons == std::vector{row.output});
            changed.edit(Context::Menu, row.action) = {row.changed};
        }
        for (bool rebound : {false, true}) {
            const auto& config = rebound ? changed : defaults;
            const auto keys = button_keys(config, layout, Context::Menu);
            const auto pictures = gfx::button_pictures(config, layout, Context::Menu);
            for (const auto& row : rows) {
                const auto key = rebound ? row.changed : row.original;
                CHECK(keys[index(row.output)] == Binding{key});
                const auto picture = std::ranges::find(pictures, row.number, &gfx::ButtonPicture::number);
                CHECK(picture != pictures.end() && picture->key == key_name(key));
                CHECK(!picture->shape.empty() && std::ranges::equal(picture->shape, gfx::key_shape(key_glyph(key))));
            }
        }
        const auto unchanged = [&](Context context, std::optional<Layer> layer = {}) {
            CHECK(button_keys(defaults, layout, context, layer) == button_keys(changed, layout, context, layer));
        };
        unchanged(Context::Map);
        for (auto context : {Context::Gameplay, Context::Vehicle}) {
            unchanged(context);
            unchanged(context, Layer::WeaponWheel);
            unchanged(context, Layer::Radio);
        }
    }
}

namespace {
// Let the OS choose a loopback port. Never send test messages to the mod.
std::uint16_t test_prompt_port() {
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    CHECK(fd >= 0);
    socklen_t size = sizeof local;
    const bool found = ::bind(fd, reinterpret_cast<sockaddr*>(&local), size) == 0 &&
                       ::getsockname(fd, reinterpret_cast<sockaddr*>(&local), &size) == 0;
    CHECK(::close(fd) == 0 && found);
    const auto port = ntohs(local.sin_port);
    return port == diag::prompt_port ? test_prompt_port() : port;
}

template<class Ready>
void await_prompt(Ready ready) {
    const auto until = std::chrono::steady_clock::now() + 2s;
    while (!ready()) {
        CHECK(std::chrono::steady_clock::now() < until);
        std::this_thread::yield();
    }
}
}  // namespace

namespace {
void check_scheme(const std::vector<diag::SchemeText>& texts) {
    unsigned counts[8][18]{};
    std::set<std::string> distinct;
    for (const auto& t : texts) {
        CHECK(t.situation < 8 && t.place < 18 && ++counts[t.situation][t.place] <= 5);
        if (!t.words.empty()) distinct.insert(t.words);
        CHECK((!t.words.empty() || !t.keys.empty()) && t.words.size() <= 25 && t.words.find_first_of("abcdefghijklmnopqrstuvwxyz") == std::string::npos);
    }
    CHECK(distinct.size() <= 128);
    const auto message = diag::scheme_message(texts);
    CHECK(message.size() < 8192 && message.back() == '\n');
    const auto json = parse_json(message);
    CHECK(json && diag::read_scheme(*json) == texts);
    diag::PromptListener listener;
    CHECK(!listener.take(message, 1s) && listener.scheme() == texts);
}

// Console text names in place order (log 54), independent of scheme_place and the layout.
// "-" has no icon, "?" has an icon but the game's name for the text is unknown.
struct ExpectedCaption {
    bool held;
    std::string words;
    std::vector<Key> keys{};
    bool operator==(const ExpectedCaption&) const = default;
};
using Captions = std::vector<ExpectedCaption>;  // in rotation order
struct ConsolePlace { const char* name; std::optional<PadOutput> button; Captions captions; };
using ConsolePage = std::array<ConsolePlace, 18>;
const ConsolePage on_foot{{
    {"MAP",            PadOutput::Touchpad, {{false, "MAP", {Key::M}}}},
    {"PAUSE",          PadOutput::Options,  {{false, "PAUSE", {Key::Escape}}}},
    {"AIM",            PadOutput::L2,       {{false, "AIM", {Key::MouseRight}}}},
    {"ATTACK",         PadOutput::R2,       {{false, "FIRE", {Key::MouseLeft}}}},
    {"HOLSTER ?",      PadOutput::L1,       {{false, "PICK UP WEAPON", {Key::Tab}}, {false, "HOLSTER", {Key::X_}}, {true, "WEAPON WHEEL", {Key::Tab}}}},
    {"COVER",          PadOutput::R1,       {{false, "TAKE COVER", {Key::Q}}}},
    {"PHONE",          PadOutput::Up,       {{false, "PHONE", {Key::N}}}},
    {"HUD HUD_NAVIGATE", PadOutput::Down,   {{false, "HUD", {Key::Down}}}},
    {"RADIO_TOGGLE",   PadOutput::Left,     {{true, "RADIO", {Key::Left}}}},
    {"DETONATE SWITCH_CHARACTER", PadOutput::Right, {{false, "DETONATE", {Key::Right}}, {true, "SWITCH CHARACTER", {Key::Right}}}},
    {"ENTER_INTERACT", PadOutput::Triangle, {{false, "INTERACT", {Key::E}}, {false, "ENTER VEHICLE", {Key::F}}}},
    {"JUMP",           PadOutput::Cross,    {{false, "JUMP", {Key::Space}}}},
    {"MELEE",          PadOutput::Square,   {{false, "RELOAD / MELEE", {Key::R}}}},
    {"DUCK",           PadOutput::Circle,   {{false, "CROUCH", {Key::LCtrl}}}},
    {"MOVE",           {},                  {{false, "MOVE", {Key::W, Key::S, Key::A, Key::D}}}},
    {"SPRINT",         PadOutput::L3,       {{false, "SPRINT", {Key::LShift}}, {false, "FOCUS (L3+R3)", {Key::CapsLock}}}},
    {"LOOK",           {},                  {{false, "LOOK"}}},
    {"LOOK_BEHIND",    PadOutput::R3,       {{false, "LOOK BEHIND", {Key::C}}, {false, "FOCUS (L3+R3)", {Key::CapsLock}}}},
}};

const ConsolePlace blank{"-", {}, {}};
const ConsolePlace character{"SWITCH_CHARACTER", PadOutput::Right, {{true, "SWITCH CHARACTER", {Key::Right}}}};
const ConsolePlace behind{"LOOK_BEHIND", PadOutput::R3, {{false, "LOOK BEHIND", {Key::C}}}};
const ConsolePage melee{{
    on_foot[0], on_foot[1],
    {"MELEE_LOCK_ON", PadOutput::L2, {{false, "LOCK ON", {Key::MouseRight}}}},
    {"MELEE_GRAPPLE", PadOutput::R2, {{false, "GRAPPLE", {Key::MouseLeft}}}},
    blank, blank, blank, blank, blank, blank, blank,
    {"MELEE_DODGE", PadOutput::Cross, {{false, "DODGE", {Key::Space}}}},
    {"MELEE_ATTACK", PadOutput::Square, {{false, "ATTACK", {Key::R}}}},
    blank, on_foot[14], blank, on_foot[16], blank,
}};
const ConsolePage swimming{{
    on_foot[0], on_foot[1],
    {"SWIM_STRAFE", PadOutput::L2, {{false, "STRAFE", {Key::MouseRight}}}},
    {"ATTACK", PadOutput::R2, {{false, "ATTACK", {Key::MouseLeft}}}},
    {"HOLSTER ?", PadOutput::L1, {{false, "HOLSTER", {Key::X_}}, {true, "WEAPON WHEEL", {Key::Tab}}}},
    {"SWIM_DIVE", PadOutput::R1, {{false, "DIVE", {Key::Q}}}},
    blank, on_foot[7],
    {"RADIO_TOGGLE RADIO_MENU", PadOutput::Left, {{true, "RADIO", {Key::Left}}}},
    character, blank,
    {"SWIM_SURFACE", PadOutput::Cross, {{false, "SURFACE", {Key::Space}}}},
    {"MELEE", PadOutput::Square, {{false, "MELEE", {Key::R}}}},
    blank, on_foot[14],
    {"SWIM_SPEED", PadOutput::L3, {{false, "SWIM FASTER", {Key::LShift}}}},
    on_foot[16], behind,
}};
const ConsolePage parachute{{
    on_foot[0], on_foot[1],
    {"PARACHUTE_LEFT", PadOutput::L2, {{false, "TURN LEFT", {Key::Q}}}},
    {"PARACHUTE_RIGHT", PadOutput::R2, {{false, "TURN RIGHT", {Key::E}}}},
    {"HOLSTER ?", PadOutput::L1, {{false, "HOLSTER", {Key::Tab}}, {true, "WEAPON WHEEL", {Key::Tab}}}},
    {"ATTACK", PadOutput::R1, {{false, "ATTACK", {Key::MouseLeft}}}},
    {"PHONE PHONE_SCANNER", PadOutput::Up, {{false, "PHONE", {Key::N}}, {true, "SCANNER", {Key::N}}}},
    on_foot[7], swimming[8], character,
    {"PARACHUTE_DETACH", PadOutput::Triangle, {{false, "DETACH", {Key::F}}}},
    {"PARACHUTE_OPEN", PadOutput::Cross, {{false, "OPEN PARACHUTE", {Key::Space}}}},
    blank, blank,
    {"PARACHUTE_TURN", {}, {{false, "STEER", {Key::W, Key::S, Key::A, Key::D}}}},
    blank, on_foot[16], behind,
}};
const ConsolePage vehicle{{
    on_foot[0], on_foot[1],
    {"VEHICLE_BRAKE", PadOutput::L2, {{false, "BRAKE", {Key::S}}}},
    {"VEHICLE_ACCELERATE", PadOutput::R2, {{false, "ACCELERATE", {Key::W}}}},
    {"HOLSTER ?", PadOutput::L1, {{false, "DRAW WEAPON", {Key::Tab}}, {true, "WEAPON WHEEL", {Key::Tab}}}},
    {"ATTACK", PadOutput::R1, {{false, "ATTACK", {Key::MouseLeft}}, {false, "EAT / DRINK", {Key::Q}}}},
    {"PHONE ?", PadOutput::Up, {{false, "PHONE", {Key::N}}}}, on_foot[7],
    {"INDICATOR_LEFT VEHICLE_MENU", PadOutput::Left, {{false, "LEFT INDICATOR", {Key::Left}}, {true, "RADIO", {Key::Q}}}},
    {"INDICATOR_RIGHT SWITCH_CHARACTER", PadOutput::Right, {{false, "RIGHT INDICATOR", {Key::Right}}, {true, "SWITCH CHARACTER", {Key::Right}}}},
    {"VEHICLE_EXIT", PadOutput::Triangle, {{false, "EXIT", {Key::F}}}},
    {"VEHICLE_HANDBRAKE", PadOutput::Cross, {{false, "HANDBRAKE", {Key::Space}}}},
    {"MELEE", PadOutput::Square, {{false, "MELEE", {Key::R}}}},
    {"VEHICLE_HEADLIGHTS VEHICLE_DUCK", PadOutput::Circle, {{false, "HEADLIGHTS", {Key::H}}, {true, "DUCK", {Key::X_}}}},
    {"VEHICLE_TURN", {}, {{false, "STEER", {Key::Count, Key::Count, Key::A, Key::D}}}},
    {"VEHICLE_HORN", PadOutput::L3, {{false, "HORN", {Key::G}}, {false, "FOCUS (L3+R3)", {Key::CapsLock}}}},
    on_foot[16], on_foot[17],
}};
const ConsolePage aircraft{{
    on_foot[0], on_foot[1],
    {"AIRCRAFT_THROTTLE_DOWN", PadOutput::L2, {{false, "THROTTLE DOWN", {Key::LCtrl}}}},
    {"AIRCRAFT_THROTTLE_UP", PadOutput::R2, {{false, "THROTTLE UP", {Key::LShift}}}},
    vehicle[4], {"ATTACK", PadOutput::R1, {{false, "ATTACK", {Key::MouseLeft}}}},
    on_foot[6], on_foot[7], {"RADIO_TOGGLE VEHICLE_MENU", PadOutput::Left, {{false, "VEHICLE MENU", {Key::Left}}, {true, "RADIO", {Key::R}}}},
    character, vehicle[10], blank,
    {"AIRCRAFT_YAW_LEFT", PadOutput::Square, {{false, "YAW LEFT", {Key::Q}}}},
    {"AIRCRAFT_YAW_RIGHT", PadOutput::Circle, {{false, "YAW RIGHT", {Key::E}}}},
    {"AIRCRAFT_PITCH_ROLL", {}, {{false, "PITCH / ROLL", {Key::W, Key::S, Key::A, Key::D}}}},
    {"?", PadOutput::L3, {}}, on_foot[16], behind,
}};
const ConsolePage bicycle{{
    on_foot[0], on_foot[1],
    {"CYCLE_BRAKE", PadOutput::L2, {{false, "BRAKE", {Key::S}}}},
    {"CYCLE_PEDAL", PadOutput::R2, {{false, "PEDAL", {Key::W}}}},
    vehicle[4], aircraft[5], vehicle[6], on_foot[7], blank, character,
    {"CYCLE_DISMOUNT", PadOutput::Triangle, {{false, "GET OFF", {Key::F}}}},
    {"CYCLE_SPRINT", PadOutput::Cross, {{false, "SPRINT", {Key::LShift}}}},
    vehicle[12],
    {"CYCLE_BUNNYHOP", PadOutput::Circle, {{false, "HOP", {Key::Space}}}},
    {"CYCLE_TURN", {}, {{false, "STEER", {Key::Count, Key::Count, Key::A, Key::D}}}},
    {"BELL", PadOutput::L3, {{false, "BELL", {Key::G}}}},
    on_foot[16], behind,
}};
const ConsolePage aiming{{
    on_foot[0], on_foot[1], on_foot[2], on_foot[3],
    {"HOLSTER ?", PadOutput::L1, {{true, "WEAPON WHEEL", {Key::Tab}}}},
    {"COVER QUICK_THROW", PadOutput::R1, {{false, "TAKE COVER", {Key::Q}}, {false, "QUICK THROW", {Key::G}}}},
    {"SCOPE_ZOOM_IN", PadOutput::Up, {{false, "ZOOM IN", {Key::WheelUp}}}},
    {"SCOPE_ZOOM_OUT", PadOutput::Down, {{false, "ZOOM OUT", {Key::WheelDown}}}},
    {"SWITCH_SHOULDER", PadOutput::Left, {{false, "SWITCH SHOULDER", {Key::X_}}}},
    {"DETONATE", PadOutput::Right, {{false, "DETONATE", {Key::Right}}}},
    {"QUICK_SWAP", PadOutput::Triangle, {{false, "QUICK SWAP", {Key::E}}}},
    blank, on_foot[12], {"DUCK_AIM", PadOutput::Circle, on_foot[13].captions}, on_foot[14],
    {"SPRINT", PadOutput::L3, {{false, "SPRINT", {Key::LShift}}}}, on_foot[16], {"ACCURATE_AIM", PadOutput::R3, {{false, "ACCURATE AIM", {Key::V}}}},
}};
const std::array<const ConsolePage*, 8> previews{&on_foot, &melee, &swimming, &parachute, &vehicle, &aircraft, &bicycle, &aiming};

void check_page(const std::vector<diag::SchemeText>& texts, std::size_t situation, const ConsolePage& expected) {
    std::array<Captions, 18> actual;
    for (const auto& t : texts) if (t.situation == situation && !t.words.empty()) actual.at(t.place).push_back({t.held, t.words, t.keys});
    for (std::size_t i = 0; i < expected.size(); ++i)
        if (actual[i] != expected[i].captions)
            fail_check(__FILE__, __LINE__, "wrong captions at " + std::to_string(situation) + "." + std::to_string(i) + " " + expected[i].name);
}
void check_on_foot(const Config& config, const ConsolePage& expected) {
    const auto texts = diag::scheme_texts(config);
    check_scheme(texts);
    check_page(texts, 0, expected);
}
// Replay the keys sent for the picture. Looking up the action here would miss a wrong picture.
constexpr Context scheme_contexts[]{Context::Gameplay, Context::Gameplay, Context::Gameplay, Context::Parachute,
                                    Context::Vehicle, Context::Plane, Context::Bicycle, Context::Gameplay};
struct CaptionPad : PadSink {
    std::vector<PadOutputs> pressed;
    bool send(const PadState& state, Time) override {
        using enum PadOutput;
        PadOutputs out;
        out.set = state.buttons;
        CHECK(out.has(L2) == (state.l2 > 0) && out.has(R2) == (state.r2 > 0));
        if (state.left.x < 0) out.add(LeftStickLeft);
        if (state.left.x > 0) out.add(LeftStickRight);
        if (state.left.y < 0) out.add(LeftStickDown);
        if (state.left.y > 0) out.add(LeftStickUp);
        // LookStick rounds a centred axis to either of the bytes around 127.5.
        if (stick_byte(state.right.x) > 128) out.add(RightStickRight);
        if (stick_byte(state.right.x) < 127) out.add(RightStickLeft);
        if (stick_byte(-state.right.y) < 127) out.add(RightStickUp);
        if (stick_byte(-state.right.y) > 128) out.add(RightStickDown);
        if (!out.empty() && (pressed.empty() || pressed.back().set != out.set)) pressed.push_back(out);
        return true;
    }
};

std::vector<PadOutputs> play_caption(const Config& config, std::uint32_t situation, const std::vector<Key>& keys, bool hold) {
    Input input(config);
    CHECK(input.config() == config);
    CaptionPad sink;
    PadDriver driver(sink);
    GameState game;
    game.context = diag::scheme_context(static_cast<diag::Scheme>(situation));
    CHECK(game.context == scheme_contexts[situation]);
    auto layout = candidate_layout();
    if (situation == 7) {
        // The game can report aiming itself. No extra held mouse button should mask an unexpected L2.
        game.ads = true;
        layout.scope(true);
    }
    Time now{0};
    const auto frames = [&](int n) {
        for (int i = 0; i < n; ++i) {
            game.time = now += 8ms;
            apply_game_state(input, game, now);
            CHECK(driver.update(input.snapshot(now), layout, game, now));
        }
    };
    input.key(Key::F12, true, now);
    input.key(Key::F12, false, now);
    frames(3);
    CHECK(sink.pressed.empty());
    if (situation == 7) CHECK(input.snapshot(now).layers[index(Layer::Aim)]);
    if (keys.empty()) input.mouse({60, 0}, now);
    else {
        for (auto key : keys) {
            if (key == Key::WheelUp || key == Key::WheelDown) input.wheel(key == Key::WheelUp ? 1 : -1, now);
            else input.key(key, true, now);
        }
        frames(hold ? 50 : 8);
        for (auto it = keys.rbegin(); it != keys.rend(); ++it)
            if (*it != Key::WheelUp && *it != Key::WheelDown) input.key(*it, false, now);
    }
    frames(16);
    return sink.pressed;
}

std::vector<diag::SchemeText> replay_scheme(const Config& config) {
    using enum PadOutput;
    const auto texts = diag::scheme_texts(config);
    check_scheme(texts);
    std::string errors;
    for (const auto& text : texts) {
        const auto replay = [&](const std::vector<Key>& keys, PadOutputs expected) {
            const auto sent = play_caption(config, text.situation, keys, text.held);
            if (sent.size() == 1 && sent.front().set == expected.set) return;
            errors += "\n  " + std::to_string(text.situation) + "." + std::to_string(text.place) + " " + text.words;
            for (auto k : keys) errors += " " + std::string(key_name(k));
            errors += " expected " + pad_outputs_text(expected) + ", sent";
            if (sent.empty()) errors += " nothing";
            for (const auto& got : sent) errors += " " + pad_outputs_text(got);
        };
        if (text.place == 16) {
            CHECK(text.keys.empty() && text.words == "LOOK");
            replay({}, RightStickRight);
        } else if (text.keys.empty()) {
            CHECK(text.place == 14 || text.words.ends_with(": NO KEY"));
        } else if (text.place == 14) {
            constexpr PadOutput ways[]{LeftStickUp, LeftStickDown, LeftStickLeft, LeftStickRight};
            CHECK(text.keys.size() == std::size(ways));
            for (std::size_t i = 0; i < text.keys.size(); ++i)
                if (text.keys[i] != Key::Count) replay({text.keys[i]}, ways[i]);
        } else {
            // A picture with no caption still belongs to this physical button.
            CHECK(text.keys.size() <= 2);
            replay(text.keys, text.words.starts_with("FOCUS") ? PadOutputs{L3, R3} : PadOutputs{on_foot.at(text.place).button.value()});
        }
    }
    if (!errors.empty()) fail_check(__FILE__, __LINE__, errors);
    return texts;
}

void check_captions(const std::vector<diag::SchemeText>& texts, unsigned situation, unsigned place, const Captions& expected) {
    Captions actual;
    for (const auto& t : texts) if (t.situation == situation && t.place == place) actual.push_back({t.held, t.words, t.keys});
    if (actual != expected) {
        std::string message = "unexpected captions at " + std::to_string(situation) + "." + std::to_string(place);
        for (const auto& entry : actual) {
            message += (entry.held ? " [held] " : " ") + entry.words;
            for (auto k : entry.keys) message += " " + std::string(k == Key::Count ? "-" : key_name(k));
        }
        fail_check(__FILE__, __LINE__, message);
    }
}
}  // namespace

TEST(scheme_every_displayed_default_key_drives_exactly_its_button_in_the_preview_context) {
    for (auto layout : {KeyboardLayout::Standard, KeyboardLayout::Compact}) replay_scheme(default_config(layout));
}

TEST(scheme_default_captions_follow_the_console_names_and_leave_unused_places_alone) {
    const auto texts = diag::scheme_texts(default_config());
    check_scheme(texts);
    for (std::size_t i = 0; i < previews.size(); ++i) check_page(texts, i, *previews[i]);
}

TEST(scheme_changed_and_second_keys_replay_in_each_preview_using_its_actual_context) {
    auto config = default_config();
    config.edit(Context::Gameplay, Action::Jump) = {Key::J, Key::K};
    config.edit(Context::Gameplay, Action::TakeCover) = {Key::F8};
    config.edit(Context::Gameplay, Action::QuickThrow) = {Key::F9};
    config.edit(Context::Vehicle, Action::VehicleMelee) = {Key::F8, Key::F9};
    config.edit(Context::Vehicle, Action::Horn) = {Key::J};
    config.edit(Context::Vehicle, Action::SteerLeft) = {Key::K, Key::A};
    config.edit(Layer::Aim, Action::ZoomIn) = {Key::F7};
    config.edit(Layer::Aim, Action::ZoomOut) = {Key::L};
    const auto texts = replay_scheme(config);
    check_captions(texts, 0, 11, {{false, "JUMP", {Key::J}}});
    check_captions(texts, 1, 11, {{false, "DODGE", {Key::J}}});
    check_captions(texts, 2, 11, {{false, "SURFACE", {Key::J}}});
    check_captions(texts, 2, 5, {{false, "DIVE", {Key::F8}}});
    check_captions(texts, 3, 11, {{false, "OPEN PARACHUTE", {Key::Space}}});
    check_captions(texts, 3, 5, {{false, "ATTACK", {Key::MouseLeft}}});
    check_captions(texts, 4, 12, {{false, "MELEE", {Key::F8}}});
    check_captions(texts, 5, 12, {{false, "YAW LEFT", {Key::Q}}});
    check_captions(texts, 5, 14, {{false, "PITCH / ROLL", {Key::W, Key::S, Key::A, Key::D}}});
    check_captions(texts, 6, 15, {{false, "BELL", {Key::G}}});
    check_captions(texts, 7, 5, {{false, "TAKE COVER", {Key::F8}}, {false, "QUICK THROW", {Key::F9}}});
    check_captions(texts, 7, 6, {{false, "ZOOM IN", {Key::F7}}});
    check_captions(texts, 7, 7, {{false, "ZOOM OUT", {Key::L}}});
}

TEST(scheme_aiming_skips_keys_taken_by_the_layer_and_finds_the_next_movement_key) {
    auto config = default_config();
    config.edit(Context::Gameplay, Action::Reload) = {Key::F8};
    config.edit(Context::Gameplay, Action::TakeCover).clear();
    config.edit(Layer::Aim, Action::ZoomIn) = {Key::W};
    config.edit(Layer::Aim, Action::ZoomOut) = {Key::F8};
    auto texts = replay_scheme(config);
    check_captions(texts, 0, 12, {{false, "RELOAD / MELEE", {Key::F8}}});
    check_captions(texts, 0, 14, on_foot[14].captions);
    check_captions(texts, 7, 4, {{true, "WEAPON WHEEL", {Key::Tab}}});
    check_captions(texts, 7, 5, {{false, "QUICK THROW", {Key::G}}});
    check_captions(texts, 7, 6, {{false, "ZOOM IN", {Key::W}}});
    check_captions(texts, 7, 7, {{false, "ZOOM OUT", {Key::F8}}});
    check_captions(texts, 7, 12, {});
    check_captions(texts, 7, 14, {{false, "MOVE", {Key::Count, Key::S, Key::A, Key::D}}});
    config.edit(Context::Gameplay, Action::MoveForward).push_back(Key::I);
    config.edit(Layer::Aim, Action::ZoomOut).clear();
    texts = replay_scheme(config);
    check_captions(texts, 7, 14, {{false, "MOVE", {Key::I, Key::S, Key::A, Key::D}}});
    check_captions(texts, 7, 7, {{false, "", {Key::Down}}});  // keep the game's label
    check_captions(texts, 7, 12, {{false, "RELOAD / MELEE", {Key::F8}}});
}

TEST(scheme_a_missing_key_can_borrow_only_a_single_button_without_other_outputs) {
    auto config = default_config();
    config.edit(Context::Gameplay, Action::Jump).clear();
    config.edit(Context::Gameplay, Action::FocusMode).clear();
    config.edit(Context::Vehicle, Action::FocusMode).clear();
    auto texts = replay_scheme(config);
    check_captions(texts, 0, 11, {{false, "JUMP: NO KEY"}});
    for (auto s : {0u, 4u}) for (auto p : {15u, 17u}) {
        auto expected = previews[s]->at(p).captions;
        expected.back() = {false, "FOCUS (L3+R3): NO KEY"};
        check_captions(texts, s, p, expected);
    }
    config.edit(Context::Gameplay, Action::TapCross) = {Key::F8};
    texts = replay_scheme(config);
    check_captions(texts, 0, 11, {{false, "JUMP", {Key::F8}}});
    check_captions(texts, 2, 11, {{false, "SURFACE", {Key::F8}}});
    // This deliberately shared key still fires the weapon, so cannot stand in for Jump.
    config.edit(Context::Gameplay, Action::TapCross) = {Key::MouseLeft};
    texts = diag::scheme_texts(config);
    check_scheme(texts);
    check_captions(texts, 0, 11, {{false, "JUMP: NO KEY"}});
    check_captions(texts, 1, 11, {{false, "DODGE: NO KEY"}});
    check_captions(texts, 2, 11, {{false, "SURFACE: NO KEY"}});
    check_captions(texts, 3, 11, parachute[11].captions);
}

TEST(scheme_substitutes_respect_forced_taps_holds_and_continuous_controls) {
    auto config = default_config();
    config.edit(Context::Gameplay, Action::Inventory).clear();
    config.edit(Context::Vehicle, Action::Headlights).clear();
    config.edit(Context::Vehicle, Action::Duck).clear();
    config.edit(Context::Vehicle, Action::ClosePhone).clear();
    config.edit(Context::Vehicle, Action::HoldCircle) = {Key::F8};
    config.edit(Context::Vehicle, Action::Handbrake).clear();
    config.edit(Context::Vehicle, Action::TapCross) = {Key::F9};
    auto texts = replay_scheme(config);
    check_captions(texts, 0, 4, {{false, "PICK UP WEAPON", {Key::Tab}}, {false, "HOLSTER", {Key::X_}}, {true, "WEAPON WHEEL: NO KEY"}});
    check_captions(texts, 4, 13, {{false, "HEADLIGHTS: NO KEY"}, {true, "DUCK: NO KEY"}});
    check_captions(texts, 5, 13, aircraft[13].captions);
    check_captions(texts, 6, 13, bicycle[13].captions);
    check_captions(texts, 4, 11, {{false, "HANDBRAKE: NO KEY"}});
    check_captions(texts, 6, 11, bicycle[11].captions);
    config.edit(Context::Vehicle, Action::HoldCircle).clear();
    config.edit(Context::Vehicle, Action::TapCircle) = {Key::F8};
    texts = replay_scheme(config);
    check_captions(texts, 4, 13, {{false, "HEADLIGHTS", {Key::F8}}, {true, "DUCK: NO KEY"}});
}

TEST(scheme_every_preview_uses_plain_icons_but_both_sticks_alone_do_not) {
    using K = gfx::KeyTable;
    constexpr unsigned icons[]{39, 38, 35, 37, 34, 36, 4, 5, 6, 7, 33, 30, 32, 31, 17, 16, 26, 25};
    constexpr auto bit = [](unsigned n) { return std::uint64_t{1} << n; };
    for (const auto before : {K::Now, K::Map, K::Pair, K::Plain}) {
        for (const auto* page : previews) {
            std::uint64_t mask = 0;
            for (std::size_t i = 0; i < page->size(); ++i)
                if (std::string_view(page->at(i).name) != "-") mask |= bit(icons[i]);
            if (page == &parachute) CHECK(!(mask & (bit(32) | bit(31) | bit(16))));
            CHECK(K::of(mask, before) == K::Plain);
        }
        CHECK(K::of(bit(15) | bit(17) | bit(23) | bit(26), before) == K::Now);
    }
}

TEST(scheme_words_only_name_the_action_unless_there_is_no_key) {
    CHECK(diag::scheme_words("Pick up weapon", true) == "PICK UP WEAPON");
    CHECK(diag::scheme_words("Pick up weapon", false) == "PICK UP WEAPON: NO KEY");
    CHECK(diag::scheme_words("Focus (L3+R3)", true) == "FOCUS (L3+R3)");
}

TEST(scheme_directions_use_stick_bindings_but_never_call_a_chord_unbound) {
    auto config = default_config();
    for (auto action : {Action::MoveForward, Action::MoveBack, Action::MoveLeft, Action::MoveRight})
        config.edit(Context::Gameplay, action).clear();
    config.edit(Context::Gameplay, Action::LeftStickUp) = {Key::I};
    config.edit(Context::Gameplay, Action::LeftStickDown) = {Key::K};
    config.edit(Context::Gameplay, Action::LeftStickLeft) = {Key::J};
    config.edit(Context::Gameplay, Action::LeftStickRight) = {Key::L};
    const auto texts = replay_scheme(config);
    for (auto s : {0u, 1u, 2u, 7u}) check_captions(texts, s, 14, {{false, "MOVE", {Key::I, Key::K, Key::J, Key::L}}});
    config = default_config();
    for (auto action : {Action::MoveForward, Action::MoveBack, Action::MoveLeft, Action::MoveRight})
        config.edit(Context::Gameplay, action).front().with = Key::RShift;
    check_captions(replay_scheme(config), 0, 14, {{false, "MOVE"}});
}

TEST(scheme_hold_and_toggle_gestures_change_the_caption_and_indicator) {
    auto config = default_config();
    config.edit(Context::Gameplay, Action::Jump) = {{Key::J, Trigger::Hold}};
    config.edit(Context::Vehicle, Action::Duck) = {{Key::X_, Trigger::Toggle}};
    config.edit(Context::Gameplay, Action::Crouch) = {{Key::K, Trigger::Toggle}};
    config.edit(Context::Gameplay, Action::PadRight) = {{Key::F8, Trigger::Toggle}};
    const auto texts = replay_scheme(config);
    check_captions(texts, 0, 11, {{true, "JUMP", {Key::J}}});
    check_captions(texts, 0, 13, {{false, "CROUCH (TOGGLE)", {Key::K}}});
    check_captions(texts, 4, 13, {{false, "HEADLIGHTS", {Key::H}}, {false, "DUCK (TOGGLE)", {Key::X_}}});
    check_captions(texts, 0, 9, {{false, "DETONATE (TOGGLE)", {Key::F8}}, {false, "SWITCH CHARACTER (TOGGLE)", {Key::F8}}});
}

TEST(scheme_duck_prefers_a_key_that_can_stay_down_and_does_not_show_hold_for_a_tap_or_wheel) {
    auto config = default_config();
    for (const Binding tap : {Binding{Key::J, Trigger::Short}, Binding{Key::WheelUp}}) {
        config.edit(Context::Vehicle, Action::Duck) = {tap, Key::K};
        check_captions(replay_scheme(config), 4, 13, {{false, "HEADLIGHTS", {Key::H}}, {true, "DUCK", {Key::K}}});
        config.edit(Context::Vehicle, Action::Duck) = {tap};
        check_captions(replay_scheme(config), 4, 13, {{false, "HEADLIGHTS", {Key::H}}, {false, "DUCK", {tap.key}}});
    }
}

TEST(keys_picture_draws_the_given_key_chord_or_available_axes_and_mouse_matches_look) {
    using gfx::keys_picture;
    for (std::size_t k = 0; k < key_count; ++k) {
        const auto key = static_cast<Key>(k);
        const auto one = keys_picture(30, std::array{key});
        const auto shape = gfx::key_shape(key_glyph(key));
        CHECK(one.has_value() == !shape.empty());
        if (one) CHECK(one->number == 30 && one->key == key_name(key) && std::ranges::equal(one->shape, shape));
    }
    constexpr auto none = Key::Count;
    CHECK(!keys_picture(30, {}) && !keys_picture(30, std::array{none}));
    CHECK(!keys_picture(30, std::array{Key::A, none}));
    CHECK(!keys_picture(30, std::array{Key::A, Key::B, Key::C}));
    CHECK(!keys_picture(17, std::array{Key::W, none, Key::A, none}));
    const auto chord = keys_picture(33, std::array{Key::RShift, Key::J});
    CHECK(chord && chord->number == 33 && chord->key == "RShift+J" && !chord->shape.empty());
    const auto move = keys_picture(17, std::array{Key::W, Key::S, Key::A, Key::D});
    const auto horizontal = keys_picture(17, std::array{none, none, Key::A, Key::D});
    const auto vertical = keys_picture(17, std::array{Key::W, Key::S, none, none});
    CHECK(move && move->key == "W+S+A+D");
    CHECK(horizontal && horizontal->key == "A+D");
    CHECK(vertical && vertical->key == "W/S");
    const auto mouse = gfx::mouse_picture(26);
    const auto icons = gfx::button_pictures(default_config(), candidate_layout(), Context::Gameplay);
    const auto matches = [&](unsigned number, const gfx::ButtonPicture& expected) {
        const auto icon = std::ranges::find(icons, number, &gfx::ButtonPicture::number);
        CHECK(icon != icons.end() && !icon->shape.empty() && std::ranges::equal(icon->shape, expected.shape));
    };
    matches(17, *move);
    matches(19, *horizontal);
    matches(18, *vertical);
    matches(26, mouse);
    CHECK(mouse.number == 26 && mouse.key == "Mouse up down left right");
}

TEST(scheme_pictures_prefer_a_single_key_then_replay_the_chord_and_independent_vehicle_edits) {
    auto config = default_config();
    config.edit(Context::Gameplay, Action::Jump) = {{Key::J, Trigger::Press, Key::RShift}, Key::K};
    config.edit(Context::Plane, Action::YawLeft) = {Key::F8};
    config.edit(Context::Plane, Action::RollRight) = {Key::J};
    config.edit(Context::Bicycle, Action::BicycleBell) = {Key::F9};
    config.edit(Context::Parachute, Action::ChuteDeploy) = {Key::F7};
    auto texts = replay_scheme(config);
    check_captions(texts, 0, 11, {{false, "JUMP", {Key::K}}});
    check_captions(texts, 3, 11, {{false, "OPEN PARACHUTE", {Key::F7}}});
    check_captions(texts, 4, 12, vehicle[12].captions);
    check_captions(texts, 5, 12, {{false, "YAW LEFT", {Key::F8}}});
    check_captions(texts, 5, 14, {{false, "PITCH / ROLL", {Key::W, Key::S, Key::A, Key::J}}});
    check_captions(texts, 6, 15, {{false, "BELL", {Key::F9}}});
    config.edit(Context::Gameplay, Action::Jump).pop_back();
    texts = replay_scheme(config);
    check_captions(texts, 0, 11, {{false, "JUMP", {Key::RShift, Key::J}}});
    check_captions(texts, 2, 11, {{false, "SURFACE", {Key::RShift, Key::J}}});
}

TEST(scheme_all_key_names_travel_separately_from_words_without_truncation) {
    for (std::size_t k = 0; k < key_count; ++k) {
        const auto key = static_cast<Key>(k);
        check_scheme({{0, 11, false, "JUMP", {key}}, {2, 11, true, "SURFACE", {Key::LShift, key}}});
    }
}

TEST(scheme_places_match_the_buttons_named_by_the_game_even_where_its_own_text_stays) {
    for (std::size_t i = 0; i < on_foot.size(); ++i) {
        const auto& place = on_foot[i];
        if (place.button && diag::scheme_place(*place.button) != i)
            fail_check(__FILE__, __LINE__, "wrong button at " + std::to_string(i) + " " + place.name);
    }
    CHECK(diag::scheme_left_stick == 14 && diag::scheme_right_stick == 16);
}

TEST(scheme_texts_show_the_default_on_foot_keys_and_follow_replacements_removals_and_second_keys) {
    auto config = default_config();
    check_on_foot(config, on_foot);
    config.edit(Context::Gameplay, Action::Jump) = {Key::J};
    config.edit(Context::Gameplay, Action::Crouch).clear();
    config.edit(Context::Gameplay, Action::Reload).push_back(Key::K);
    config.edit(Context::Vehicle, Action::Pause) = {Key::F8};
    auto want = on_foot;
    want[11].captions = {{false, "JUMP", {Key::J}}};
    want[13].captions = {{false, "CROUCH: NO KEY"}};
    want[12].captions = {{false, "RELOAD / MELEE", {Key::R}}};
    check_on_foot(config, want);
    for (std::size_t k = 0; k < key_count; ++k) {
        config.edit(Context::Gameplay, Action::Jump) = {static_cast<Key>(k)};
        check_scheme(diag::scheme_texts(config));
    }
}

TEST(scheme_move_uses_the_first_key_for_each_direction_and_never_truncates_or_moves_look) {
    auto config = default_config();
    config.edit(Context::Gameplay, Action::MoveForward) = {Key::I, Key::W};
    config.edit(Context::Gameplay, Action::MoveLeft) = {Key::J, Key::A};
    config.edit(Context::Gameplay, Action::MoveBack) = {Key::K, Key::S};
    config.edit(Context::Gameplay, Action::MoveRight) = {Key::L, Key::D};
    auto want = on_foot;
    want[14].captions = {{false, "MOVE", {Key::I, Key::K, Key::J, Key::L}}};
    check_on_foot(config, want);
    config.edit(Context::Gameplay, Action::MoveForward) = {Key::MouseMiddle};
    want[14].captions = {{false, "MOVE", {Key::MouseMiddle, Key::K, Key::J, Key::L}}};
    check_on_foot(config, want);
    config.edit(Context::Gameplay, Action::MoveRight) = {Key::F8, Key::L};
    want[14].captions.front().keys.back() = Key::F8;
    check_on_foot(config, want);
    std::size_t index = 0;
    for (const auto way : {Action::MoveForward, Action::MoveBack, Action::MoveLeft, Action::MoveRight}) {
        config.edit(Context::Gameplay, way).clear();
        want[14].captions.front().keys[index++] = Key::Count;
        if (index == 4) want[14].captions = {{false, "MOVE: NO KEY"}};
        check_on_foot(config, want);
    }
}

TEST(scheme_message_carries_situation_before_place_and_keeps_each_previews_own_limit) {
    const std::vector<diag::SchemeText> example{{7, 6, false, "ZOOM IN", {Key::Z}}, {0, 6, true, "PHONE", {Key::B, Key::N}},
                                                {5, 15, false, "", {Key::G}}, {4, 14, false, "STEER", {Key::Count, Key::Count, Key::A, Key::D}}};
    const auto wire = R"({"prompts":1,"op":"scheme","texts":[[7,6,false,"ZOOM IN",26],[0,6,true,"PHONE",2,14],)"
                      R"([5,15,false,"",7],[4,14,false,"STEER",0,0,1,4]]})" "\n";
    CHECK(diag::scheme_message(example) == wire);
    const auto parsed = parse_json(wire);
    CHECK(parsed && diag::read_scheme(*parsed) == example);
    check_scheme({});
    std::vector<diag::SchemeText> full;
    for (unsigned place = 0; place < 18; ++place) for (unsigned i = 0; i < 5; ++i)
        full.push_back({7, place, false, std::string(i, '"') + std::string(25 - i, '\\')});
    full.push_back({0, 0, true, "FOOT"});
    check_scheme(full);
    full.push_back({7, 0, false, "EXTRA"});
    const auto json = parse_json(diag::scheme_message(full));
    CHECK(json && !diag::read_scheme(*json));
}

TEST(read_scheme_refuses_a_bad_list_or_record_without_losing_the_previous_texts) {
    diag::PromptListener listener;
    const auto before = diag::scheme_texts(default_config());
    CHECK(!listener.take(diag::scheme_message(before), 1s) && listener.scheme() == before);
    for (const auto* fields : {
            R"("other":[])", R"("texts":false)", R"("texts":{})", R"("texts":[0])",
            R"("texts":[[1,true,"A"]])", R"("texts":[[2,1,true,"A",0]])", R"("texts":[[2,"1",true,"A"]])",
            R"("texts":[[2,1,1,"A"]])", R"("texts":[[2,1,true,null]])", R"("texts":[[2,1,true,"A"],[2,18,false,"B"]])",
            R"("texts":[[2,-1,true,"A"]])", R"("texts":[[2,1.5,true,"A"]])", R"("texts":[[2,1,true,""]])",
            R"("texts":[[8,1,true,"A"]])", R"("texts":[[-1,1,true,"A"]])", R"("texts":[[1.5,1,true,"A"]])",
            R"("texts":[["1",1,true,"A"]])", R"("texts":[[true,1,true,"A"]])", R"("texts":[[0,1,true,"A"],[8,0,false,"B"]])",
            R"("texts":[[2,1,true,"12345678901234567890123456"]])",
            R"("texts":[[0,1,false,"A","J"]])", R"("texts":[[0,1,false,"A",""]])",
            R"("texts":[[0,1,false,"A",1,2,3]])", R"("texts":[[0,14,false,"MOVE",1,4]])",
            R"("texts":[[0,14,false,"MOVE",1,2,3,4,5]])", R"("texts":[[0,14,false,"MOVE",1,4,false,2]])",
            R"("texts":[[0,1,false,"A",1.5]])", R"("texts":[[0,1,false,"A",-1]])", R"("texts":[[0,1,false,"A",999]])",
            R"("texts":[[7,17,true,"A"],[7,17,false,"B"],[7,17,true,"C"],[7,17,true,"D"],[7,17,false,"E"],[7,17,false,"F"]])"}) {
        const auto message = std::string(R"({"prompts":1,"op":"scheme",)") + fields + "}";
        const auto json = parse_json(message);
        CHECK(json && !diag::read_scheme(*json));
        CHECK(!listener.take(message, 2s) && listener.scheme() == before);
    }
    CHECK(!listener.take(diag::scheme_message({}), 3s) && listener.scheme() && listener.scheme()->empty());
}

TEST(prompt_link_survives_no_listener_and_ignores_stop_before_the_first_show) {
    const auto port = test_prompt_port();
    diag::PromptLink sender;
    CHECK(sender.send_to(port));
    diag::PromptListener::Keys keys{};
    keys[index(PadOutput::Cross)] = Binding(Key::Space);
    const auto show = diag::prompt_show(&keys);
    for (int i = 0; i < 10; ++i) CHECK(sender.send(show));
    diag::PromptListener listener;
    CHECK(listener.listen(port));
    CHECK(!listener.read(0s) && !listener.linked());
    CHECK(sender.send(diag::prompt_stop));
    CHECK(!listener.read(20s) && !listener.stopped() && !listener.linked());
    CHECK(sender.send(show));
    await_prompt([&] { return listener.read(21s); });
    CHECK(listener.linked() && listener.keys() == keys && !listener.stopped());
    CHECK(sender.send(diag::prompt_stop));
    await_prompt([&] { return !listener.read(22s) && listener.stopped(); });
}

TEST(prompt_link_damaged_messages_do_not_change_keys_or_postpone_silence) {
    const auto port = test_prompt_port();
    diag::PromptListener listener;
    diag::PromptLink sender;
    CHECK(listener.listen(port) && sender.send_to(port));
    const auto show = R"({"prompts":1,"op":"show","keys":{"Cross":"F7"}})";
    CHECK(sender.send(show));
    await_prompt([&] { return listener.read(1s); });
    CHECK(listener.keys()[index(PadOutput::Cross)] == Binding(Key::F7));
    const auto before = listener.keys();
    // An identical message still renews the ten seconds.
    CHECK(sender.send(show));
    CHECK(!listener.read(9s));
    for (const auto* bad : {"{", "null", R"({"prompts":2,"op":"stop"})", R"({"op":"stop"})",
                            R"({"prompts":1,"op":false})", R"({"prompts":1,"op":"show","keys":[]})",
                            R"({"prompts":1,"op":"show","keys":{"Cross":"F8")", R"({"prompts":1,"op":"other","keys":{}})"})
        CHECK(sender.send(bad));
    CHECK(!listener.read(18s) && listener.keys() == before && !listener.stopped());
    CHECK(!listener.read(19s - 1us) && !listener.stopped());
    CHECK(!listener.read(19s) && listener.stopped());
}

TEST(pointer_messages_expire_independently_and_never_renew_or_replace_the_keys) {
    diag::PromptListener listener;
    const diag::MenuPointer corner{1919, 1079, true, 1048575}, hidden{0, 0, false, 0};
    CHECK(!listener.take(diag::prompt_pointer(corner), 0s));
    CHECK(listener.pointer(0s) == corner && !listener.linked());
    const auto menu = button_keys(default_config(), candidate_layout(), Context::Menu);
    CHECK(listener.take(diag::prompt_show(&menu), 1s));
    CHECK(listener.pointer(1199ms) == corner && !listener.pointer(1200ms));
    CHECK(!listener.take(diag::prompt_pointer(hidden), 2s));
    CHECK(!listener.take(diag::prompt_pointer(hidden), 2500ms));
    CHECK(listener.pointer(3699ms) == hidden && !listener.pointer(3700ms));
    CHECK(!listener.take(diag::prompt_pointer(corner), 4s));
    CHECK(!listener.take(diag::prompt_pointer({}), 4001ms) && !listener.pointer(4001ms));
    CHECK(!listener.take(diag::prompt_pointer(corner), 10999ms));
    CHECK(!listener.read(10999ms) && !listener.stopped() && listener.pointer(10999ms) == corner);
    CHECK(!listener.read(11s) && listener.stopped() && listener.keys() == menu);
}

TEST(pointer_invalid_coordinates_layer_or_visibility_clear_the_previous_position) {
    diag::PromptListener listener;
    const auto menu = button_keys(default_config(), candidate_layout(), Context::Menu);
    CHECK(listener.take(diag::prompt_show(&menu), 0s));
    const auto valid = diag::prompt_pointer(diag::MenuPointer{1, 2, true, 3});
    for (const auto& [field, values] : std::map<std::string, std::vector<std::string>>{
             {"x", {"-1", "1920", "0.5", "true"}}, {"y", {"-1", "1080", "1.5", "null"}},
             {"layer", {"-1", "1048576", "0.5", "\"1\""}}, {"shown", {"1", "\"true\"", "null"}}}) {
        for (const auto& value : values) {
            std::string bad = valid;
            const auto start = bad.find("\"" + field + "\":") + field.size() + 3;
            bad.replace(start, bad.find_first_of(",}", start) - start, value);
            CHECK(parse_json(bad));
            CHECK(!listener.take(valid, 1s) && listener.pointer(1s));
            CHECK(!listener.take(bad, 1s) && !listener.pointer(1s) && listener.keys() == menu);
        }
    }
    CHECK(!listener.take(valid, 1s) && listener.pointer(1s));
    CHECK(!listener.take(diag::prompt_stop, 2s) && listener.stopped() && !listener.pointer(2s));
}

TEST(pointer_loopback_reports_when_drawn_and_repeats_until_hidden) {
    const auto port = test_prompt_port();
    diag::PromptListener listener;
    diag::PromptLink sender;
    CHECK(listener.listen(port) && sender.send_to(port));
    const auto menu = button_keys(default_config(), candidate_layout(), Context::Menu);
    CHECK(sender.send(diag::prompt_show(&menu)));
    await_prompt([&] { return listener.read(0s); });
    const diag::MenuPointer at{320, 540, true, 1};
    CHECK(sender.send(diag::prompt_pointer(at)));
    await_prompt([&] { CHECK(!listener.read(1s)); return listener.pointer(1s) == at; });
    const auto expect = [&](const char* wanted) {
        std::string reply;
        await_prompt([&] { return !(reply = sender.read()).empty(); });
        CHECK(reply == wanted && sender.read().empty());
    };
    listener.tell_pointer(true, 1s);
    expect(diag::prompt_pointer_drawn);
    listener.tell_pointer(true, 1499ms);
    CHECK(sender.read().empty());
    listener.tell_pointer(true, 1500ms);
    expect(diag::prompt_pointer_drawn);
    listener.tell_pointer(false, 1501ms);
    expect(diag::prompt_pointer_away);
}

TEST(prompt_link_round_trips_every_key_and_clears_the_previous_picture) {
    const auto port = test_prompt_port();
    diag::PromptListener listener;
    diag::PromptLink sender;
    CHECK(listener.listen(port) && sender.send_to(port));
    for (std::size_t k = 0; k < key_count; ++k) {
        diag::PromptListener::Keys keys{};
        keys[k % pad_output_count] = Binding(static_cast<Key>(k));
        CHECK(sender.send(diag::prompt_show(&keys)));
        await_prompt([&] { return listener.read(1s); });
        CHECK(listener.keys() == keys);
    }
    CHECK(sender.send(R"({"prompts":1,"op":"show","keys":{}})"));
    await_prompt([&] { return listener.read(2s); });
    CHECK(listener.keys() == diag::PromptListener::Keys{});
}

namespace {
// The real key names spell out Apostrophe and Backslash. Exercise the
// serializer with literal punctuation as well.
struct Literal { std::string_view text; };
struct LiteralBinding { Literal key; };
std::string_view key_name(Literal name) { return name.text; }
}  // namespace

TEST(prompt_link_escapes_a_literal_quote_and_backslash) {
    std::array<std::optional<LiteralBinding>, pad_output_count> keys{};
    keys[index(PadOutput::Cross)] = LiteralBinding{{"\""}};
    keys[index(PadOutput::Square)] = LiteralBinding{{"\\"}};
    const auto j = parse_json(diag::prompt_show(&keys));
    CHECK(j);
    const auto& names = field(*j, "keys");
    CHECK(field(names, "Cross").text == "\"" && field(names, "Square").text == "\\");
}

TEST(prompt_link_pictures_match_every_context_and_layer) {
    const auto layout = candidate_layout();
    for (const auto keyboard : {KeyboardLayout::Standard, KeyboardLayout::Compact}) for (bool changed : {false, true}) {
        auto c = default_config(keyboard);
        if (changed) {
            c.edit(Context::Gameplay, Action::Jump) = {Key::Apostrophe};
            c.edit(Context::Vehicle, Action::Handbrake) = {Key::Backslash};
            c.edit(Context::Minigame, Action::MinigameConfirm) = {Key::F8};
        }
        for (std::size_t i = 0; i < context_count; ++i) for (std::size_t j = 0; j <= layer_count; ++j) {
            const auto context = static_cast<Context>(i);
            std::optional<Layer> layer;
            if (j != layer_count) layer = static_cast<Layer>(j);
            const auto keys = button_keys(c, layout, context, layer);
            const auto mouse = layout.mouse_on(context);
            const auto map = context == Context::Menu ? std::optional(button_keys(c, layout, Context::Map)) : std::nullopt;
            using More = diag::PromptMore<diag::PromptListener::Keys>;
            diag::PromptListener receiver;
            const auto message = diag::prompt_show(&keys, More{map ? &*map : nullptr, mouse, true});
            CHECK(receiver.take(message, 1s));
            CHECK(receiver.soon() && receiver.mouse() == mouse && receiver.map_keys() == map);
            CHECK(!receiver.take(message, 2s));
            CHECK(receiver.take(diag::prompt_show(&keys, More{map ? &*map : nullptr, mouse, false}), 3s));
            CHECK(!receiver.soon() && receiver.keys() == keys);
            const auto expected = gfx::button_pictures(c, layout, context, layer);
            const auto actual = gfx::button_pictures(receiver.keys(), receiver.mouse());
            CHECK(std::ranges::equal(expected, actual, [](const auto& a, const auto& b) {
                return a.number == b.number && a.key == b.key && std::ranges::equal(a.shape, b.shape);
            }));
        }
    }
}

TEST(phone_wheel_changes_only_the_three_vertical_right_stick_pictures) {
    const auto layout = candidate_layout();
    for (auto context : {Context::Gameplay, Context::Vehicle}) {
        const auto keys = button_keys(default_config(), layout, context);
        const auto mouse = layout.mouse_on(context);
        using More = diag::PromptMore<diag::PromptListener::Keys>;
        diag::PromptListener receiver;
        const auto closed = diag::prompt_show(&keys, More{nullptr, mouse});
        CHECK(receiver.take(closed, 0s) && !receiver.wheel());
        const auto open = diag::prompt_show(&keys, More{nullptr, mouse, false, PadLayout::Stick::Right});
        CHECK(open.find("\"wheel\":\"right\"") != std::string::npos);
        CHECK(receiver.take(open, 1s) && receiver.wheel() == PadLayout::Stick::Right);
        const auto pictures = gfx::button_pictures(receiver.keys(), receiver.mouse(), receiver.wheel());
        const auto drawing = [&](unsigned number, std::string_view label) {
            CHECK(std::ranges::count(pictures, number, &gfx::ButtonPicture::number) == 1);
            const auto icon = std::ranges::find(pictures, number, &gfx::ButtonPicture::number);
            CHECK(icon->key == label && !icon->shape.empty());
            return icon->shape;
        };
        const auto up = drawing(21, "WheelUp"), down = drawing(22, "WheelDown");
        CHECK(std::ranges::equal(up, gfx::key_shape(key_glyph(Key::WheelUp))));
        CHECK(std::ranges::equal(down, gfx::key_shape(key_glyph(Key::WheelDown))));
        CHECK(drawing(27, "Wheel up/down").size() == up.size() + down.size());
        CHECK(receiver.take(closed, 2s) && !receiver.wheel());
        const auto ordinary = gfx::button_pictures(receiver.keys(), receiver.mouse(), receiver.wheel());
        CHECK(pictures.size() == ordinary.size());
        for (const auto& icon : ordinary) {
            if (icon.number == 21 || icon.number == 22 || icon.number == 27) continue;
            CHECK(std::ranges::equal(drawing(icon.number, icon.key), icon.shape));
        }
    }
}

TEST(scope_zoom_changes_only_icon_ten_to_the_vertical_pair_in_the_show_message) {
    const auto layout = candidate_layout();
    const auto keys = button_keys(default_config(), layout, Context::Gameplay, Layer::Aim);
    const auto mouse = layout.mouse_on(Context::Gameplay);
    const auto ordinary = gfx::button_pictures(keys, mouse);
    using More = diag::PromptMore<diag::PromptListener::Keys>;
    diag::PromptListener receiver;
    CHECK(receiver.take(diag::prompt_show(&keys, More{nullptr, mouse}), 0s) && !receiver.zoom());
    for (const auto zoom : {std::array{Key::WheelUp, Key::WheelDown}, std::array{Key::J, Key::WheelDown}}) {
        const auto show = diag::prompt_show(&keys, More{nullptr, mouse, false, {}, zoom});
        CHECK(receiver.take(show, 1s) && receiver.zoom() == zoom);
        CHECK(!receiver.take(show, 1s) && !receiver.wheel());
        const auto pictures = gfx::button_pictures(receiver.keys(), receiver.mouse(), receiver.wheel(), receiver.zoom());
        CHECK(pictures.size() == ordinary.size());
        auto vertical = keys;
        vertical[index(PadOutput::Up)] = zoom[0];
        vertical[index(PadOutput::Down)] = zoom[1];
        const auto reference = gfx::button_pictures(vertical, mouse);
        const auto pair = std::ranges::find(reference, 11, &gfx::ButtonPicture::number);
        CHECK(pair != reference.end() && !pair->shape.empty());
        CHECK(std::ranges::count(pictures, 10, &gfx::ButtonPicture::number) == 1);
        for (const auto& before : ordinary) {
            const auto after = std::ranges::find(pictures, before.number, &gfx::ButtonPicture::number);
            CHECK(after != pictures.end());
            const auto& want = before.number == 10 ? *pair : before;
            CHECK(after->key == want.key && std::ranges::equal(after->shape, want.shape));
        }
    }
    CHECK(receiver.take(diag::prompt_show(&keys, More{nullptr, mouse}), 2s) && !receiver.zoom());
}

TEST(scope_malformed_zoom_lists_clear_the_previous_pair_but_keep_the_other_keys) {
    diag::PromptListener receiver;
    const auto message = [](const std::string& zoom) {
        return R"({"prompts":1,"op":"show","keys":{"Cross":"J"},"zoom":)" + zoom + "}\n";
    };
    for (const auto bad : {"null", "true", "{}", R"("WheelUp")", "[]", R"(["J"])", R"(["J","K","L"])",
                           R"([1,"K"])", R"(["J",false])", R"(["no-key","K"])", R"(["J","no-key"])"}) {
        CHECK(receiver.take(message(R"(["J","WheelDown"])"), 0s));
        CHECK(receiver.zoom() == std::array{Key::J, Key::WheelDown});
        CHECK(receiver.take(message(bad), 0s) && !receiver.zoom());
        CHECK(receiver.keys()[index(PadOutput::Cross)] == Binding(Key::J));
    }
}

TEST(prompt_link_only_identifies_one_supported_layer_at_a_time) {
    for (unsigned bits = 0; bits < (1u << layer_count); ++bits) {
        LayerSet open(bits);
        const auto answer = diag::prompt_layer(open);
        open.reset(index(Layer::NoGun));  // empty hands leave the buttons alone
        const bool known = open.count() == 1 && (open[index(Layer::Aim)] || open[index(Layer::Talk)] ||
                                               open[index(Layer::WeaponWheel)] || open[index(Layer::Radio)]);
        CHECK(answer.certain == (open.none() || known));
        CHECK(answer.layer.has_value() == known);
        if (answer.layer) CHECK(open[index(*answer.layer)]);
    }
}

TEST(mapkeys_loopback_reports_changes_and_repeats_in_either_start_order) {
    const auto menu = button_keys(default_config(), candidate_layout(), Context::Menu);
    const auto map = button_keys(default_config(), candidate_layout(), Context::Map);
    CHECK(menu != map);
    for (bool mod_first : {false, true}) {
        const auto port = test_prompt_port();
        diag::PromptLink mod;
        diag::PromptListener prompts;
        if (mod_first) {
            CHECK(mod.send_to(port));
            CHECK(mod.send(diag::prompt_show(&menu)));
            CHECK(prompts.listen(port));
        } else {
            CHECK(prompts.listen(port));
            CHECK(mod.send_to(port));
        }
        prompts.tell_map(true, 0s);
        prompts.tell_phone(true, false, 0s);
        prompts.tell_scope(true, 0s);
        prompts.tell_triggers(true, 0s);
        prompts.tell_shop(true, false, 0s);
        CHECK(!prompts.linked() && mod.read().empty());
        const auto show = [&](const auto& keys, Time now) {
            CHECK(mod.send(diag::prompt_show(&keys)));
            await_prompt([&] { return prompts.read(now); });
            CHECK(prompts.keys() == keys);
        };
        const auto expect = [&](const char* message) {
            std::string answer;
            await_prompt([&] { return !(answer = mod.read()).empty(); });
            CHECK(answer == message && mod.read().empty());
        };
        show(menu, 500ms);
        prompts.tell_map(true, 500ms);
        expect(diag::prompt_map_open);
        prompts.tell_phone(true, false, 500ms);
        expect("{\"prompts\":1,\"op\":\"phone\",\"open\":true}\n");
        prompts.tell_scope(true, 500ms);
        expect("{\"prompts\":1,\"op\":\"scope\",\"there\":true}\n");
        prompts.tell_triggers(true, 500ms);
        expect("{\"prompts\":1,\"op\":\"triggers\",\"both\":true}\n");
        prompts.tell_shop(true, false, 500ms);
        expect("{\"prompts\":1,\"op\":\"shop\",\"open\":true}\n");
        show(map, 600ms);
        prompts.tell_scope(true, 999ms);
        prompts.tell_triggers(true, 999ms);
        prompts.tell_shop(true, false, 999ms);
        prompts.tell_map(true, 999ms);
        prompts.tell_phone(true, false, 999ms);
        CHECK(mod.read().empty());
        prompts.tell_map(true, 1s);
        expect(diag::prompt_map_open);
        prompts.tell_phone(true, false, 1s);
        expect(diag::prompt_phone_open);
        prompts.tell_scope(true, 1s);
        expect(diag::prompt_scope_there);
        prompts.tell_triggers(true, 1s);
        expect(diag::prompt_triggers_both);
        prompts.tell_triggers(false, 1001ms);
        expect("{\"prompts\":1,\"op\":\"triggers\",\"both\":false}\n");
        prompts.tell_shop(true, false, 1s);
        expect(diag::prompt_shop_open);
        prompts.tell_shop(true, true, 1s);
        expect("{\"prompts\":1,\"op\":\"shop\",\"open\":true,\"tabs\":true}\n");
        prompts.tell_list(true, 1s);
        expect("{\"prompts\":1,\"op\":\"list\",\"open\":true}\n");
        prompts.tell_list(false, 1001ms);
        expect("{\"prompts\":1,\"op\":\"list\",\"open\":false}\n");
        prompts.tell_shop(false, false, 1001ms);
        expect("{\"prompts\":1,\"op\":\"shop\",\"open\":false}\n");
        prompts.tell_phone(true, true, 1001ms);
        expect("{\"prompts\":1,\"op\":\"phone\",\"open\":true,\"scrolls\":true}\n");
        prompts.tell_phone(true, true, 1002ms);
        CHECK(mod.read().empty());
        prompts.tell_phone(true, false, 1003ms);
        expect(diag::prompt_phone_open);
        prompts.tell_scope(false, 1003ms);
        expect(diag::prompt_scope_gone);
        prompts.tell_map(false, 1004ms);
        expect(diag::prompt_map_closed);
        prompts.tell_phone(false, false, 1004ms);
        expect("{\"prompts\":1,\"op\":\"phone\",\"open\":false}\n");
        show(menu, 1100ms);
        prompts.tell_map(false, 1504ms);
        expect(diag::prompt_map_closed);
        prompts.tell_triggers(false, 1504ms);
        expect(diag::prompt_triggers_gone);
        prompts.tell_phone(false, false, 1504ms);
        expect(diag::prompt_phone_closed);
    }
}
