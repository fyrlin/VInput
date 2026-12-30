// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings_list.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <set>
#include <utility>

namespace kbm {
namespace {
Issue& add(std::vector<Issue>& out, Severity s, IssueCode code, std::string message, int line = 0) {
    out.push_back({s, code, std::move(message), line});
    return out.back();
}
std::string str(std::string_view v) { return std::string(v); }

std::string_view trim(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) return {};
    return s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

bool read_bool(std::string_view text, bool& value) {
    if (text != "true" && text != "false") return false;
    value = text == "true";
    return true;
}
struct Essential { ScopeMask where; Action action; };
constexpr Essential essentials[]{
    {ctx::W | ctx::Chute | ctx::N, Action::Pause}, {ctx::M | ctx::P, Action::Select},
    {ctx::M | ctx::P | ctx::Ph, Action::BackMenu}, {ctx::N, Action::MinigameExit}};
// One key for both, on purpose: the game knows which one applies.
// The arrow keys also press the directional pad, whatever else they stand for.
constexpr std::pair<Action, Action> companions[]{
    {Action::QuickThrow, Action::ReplyPositive}, {Action::PadUp, Action::AnswerPhone}, {Action::PadDown, Action::DropWeapon},
    {Action::PadLeft, Action::RadioMenu}, {Action::PadLeft, Action::IndicatorLeft},
    {Action::PadRight, Action::QuickUse}, {Action::PadRight, Action::IndicatorRight}};

bool excludes(Trigger a, Trigger b) {
    const auto pair = [&](Trigger x, Trigger y) { return (a == x && b == y) || (a == y && b == x); };
    return pair(Trigger::Short, Trigger::Hold) || pair(Trigger::Click, Trigger::Drag);
}
// These came after 7.1.2. In a profile from before, the player may already use their key for
// something else in a car, and one key must not suddenly do both. A tap beside a hold is no
// clash. A profile that wants both lists the action.
struct Added { Context context; Action action; };
constexpr Added added_after_7_1_2[]{{Context::Vehicle, Action::ClosePhone}, {Context::Vehicle, Action::Consume},
                                   {Context::Menu, Action::MapRecentre}, {Context::Menu, Action::MapFlatView}};
bool takes_a_players_key(const Config& c, const Added& added) {
    const auto in = index(added.context);
    if (c.own[in][index(added.action)]) return false;
    for (const auto& mine : c.bindings[in][index(added.action)])
        for (std::size_t a = 0; a < action_count; ++a)
            if (c.own[in][a])
                for (const auto& b : c.bindings[in][a])
                    if (b.with == mine.key || (b.key == mine.key && (b.with != Key::Count || !excludes(b.trigger, mine.trigger)))) return true;
    return false;
}
// These vehicles, and the parachute, got other usual keys with that change. A player who had already chosen a key there keeps it for
// that alone.
struct Newer { ScopeMask where; Action action; };
constexpr Newer newer[]{
    {ctx::Air, Action::PitchDown}, {ctx::Air, Action::PitchUp}, {ctx::Air, Action::RollLeft}, {ctx::Air, Action::RollRight}, {ctx::Air, Action::YawLeft}, {ctx::Air, Action::YawRight},
    {ctx::Air, Action::ThrottleUp}, {ctx::Air, Action::ThrottleDown}, {ctx::Air, Action::LandingGear}, {ctx::Air, Action::TapCross}, {ctx::Air, Action::RadioMenu}, {ctx::Air, Action::DrawWeapon},
    {ctx::Bike | ctx::Cycle | ctx::Air, Action::ClosePhone}, {ctx::Bike, Action::Consume}, {ctx::Cycle, Action::BicycleBell},
    {ctx::Chute, Action::Fire}, {ctx::Chute, Action::Inventory}, {ctx::Chute, Action::Phone}, {ctx::Chute, Action::Map}, {ctx::Chute, Action::RadioMenu}};
void leave_chosen_keys_alone(Config& c) {
    for (const auto& [where, action] : newer)
        for (std::size_t s = 0; s < context_count; ++s) {
            const auto a = index(action);
            if (!(where & in(Scope::at(s))) || c.own[s][a]) continue;
            const auto taken = [&](const Binding& usual) {
                for (std::size_t o = 0; o < action_count; ++o)
                    if (c.own[s][o]) for (const auto& b : c.bindings[s][o]) if (b.with == usual.key || (b.key == usual.key && !excludes(b.trigger, usual.trigger))) return true;
                return false;
            };
            auto left = c.bindings[s][a];  // looked at as a whole: after edit() these count as chosen, too
            if (std::erase_if(left, taken)) c.edit(Scope::at(s), action) = std::move(left);
        }
}
// For the mod all vehicles were cars once, and a parachute was the same as walking. So what the player chose there also counted for
// the others, and still does where they have the same action with the same usual keys. Not if a key would then do two things.
struct Once { Context was; ScopeMask now; };
constexpr Once once[]{{Context::Vehicle, ctx::Bike | ctx::Boat | ctx::Cycle | ctx::Air}, {Context::Gameplay, ctx::Chute}};
void carry_over(Config& c) {
    const auto usual = default_config(c.layout);
    auto with = c;
    // Whether a key does something in the second place that it did not do in the first.
    const auto does_more = [&](Context was, Context to, Key key) {
        const auto has = [&](Context where, std::size_t a) { return std::any_of(c.bindings[index(where)][a].begin(), c.bindings[index(where)][a].end(), [&](const Binding& b) { return b.key == key; }); };
        for (std::size_t a = 0; a < action_count; ++a) if (has(to, a) && !has(was, a)) return true;
        return false;
    };
    std::array<std::bitset<action_count>, context_count> carried{};
    for (const auto& [was, now] : once)
        for (std::size_t s = 0; s < context_count; ++s)
            for (std::size_t a = 0; a < action_count; ++a) {
                const auto to = static_cast<Context>(s);
                const auto action = static_cast<Action>(a);
                if (!(now & in(to)) || !c.own[index(was)][a] || c.own[s][a] || !action_available(action, to) || usual.keys(was, action) != usual.keys(to, action)) continue;
                // A key that only has to be held with another one may do something by itself there: Shift, the throttle.
                const auto& keys = c.keys(was, action);
                if (std::any_of(keys.begin(), keys.end(), [&](const Binding& b) { return b.with != Key::Count && does_more(was, to, b.with); })) continue;
                with.edit(to, action) = c.keys(was, action);
                carried[s].set(a);
            }
    const auto before = find_conflicts(c);
    for (bool again = true; again;) {
        again = false;
        for (const auto& conflict : find_conflicts(with)) {
            if (conflict.context.is_layer() || carried[index(conflict.context)].none()) continue;
            const auto was = in(conflict.context) & ctx::Chute ? Context::Gameplay : Context::Vehicle;
            const bool had = std::any_of(before.begin(), before.end(), [&](const Conflict& b) {
                return b.key == conflict.key && (b.context == Scope{was} || b.context == conflict.context) &&
                       std::all_of(conflict.actions.begin(), conflict.actions.end(), [&](Action a) { return std::find(b.actions.begin(), b.actions.end(), a) != b.actions.end(); });
            });
            if (had) continue;
            for (const auto action : conflict.actions) {
                const auto s = index(conflict.context), a = index(action);
                if (!carried[s][a]) continue;
                with.bindings[s][a] = c.bindings[s][a];
                with.own[s].reset(a);
                carried[s].reset(a);
                again = true;
            }
        }
    }
    c = std::move(with);
}
bool uses_numpad(const Binding& b) { return is_numpad(b.key) || (b.with != Key::Count && is_numpad(b.with)); }
}  // namespace

std::string write_number(double value) {
    for (int precision = 6;; ++precision) {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out.precision(precision);
        out << value;
        double back = 0;
        if (precision >= 17 || (read_number(out.str(), back) && back == value)) return out.str();
    }
}

bool action_essential(Action action, Scope scope) {
    return std::any_of(std::begin(essentials), std::end(essentials),
                       [&](const Essential& e) { return (e.where & in(scope)) && e.action == action; });
}

std::string_view aim_backend_id(AimBackend backend) {
    switch (backend) {
        case AimBackend::Auto: return "auto";
        case AimBackend::Stick: return "stick";
        case AimBackend::Native: return "native";
    }
    return {};
}
std::optional<AimBackend> parse_aim_backend(std::string_view id) {
    for (const auto backend : {AimBackend::Auto, AimBackend::Stick, AimBackend::Native})
        if (aim_backend_id(backend) == id) return backend;
    return std::nullopt;
}

std::string_view layout_id(KeyboardLayout layout) {
    switch (layout) {
        case KeyboardLayout::Standard: return "standard";
        case KeyboardLayout::Compact: return "compact";
        case KeyboardLayout::Count: break;
    }
    return {};
}
std::string_view layout_label(KeyboardLayout layout) {
    switch (layout) {
        case KeyboardLayout::Standard: return "Standard, with number pad";
        case KeyboardLayout::Compact: return "Compact, no number pad";
        case KeyboardLayout::Count: break;
    }
    return {};
}
std::optional<KeyboardLayout> parse_layout(std::string_view id) {
    for (std::size_t i = 0; i < layout_count; ++i)
        if (layout_id(static_cast<KeyboardLayout>(i)) == id) return static_cast<KeyboardLayout>(i);
    return {};
}

// The keys follow TrueKeys 0.6.2 where it has the action. See docs/TRUEKEYS-AUDIT.md.
Config default_config(KeyboardLayout layout) {
    Config c;
    c.layout = layout;
    const bool compact = layout == KeyboardLayout::Compact;
    using A = Action;
    using K = Key;
    using T = Trigger;
    // Binds the action in each of these scopes that has it.
    const auto bind = [&](ScopeMask where, A action, std::vector<Binding> keys) {
        for (std::size_t s = 0; s < scope_count; ++s)
            if ((where & in(Scope::at(s))) && action_available(action, Scope::at(s))) c.bindings[s][index(action)] = keys;
    };
    constexpr auto all = ~ScopeMask{0};
    // A key on the number pad, and what replaces it on a keyboard without one.
    const auto pad = [&](K numpad, K other) { return std::vector<Binding>{compact ? other : numpad}; };

    // On foot
    bind(all, A::MoveForward, {K::W}); bind(all, A::MoveLeft, {K::A});
    bind(all, A::MoveBack, {K::S}); bind(all, A::MoveRight, {K::D});
    bind(all, A::Sprint, {K::LShift}); bind(all, A::Precise, {K::Grave});
    bind(all, A::Crouch, {K::LCtrl}); bind(all, A::Jump, {K::Space});
    bind(all, A::Interact, {K::E}); bind(all, A::Reload, {K::R}); bind(all, A::TakeCover, {K::Q});
    bind(all, A::Melee, {K::Mouse4}); bind(all, A::EnterVehicle, {K::F});
    bind(all, A::WeaponUnarmed, {K::Num1}); bind(all, A::WeaponMelee, {K::Num2}); bind(all, A::WeaponSidearm, {K::Num3});
    bind(all, A::WeaponGadget, {K::Num4}); bind(all, A::WeaponLong, {K::Num5}); bind(all, A::WeaponOther, {K::Num6});
    bind(ctx::G, A::Holster, {K::X_}); bind(ctx::Chute, A::Holster, {{K::Tab, T::Short}});
    bind(all, A::DropWeapon, {K::Down}); bind(all, A::QuickThrow, {K::G}); bind(all, A::Detonate, {K::T});
    bind(all, A::QuickUse, {K::Right}); bind(all, A::Ping, {K::B}); bind(all, A::Rest, {K::Backspace});
    bind(all, A::FocusMode, {K::CapsLock});
    bind(ctx::G | ctx::Pass, A::ReplyPositive, {K::G}); bind(ctx::G, A::ReplyNegative, {K::H});

    // Everywhere the player plays
    bind(all, A::Inventory, {K::Tab}); bind(all, A::Fire, {K::MouseLeft});
    // On foot a tap of the wheel key picks things up. In a vehicle it draws the weapon, and a
    // drawn weapon aims by itself. Passengers keep RMB, which shows a taxi's options.
    bind(ctx::G | ctx::Draw | ctx::Chute, A::Inventory, {{K::Tab, T::Hold}}); bind(all, A::PickUp, {{K::Tab, T::Short}});
    bind(all, A::DrawWeapon, {{K::Tab, T::Short}});
    bind(ctx::G | ctx::Air | ctx::Pass, A::Aim, {K::MouseRight});
    bind(all, A::NextWeapon, {K::WheelDown}); bind(all, A::PreviousWeapon, {K::WheelUp});
    bind(all, A::ChangeCamera, {K::V}); bind(all, A::LookBehind, {K::C, K::MouseMiddle});
    bind(all, A::Phone, {K::N}); bind(all, A::AnswerPhone, {K::Up}); bind(all, A::Radar, {K::Z});
    bind(all, A::ClosePhone, {K::LCtrl}); bind(ctx::Bike | ctx::Cycle | ctx::Air, A::ClosePhone, {K::Backspace});  // there Ctrl leans, or slows down
    bind(all, A::Map, {K::M}); bind(all, A::Pause, {K::Escape, K::P});

    bind(all, A::PadUp, {K::Up}); bind(all, A::PadDown, {K::Down}); bind(all, A::PadLeft, {K::Left}); bind(all, A::PadRight, {K::Right});

    // Vehicles
    bind(all, A::Accelerate, {K::W}); bind(all, A::Brake, {K::S});
    bind(all, A::SteerLeft, {K::A}); bind(all, A::SteerRight, {K::D});
    bind(all, A::Handbrake, {K::Space}); bind(all, A::SharpTurn, {K::Space}); bind(all, A::ExitVehicle, {K::F});
    bind(all, A::Horn, {K::G}); bind(all, A::Headlights, {K::H});
    bind(all, A::Talk, {K::E}); bind(all, A::Duck, {K::X_}); bind(all, A::Boost, {K::B});
    bind(all, A::VehicleMelee, {K::R}); bind(all, A::IndicatorLeft, {K::Left}); bind(all, A::IndicatorRight, {K::Right});
    bind(all, A::ArmUp, pad(K::Kp8, K::I)); bind(all, A::ArmDown, pad(K::Kp5, K::K));
    bind(all, A::StrafeLeft, {K::R}); bind(all, A::StrafeRight, {K::X_});
    bind(all, A::ChangeSeat, {K::H}); bind(all, A::EmergencyStop, {K::X_});
    bind(all, A::Pressure, {K::LAlt});
    bind(all, A::NextRadio, {K::Period}); bind(all, A::PreviousRadio, {K::Comma});
    bind(ctx::V, A::RadioMenu, {{K::Q, T::Hold}});
    bind(all, A::Consume, {{K::Q, T::Short}});  // the owner asked for R1 on Q; holding it stays the radio
    bind(ctx::G | ctx::Chute, A::RadioMenu, {K::Left}); bind(ctx::Air, A::RadioMenu, {K::R, K::Left});  // Q turns an aircraft
    if (compact) {
        bind(ctx::Bike, A::LeanForward, {K::LShift}); bind(ctx::Bike, A::LeanBack, {K::LCtrl});
    } else {
        bind(ctx::Bike, A::LeanForward, {K::Kp8, K::LShift}); bind(ctx::Bike, A::LeanBack, {K::Kp5, K::LCtrl});
    }
    bind(ctx::Cycle, A::LeanForward, pad(K::Kp8, K::I)); bind(ctx::Cycle, A::LeanBack, pad(K::Kp5, K::K));
    bind(all, A::RearBrake, {K::Q}); bind(all, A::BicycleHop, {K::Space}); bind(all, A::BicycleBell, {K::G});  // as the horn

    // Aircraft. The mouse moves the camera, so the left hand flies alone: the letters are the stick, and up pushes the nose
    // down. The number pad does the same, for those who know it from the PC.
    bind(all, A::PitchDown, {K::W}); bind(all, A::PitchUp, {K::S});
    bind(all, A::RollLeft, {K::A}); bind(all, A::RollRight, {K::D});
    if (!compact) for (const auto& [action, key] : {std::pair{A::PitchDown, K::Kp8}, {A::PitchUp, K::Kp5}, {A::RollLeft, K::Kp4}, {A::RollRight, K::Kp6}})
        for (const auto at : {Context::Helicopter, Context::Plane}) c.bindings[index(at)][index(action)].push_back(key);
    bind(all, A::YawLeft, {K::Q}); bind(all, A::YawRight, {K::E});
    bind(all, A::ThrottleUp, {K::LShift}); bind(all, A::ThrottleDown, {K::LCtrl});
    bind(all, A::LandingGear, {K::G});
    bind(ctx::Air, A::TapCross, {K::Space});  // chooses on the phone. What else it does in the air is not known
    bind(all, A::TargetLeft, pad(K::Kp7, K::U)); bind(all, A::TargetRight, pad(K::Kp9, K::O));
    // The vertical flight mode has no key: nobody knows its button.

    // Parachute
    bind(all, A::ChuteForward, {K::W}); bind(all, A::ChuteBack, {K::S});
    bind(all, A::ChuteLeft, {K::A}); bind(all, A::ChuteRight, {K::D});
    bind(all, A::ChuteDeploy, {K::Space}); bind(all, A::ChuteDetach, {K::F});
    bind(all, A::ChuteBrakeLeft, {K::Q}); bind(all, A::ChuteBrakeRight, {K::E});

    // Menus, map and phone
    bind(ctx::M, A::NavUp, {K::Up, K::W}); bind(ctx::M, A::NavLeft, {K::Left, K::A});
    bind(ctx::M, A::NavDown, {K::Down, K::S}); bind(ctx::M, A::NavRight, {K::Right, K::D});
    bind(ctx::P | ctx::Ph, A::NavUp, {K::Up}); bind(ctx::P | ctx::Ph, A::NavLeft, {K::Left});
    bind(ctx::P | ctx::Ph, A::NavDown, {K::Down}); bind(ctx::P | ctx::Ph, A::NavRight, {K::Right});
    bind(all, A::BackMenu, {K::Escape, K::MouseRight, K::Backspace, K::LCtrl});
    bind(ctx::M | ctx::Ph, A::Select, {K::MouseLeft, K::Enter, K::Space}); bind(ctx::P, A::Select, {K::Enter, K::Space});
    bind(ctx::M, A::TabLeft, {K::Q}); bind(ctx::M, A::TabRight, {K::E});
    bind(ctx::P, A::TabLeft, {K::Q, K::Mouse4}); bind(ctx::P, A::TabRight, {K::E, K::Mouse5});
    bind(all, A::SubTabLeft, {K::PageUp}); bind(all, A::SubTabRight, {K::PageDown});
    bind(all, A::MenuOption, {K::R}); bind(all, A::MenuExtra, {K::Y, K::Tab}); bind(all, A::MenuDelete, {K::Delete});
    bind(all, A::ScrollUp, {K::WheelUp}); bind(all, A::ScrollDown, {K::WheelDown});
    bind(all, A::PanUp, {K::W}); bind(all, A::PanLeft, {K::A}); bind(all, A::PanDown, {K::S}); bind(all, A::PanRight, {K::D});
    bind(all, A::ZoomIn, {K::WheelUp}); bind(all, A::ZoomOut, {K::WheelDown});
    bind(all, A::SetWaypoint, {{K::MouseLeft, T::Click}}); bind(all, A::DragMap, {{K::MouseLeft, T::Drag}});
    bind(all, A::MapMarker, {K::MouseMiddle, K::R}); bind(all, A::MapRecentre, {K::C}); bind(all, A::MapFlatView, {K::V});

    // Minigames
    bind(all, A::MinigameUp, {K::W, K::Up}); bind(all, A::MinigameLeft, {K::A, K::Left});
    bind(all, A::MinigameDown, {K::S, K::Down}); bind(all, A::MinigameRight, {K::D, K::Right});
    bind(all, A::MinigamePrimary, {K::MouseLeft}); bind(all, A::MinigameSecondary, {K::MouseRight});
    bind(all, A::MinigameConfirm, {K::Space, K::Enter}); bind(all, A::MinigameOption, {K::R}); bind(all, A::MinigameExtra, {K::E});
    bind(all, A::MinigamePrevious, {K::Tab}); bind(all, A::MinigameNext, {K::Q});
    bind(all, A::MinigamePressLeft, {K::LShift}); bind(all, A::MinigamePressRight, {K::C});
    bind(all, A::MinigameReel, {K::WheelDown}); bind(all, A::MinigameUnreel, {K::WheelUp});
    bind(all, A::MinigameAbort, {K::X_}); bind(all, A::MinigameExit, {K::LCtrl, K::Backspace});
    bind(all, A::MinigameRecentre, {K::MouseMiddle});

    // Layers
    bind(all, A::Punch, {K::MouseLeft}); bind(all, A::Grab, {K::R});
    bind(all, A::AimDownSight, {K::V}); bind(all, A::SwitchShoulder, {K::X_});
    bind(ctx::LTalk, A::ReplyPositive, {K::MouseLeft}); bind(ctx::LTalk, A::ReplyNegative, {K::MouseRight});
    bind(ctx::LRadio, A::NextRadio, {K::WheelDown}); bind(ctx::LRadio, A::PreviousRadio, {K::WheelUp});
    bind(all, A::RadioPower, {K::MouseLeft, K::Space}); bind(all, A::RadioEpisodes, {K::R}); bind(all, A::RadioCategory, {K::MouseRight});
    bind(all, A::CategoryUp, {K::WheelUp}); bind(all, A::CategoryDown, {K::WheelDown});
    bind(all, A::WheelNextItem, {K::WheelDown, K::MouseLeft, K::E}); bind(all, A::WheelPreviousItem, {K::WheelUp, K::MouseRight}); bind(all, A::WheelEquip, {K::Space});
    bind(all, A::WheelPills, {K::R}); bind(all, A::WheelAdrenaline, {K::F}); bind(all, A::WheelNextView, {K::Q});
    bind(all, A::WheelDrop, {K::LCtrl}); bind(all, A::WheelStats, {K::LShift}); bind(all, A::WheelPlayPause, {K::C});
    bind(all, A::WheelTrayLeft, {K::Left}); bind(all, A::WheelTrayRight, {K::Right});
    bind(all, A::WheelVariantUp, {K::Up}); bind(all, A::WheelVariantDown, {K::Down});
    return c;
}

namespace {
// The keys version 1 had by default, where they differ from today's for an action it had.
std::optional<std::vector<Binding>> version_1_default(Scope scope, Action action, KeyboardLayout layout) {
    using K = Key;
    if (in(scope) & ctx::Air) {
        const auto pad = [&](K numpad, K other) { return std::vector<Binding>{layout == KeyboardLayout::Compact ? other : numpad}; };
        switch (action) {
            case Action::ThrottleUp: return {{K::W}};
            case Action::ThrottleDown: return {{K::S}};
            case Action::YawLeft: return {{K::A}};
            case Action::YawRight: return {{K::D}};
            case Action::PitchDown: return pad(K::Kp8, K::I);
            case Action::PitchUp: return pad(K::Kp5, K::K);
            case Action::RollLeft: return pad(K::Kp4, K::J);
            case Action::RollRight: return pad(K::Kp6, K::L);
            case Action::LandingGear: return std::vector<Binding>{};
            default: break;
        }
    }
    if (scope == Context::Map) switch (action) {
        case Action::NavUp: return {{K::Up, K::W}};
        case Action::NavLeft: return {{K::Left, K::A}};
        case Action::NavDown: return {{K::Down, K::S}};
        case Action::NavRight: return {{K::Right, K::D}};
        case Action::SetWaypoint: return {{K::MouseLeft}};
        default: return {};
    }
    if ((in(scope) & ctx::Drive) && action == Action::Aim) return {{K::MouseRight}};
    if (scope == Context::Gameplay && action == Action::Inventory) return {{K::Tab}};
    if (scope == Context::Minigame && action == Action::MinigamePrimary) return {{K::MouseLeft, K::Space}};
    return {};
}
bool added_in_version_2(Scope scope, Action action) {
    if (scope == Context::Map && (action == Action::Map || action == Action::TabLeft || action == Action::TabRight)) return true;
    if (scope.is_layer() || (in(scope) & (ctx::Cycle | ctx::Pass | ctx::Chute | ctx::Ph))) return false;  // all new, so no clash
    constexpr Action added[]{
        Action::Precise, Action::PickUp, Action::WeaponUnarmed, Action::WeaponMelee, Action::WeaponSidearm, Action::WeaponGadget,
        Action::WeaponLong, Action::WeaponOther, Action::Holster, Action::DropWeapon, Action::QuickThrow, Action::Detonate,
        Action::QuickUse, Action::FocusMode, Action::Ping, Action::Radar, Action::Rest, Action::ReplyPositive, Action::ReplyNegative,
        Action::ClosePhone, Action::Consume, Action::AnswerPhone, Action::Talk, Action::Duck, Action::Boost, Action::VehicleMelee, Action::IndicatorLeft,
        Action::IndicatorRight, Action::ArmUp, Action::ArmDown, Action::StrafeLeft, Action::StrafeRight, Action::RadioMenu,
        Action::Pressure, Action::TargetLeft, Action::TargetRight, Action::FlightMode, Action::SubTabLeft, Action::SubTabRight,
        Action::MenuOption, Action::MenuExtra, Action::MenuDelete, Action::PanUp, Action::PanLeft, Action::PanDown, Action::PanRight,
        Action::DragMap, Action::MapMarker, Action::MapRecentre, Action::MapFlatView, Action::MinigameConfirm, Action::MinigameOption,
        Action::MinigameExtra, Action::MinigamePrevious, Action::MinigameNext, Action::MinigamePressLeft, Action::MinigamePressRight,
        Action::MinigameReel, Action::MinigameUnreel, Action::MinigameAbort, Action::DrawWeapon, Action::SharpTurn,
        Action::MinigameRecentre, Action::PadUp, Action::PadDown, Action::PadLeft, Action::PadRight};
    if (is_vehicle(scope.context()) && action == Action::Inventory) return true;
    return std::find(std::begin(added), std::end(added), action) != std::end(added);
}
}  // namespace

Config switch_layout(const Config& config, KeyboardLayout layout) {
    if (index(layout) >= layout_count) return config;
    const auto defaults = default_config(layout);
    auto out = config;
    out.layout = layout;
    for (std::size_t s = 0; s < scope_count; ++s)
        for (std::size_t a = 0; a < action_count; ++a)
            if (!config.own[s][a]) out.bindings[s][a] = defaults.bindings[s][a];
    return out;
}
Config reset_bindings(const Config& config, Scope scope, std::optional<Action> action) {
    auto out = config;
    if (index(scope) >= scope_count || (action && index(*action) >= action_count)) return out;
    if (action) out.own[index(scope)].reset(index(*action));
    else out.own[index(scope)].reset();
    return switch_layout(out, out.layout);
}
KeyMap::KeyMap(const Config& config) {
    for (std::size_t s = 0; s < scope_count; ++s)
        for (std::size_t a = 0; a < action_count; ++a)
            for (const auto& b : config.bindings[s][a])
                if (index(b.key) < key_count) entries[s][index(b.key)].push_back({static_cast<Action>(a), b});
}

bool has_errors(const std::vector<Issue>& issues) {
    return std::any_of(issues.begin(), issues.end(), [](const Issue& i) { return i.severity == Severity::Error; });
}

std::vector<Conflict> find_conflicts(const Config& config) {
    std::vector<Conflict> out;
    const auto clash = [](const KeyMap::Entry& x, const KeyMap::Entry& y) {
        if (x.action == y.action || x.binding.with != y.binding.with || excludes(x.binding.trigger, y.binding.trigger)) return false;
        return std::none_of(std::begin(companions), std::end(companions), [&](const auto& c) {
            return (c.first == x.action && c.second == y.action) || (c.first == y.action && c.second == x.action);
        });
    };
    const KeyMap map(config);
    for (std::size_t s = 0; s < scope_count; ++s)
        for (std::size_t k = 0; k < key_count; ++k) {
            const auto& list = map.entries[s][k];
            std::vector<Action> actions;
            for (const auto& x : list)
                if (std::any_of(list.begin(), list.end(), [&](const auto& y) { return clash(x, y); }) &&
                    (actions.empty() || actions.back() != x.action)) actions.push_back(x.action);
            if (!actions.empty()) out.push_back({Scope::at(s), static_cast<Key>(k), std::move(actions)});
        }
    return out;
}

std::vector<Issue> validate(const Config& config) {
    std::vector<Issue> out;
    each_setting(config, [&](const char* section, const char* name, const auto& value, double low, double high, const char*) {
        const auto v = static_cast<double>(value);
        if (!std::isfinite(v) || v < low || v > high)
            add(out, Severity::Error, IssueCode::OutOfRange,
                std::string(section) + "." + name + " must be between " + write_number(low) + " and " + write_number(high))
                .setting = std::string(section) + "." + name;
    });
    if (aim_backend_id(config.aim.backend).empty())
        add(out, Severity::Error, IssueCode::OutOfRange, "unknown aim backend").setting = "aim.backend";
    if (index(config.layout) >= layout_count)
        add(out, Severity::Error, IssueCode::OutOfRange, "unknown keyboard layout").setting = "keyboard.layout";
    if (config.device.stick_release >= config.device.stick_enter)
        add(out, Severity::Error, IssueCode::OutOfRange, "device.stick_release must be lower than device.stick_enter")
            .setting = "device.stick_release";

    for (std::size_t ci = 0; ci < scope_count; ++ci) {
        const auto context = Scope::at(ci);
        for (std::size_t ai = 0; ai < action_count; ++ai) {
            const auto action = static_cast<Action>(ai);
            const auto& keys = config.bindings[ci][ai];
            const auto where = str(scope_id(context)) + "." + str(action_id(action));
            if (keys.empty()) continue;
            const auto report = [&](Severity severity, IssueCode code, const std::string& what, std::optional<Key> key = {}) {
                auto& issue = add(out, severity, code, where + ": " + what);
                issue.context = context;
                issue.action = action;
                issue.key = key;
            };
            if (!action_available(action, context))
                report(Severity::Error, IssueCode::NotAvailable, "action does not exist in this context");
            if (keys.size() > max_bindings_per_action)
                report(Severity::Error, IssueCode::TooManyKeys, "at most " + std::to_string(max_bindings_per_action) + " keys are allowed");
            if (config.layout == KeyboardLayout::Compact && uses_numpad(keys.front())) {
                const bool other = std::any_of(keys.begin(), keys.end(), [](const Binding& b) { return !uses_numpad(b); });
                report(Severity::Warning, IssueCode::NeedsNumpad,
                       binding_text(keys.front()) + (other ? " is on the number pad, and prompts show it before the other keys"
                                                            : " is on the number pad, and there is no key outside it"), keys.front().key);
            }
            for (std::size_t i = 0; i < keys.size(); ++i) {
                const auto& b = keys[i];
                if (index(b.key) >= key_count || index(b.trigger) >= trigger_count || index(b.with) > key_count) {
                    report(Severity::Error, IssueCode::UnknownName, "invalid key");
                    continue;
                }
                if (std::any_of(keys.begin(), keys.begin() + static_cast<std::ptrdiff_t>(i),
                                [&](const Binding& o) { return o.key == b.key && o.with == b.with; }))
                    report(Severity::Error, IssueCode::Duplicate, str(key_name(b.key)) + " is listed twice", b.key);
                if (b.with == b.key || (b.with != Key::Count && is_wheel(b.with)))
                    report(Severity::Error, IssueCode::BadTrigger, binding_text(b) + ": the first key must be another one that can be held", b.key);
                if (is_wheel(b.key) && b.trigger != Trigger::Press && b.trigger != Trigger::Toggle)
                    report(Severity::Error, IssueCode::BadTrigger, "the wheel can only be pressed or toggle", b.key);
                const bool pointer = !context.is_layer() && has_cursor(context.context());
                if ((b.trigger == Trigger::Click || b.trigger == Trigger::Drag) && (!is_mouse_button(b.key) || !pointer))
                    report(Severity::Error, IssueCode::BadTrigger, "click and drag need a mouse button, in a menu or on the map", b.key);
                const bool holds = action_resumes(action) || is_pedal(action) || action == Action::Aim || action == Action::Handbrake || action == Action::Inventory;
                if (holds && (is_wheel(b.key) || b.trigger == Trigger::Short || b.trigger == Trigger::Click) && b.trigger != Trigger::Toggle)
                    report(Severity::Warning, IssueCode::WheelCannotHold,
                           is_wheel(b.key) ? "the wheel only sends taps, but this action is normally held"
                                           : "a short press only sends taps, but this action is normally held", b.key);
            }
        }
    }
    for (const auto& e : essentials)
        for (std::size_t c = 0; c < scope_count; ++c)
            if ((e.where & in(Scope::at(c))) && config.bindings[c][index(e.action)].empty()) {
                auto& issue = add(out, Severity::Error, IssueCode::EssentialUnbound,
                                  str(scope_id(Scope::at(c))) + "." + str(action_id(e.action)) + " must keep at least one key");
                issue.context = Scope::at(c);
                issue.action = e.action;
            }
    for (std::size_t l = 0; l < layer_count; ++l) {
        const auto layer = static_cast<Layer>(l);
        const auto opener = layer_opener(layer);
        if (!opener) continue;
        for (std::size_t c = 0; c < context_count; ++c) {
            if (!(layer_contexts(layer) & in(Scope::at(c))) || !action_available(*opener, Scope::at(c)) || !config.bindings[c][index(*opener)].empty()) continue;
            auto& issue = add(out, Severity::Warning, IssueCode::LayerUnreachable,
                              str(scope_id(Scope::at(c))) + ": nothing opens \"" + str(scope_label(layer)) + "\"");
            issue.context = Scope::at(c);
            issue.action = *opener;
        }
    }
    for (const auto& conflict : find_conflicts(config)) {
        std::string message = str(scope_id(conflict.context)) + ": " + str(key_name(conflict.key)) + " drives";
        for (std::size_t i = 0; i < conflict.actions.size(); ++i)
            message += (i ? ", " : " ") + str(action_id(conflict.actions[i]));
        auto& issue = add(out, Severity::Warning, IssueCode::Conflict, std::move(message));
        issue.context = conflict.context;
        issue.key = conflict.key;
        issue.actions = conflict.actions;
    }
    return out;
}

RebindResult rebind(const Config& config, Scope context, Action action, std::size_t slot, std::optional<Binding> key) {
    RebindResult result{config, {}, {}};
    if (!action_available(action, context) || (key && index(key->key) >= key_count)) {
        add(result.issues, Severity::Error, IssueCode::NotAvailable, "this action cannot be bound here");
        return result;
    }
    const auto count = config.keys(context, action).size();
    if (slot > count || (!key && slot == count)) {
        add(result.issues, Severity::Error, IssueCode::OutOfRange, "no such binding slot");
        return result;
    }
    auto edited = config;
    auto& keys = edited.edit(context, action);
    if (!key) {
        keys.erase(keys.begin() + static_cast<std::ptrdiff_t>(slot));
    } else {
        if (slot == keys.size()) keys.push_back(*key);
        else keys[slot] = *key;
        for (std::size_t i = keys.size(); i-- > 0;)
            if (i != slot && keys[i].key == key->key && keys[i].with == key->with) {
                keys.erase(keys.begin() + static_cast<std::ptrdiff_t>(i));
                if (i < slot) --slot;
            }
    }
    result.issues = validate(edited);
    if (!result.ok()) return result;
    if (key)
        for (auto& conflict : find_conflicts(edited))
            if (conflict.context == context && conflict.key == key->key &&
                std::find(conflict.actions.begin(), conflict.actions.end(), action) != conflict.actions.end())
                result.conflicts.push_back(std::move(conflict));
    result.config = std::move(edited);
    return result;
}

ParseResult parse_config(std::string_view text) {
    ParseResult result{default_config(), {}};
    auto& issues = result.issues;
    const auto fail = [&](IssueCode code, std::string message, int line) {
        add(issues, Severity::Error, code, std::move(message), line);
    };
    std::string section;
    bool version_seen = false, skip_section = false;
    ScopeMask binding_scopes = 0;
    int version = config_version;
    bool each_vehicle = false;
    std::set<std::string> seen;
    auto& given = result.config.own;
    int number = 0;

    while (!text.empty()) {
        ++number;
        const auto end = text.find('\n');
        auto line = trim(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (line.empty() || line.front() == '#') continue;

        if (line.front() == '[') {
            if (line.back() != ']') { fail(IssueCode::Syntax, "missing ]", number); continue; }
            section = str(trim(line.substr(1, line.size() - 2)));
            binding_scopes = 0;
            skip_section = false;
            if (section.starts_with("bindings.")) {
                const auto name = std::string_view(section).substr(9);
                if (const auto scope = parse_scope(name)) binding_scopes = in(*scope);
                else if (version == 1 && name == "aircraft") binding_scopes = ctx::Air;  // one profile then, two now
            }
            bool of_settings = false;
            each_setting(result.config, [&](const char* s, const char*, const auto&, double, double, const char*) { of_settings |= section == s; });
            if (!binding_scopes && section != "keyboard" && section != "aim" && !of_settings) {
                add(issues, Severity::Warning, IssueCode::UnknownName, "unknown section [" + section + "] ignored", number);
                skip_section = true;
            }
            continue;
        }
        if (skip_section) continue;
        const auto equals = line.find('=');
        if (equals == std::string_view::npos) { fail(IssueCode::Syntax, "expected name = value", number); continue; }
        const auto name = str(trim(line.substr(0, equals)));
        const auto value = trim(line.substr(equals + 1));

        if (!version_seen) {
            if (!section.empty() || name != "version" || !read_number(value, version)) {
                fail(IssueCode::Version, "the first setting must be version = " + std::to_string(config_version), number);
                break;
            }
            if (version != config_version && version != 1) {
                fail(IssueCode::Version, "unsupported version " + std::to_string(version) + "; this build reads version " +
                                             std::to_string(config_version), number);
                break;
            }
            version_seen = true;
            result.version = version;
            continue;
        }
        if (!seen.insert(section + "." + name).second) {
            fail(IssueCode::Duplicate, name + " is set twice in this section", number);
            continue;
        }
        if (binding_scopes) {
            const auto action = parse_action(name);
            if (!action) {
                add(issues, Severity::Warning, IssueCode::UnknownName, "unknown action " + name + " ignored", number);
                continue;
            }
            std::vector<Binding> keys;
            bool valid = true;
            if (value != "none") {
                for (auto rest = value;;) {
                    const auto comma = rest.find(',');
                    const auto token = trim(rest.substr(0, comma));
                    if (const auto key = parse_binding(token)) keys.push_back(*key);
                    else { fail(IssueCode::UnknownName, "unknown key \"" + str(token) + "\"", number); valid = false; }
                    if (comma == std::string_view::npos) break;
                    rest = rest.substr(comma + 1);
                }
            }
            for (std::size_t c = 0; valid && c < scope_count; ++c)
                if (binding_scopes & in(Scope::at(c))) result.config.edit(Scope::at(c), *action) = keys;
            continue;
        }
        if (section == "keyboard" && name == "layout") {
            if (const auto layout = parse_layout(value)) result.config.layout = *layout;
            else fail(IssueCode::Syntax, "layout: invalid value \"" + str(value) + "\"", number);
            continue;
        }
        if (section == "keyboard" && name == "each_vehicle") {  // written since each has keys of its own
            if (!read_bool(value, each_vehicle)) fail(IssueCode::Syntax, "each_vehicle: invalid value \"" + str(value) + "\"", number);
            continue;
        }
        if (section == "aim" && name == "backend") {
            if (const auto backend = parse_aim_backend(value)) result.config.aim.backend = *backend;
            else fail(IssueCode::Syntax, "backend: invalid value \"" + str(value) + "\"", number);
            continue;
        }
        bool known = false;
        each_setting(result.config, [&](const char* s, const char* n, auto& target, double, double, const char*) {
            if (section != s || name != n) return;
            known = true;
            bool ok = false;
            if constexpr (std::is_same_v<std::remove_reference_t<decltype(target)>, bool>) ok = read_bool(value, target);
            else ok = read_number(value, target);
            if (!ok) fail(IssueCode::Syntax, name + ": invalid value \"" + str(value) + "\"", number);
        });
        if (!known) add(issues, Severity::Warning, IssueCode::UnknownName, "unknown setting " + name + " ignored", number);
    }
    if (!version_seen && issues.empty()) fail(IssueCode::Version, "version is missing", 0);
    if (!has_errors(issues)) {
        // The layout may come after the bindings, so the gaps are filled last.
        const auto defaults = default_config(result.config.layout);
        const auto listed = given;
        if (version == 1) {
            // That version wrote every action, so the player's own keys must be told apart.
            for (std::size_t c = 0; c < scope_count; ++c)
                for (std::size_t a = 0; a < action_count; ++a)
                    if (given[c][a] && result.config.bindings[c][a] ==
                                           version_1_default(Scope::at(c), static_cast<Action>(a), result.config.layout).value_or(defaults.bindings[c][a]))
                        given[c].reset(a);
            add(issues, Severity::Warning, IssueCode::Version, "this file is from version 1; saving converts it and keeps a copy");
        }
        result.config = switch_layout(result.config, result.config.layout);
        if (version == 1) {
            // Actions added since must not take a key the player already uses for something else.
            for (std::size_t c = 0; c < scope_count; ++c) {
                KeySet used;
                for (std::size_t a = 0; a < action_count; ++a)
                    if (given[c][a]) for (const auto& b : result.config.bindings[c][a]) if (index(b.key) < key_count) used.set(index(b.key));
                for (std::size_t a = 0; a < action_count; ++a) {
                    const auto action = static_cast<Action>(a);
                    if (listed[c][a] || !added_in_version_2(Scope::at(c), action)) continue;
                    const auto& keys = result.config.bindings[c][a];
                    if (std::any_of(keys.begin(), keys.end(), [&](const Binding& b) { return used[index(b.key)]; }))
                        std::erase_if(result.config.edit(Scope::at(c), action), [&](const Binding& b) { return used[index(b.key)]; });
                }
            }
        }
        for (const auto& added : added_after_7_1_2)
            if (!given[index(added.context)][index(added.action)] && (version != 1 || added.context == Context::Menu) && takes_a_players_key(result.config, added))
                result.config.edit(added.context, added.action).clear();
        if (!each_vehicle && version != 1) {
            leave_chosen_keys_alone(result.config);
            carry_over(result.config);
        }
        auto more = validate(result.config);
        issues.insert(issues.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
    }
    if (has_errors(issues)) result.config = default_config();
    return result;
}

std::string serialize_config(const Config& config, bool all) {
    std::string out = "# Keyboard and mouse configuration. Only the keys you set are listed; everything else follows the defaults.\n"
                      "# Separate several keys with commas, use none to unbind. Example: ping = B:short, LCtrl+F\n"
                      "# After the colon: short, hold, toggle, click or drag. To see every action: kbm_probe --print-config FILE\n";
    out += "version = " + std::to_string(config_version) + "\n";
    out += "\n[keyboard]\nlayout = " + str(layout_id(config.layout)) + "\neach_vehicle = true\n";
    out += "\n[aim]\nbackend = " + str(aim_backend_id(config.aim.backend)) + "\n";
    std::string section;
    each_setting(config, [&](const char* s, const char* name, const auto& value, double, double, const char*) {
        if (section != s) { section = s; out += "\n[" + section + "]\n"; }
        out += std::string(name) + " = ";
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(value)>, bool>) out += value ? "true" : "false";
        else if constexpr (std::is_same_v<std::remove_cvref_t<decltype(value)>, int>) out += std::to_string(value);
        else out += write_number(value);
        out += "\n";
    });
    for (std::size_t c = 0; c < scope_count; ++c) {
        const auto scope = Scope::at(c);
        std::string lines;
        for (std::size_t a = 0; a < action_count; ++a) {
            const auto action = static_cast<Action>(a);
            const auto& keys = config.bindings[c][a];
            const bool own = config.own[c][a] || std::ranges::any_of(added_after_7_1_2, [&](const Added& added) {
                return scope == added.context && action == added.action && takes_a_players_key(config, added);
            });
            if (!own && (!all || !action_available(action, scope))) continue;
            lines += (own ? "" : "# ") + str(action_id(action)) + " = ";
            if (keys.empty()) lines += "none";
            for (std::size_t i = 0; i < keys.size(); ++i) lines += (i ? ", " : "") + binding_text(keys[i]);
            lines += "\n";
        }
        if (!lines.empty()) out += "\n[bindings." + str(scope_id(scope)) + "]\n" + lines;
    }
    return out;
}
}  // namespace kbm
