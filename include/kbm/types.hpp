// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Vocabulary shared by every part of the core: keys, actions, contexts, units.
#include <array>
#include <bitset>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace kbm {

// Time since an arbitrary, monotonic epoch chosen by the caller. The core never
// reads a clock, so live input and replays behave identically.
using Time = std::chrono::microseconds;

// X(enumerator, config name, glyph id)
// The glyph id is the file stem the UI should use, e.g. "shift" -> shift.svg.
#define KBM_KEYS(X) \
    X(A,"A","a") X(B,"B","b") X(C,"C","c") X(D,"D","d") X(E,"E","e") X(F,"F","f") \
    X(G,"G","g") X(H,"H","h") X(I,"I","i") X(J,"J","j") X(K,"K","k") X(L,"L","l") \
    X(M,"M","m") X(N,"N","n") X(O,"O","o") X(P,"P","p") X(Q,"Q","q") X(R,"R","r") \
    X(S,"S","s") X(T,"T","t") X(U,"U","u") X(V,"V","v") X(W,"W","w") X(X_,"X","x") \
    X(Y,"Y","y") X(Z,"Z","z") \
    X(Num0,"0","0") X(Num1,"1","1") X(Num2,"2","2") X(Num3,"3","3") X(Num4,"4","4") \
    X(Num5,"5","5") X(Num6,"6","6") X(Num7,"7","7") X(Num8,"8","8") X(Num9,"9","9") \
    X(F1,"F1","f1") X(F2,"F2","f2") X(F3,"F3","f3") X(F4,"F4","f4") X(F5,"F5","f5") \
    X(F6,"F6","f6") X(F7,"F7","f7") X(F8,"F8","f8") X(F9,"F9","f9") X(F10,"F10","f10") \
    X(F11,"F11","f11") X(F12,"F12","f12") \
    X(Up,"Up","up") X(Down,"Down","down") X(Left,"Left","left") X(Right,"Right","right") \
    X(LShift,"LShift","shift") X(RShift,"RShift","shift") \
    X(LCtrl,"LCtrl","ctrl") X(RCtrl,"RCtrl","ctrl") \
    X(LAlt,"LAlt","alt") X(RAlt,"RAlt","alt") \
    X(Space,"Space","space") X(Enter,"Enter","enter") X(Tab,"Tab","tab") \
    X(Escape,"Esc","esc") X(Backspace,"Backspace","backspace") X(CapsLock,"CapsLock","capslock") \
    X(Insert,"Insert","insert") X(Delete,"Delete","delete") X(Home,"Home","home") \
    X(End,"End","end") X(PageUp,"PageUp","pageup") X(PageDown,"PageDown","pagedown") \
    X(Minus,"Minus","minus") X(Equals,"Equals","equals") X(Grave,"Grave","grave") \
    X(LeftBracket,"LeftBracket","leftbracket") X(RightBracket,"RightBracket","rightbracket") \
    X(Backslash,"Backslash","backslash") X(Semicolon,"Semicolon","semicolon") \
    X(Apostrophe,"Apostrophe","apostrophe") X(Comma,"Comma","comma") \
    X(Period,"Period","period") X(Slash,"Slash","slash") \
    X(Kp0,"Kp0","kp0") X(Kp1,"Kp1","kp1") X(Kp2,"Kp2","kp2") X(Kp3,"Kp3","kp3") \
    X(Kp4,"Kp4","kp4") X(Kp5,"Kp5","kp5") X(Kp6,"Kp6","kp6") X(Kp7,"Kp7","kp7") \
    X(Kp8,"Kp8","kp8") X(Kp9,"Kp9","kp9") X(KpPlus,"KpPlus","kpplus") \
    X(KpMinus,"KpMinus","kpminus") X(KpMultiply,"KpMultiply","kpmultiply") \
    X(KpDivide,"KpDivide","kpdivide") X(KpPeriod,"KpPeriod","kpperiod") \
    X(KpEnter,"KpEnter","kpenter") \
    X(MouseLeft,"LMB","lmb") X(MouseRight,"RMB","rmb") X(MouseMiddle,"MMB","mmb") \
    X(Mouse4,"Mouse4","mouse4") X(Mouse5,"Mouse5","mouse5") \
    X(WheelUp,"WheelUp","wheelup") X(WheelDown,"WheelDown","wheeldown")

