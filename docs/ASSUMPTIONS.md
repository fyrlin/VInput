# What we assume about GTA VI

Nothing here has been seen on a PS5 with `01.002.001` or `01.003.001`. Our evidence is [TrueKeys v0.6.2](TRUEKEYS-AUDIT.md), which runs on another build and **addresses the game's own actions**. A virtual controller can only press buttons. So "TrueKeys has it" shows that the game knows an action, not that a controller button exists for it.

What protects us meanwhile: there is no default `PadLayout`. An action without a confirmed button sends nothing, and its prompt keeps the controller icon.

## Next and previous weapon: unverified for the PS5 control scheme

`next_weapon` and `previous_weapon` (mouse wheel, on foot and in every vehicle) stay implemented and bound. Unknown:

- whether any controller button steps through weapons on the PS5, outside the weapon wheel;
- if so, whether it works on foot, in vehicles, or only in some of them;
- whether it includes gadgets, which TrueKeys leaves out, and thrown weapons.

If there is no such button, a virtual controller cannot offer these two. It could only imitate them by opening the weapon wheel and choosing there, which is not built. Then the wheel keys must be left unbound or given another job, and the settings page must say so.

## Other actions that may have no button of their own

| Actions | Why in doubt |
|---|---|
| `weapon_unarmed`, `weapon_melee`, `weapon_sidearm`, `weapon_gadget`, `weapon_long`, `weapon_other` | Direct choice by class is a keyboard idea. Same question as above |
| `landing_gear` | Our own guess. TrueKeys has no such action by name. No default key |
| `pick_up` | On foot, a tap of Tab. Decided by the owner on 2026-12-24 for everything that can be picked up, weapons included. **Awaiting a check in the game**: which button picks up, whether it is the same for every item, and whether it is separate from `interact` (E, unchanged). TrueKeys separates the two by timing on one key |
| `rear_brake` (bicycle) | TrueKeys: "no visible effect seen yet" |
| `radio_power`, `radio_category`, `radio_episodes`, `category_up`, `category_down` | How the PS5 radio menu is laid out is unknown |
| `next_radio`, `previous_radio` | TrueKeys plays a timed sequence through the radio menu. One button may not do it |
| `wheel_*` (13 actions) | The items are from TrueKeys; which button does what inside the wheel is unknown |
| `arm_up`, `arm_down`, `emergency_stop`, `change_seat`, `target_left`, `target_right`, `flight_mode` | Named by TrueKeys only, for special vehicles or situations |
| `map_flat_view`, `map_recentre`, `sub_tab_left`, `sub_tab_right`, `menu_delete` | Same, in menus |
| `chute_*` | TrueKeys shows the keys on its picture only; its settings have no parachute part |

## Actions that probably share a button

From TrueKeys' groups, made for an Xbox controller. A virtual controller cannot separate two actions on one button if both are possible at that moment.

| Button (assumed) | Actions |
|---|---|
| Triangle | `interact`, `enter_vehicle` |
| Circle | `crouch`, `rest` |
| Square | `reload`, `change_camera`, `reply_negative` |
| L1 | `inventory`, `holster`, `pick_up` |
| R1 | `take_cover`, `quick_throw` |
| R3 | `look_behind`, `ping` |
| D-pad right | `talk`, `detonate`, `quick_use` |
| D-pad down | `radar`, `drop_weapon` |
| R2 | `fire`, `grab` (and `wheel_equip`: our guess, not from TrueKeys) |
| L3 and R3 together | `focus_mode` |

## Assumptions in the way it works

| Assumption | Where | If wrong |
|---|---|---|
| Holding a button keeps the weapon wheel open, and the game takes the choice when it closes | `layer_opener`, `PadDriver::layer_presses` | Choices need another order |
| In a vehicle, one button draws and holsters the weapon | `draw_weapon` | Unknown whether the PS5 has one. If aiming draws by itself, `draw_weapon` stays without a button and `aim` alone does it |
| Holding the aim button is right for as long as the weapon is out, and harmless while driving | `Input::update_weapon` | Aim must be pressed only while shooting |
| Whether a gun is in hand can be read in a vehicle | `GameState::facts` | We count taps and can be out of step until the next tap |
| Closing the radio menu keeps the station chosen in it | `radio_menu` | A button must be pressed before closing |
| A boat has a sharp turn on a button of its own | `sharp_turn` | It may be the handbrake's button, or need a stick |
| The game cannot fire while the weapon wheel is open | `ended_by_wheel` | A shot needs the wheel closed first |
| 34 ms are enough for the game to notice a press, or a pause between two | `PadLayout::shortest_press` | Presses must last longer |
| The game answers the stick as measured on 01.002.001 | `StickAimSettings` | Calibrate; the settings cover it: [MOUSE-TO-STICK.md](MOUSE-TO-STICK.md) |
| `/dev/hid` works on 14.40 as on 11.20. Seen without a game | `console::HidPad` | No virtual controller: [PAD-TEST.md](PAD-TEST.md) |
| A menu that was asked for opens within the time the core waits | `fact_delay` | The layer closes too early |
| Aiming, gun in hand, open menus, driver or passenger can be read | `GameState` | Those layers follow the keys only, or stay closed |
| The virtual controller may send partial triggers and any stick direction | `PadState` | No trigger pressure |
| The camera can be turned directly, by angle | `AimSink` | Mouse aim needs a stick, with all its drawbacks |
| A short press of 120 ms and a hold after 220 ms suit the game | `gestures` | Adjustable in the settings |
| Phone steps of 65 ms suit the game | `PhoneNavigation` | A constant in the code has to change |

Minigames have [their own list](MINIGAMES.md#assumptions), and so have [prompts in the game](INGAME-PROMPTS.md#assumptions-to-test).

## How to settle them

Most of the tables need only the owner, a normal controller and the unmodified game: press each button in each situation and write down what happens. That gives the first real `PadLayout`, and answers the weapon question, before any console work.
