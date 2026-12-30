# Design: layers, gestures and analogue output (stages C, D, E)

**Built on 2026-12-23**, after the owner's approval. By Claude, reviewed by Codex (lana). Reference layout: TrueKeys 0.6.2. Simulated and tested on a PC only.

Where the code differs from the plan below:

- Layers use the same sections as contexts, `[bindings.radio]`, not `[layer.radio]`. Blocking a key is the action `nothing`.
- Whether a layer is held or toggled comes from the binding of its opening action, so the player can change it: `radio_menu = Q:toggle`.
- Bindings may need a second key: `LCtrl+E`. In one scope a combination goes before the plain key.
- Bindings travel as text in settings messages, `"E:hold"`, and `rebind` takes the parts separately.
- If the game says "closed" within 500 ms after the player opened the radio or the wheel, that is not believed yet.
- Reaching a prompt's action may take two keys at most in the game; the browser shows longer paths too.

The three stages share one settings format, so they were designed and built together.

## Principles

1. Bindings name **actions**, never controller buttons.
2. A key keeps its meaning from press to release. A layer may end that meaning early, but a new one always needs a fresh press. The one listed exception is RMB in the radio.
3. Unknown is never "no". Without a fact from the game, the layer that depends on it stays off.
4. Everything is decided from event times, not from frames.
5. Whatever interrupts input (focus, controller, key capture, new settings) releases everything and fires nothing.
6. Every action that has a default key in one keyboard layout has a usable one in the other. Landing gear has none in either until it is verified.

## Tab on foot

A tap picks up (`pick_up`), holding opens the weapon wheel (`inventory`). So the wheel opens after `hold_ms` (220 ms) and not at once. A hold never picks anything up, and neither does a tap while the wheel is open. E stays for everything else (`interact`). Whether the game keeps these two apart is unverified.

## Weapons in vehicles

In a car, on a motorcycle, bicycle or boat and as a passenger, one key does it all: a tap of Tab draws or holsters (`draw_weapon`), holding it opens the weapon wheel. **A drawn weapon aims by itself**: the core holds `aim` until it is holstered, so no key has to be held. Aircraft and walking are unchanged.

- If the game says whether a gun is in hand, that decides. After a tap it has half a second to follow; once it has confirmed, its word counts at once.
- If it does not say, every tap changes our own idea, which starts as holstered on entering a vehicle. It also starts again after losing the window, using the controller, or unplugging the device that drew. So it can be wrong: one more tap puts it right.
- The open weapon wheel, and a waiting key capture, pause aiming. It comes back as a new press.
- `aim` has no key of its own while driving, but can be given one. A passenger keeps RMB, which shows a taxi's options.

## C. Layers

A **layer** lies in front of a context and gives some keys another job. The context does not change, so W keeps driving while the radio is open. Using contexts for this would release every held key.

| Layer, front to back | On while | In | Example |
|---|---|---|---|
| Weapon wheel | the wheel key is held | on foot, vehicles | LMB equips |
| Radio categories | RMB is held in the radio layer | radio layer | wheel moves the categories |
| Radio | Q is held in vehicles, Left on foot. A toggle if bound so | on foot, vehicles | wheel changes station |
| Talk | E is held | vehicles, not aircraft | LMB friendly, RMB hostile |
| Aim | aiming | on foot | V aims down the sight, wheel zooms |
| No gun | the game reports no gun in hand | on foot | LMB punches |

**Rules**

- The order is fixed in the code. TrueKeys derives it from the order in which it looks; ours cannot change by accident.
- When a key goes down, the frontmost open layer that uses it gets it. Otherwise the context does. Each layer can also **block** keys, which then do nothing.
- That owner keeps the key until release, with three exceptions, each a column in the layer table:

| Exception | Layer | Behaviour |
|---|---|---|
| Stops actions when it opens | Weapon wheel | Fire and aim are released. The held button does nothing until pressed again |
| Does not open over held keys | Talk | With a mouse button down, E does its own job but opens no layer, until E is pressed again. In a taxi, RMB shows the driver's options and E then skips the ride |
| Takes a held key | Radio | RMB already held when the radio opens starts working on the categories |

  All three follow TrueKeys. For talk the order matters: E first and then a mouse button gives the reply.