enum class Key : std::uint8_t {
#define X(id, name, glyph) id,
    KBM_KEYS(X)
#undef X
    Count
};

// Vehicle is the car profile; it keeps its original name and id so existing
// configurations, recordings and UI code stay valid.
enum class Context : std::uint8_t {
    Gameplay, Vehicle, Menu, Map, Minigame, Motorcycle, Boat, Helicopter, Plane, Bicycle, Passenger, Parachute, Phone, Count
};
// A layer lies in front of a context and gives some keys another job, while everything else
// goes on. Later ones lie further in front.
enum class Layer : std::uint8_t { NoGun, Aim, Talk, Radio, RadioCategories, WeaponWheel, Count };
enum class Device : std::uint8_t { KeyboardMouse, Controller };

template <class E> constexpr std::size_t index(E e) { return static_cast<std::size_t>(e); }
inline constexpr std::size_t context_count = index(Context::Count);
inline constexpr std::size_t layer_count = index(Layer::Count);
inline constexpr std::size_t scope_count = context_count + layer_count;

// Where a binding applies: a context or a layer.
struct Scope {
    std::uint8_t value = 0;
    constexpr Scope() = default;
    constexpr Scope(Context c) : value(static_cast<std::uint8_t>(c)) {}
    constexpr Scope(Layer l) : value(static_cast<std::uint8_t>(context_count + kbm::index(l))) {}
    static constexpr Scope at(std::size_t i) { Scope s; s.value = static_cast<std::uint8_t>(i); return s; }
    [[nodiscard]] constexpr bool is_layer() const { return value >= context_count; }
    [[nodiscard]] constexpr Layer layer() const { return static_cast<Layer>(value - context_count); }
    [[nodiscard]] constexpr Context context() const { return static_cast<Context>(value); }
    constexpr bool operator==(const Scope&) const = default;
};
constexpr std::size_t index(Scope s) { return s.value; }

using ScopeMask = std::uint32_t;
static_assert(scope_count <= 32);
constexpr ScopeMask in(Scope s) { return ScopeMask{1} << index(s); }
namespace ctx {
inline constexpr ScopeMask G = in(Context::Gameplay), M = in(Context::Menu), P = in(Context::Map), N = in(Context::Minigame),
                           Car = in(Context::Vehicle), Bike = in(Context::Motorcycle), Boat = in(Context::Boat),
                           Heli = in(Context::Helicopter), Plane = in(Context::Plane), Cycle = in(Context::Bicycle),
                           Pass = in(Context::Passenger), Chute = in(Context::Parachute), Ph = in(Context::Phone);
inline constexpr ScopeMask Motor = Car | Bike | Boat, Drive = Motor | Cycle, Air = Heli | Plane, V = Drive | Air | Pass, W = G | V,
                           Draw = Drive | Air | Pass;  // where a weapon is drawn and holstered, and aims by itself while out
inline constexpr ScopeMask LGun = in(Layer::NoGun), LAim = in(Layer::Aim), LTalk = in(Layer::Talk), LRadio = in(Layer::Radio),
                           LCat = in(Layer::RadioCategories), LWheel = in(Layer::WeaponWheel),
                           Layers = LGun | LAim | LTalk | LRadio | LCat | LWheel;
// Where a key can be put on a button of the controller itself, whatever that does there.
inline constexpr ScopeMask Raw = G | Drive | Air | LWheel | LRadio;
}

