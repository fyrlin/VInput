// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm/layouts.hpp"

namespace kbm {
std::string_view evidence_id(Evidence evidence) {
    switch (evidence) {
        case Evidence::OwnerVerified: return "owner_verified";
        case Evidence::OwnerReported: return "owner_reported";
        case Evidence::Researched: return "researched";
        case Evidence::Assumed: return "assumed";
        case Evidence::Unknown: break;
    }
    return "unknown";
}

std::span<const CandidateButton> candidate_buttons() {
    using A = Action;
    using P = PadOutput;
    using enum Evidence;
    constexpr auto G = Context::Gameplay, Car = Context::Vehicle, Bike = Context::Motorcycle, Cycle = Context::Bicycle, Plane = Context::Plane, Chute = Context::Parachute, Menu = Context::Menu;
    static constexpr auto base = std::nullopt;
    static const std::vector<CandidateButton> all = [] {
    std::vector<CandidateButton> rows{
        {G, base, A::MoveForward, P::LeftStickUp, Researched},
        {G, base, A::MoveBack, P::LeftStickDown, Researched},
        {G, base, A::MoveLeft, P::LeftStickLeft, Researched},
        {G, base, A::MoveRight, P::LeftStickRight, Researched},
        {G, base, A::Sprint, P::L3, Researched},  // a click there: letting go may not end it
        {G, base, A::Jump, P::Cross, Researched},
        {G, base, A::Crouch, P::Circle, Researched},
        {G, base, A::Aim, P::L2, Researched},
        {G, base, A::Fire, P::R2, Researched},
        {G, base, A::Reload, P::Square, Researched},
        {G, base, A::FocusMode, {P::L3, P::R3}, Researched},  // both in the same frame
        {G, base, A::TakeCover, P::R1, Researched},
        {G, Layer::Aim, A::QuickThrow, P::R1, Researched},  // without aiming R1 takes cover
        {G, Layer::Aim, A::AimDownSight, P::R3, Researched},  // ACCURATE_AIM and SWITCH_SHOULDER, on the game's own page
        {G, Layer::Aim, A::SwitchShoulder, P::Left, Researched},
        {G, base, A::PickUp, P::L1, Researched},            // a dropped gun; other loot often Triangle
        {G, base, A::Holster, P::L1, Researched},
        {G, base, A::Inventory, P::L1, Researched},
        {G, base, A::Interact, P::Triangle, Researched},
        {G, base, A::EnterVehicle, P::Triangle, Researched},
        {G, base, A::LookBehind, P::R3, Researched},
        {G, base, A::Phone, P::Up, Researched},
        {G, base, A::Map, P::Touchpad, Researched},
        {G, base, A::Pause, P::Options, Researched},

        // Aim has no button here: L2 is the brake, and a drawn weapon aims by itself.
        {Car, base, A::Accelerate, P::R2, Researched},
        {Car, base, A::Brake, P::L2, Researched},
        {Car, base, A::SteerLeft, P::LeftStickLeft, Researched},
        {Car, base, A::SteerRight, P::LeftStickRight, Researched},
        {Car, base, A::Handbrake, P::Cross, Researched},
        {Car, base, A::ExitVehicle, P::Triangle, Researched},
        {Car, base, A::DrawWeapon, P::L1, Researched},
        {Car, base, A::Inventory, P::L1, Researched},
        {Car, base, A::Fire, P::R1, Researched},
        {Car, base, A::LookBehind, P::R3, Assumed},
        {Car, base, A::Horn, P::L3, Researched},
        {Car, base, A::Headlights, P::Circle, Researched},  // a tap; holding it ducks
        {Car, base, A::Duck, P::Circle, Researched},        // held
        {Car, base, A::FocusMode, {P::L3, P::R3}, Researched},  // one guide, on a motorcycle
        {Car, base, A::VehicleMelee, P::Square, Researched},  // the door in a car, a kick on two wheels
        {Car, base, A::Phone, P::Up, Assumed},
        {Car, base, A::ClosePhone, P::Circle, OwnerReported},  // without the phone that is Headlights
        {Car, base, A::Consume, P::R1, OwnerReported},    // with a weapon drawn that is Fire
        {Car, base, A::Map, P::Touchpad, Assumed},
        {Car, base, A::Pause, P::Options, Assumed},
        {Car, base, A::IndicatorLeft, P::Left, Researched},  // a tap, as on the game's own page; held, the radio
        {Car, base, A::IndicatorRight, P::Right, Researched},
        {Car, base, A::RadioMenu, P::Left, Researched},
        {Car, Layer::Radio, A::PreviousRadio, P::L1, Researched},
        {Car, Layer::Radio, A::NextRadio, P::R1, Researched},
        {Car, Layer::Radio, A::RadioPower, P::Cross, Researched},
        {Car, Layer::Radio, A::RadioEpisodes, P::Square, Researched},
        // On foot with headphones.
        {G, base, A::RadioMenu, P::Left, Researched},
        {G, Layer::Radio, A::PreviousRadio, P::L1, Researched},
        {G, Layer::Radio, A::NextRadio, P::R1, Researched},
        {G, Layer::Radio, A::RadioPower, P::Cross, Researched},
        {G, Layer::Radio, A::RadioEpisodes, P::Square, Researched},

        // Below, a motorcycle gets all buttons of the car: the game shows one page of its controls for both.
        {Bike, base, A::LeanForward, P::LeftStickUp, Assumed},
        {Bike, base, A::LeanBack, P::LeftStickDown, Assumed},

        // Bicycle, aircraft and parachute: from the names of the game's own texts on its page "Control Scheme".
        {Cycle, base, A::Accelerate, P::R2, Researched},
        {Cycle, base, A::Brake, P::L2, Researched},
        {Cycle, base, A::Sprint, P::Cross, Researched},
        {Cycle, base, A::SteerLeft, P::LeftStickLeft, Researched},
        {Cycle, base, A::SteerRight, P::LeftStickRight, Researched},
        {Cycle, base, A::LeanForward, P::LeftStickUp, Assumed},
        {Cycle, base, A::LeanBack, P::LeftStickDown, Assumed},
        {Cycle, base, A::BicycleHop, P::Circle, Researched},
        {Cycle, base, A::BicycleBell, P::L3, Researched},
        {Cycle, base, A::ExitVehicle, P::Triangle, Researched},
        {Cycle, base, A::VehicleMelee, P::Square, Researched},

        {Plane, base, A::ThrottleUp, P::R2, Researched},
        {Plane, base, A::ThrottleDown, P::L2, Researched},
        {Plane, base, A::PitchDown, P::LeftStickUp, Researched},
        {Plane, base, A::PitchUp, P::LeftStickDown, Researched},
        {Plane, base, A::RollLeft, P::LeftStickLeft, Researched},
        {Plane, base, A::RollRight, P::LeftStickRight, Researched},
        {Plane, base, A::YawLeft, P::Square, Researched},
        {Plane, base, A::YawRight, P::Circle, Researched},
        {Plane, base, A::LandingGear, P::L3, Assumed},  // the button does something there, and in GTA V it is this
        {Plane, base, A::ExitVehicle, P::Triangle, Researched},
        {Plane, base, A::RadioMenu, P::Left, Researched},

        {Chute, base, A::ChuteForward, P::LeftStickUp, Researched},
        {Chute, base, A::ChuteBack, P::LeftStickDown, Researched},
        {Chute, base, A::ChuteLeft, P::LeftStickLeft, Researched},
        {Chute, base, A::ChuteRight, P::LeftStickRight, Researched},
        {Chute, base, A::ChuteBrakeLeft, P::L2, Researched},
        {Chute, base, A::ChuteBrakeRight, P::R2, Researched},
        {Chute, base, A::ChuteDeploy, P::Cross, Researched},
        {Chute, base, A::ChuteDetach, P::Triangle, Researched},
        {Chute, base, A::Holster, P::L1, Researched},
        {Chute, base, A::RadioMenu, P::Left, Researched},

        // Minigames: the sticks, as the owner saw it in hotwiring. The mouse moves the right one.
        {Context::Minigame, base, A::MinigameUp, P::LeftStickUp, Researched},
        {Context::Minigame, base, A::MinigameDown, P::LeftStickDown, Researched},
        {Context::Minigame, base, A::MinigameLeft, P::LeftStickLeft, Researched},
        {Context::Minigame, base, A::MinigameRight, P::LeftStickRight, Researched},
        {Context::Minigame, base, A::MinigameConfirm, P::Cross, Assumed},
        {Context::Minigame, base, A::MinigameExit, P::Circle, Assumed},
        {Context::Minigame, base, A::Pause, P::Options, Assumed},

        // The console's usual buttons, so that whoever pauses can also go back.
        {Menu, base, A::Select, P::Cross, Assumed},
        {Menu, base, A::BackMenu, P::Circle, Assumed},
        {Menu, base, A::NavUp, P::Up, Assumed},
        {Menu, base, A::NavDown, P::Down, Assumed},
        {Menu, base, A::NavLeft, P::Left, Assumed},
        {Menu, base, A::NavRight, P::Right, Assumed},
        {Menu, base, A::TabLeft, P::L1, OwnerReported},
        {Menu, base, A::TabRight, P::R1, OwnerReported},
        {Menu, base, A::MenuOption, P::Square, OwnerReported},  // Photo Studio in the pause menu
        {Menu, base, A::MenuExtra, P::Triangle, Assumed},
        {Menu, base, A::SubTabLeft, P::L2, Assumed},
        {Menu, base, A::SubTabRight, P::R2, Assumed},
        // The pause menu opens on the map, so these are right before the map is recognised.
        {Menu, base, A::MapRecentre, P::L3, Researched},
        {Menu, base, A::MapFlatView, P::R3, Researched},
        {Context::Map, base, A::BackMenu, P::Circle, Researched},
        {Context::Map, base, A::Map, P::Circle, Researched},  // closes it
        {Context::Map, base, A::Select, P::Cross, Researched},
        {Context::Map, base, A::SetWaypoint, P::Cross, Researched},
        {Context::Map, base, A::MapMarker, P::Square, Researched},
        {Context::Map, base, A::MapRecentre, P::L3, Researched},
        {Context::Map, base, A::MapFlatView, P::R3, Researched},
        {Context::Map, base, A::ZoomIn, P::R2, Researched},
        {Context::Map, base, A::ZoomOut, P::L2, Researched},
        {Context::Map, base, A::TabLeft, P::L1, Researched},
        {Context::Map, base, A::TabRight, P::R1, Researched},
        {Context::Map, base, A::PanUp, P::LeftStickUp, Researched},
        {Context::Map, base, A::PanDown, P::LeftStickDown, Researched},
        {Context::Map, base, A::PanLeft, P::LeftStickLeft, Researched},
        {Context::Map, base, A::PanRight, P::LeftStickRight, Researched},
        {Context::Map, base, A::NavUp, P::Up, Assumed},
        {Context::Map, base, A::NavDown, P::Down, Assumed},
        {Context::Map, base, A::NavLeft, P::Left, Assumed},
        {Context::Map, base, A::NavRight, P::Right, Assumed},
        {Context::Phone, base, A::BackMenu, P::Circle, Assumed},
        {Context::Phone, base, A::Select, P::Cross, Assumed},
        {Context::Phone, base, A::NavUp, P::Up, Assumed},
        {Context::Phone, base, A::NavDown, P::Down, Assumed},
        {Context::Phone, base, A::NavLeft, P::Left, Assumed},
        {Context::Phone, base, A::NavRight, P::Right, Assumed},
    };
    // What is the same in all of them. Before the arrow keys and the wheel, which follow by themselves.
    const auto add = [&](Context c, std::optional<Layer> layer, A action, PadOutputs button, Evidence evidence) {
        if (action_available(action, layer ? Scope{*layer} : Scope{c})) rows.push_back({c, layer, action, button, evidence});
    };
    for (const auto row : std::vector<CandidateButton>(rows)) {
        if (row.context != Car) continue;
        add(Bike, row.layer, row.action, row.buttons, row.action == A::VehicleMelee ? row.evidence : Assumed);  // the game's page and the owner speak of cars
        if (row.layer) for (const auto c : {Plane, Chute}) add(c, row.layer, row.action, row.buttons, Assumed);
    }
    for (const auto c : {Cycle, Plane, Chute}) {
        for (const auto& [action, button] : {std::pair{A::Inventory, P::L1}, {A::DrawWeapon, P::L1}, {A::Fire, P::R1}, {A::LookBehind, P::R3}, {A::Phone, P::Up}, {A::Map, P::Touchpad}, {A::Pause, P::Options}})
            add(c, base, action, button, Researched);
        add(c, base, A::ClosePhone, P::Circle, Assumed);
    }
    // One page in the game for all that flies.
    for (const auto row : std::vector<CandidateButton>(rows)) if (row.context == Plane) rows.push_back({Context::Helicopter, row.layer, row.action, row.buttons, row.evidence});
    // The arrow keys. Everywhere they are the directional pad itself; in the weapon wheel they
    // are named for what they seem to do there.
    constexpr std::array<std::array<A, 2>, 4> arrows{{{A::PadUp, A::WheelVariantUp}, {A::PadDown, A::WheelVariantDown},
                                                      {A::PadLeft, A::WheelTrayLeft}, {A::PadRight, A::WheelTrayRight}}};
    for (std::size_t c = 0; c < context_count; ++c)
        for (std::size_t i = 0; i < arrows.size(); ++i) {
            const auto context = static_cast<Context>(c);
            const auto button = static_cast<P>(index(P::Up) + i);  // up, down, left, right follow each other
            if (action_available(arrows[i][0], context)) rows.push_back({context, base, arrows[i][0], button, Assumed});
            if (layer_contexts(Layer::WeaponWheel) & in(context)) rows.push_back({context, Layer::WeaponWheel, arrows[i][1], button, Assumed});
        }
    // Missed by the owner in the first tests in the game. What Q does there is not described yet.
    // Only where the wheel itself has a button: without it they would mean something else.
    for (const auto context : {G, Car, Bike, Cycle, Plane, Context::Helicopter, Chute}) {
        const auto seen = context == G || context == Car ? OwnerReported : Assumed;
        rows.push_back({context, Layer::WeaponWheel, A::WheelDrop, P::Circle, seen});
        rows.push_back({context, Layer::WeaponWheel, A::WheelNextView, P::R1, seen});
        rows.push_back({context, Layer::WeaponWheel, A::WheelPills, P::Square, seen});  // the two healing items
        rows.push_back({context, Layer::WeaponWheel, A::WheelAdrenaline, P::Triangle, seen});
        rows.push_back({context, Layer::WeaponWheel, A::WheelEquip, P::Cross, context == G ? Researched : seen});  // in a car: the helmet
    }
    // Not in a car: L2 and R2 are its pedals, and an open wheel would take them away.
    rows.push_back({G, Layer::WeaponWheel, A::WheelPreviousItem, P::L2, Researched});
    rows.push_back({G, Layer::WeaponWheel, A::WheelNextItem, P::R2, Researched});
    return rows;
    }();
    return all;
}

PadLayout candidate_layout() {
    PadLayout out;
    out.camera = PadLayout::Camera{};
    out.map_follows_mouse = true;
    out.menu_stick = PadLayout::Stick::Right;
    out.shortest_press = std::chrono::milliseconds(34);
    for (const auto& b : candidate_buttons())
        (b.layer ? out.at(b.context, *b.layer, b.action) : out.at(b.context, b.action)) = b.buttons;
    // The buttons themselves need no evidence: what they do is up to the player.
    using enum PadOutput;
    constexpr std::array<PadOutput, 12> buttons{Cross, Circle, Square, Triangle, L1, R1, L2, R2, L3, R3, Touchpad, Options};
    const auto raw = [&](auto&& at) {
        for (std::size_t i = 0; i < buttons.size(); ++i)
            for (const auto first : {Action::TapCross, Action::HoldCross}) at(static_cast<Action>(index(first) + i)) = buttons[i];
        at(Action::HoldUp) = Up, at(Action::HoldDown) = Down, at(Action::HoldLeft) = Left, at(Action::HoldRight) = Right;
        for (std::size_t i = 0; i < 8; ++i) at(static_cast<Action>(index(Action::LeftStickUp) + i)) = static_cast<PadOutput>(index(LeftStickUp) + i);
    };
    for (std::size_t c = 0; c < context_count; ++c) {
        const auto context = static_cast<Context>(c);
        if (action_available(Action::TapCross, context)) raw([&](Action a) -> PadOutputs& { return out.at(context, a); });
        for (const auto layer : {Layer::WeaponWheel, Layer::Radio}) {
            if (!out.layers.contains({context, layer}) || out.at(context, *layer_opener(layer)).empty()) continue;
            raw([&](Action a) -> PadOutputs& { return out.at(context, layer, a); });
        }
    }
    return out;
}

std::string_view pad_output_id(PadOutput output) {
    constexpr std::array<std::string_view, pad_output_count> names{
        "Cross", "Circle", "Square", "Triangle", "L1", "R1", "L2", "R2", "L3", "R3", "Up", "Down", "Left", "Right", "Options",
        "Create", "Touchpad", "LeftStickUp", "LeftStickDown", "LeftStickLeft", "LeftStickRight",
        "RightStickUp", "RightStickDown", "RightStickLeft", "RightStickRight"};
    return index(output) < names.size() ? names[index(output)] : "";
}
std::string pad_outputs_text(const PadOutputs& outputs) {
    std::string out;
    for (std::size_t o = 0; o < pad_output_count; ++o)
        if (outputs.set[o]) out += (out.empty() ? "" : "+") + std::string(pad_output_id(static_cast<PadOutput>(o)));
    return out;
}
}  // namespace kbm