- When a layer closes, its actions are released. Its held keys need a fresh press, except for actions that resume by themselves, such as walking.
- A layer's own key must belong to a context or to a layer further back. So there can be no loops.
- The weapon wheel switches the aim layer off while it is open. No key fires, aims or punches meanwhile, and shots not sent yet are dropped when it opens.
- What was pressed in a layer and not sent before it closed is dropped if its button does something else outside. With both on R2, a late "equip" would be a shot.
- Unplugging a device ends the toggles, short presses, phone steps and pressure meter it started. A toggled combination ends with either of its devices.
- If the game reports that its radio or wheel is open or closed, that overrides our own idea of it.
- Whether a layer is held or toggled is part of the layer table. It does not need the gestures of stage D, so Q can open the radio in stage C.
- Toggled layers close on a change of context, focus loss, controller use and new settings.

**In the code:** `enum class Layer`, a constant table (contexts, order, opening action, held or toggled), and `Scope` = a context or a layer. `Config` stores bindings for each scope. `Snapshot` lists the open layers. `GameState` gains `std::optional` facts: gun in hand, radio open, wheel open.

**Prompts:** the key shown is one that works *now*: the action's first key in the frontmost open scope that has it, unless a layer in front takes that key. If the action is only in a closed layer, the prompt gives the **whole path**: an ordered list of keys, each with "tap" or "keep holding". Radio categories, for example, are hold Q, hold RMB, turn the wheel in a car, but hold Left, hold RMB, turn the wheel on foot.

- The path is worked out as if the player pressed it now. Keys that a layer takes or blocks are skipped for another key of the same action.
- It is impossible if a needed layer cannot open, for example "no gun" with a gun in hand, or if the same key would have to do two things at once. Then the controller icon stays.
- It also stays if the path has more than two keys, or the display cannot show it.
- Settings report an action that no path can reach.

**Conflicts:** two actions on one key in the *same* scope. The same key in two scopes is the purpose of layers, not a conflict.

## D. Gestures

A binding becomes a key plus **when** it acts:

| Trigger | The action is on |
|---|---|
| `press` (normal) | while the key is down |
| `short` | for a moment after release, if released before the limit |
| `hold` | from the limit until release |
| `toggle` | from one press to the next |
| `click` | for a moment after release, if the mouse hardly moved |
| `drag` | from the moment it moved further, until release |

`click` and `drag` work only for mouse buttons where there is a pointer.

- Limits: 220 ms for a hold, 120 ms for a short pulse, 30 counts for a drag, all adjustable. These are TrueKeys' values.
- **Exactly** at the limit counts as a hold. A key held for 300 ms counts as a hold even if no frame happened in between. The action then starts at 220 ms and ends at 300 ms, not at the moment we noticed.
- The virtual controller sends such a missed hold as a press of one frame, so that it is not lost. It cannot make up the length: if the game wants a longer hold, the player must hold longer.
- A drag is measured by adding up `abs(dx) + abs(dy)` of each mouse event, above the limit, as in TrueKeys. Moving back to the start does not make it a click. The sum uses raw events, not frames.
- `short` with `hold`, or `click` with `drag`, on one key is not a conflict. `press` with any of them is, and gives a warning.
- The gesture is cancelled, and nothing fires, when the key loses its owner: that layer closed, the context or settings changed, or input was interrupted. A layer opening elsewhere does not cancel it.
- `short` costs a delay until release, `hold` a delay of 220 ms. So defaults use them only where TrueKeys gives one key two jobs. Where the game measures the hold itself, we pass the key through.
- There are two kinds of progress, and they are never mixed. The **ring** shows the game's hold and starts when the action does. The wait of up to 220 ms before it is ours: the key shows as pressed, without a ring. So a 500 ms hold on a `hold` binding takes 720 ms, one more reason to avoid it where the game measures the hold itself.
- An action that has to be **held** by nature, such as walking, gives a warning on `short` or `click`.

Sequences of several timed buttons belong to the controller layout of the game, not to the player's bindings. They wait for tests on the console. TrueKeys has two: stepping through stations without the menu, and a short E, which sends "pick up" for 0-80 ms and then "interact" from 115 to 195 ms.

## E. Analogue output

`PadState` gains `l2` and `r2` from 0 to 1. Sticks already carry partial values. A digital trigger is 0 or 1, so existing layouts do not change.

| Part | Behaviour |
|---|---|
| **Pressure meter** | LAlt: tap to open, or hold. The mouse then sets the level and does not move the camera; 500 counts from empty to full. It scales accelerating and other listed actions. Shown whenever it is below 100% |
| **Reset** | Back to 100% on leaving the vehicle or minigame, and when the controller takes over. Focus loss keeps it |
| **Precise movement** | A factor on a pair of directions, for example 0.35 for the pool cue |
| **Mouse as stick, position** | Movement shifts a point inside the stick's circle and it stays there: lockpicking |
| **Mouse as stick, speed** | Speed sets the deflection, and it returns to neutral after a pause |
| **Wheel as stick** | Each notch turns the stick by an angle, at limited speed: fishing |