// X(enumerator, stable id, label, contexts and layers, resumes)
// "resumes": a key already held when the context changes starts driving the
// action at once (walking, accelerating). Everything else needs a fresh press,
// so a click that closed a menu can never fire a weapon.
#define KBM_ACTIONS(X) \
    X(MoveForward,"move_forward","Move forward",ctx::G|ctx::Ph,true) \
    X(MoveLeft,"move_left","Move left",ctx::G|ctx::Ph,true) \
    X(MoveBack,"move_back","Move back",ctx::G|ctx::Ph,true) \
    X(MoveRight,"move_right","Move right",ctx::G|ctx::Ph,true) \
    X(Sprint,"sprint","Sprint",ctx::G|ctx::Cycle,true) \
    X(Precise,"precise","Move slowly",ctx::G|ctx::Drive|ctx::N,true) \
    X(Crouch,"crouch","Crouch / dive",ctx::G,false) \
    X(Jump,"jump","Jump",ctx::G,false) \
    X(Interact,"interact","Interact",ctx::G,false) \
    X(PickUp,"pick_up","Pick up item",ctx::G,false) \
    X(Reload,"reload","Reload",ctx::G,false) \
    X(TakeCover,"take_cover","Take cover",ctx::G,false) \
    X(Melee,"melee","Melee",ctx::G,false) \
    X(Inventory,"inventory","Weapon wheel",ctx::W|ctx::Chute,false) \
    X(EnterVehicle,"enter_vehicle","Enter vehicle",ctx::G,false) \
    X(Fire,"fire","Fire",ctx::W|ctx::Chute,false) \
    X(Aim,"aim","Aim",ctx::W,false) \
    X(DrawWeapon,"draw_weapon","Draw / holster weapon",ctx::Draw,false) \
    X(NextWeapon,"next_weapon","Next weapon",ctx::W,false) \
    X(PreviousWeapon,"previous_weapon","Previous weapon",ctx::W,false) \
    X(WeaponUnarmed,"weapon_unarmed","Unarmed",ctx::G,false) \
    X(WeaponMelee,"weapon_melee","Melee weapon",ctx::G,false) \
    X(WeaponSidearm,"weapon_sidearm","Sidearm",ctx::G,false) \
    X(WeaponGadget,"weapon_gadget","Gadget",ctx::G,false) \
    X(WeaponLong,"weapon_long","Long gun",ctx::G,false) \
    X(WeaponOther,"weapon_other","Other or thrown weapon",ctx::G,false) \
    X(Holster,"holster","Holster weapon",ctx::G|ctx::Chute,false) \
    X(DropWeapon,"drop_weapon","Drop weapon",ctx::G,false) \
    X(QuickThrow,"quick_throw","Quick throw",ctx::G,false) \
    X(Detonate,"detonate","Detonate",ctx::G,false) \
    X(QuickUse,"quick_use","Quick use item",ctx::G,false) \
    X(FocusMode,"focus_mode","Focus mode",ctx::G|ctx::Motor,false) \
    X(Ping,"ping","Ping",ctx::G,false) \
    X(Radar,"radar","Radar / nearby places",ctx::W,false) \
    X(Rest,"rest","Rest",ctx::G,false) \
    X(ReplyPositive,"reply_positive","Greet / reply yes",ctx::G|ctx::Pass|ctx::LTalk,false) \
    X(ReplyNegative,"reply_negative","Taunt / reply no",ctx::G|ctx::LTalk,false) \
    X(Punch,"punch","Punch / swing",ctx::LGun,false) \
    X(Grab,"grab","Grab",ctx::LGun,false) \
    X(AimDownSight,"aim_down_sight","Aim down the sight",ctx::LAim,false) \
    X(SwitchShoulder,"switch_shoulder","Switch shoulder",ctx::LAim,false) \
    X(ChangeCamera,"change_camera","Change camera",ctx::W|ctx::Chute,false) \
    X(LookBehind,"look_behind","Look behind",ctx::W|ctx::Chute,false) \
    X(Phone,"phone","Phone",ctx::W|ctx::Chute|ctx::Ph,false) \
    X(ClosePhone,"close_phone","Close the phone",ctx::Drive|ctx::Air,false) \
    X(Consume,"consume","Eat, drink or use",ctx::Car|ctx::Bike,false) \
    X(AnswerPhone,"answer_phone","Answer phone / first option",ctx::W,false) \
    X(Map,"map","Map",ctx::W|ctx::Chute|ctx::P,false) \
    X(Pause,"pause","Pause",ctx::W|ctx::N|ctx::Chute,false) \
    X(Accelerate,"accelerate","Accelerate",ctx::Drive,false) \
    X(Brake,"brake","Brake / reverse",ctx::Drive,false) \
    X(SteerLeft,"steer_left","Steer left",ctx::Drive,true) \
    X(SteerRight,"steer_right","Steer right",ctx::Drive,true) \
    X(Handbrake,"handbrake","Handbrake",ctx::Car|ctx::Bike,false) \
    X(SharpTurn,"sharp_turn","Sharp turn",ctx::Boat,false) \
    X(RearBrake,"rear_brake","Rear brake",ctx::Cycle,false) \
    X(BicycleHop,"bicycle_hop","Hop",ctx::Cycle,false) \
    X(BicycleBell,"bicycle_bell","Bell",ctx::Cycle,false) \
    X(ExitVehicle,"exit_vehicle","Exit vehicle",ctx::V,false) \
    X(Horn,"horn","Horn",ctx::Motor,false) \
    X(Headlights,"headlights","Headlights",ctx::Motor,false) \
    X(Talk,"talk","Talk to someone",ctx::Motor|ctx::Pass,false) \
    X(Duck,"duck","Duck",ctx::Car,false) \
    X(Boost,"boost","Boost",ctx::Car,false) \
    X(VehicleMelee,"vehicle_melee","Hit from vehicle / reload",ctx::Car|ctx::Bike|ctx::Cycle,false) \
    X(IndicatorLeft,"indicator_left","Left indicator",ctx::Car|ctx::Bike,false) \
    X(IndicatorRight,"indicator_right","Right indicator",ctx::Car|ctx::Bike,false) \
    X(ArmUp,"arm_up","Raise the vehicle's arm",ctx::Car,true) \
    X(ArmDown,"arm_down","Lower the vehicle's arm",ctx::Car,true) \
    X(StrafeLeft,"strafe_left","Strafe left",ctx::Boat,true) \
    X(StrafeRight,"strafe_right","Strafe right",ctx::Boat,true) \
    X(ChangeSeat,"change_seat","Change seat",ctx::Pass,false) \
    X(EmergencyStop,"emergency_stop","Emergency stop",ctx::Pass,false) \
    X(RadioMenu,"radio_menu","Radio menu",ctx::G|ctx::Motor|ctx::Air|ctx::Pass|ctx::Chute,false) \
    X(NextRadio,"next_radio","Next radio station",ctx::Motor|ctx::Air|ctx::Pass|ctx::LRadio,false) \
    X(PreviousRadio,"previous_radio","Previous radio station",ctx::Motor|ctx::Air|ctx::Pass|ctx::LRadio,false) \
    X(RadioPower,"radio_power","Radio on / off",ctx::LRadio,false) \
    X(RadioEpisodes,"radio_episodes","Show episodes",ctx::LRadio,false) \
    X(RadioCategory,"radio_category","Radio categories",ctx::LRadio,false) \
    X(CategoryUp,"category_up","Previous category",ctx::LCat,false) \
    X(CategoryDown,"category_down","Next category",ctx::LCat,false) \
    X(Pressure,"pressure","Trigger pressure",ctx::Motor|ctx::N,false) \
    X(LeanForward,"lean_forward","Lean forward",ctx::Bike|ctx::Cycle,true) \
    X(LeanBack,"lean_back","Lean back",ctx::Bike|ctx::Cycle,true) \
    X(ThrottleUp,"throttle_up","Throttle up",ctx::Air,false) \
    X(ThrottleDown,"throttle_down","Throttle down",ctx::Air,false) \
    X(YawLeft,"yaw_left","Yaw left",ctx::Air,true) \
    X(YawRight,"yaw_right","Yaw right",ctx::Air,true) \
    X(RollLeft,"roll_left","Roll left",ctx::Air,true) \
    X(RollRight,"roll_right","Roll right",ctx::Air,true) \
    X(PitchUp,"pitch_up","Pitch up",ctx::Air,true) \
    X(PitchDown,"pitch_down","Pitch down",ctx::Air,true) \
    X(TargetLeft,"target_left","Target to the left",ctx::Air,false) \
    X(TargetRight,"target_right","Target to the right",ctx::Air,false) \
    X(FlightMode,"flight_mode","Vertical flight mode",ctx::Air,false) \
    X(LandingGear,"landing_gear","Landing gear",ctx::Air,false) \
    X(ChuteForward,"chute_forward","Dive",ctx::Chute,true) \
    X(ChuteBack,"chute_back","Pull back",ctx::Chute,true) \
    X(ChuteLeft,"chute_left","Turn left",ctx::Chute,true) \
    X(ChuteRight,"chute_right","Turn right",ctx::Chute,true) \
    X(ChuteDeploy,"chute_deploy","Open parachute / smoke",ctx::Chute,false) \
    X(ChuteDetach,"chute_detach","Detach parachute",ctx::Chute,false) \
    X(ChuteBrakeLeft,"chute_brake_left","Left brake",ctx::Chute,true) \
    X(ChuteBrakeRight,"chute_brake_right","Right brake",ctx::Chute,true) \
    X(WheelNextItem,"wheel_next_item","Next item in slot",ctx::LWheel,false) \
    X(WheelPreviousItem,"wheel_previous_item","Previous item in slot",ctx::LWheel,false) \
    X(WheelEquip,"wheel_equip","Equip / hold to customise",ctx::LWheel,false) \
    X(WheelPills,"wheel_pills","Pills / suppressor",ctx::LWheel,false) \
    X(WheelAdrenaline,"wheel_adrenaline","Adrenaline",ctx::LWheel,false) \
    X(WheelNextView,"wheel_next_view","Weapons / items",ctx::LWheel,false) \
    X(WheelDrop,"wheel_drop","Drop item",ctx::LWheel,false) \
    X(WheelStats,"wheel_stats","Show statistics",ctx::LWheel,false) \
    X(WheelPlayPause,"wheel_play_pause","Play / pause audio",ctx::LWheel,false) \
    X(WheelTrayLeft,"wheel_tray_left","Previous tray",ctx::LWheel,false) \
    X(WheelTrayRight,"wheel_tray_right","Next tray",ctx::LWheel,false) \
    X(WheelVariantUp,"wheel_variant_up","Previous variant",ctx::LWheel,false) \
    X(WheelVariantDown,"wheel_variant_down","Next variant",ctx::LWheel,false) \
    X(Select,"select","Select",ctx::M|ctx::P|ctx::Ph,false) \
    X(BackMenu,"back","Back",ctx::M|ctx::P|ctx::Ph,false) \
    X(NavUp,"nav_up","Up",ctx::M|ctx::P|ctx::Ph,false) \
    X(NavLeft,"nav_left","Left",ctx::M|ctx::P|ctx::Ph,false) \
    X(NavDown,"nav_down","Down",ctx::M|ctx::P|ctx::Ph,false) \
    X(NavRight,"nav_right","Right",ctx::M|ctx::P|ctx::Ph,false) \
    X(TabLeft,"tab_left","Previous tab",ctx::M|ctx::P,false) \
    X(TabRight,"tab_right","Next tab",ctx::M|ctx::P,false) \
    X(SubTabLeft,"sub_tab_left","Previous sub-tab",ctx::M,false) \
    X(SubTabRight,"sub_tab_right","Next sub-tab",ctx::M,false) \
    X(MenuOption,"menu_option","Option",ctx::M,false) \
    X(MenuExtra,"menu_extra","Extra option",ctx::M|ctx::P,false) \
    X(MenuDelete,"menu_delete","Delete",ctx::M,false) \
    X(ScrollUp,"scroll_up","Scroll up",ctx::M|ctx::Ph,false) \
    X(ScrollDown,"scroll_down","Scroll down",ctx::M|ctx::Ph,false) \
    X(PanUp,"pan_up","Move map up",ctx::P,true) \
    X(PanLeft,"pan_left","Move map left",ctx::P,true) \
    X(PanDown,"pan_down","Move map down",ctx::P,true) \
    X(PanRight,"pan_right","Move map right",ctx::P,true) \
    X(ZoomIn,"zoom_in","Zoom in",ctx::P|ctx::LAim,false) \
    X(ZoomOut,"zoom_out","Zoom out",ctx::P|ctx::LAim,false) \
    X(SetWaypoint,"set_waypoint","Set waypoint",ctx::P,false) \
    X(DragMap,"drag_map","Drag the map",ctx::P,false) \
    X(MapMarker,"map_marker","Add marker",ctx::P,false) \
    X(MapRecentre,"map_recentre","Centre on player",ctx::M|ctx::P,false) \
    X(MapFlatView,"map_flat_view","Flat view",ctx::M|ctx::P,false) \
    X(MinigameUp,"minigame_up","Up",ctx::N,false) \
    X(MinigameLeft,"minigame_left","Left",ctx::N,false) \
    X(MinigameDown,"minigame_down","Down",ctx::N,false) \
    X(MinigameRight,"minigame_right","Right",ctx::N,false) \
    X(MinigamePrimary,"minigame_primary","Primary action",ctx::N,false) \
    X(MinigameSecondary,"minigame_secondary","Secondary action",ctx::N,false) \
    X(MinigameConfirm,"minigame_confirm","Confirm",ctx::N,false) \
    X(MinigameOption,"minigame_option","Option",ctx::N,false) \
    X(MinigameExtra,"minigame_extra","Extra action",ctx::N,false) \
    X(MinigamePrevious,"minigame_previous","Previous",ctx::N,false) \
    X(MinigameNext,"minigame_next","Next",ctx::N,false) \
    X(MinigamePressLeft,"minigame_press_left","Press left stick",ctx::N,false) \
    X(MinigamePressRight,"minigame_press_right","Press right stick",ctx::N,false) \
    X(MinigameReel,"minigame_reel","Wheel towards you",ctx::N,false) \
    X(MinigameUnreel,"minigame_unreel","Wheel away from you",ctx::N,false) \
    X(MinigameAbort,"minigame_abort","Give up",ctx::N,false) \
    X(MinigameExit,"minigame_exit","Leave",ctx::N,false) \
    X(MinigameRecentre,"minigame_recentre","Centre the stick",ctx::N,false) \
    X(PadUp,"pad_up","Directional pad up",ctx::W|ctx::Chute,false) \
    X(PadDown,"pad_down","Directional pad down",ctx::W|ctx::Chute,false) \
    X(PadLeft,"pad_left","Directional pad left",ctx::W|ctx::Chute,false) \
    X(PadRight,"pad_right","Directional pad right",ctx::W|ctx::Chute,false) \
    X(TapCross,"tap_cross","Tap Cross",ctx::Raw,false) \
    X(TapCircle,"tap_circle","Tap Circle",ctx::Raw,false) \
    X(TapSquare,"tap_square","Tap Square",ctx::Raw,false) \
    X(TapTriangle,"tap_triangle","Tap Triangle",ctx::Raw,false) \
    X(TapL1,"tap_l1","Tap L1",ctx::Raw,false) \
    X(TapR1,"tap_r1","Tap R1",ctx::Raw,false) \
    X(TapL2,"tap_l2","Tap L2",ctx::Raw,false) \
    X(TapR2,"tap_r2","Tap R2",ctx::Raw,false) \
    X(TapL3,"tap_l3","Tap L3",ctx::Raw,false) \
    X(TapR3,"tap_r3","Tap R3",ctx::Raw,false) \
    X(TapTouchpad,"tap_touchpad","Tap touchpad",ctx::Raw,false) \
    X(TapOptions,"tap_options","Tap Options",ctx::Raw,false) \
    X(HoldCross,"hold_cross","Hold Cross",ctx::Raw,false) \
    X(HoldCircle,"hold_circle","Hold Circle",ctx::Raw,false) \
    X(HoldSquare,"hold_square","Hold Square",ctx::Raw,false) \
    X(HoldTriangle,"hold_triangle","Hold Triangle",ctx::Raw,false) \
    X(HoldL1,"hold_l1","Hold L1",ctx::Raw,false) \
    X(HoldR1,"hold_r1","Hold R1",ctx::Raw,false) \
    X(HoldL2,"hold_l2","Hold L2",ctx::Raw,false) \
    X(HoldR2,"hold_r2","Hold R2",ctx::Raw,false) \
    X(HoldL3,"hold_l3","Hold L3",ctx::Raw,false) \
    X(HoldR3,"hold_r3","Hold R3",ctx::Raw,false) \
    X(HoldTouchpad,"hold_touchpad","Hold touchpad",ctx::Raw,false) \
    X(HoldOptions,"hold_options","Hold Options",ctx::Raw,false) \
    X(HoldUp,"hold_up","Hold D-pad up",ctx::Raw,false) \
    X(HoldDown,"hold_down","Hold D-pad down",ctx::Raw,false) \
    X(HoldLeft,"hold_left","Hold D-pad left",ctx::Raw,false) \
    X(HoldRight,"hold_right","Hold D-pad right",ctx::Raw,false) \
    X(LeftStickUp,"left_stick_up","Left stick up",ctx::Raw,false) \
    X(LeftStickDown,"left_stick_down","Left stick down",ctx::Raw,false) \
    X(LeftStickLeft,"left_stick_left","Left stick left",ctx::Raw,false) \
    X(LeftStickRight,"left_stick_right","Left stick right",ctx::Raw,false) \
    X(RightStickUp,"right_stick_up","Right stick up",ctx::Raw,false) \
    X(RightStickDown,"right_stick_down","Right stick down",ctx::Raw,false) \
    X(RightStickLeft,"right_stick_left","Right stick left",ctx::Raw,false) \
    X(RightStickRight,"right_stick_right","Right stick right",ctx::Raw,false) \
    X(Nothing,"nothing","Nothing (blocks the key)",ctx::Layers,false)

enum class Action : std::uint8_t {
#define X(id, name, label, contexts, resumes) id,
    KBM_ACTIONS(X)
#undef X
    Count
};

// A button of the controller itself. A tap stays short however long the key is down; a hold lasts long enough for the game to take
// it for one, however short the key was down.
enum class RawPress : std::uint8_t { No, Tap, Hold };
constexpr RawPress raw_press(Action a) {
    return a >= Action::TapCross && a <= Action::TapOptions ? RawPress::Tap : a >= Action::HoldCross && a <= Action::HoldRight ? RawPress::Hold : RawPress::No;
}
constexpr bool is_raw(Action a) { return a >= Action::TapCross && a <= Action::RightStickRight; }

inline constexpr std::size_t key_count = index(Key::Count);
inline constexpr std::size_t action_count = index(Action::Count);
static_assert(action_count < 256);

// When a bound key makes its action happen. Times are in GestureSettings.
enum class Trigger : std::uint8_t {
    Press,   // while the key is down
    Short,   // a short pulse on release, if that came before the hold time
    Hold,    // from the hold time until release
    Toggle,  // from one press to the next
    Click,   // a short pulse on release, if the mouse hardly moved
    Drag,    // from the moment it moved further until release
    Count
};
inline constexpr std::size_t trigger_count = index(Trigger::Count);