- The same movement over the same time gives the same total push at any frame rate. Movement too small for the game's dead zone is saved up and sent as a short push above it once there is enough: 20 counts at the default setting, or 12.5 ms of a full stick. Up to that much can wait for the next movement, so two frame rates may differ by it at any moment, but nothing is lost.
- Mouse movement goes to exactly one place: camera, meter, stick or pointer. What moved before a switch is not delivered after it.
- Which of these a minigame uses is part of its controller layout, next to its buttons.
- The calculations live in `kbm/analog.hpp`, without knowing the game. The candidates to port are in [TRUEKEYS-REUSE.md](TRUEKEYS-REUSE.md).

## Settings, version 2

```ini
version = 2
[keyboard]
layout = compact
[gestures]
hold_ms = 220
[bindings.gameplay]
interact = E:hold
pick_up = E:short
[bindings.radio]
radio_power = LMB
nothing = R
```

- **The file stores what the player set, and only that.** Each action is either *inherited* or *set by the player*. A set action stays set even if it equals the default, now or later, and `none` counts as set. TrueKeys must guess this, using 61 old copies of its defaults.
- Editing an action sets it. A new operation, "reset to default", makes it inherited again.
- Switching the keyboard layout changes only inherited actions. That also removes today's exception, where a player's key that equals the old layout's default follows the switch.
- `read` returns both the player's settings and the resulting complete list. Recordings store the complete list, so they replay the same after defaults change. `kbm_probe --print-config FILE` prints it.
- The cost: an update can change a key the player never touched. The release notes must say so.
- Version 1 files are read as they are, with every binding as `press`. The first save keeps the old file as `kbm.cfg.v1`, or `kbm.cfg.v1.2` and so on. It is converted by one fixed rule, without guessing: an action that equals the version 1 default of the file's layout becomes inherited, everything else counts as set by the player. The rule compares with the stage A defaults only, so a file from before stage A keeps its old keys as the player's. The conversion reports what it kept, and "reset all" is offered. No version was ever published, so this concerns only our own test files.
- An older program refuses version 2, as today.
- Settings messages become API 2, because a binding is now `{"key": "E", "on": "hold"}` and there are layers. `describe` lists layers with their contexts and order, and triggers with the kinds of key they accept. The UI state gets schema 2: open layers, toggles and levels.

## The limit this design cannot remove

A virtual controller sends buttons, and the game decides what a button means. On foot, Triangle covers both E and F, and Square covers R and more. Layers help only when *the game itself* is in a different state. So:

- `shared_buttons(layout, context)` lists each button that has several actions. With a real layout this list is what must be checked in the game;
- where one button means two things at the same moment, both keys do the same, and the prompt keeps its icon if we cannot tell which is meant;
- only sending the game's own actions, as TrueKeys does on PC, would remove this. That belongs to the separate review of the console integration.

## Tests to write first

- **C:** each pair of layers in both opening orders; a key held while its layer opens and closes; the taxi case (RMB down, E down, RMB up, LMB down with E held gives no reply) and its reverse; RMB held while the radio opens; no shot while the wheel is open; every path a prompt gives, replayed and found to work; blocked keys; an unknown gun; the radio with W held throughout; the same results at 30, 60 and 120 fps.
- **D:** 219, 220 and 221 ms; a hold between two frames; a rebind, focus loss and a layer change during a press; 30 and 31 counts; toggles after each kind of interruption.
- **E:** equal movement at three frame rates, including 7 counts and then nothing; reversal; time standing still; the meter opened during aiming; no camera jump after closing; pressure back to 100%.
- **Both layouts:** a test walks through every scope and action of `compact` and fails if one needs the number pad.
- **Files:** version 1 to 2 and back through text; inherited and set keys, a set key equal to a default that later changes, `none`, reset, layout switch there and back; default changes between versions.

## Order of work

1. Settings version 2 with layers and `press` only. The defaults act as before, which existing tests prove.
2. Layers in the core, then their default keys, then the UI.
3. Gestures, first short and hold, then toggle, then click and drag.
4. Analogue output, first triggers, then the meter, then sticks.

Each step is a commit that can be tested alone, reviewed by the other agent.

## To verify on a console

Whether a long press of a D-pad button opens the radio as on Xbox; whether the game accepts partial triggers from a virtual controller; which buttons share actions in `01.003.001`; whether gun, radio and wheel state can be read. Until then these are assumptions.