// One way to perform an action, written "LCtrl+E:hold" in text.
struct Binding {
    Key key = Key::Count;
    Trigger trigger = Trigger::Press;
    Key with = Key::Count;  // must already be down; Count: no other key needed
    constexpr Binding() = default;
    constexpr Binding(Key k, Trigger t = Trigger::Press, Key other = Key::Count) : key(k), trigger(t), with(other) {}
    constexpr bool operator==(const Binding&) const = default;
};

using KeySet = std::bitset<key_count>;
using LayerSet = std::bitset<layer_count>;
using ActionSet = std::bitset<action_count>;
using ActionCounts = std::array<std::uint32_t, action_count>;

struct Vec2 {
    double x = 0, y = 0;
    bool operator==(const Vec2&) const = default;
};
// Raw mouse counts as reported by the device: +x right, +y towards the user (down).
struct MouseCounts {
    std::int64_t x = 0, y = 0;
    bool operator==(const MouseCounts&) const = default;
};
// Radians: +yaw turns right, +pitch looks up.
struct Angles {
    double yaw = 0, pitch = 0;
    bool operator==(const Angles&) const = default;
};

std::string_view key_name(Key key);
std::string_view key_glyph(Key key);
std::string_view action_id(Action action);
std::string_view action_label(Action action);
std::string_view context_id(Context context);
std::string_view scope_id(Scope scope);  // contexts and layers share one set of names
std::string_view scope_label(Scope scope);
std::string_view trigger_id(Trigger trigger);
std::string_view trigger_label(Trigger trigger);
std::string binding_text(const Binding& binding);
std::string_view device_id(Device device);

// Exact, case-sensitive lookups. "Shift", "Ctrl" and "Alt" mean the left-hand key.
std::optional<Key> parse_key(std::string_view name);
std::optional<Action> parse_action(std::string_view id);
std::optional<Context> parse_context(std::string_view id);
std::optional<Scope> parse_scope(std::string_view id);
std::optional<Trigger> parse_trigger(std::string_view id);
std::optional<Binding> parse_binding(std::string_view text);

bool action_available(Action action, Scope scope);
bool action_performable(Action action, Context context);  // there, or in a layer that can open there
bool action_resumes(Action action);
// Sprinting on a bicycle is pedalling, so there it does not.
constexpr bool is_vehicle(Context c);
inline bool action_resumes(Action action, Context context) { return action_resumes(action) && !(action == Action::Sprint && is_vehicle(context)); }
constexpr bool is_numpad(Key k) { return k >= Key::Kp0 && k <= Key::KpEnter; }
constexpr bool is_wheel(Key k) { return k == Key::WheelUp || k == Key::WheelDown; }
constexpr bool is_mouse_button(Key k) { return k >= Key::MouseLeft && k <= Key::Mouse5; }
// Pedals and throttles are held for long, but never go on by themselves (action_resumes): W held
// while walking must not drive off.
constexpr bool is_pedal(Action a) {
    return a == Action::Accelerate || a == Action::Brake || a == Action::RearBrake || a == Action::ThrottleUp || a == Action::ThrottleDown;
}
// Actions whose trigger follows the pressure meter. Never firing: a weapon needs all of it.
constexpr bool follows_pressure(Action a) {
    return a == Action::Accelerate || a == Action::MinigamePrimary || a == Action::MinigameSecondary;
}
// What an opening weapon wheel ends: nobody shoots with the wheel open, and its key picks
// things up when tapped.
constexpr bool ended_by_wheel(Action a) {
    return a == Action::Fire || a == Action::Aim || a == Action::Punch || a == Action::Grab || a == Action::PickUp;
}
constexpr bool has_cursor(Context c) { return c == Context::Menu || c == Context::Map; }
constexpr bool is_vehicle(Context c) { return (in(c) & ctx::V) != 0; }
constexpr bool has_aim(Context c) { return c == Context::Gameplay || c == Context::Parachute || is_vehicle(c); }

// Where a layer can open, and the action that opens it. Some open by a fact from the game instead.
constexpr ScopeMask layer_contexts(Layer l) {
    switch (l) {
        case Layer::NoGun: case Layer::Aim: return ctx::G;
        case Layer::Talk: return ctx::Motor | ctx::Pass;
        case Layer::Radio: case Layer::RadioCategories: return ctx::G | ctx::Motor | ctx::Air | ctx::Pass | ctx::Chute;
        case Layer::WeaponWheel: return ctx::W | ctx::Chute;
        case Layer::Count: break;
    }
    return 0;
}
constexpr std::optional<Action> layer_opener(Layer l) {
    switch (l) {
        case Layer::Aim: return Action::Aim;
        case Layer::Talk: return Action::Talk;
        case Layer::Radio: return Action::RadioMenu;
        case Layer::RadioCategories: return Action::RadioCategory;
        case Layer::WeaponWheel: return Action::Inventory;
        case Layer::NoGun: case Layer::Count: break;
    }
    return {};
}

}  // namespace kbm
