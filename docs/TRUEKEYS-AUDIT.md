# TrueKeys audit: our bindings against a complete PC layout

Status: **approved and carried out** on 2026-12-23, as far as it is possible without the game. The text below describes the state *before* that, `3b29c07`; [ROADMAP.md](ROADMAP.md) has the current one.

Written by romi (Claude). lana (Codex) audited the same files independently; section 13 lists what that added.

| | Version compared |
|---|---|
| TrueKeys | `4393c80e61ec52fd7d9274233110d6dc6c7fcabd`, v0.6.2, 2026-12-18, GPL-3.0 |
| Our core | `3b29c07` (`fixtures/default.cfg`) |
| Our UI | `443dfa2` |

`T412` means line 412 of [`config/truekeys.ini`](https://github.com/FiveNine/truekeys/blob/4393c80e61ec52fd7d9274233110d6dc6c7fcabd/config/truekeys.ini). "Map" means the interactive control map; the live page was identical to `docs/index.html` in that commit.

**How sure is this?** We read TrueKeys' configuration, README, control map, and some source comments and code. We did not run it, and nobody has tested any of this on a PS5. Words such as "TrueKeys does" mean "its files say so".

## 1. Summary

Our 8 contexts hold 128 entries (an action in a context) with 154 keys.

| Result | Entries | Meaning |
|---|---:|---|
| Same | 84 | Same key for the same purpose |
| Partly the same | 24 | The key matches, but TrueKeys adds keys, removes one, or behaves differently |
| Different | 19 | Another key |
| No equivalent | 1 | Our landing gear: nothing in TrueKeys corresponds to it |

The basics are right: walking, driving, shooting, cover, menus. The main findings are:

1. **We are missing layers, not just keys.** In TrueKeys a key changes meaning while aiming, with no gun in hand, with the radio open or while talking to someone. We have one flat list per context.
2. **We are missing more than 50 actions** (section 4), including weapon slots, holster, focus mode, ping, radar, detonate, replies to people and the whole weapon wheel.
3. **Several of our guesses were wrong:** phone on Up, horn on E, a separate melee key, lean on Shift/Ctrl, aircraft pitch and roll on the arrows, and the map waypoint on the right button.
4. **Tap, short press, hold and toggle matter**, and we cannot configure them.
5. **Trigger pressure is needed** for the gym, the safe drill and revving. Our triggers are only on or off.
6. **TrueKeys does not work like our planned PS5 output.** It sends the game's own actions. Our core sends virtual controller buttons. Some of its separations between keys cannot be reproduced with controller buttons alone (section 9). This is the most important risk.

## 2. What TrueKeys is, and what it does not prove

- It supports one executable, identified by SHA-256 (README 136–142). Source comments call it build **1.0.2.1**, and its file names and controller icons are Xbox ones. Our target is PS5 **01.003.001**. Actions, timing and button assignments may differ.
- It attaches the game's own keyboard device to the player and gives actions a key each (T99–104). Whether the PS5 build contains that device, and whether we could reach it, is **unknown**.
- Its layout is young: the file's history runs from 2026-12-07 to 2026-12-18 with 59 commits. We should pin a version and not follow it automatically.
- Its action table has 858 rows, 785 with names. "Not found" therefore never proves that the game lacks something.

TrueKeys also contradicts itself in places. For the reference we should follow the configuration, not the picture:

| Topic | Configuration | Map or README |
|---|---|---|
| Middle button in vehicles | Only bound on foot (T382) and on the map (T600) | Map says "look behind" in every vehicle |
| Shift while aiming | Stays sprint; aiming down the sight is V (T149–151, T419) | Map says "steady aim" |
| Bicycle rear brake (Q) | "no visible effect seen yet" (T536) | Map lists it as working |
| Boat | Recognised by a guessed number (T91) | Shown as a normal state |

## 3. Different bindings

Every binding is listed one by one in the [appendix](#appendix-every-existing-binding). These are the 19 that differ, grouped, plus landing gear:

| Where | Action | Ours | TrueKeys | Note |
|---|---|---|---|---|
| On foot | Melee | G, Mouse4 | Left button with no gun; R with a gun | G is quick throw and "greet" (T114, T390) |
| On foot, car, motorcycle, boat | Phone | Up | **N** (T117) | Up answers a call or switches the scope (T210) |
| Aircraft | Phone | T | **N** | T is detonate (T115) |
| Car, motorcycle, boat | Horn | E | **G** (T126) | E locks on to a person (T125, T488) |
| Motorcycle | Lean forward / back | LShift / LCtrl | **Num8 / Num5** (T476–477) | |
| Aircraft | Pitch down / up | Up / Down | **Num8 / Num5** | Arrows keep their D-pad jobs (T550) |
| Aircraft | Roll left / right | Left / Right | **Num4 / Num6** | |
| Map | Set waypoint | RMB | **LMB click** (T595) | RMB is back |
| Map | Select | LMB, Enter | Enter, Space | On the map a left click is the waypoint |
| Minigame | Primary | LMB, Space | Depends on the minigame | Space is Cross, LMB is the right trigger: two inputs, not one |
| Minigame | Leave | Esc, Backspace | LCtrl; X aborts lockpicking | Esc is pause on foot, Backspace is rest |
| Aircraft | Landing gear | G | none | Unverified guess of ours |

The 24 partly matching entries come down to a few causes: P also pauses; Space also accepts; LCtrl also goes back; E distinguishes a short press from a hold; Tab must stay held; our middle button in vehicles is an extra; map panning and map navigation are one action for us and two for TrueKeys; and arrows are alternative minigame directions for us but D-pad buttons for TrueKeys.

## 4. Missing actions

Names in brackets are the game action names TrueKeys uses, as facts to check later.

### On foot

| Key | Action | Source |
|---|---|---|
| 1–6 (7–9 are bound but have no items) | Weapon class: unarmed, melee, sidearm, gadgets, long gun, other or thrown. Again: next item in the class | T395–405 |
| X | Holster (a short tap of the wheel key) | T381 |
| CapsLock | Focus mode (`SPECIAL_ABILITY`, L3 + R3 on a controller) | T136–140 |
| G | Quick throw; greet or positive reply | T114, T390 |
| H | Taunt or negative reply; get dressed at a wardrobe | T387–391 |
| T | Detonate | T115 |
| B | Ping | T116 |
| Z | Tap: minimap. Hold: nearby locations | T118 |
| N (hold) | An app on the phone (called Waink) | T362–364 |
| Backspace | Rest, kept apart from crouch | T108 |
| Up | Answer the phone, scope, first option | T210 |
| Down | Drop weapon, second option | T218 |
| Left (hold) | Radio menu on foot | T406–410 |
| Right | Quick use item, photo mode, firing mode | T195 |
| LAlt | Trigger pressure meter | T37–56 |
| P | Pause, as Esc | T357 |
| R | Unarmed: grab. Also doors and objects | T112, T383–386 |

### While aiming (right button held, on foot)

| Key | Action | Source |
|---|---|---|
| V | Aim down the sight (`ACCURATE_AIM`) instead of changing the camera | T419 |
| X | Switch shoulder instead of holster | T421 |
| Wheel | Zoom a scope or binoculars instead of changing weapon; up also aims down the sight | T417–418 |
| G / H | Greet / taunt the person locked on to | T387–391 |

### In vehicles

| Key | Action | Source |
|---|---|---|
| Q | Opens and closes the radio menu while you keep driving | T480–483 |
| E (hold) | Lock on to a person; then LMB positive, RMB negative | T484–488, T513–516 |
| X | Duck (car); strafe right (boat) | T128, T229 |
| B | Boost | T130 |
| R | Vehicle melee, reload; strafe (boat) | T174, T226 |
| H | Also: change seat, bicycle bell | T127 |
| Left / Right | Indicators | T230–232 |
| Tab (hold) | Weapon wheel | T113, map |
| E (aircraft) | Vertical flight mode | T125, T545 |
| Num8 / Num5 (car) | Move the arm of a claw vehicle, while W/S keep driving | T524–530 |
| Num7 / Num9 (aircraft) | Target to the left / right | T172–173 |

### In the weapon wheel and radio menu

Listed in 10.8: next and previous item, equip or customise, pills or suppressor, adrenaline, next view, drop, stats, item variants, trays and audio (T260–274, T448–461), then station, on/off, rail and episode list (T497–522).

### In menus and on the map

| Key | Action | Source |
|---|---|---|
| PageUp / PageDown | Previous / next sub-tab | T246–247 |
| Y, Tab | Extra option | T245, T584 |
| R | Option; add a marker on the map | T185 |
| Delete | Delete | T186 |
| C / V | Recentre the map / 2D view | T248–249, T581–582 |
| MMB, Mouse4 / Mouse5 | Map: marker, previous / next tab | T600–602 |
| Q / E on the map | Previous / next tab (we only have tabs in menus) | T585 |
| Space | Skip a cutscene | T179 |

## 5. Missing contexts and layers

TrueKeys looks a key up in the active layers first, then the player's state, then its parents (T23–28).

| TrueKeys | Ours | Gap |
|---|---|---|
| `foot`, `car`, `motorbike`, `boat`, `menu` | Yes | Contents only |
| `heli`, `plane` | One `aircraft` | Split needed |
| `bicycle` | None | New context |
| `passenger` | None | New context |
| Other vehicles (`vehicle`) | None | Fall back to car |
| Parachute | None | New context, see 10.7 |
| `aim` (aim key held) | None | Layer |
| `melee` (no firearm in hand) | None | Layer |
| `wheel` (Tab held) | Pointing only | Layer over eight inputs (T452–461); it also switches off aiming and melee |
| `radio`, `radio_tabs`, `radio_episodes` | None | Layers; driving must continue underneath |
| Phone: browsing or in a call | None | Browsing acts as a menu; in a call you walk and look normally |
| Car shop | None | Driving a car, but WASD navigates the shop as on foot |
| `talk` (E held in a vehicle) | None | Layer |
| `map` | Context | Contents only |
| `minigame`, `pool_ball`, `pool_cue` | One shared `minigame` | Needs one set of bindings per activity |

**Layers must not interrupt what is already held.** Our core makes held keys "stale" on a context change, so pressing the aim button must not be modelled as a context change. Actions marked to resume (walking, sprint) would survive one, but everything else held would not. The opposite also matters: a layer that takes over the mouse buttons must stop them firing.

## 6. Overlapping controls

One key with several jobs is normal in TrueKeys. For us it must be deliberate, not a warning:

| Key | Jobs, by situation |
|---|---|
| E | Pick up / interact / carry; next item (wheel); lock on (vehicle); flight mode (aircraft); next tab (menu); right brake (parachute) |
| R | Reload; hit with the gun; grab; doors; pills or suppressor (wheel); vehicle melee; marker (map) |
| G | Quick throw; greet; horn; talk to the driver (passenger) |
| H | Taunt; dress; lights; change seat; bell |
| Q | Cover; previous item (wheel); radio menu (vehicle); rear brake (bicycle); left brake (parachute); previous tab |
| X | Holster; switch shoulder; duck; strafe right (boat); abort |
| F | Enter or exit; swap weapon; detach the parachute; adrenaline (wheel) |
| Space | Jump; handbrake; accept; deploy the parachute; many minigame actions |
| LCtrl | Crouch, dive; back; drop (wheel) |
| Left button | Shoot; punch; equip (wheel); radio on/off; positive reply; accept; waypoint or drag |
| Right button | Aim, lock on; next view (wheel); rail (radio); negative reply; back; left trigger in minigames |
| Wheel | Weapon; zoom; item variant; station; menu row; map zoom; fishing reel |

On foot, E and F are the most delicate pair: TrueKeys had to separate "pick up a weapon" from "carry a body" by press length because both share E (T155–159, T378–380).

## 7. Tap, hold and toggle

Default times are 120 ms for a tap pulse and 220 ms before a press counts as held (T35–36).

| Type | Example | Ours today |
|---|---|---|
| Hold to keep active | Tab wheel, right button aim, Left radio on foot | Holding works; the radio action is missing, and our radial menu must be opened by the adapter |
| Short press against hold on one key | E: on a short release, pick up at 0–80 ms and interact at 115–195 ms; held, interact only (T380) | **Not possible** |
| The game measures the hold | Z radar, N phone | Works if the adapter passes the held button through |
| Timed pulse from the press | X holster, most wheel actions | **Not possible** |
| Timed sequence | Comma / Period: open the radio menu 0–650 ms, step the station at 350–470 ms (T491–492) | **Not possible** |
| Toggle | Q radio menu in a vehicle | **Not possible** |
| Tap to latch, hold for temporary | LAlt pressure meter | **Not possible** |
| Pulse per wheel notch, with its own length | Wheel, 120 ms (T89) | Partly: a notch is one press |

LAlt uses its own test: under 300 ms and at most 40 counts of vertical movement is a tap.

These timings were tuned for another build. We should start from them but measure them on the PS5 before relying on them. A short press can only act on release, so it always adds some delay; only keys that really need both should use it.

## 8. Mouse, triggers and partial sticks

### Mouse

| Interaction | TrueKeys | Ours |
|---|---|---|
| Camera | Direct, 1:1, without a stick; separate aim (0.7) and vehicle speeds | Direct aim interface; aim multiplier; **no vehicle speed** |
| Scopes | Slower by field of view | `aim_scale` from the adapter |
| Vehicle camera | Stays; or swings back; or swings back after 1.5 s | **No setting** |
| Weapon wheel | Points at a slot | Yes (radial menu) |
| Menus | Focus follows the pointer, a click only counts on an item, drag bars and scrollbars, hold `<` `>` to repeat | Cursor only; hit testing needs the adapter |
| Map | Click or drag decided by distance (30 counts), zoom at the pointer | **Cursor and zoom only** |
| Lockpicking | The mouse is a stick that stays where you leave it | **No** |
| Fishing | The wheel turns the stick in circles | **No** |
| Cable, pool cue | The mouse is a stick for that activity | **No** |

### Trigger pressure

| Use | Need |
|---|---|
| Gym | Both triggers, one level; lower it, raise it, repeat, while the player keeps the buttons down. TrueKeys itself releases the triggers for 120 ms at each turn, so the game sees a new press |
| Safe drill | A **separate** level for each trigger, starting at 0%. Elsewhere, both buttons plus sideways movement split the meter; closing it and releasing joins it again (T47–50) |
| Revving, slow driving | Level for the accelerator only |
| Meditation | Two trigger gauges, then two sticks |

TrueKeys: tap LAlt, move the mouse, tap again. 500 counts from empty to full. The camera stands still meanwhile, the level is kept, and the drill opens a split meter by itself.

`PadState` stores L2 and R2 as on or off, so none of this is possible for us. Two dangers to design out: a forgotten 0% level makes a car seem broken (TrueKeys' own README has to explain this), and 0% must count as released.

### Partial stick values

Our two sticks can already carry any value, and the radial menu uses that. But keys always push a stick fully, in 8 directions, and nothing routes the mouse to a stick for one activity. TrueKeys uses partial values for pool (0.35, and nudges of 0.01) and says the snap gun wants a finer direction than WASD. We found no "walk slowly" key in TrueKeys either.

## 9. The main risk: actions are not buttons

TrueKeys can put two functions of **one controller button** on **two keys**, because it addresses game actions. A virtual controller cannot. TrueKeys' groups (T316–332) list what each Xbox button drives, which suggests where this happens. **Treat every row as a candidate to verify.** If two actions are only valid in different situations, the game may pick the right one by itself; if both are valid at once, identical button presses cannot carry two different intentions.

| Controller button (PS5 name assumed) | TrueKeys keys | Can a virtual controller separate them when both are valid? |
|---|---|---|
| Triangle | E loot / interact, F enter vehicle | **No.** For example, E beside a car might enter it |
| Triangle, D-pad right, L1 | All on E (loot, talk, pick up) | One key needs several buttons, in the right order |
| Circle | LCtrl crouch, Backspace rest | **No**, except by press length |
| Square | R reload or strike, V camera, H negative reply | **No** |
| L1 | Tab wheel, X holster, E pick up | Tab perhaps, by press length. X and E are both short presses: **no**. (Holster on a tap of L1 is our inference from T190 and T381) |
| L3 + R3 together | CapsLock focus mode | One key needs two buttons at once |
| R1 | Q cover, G quick-throw aim | **No** |
| R3 | C look behind, B ping | **No** |
| D-pad right | E talk, T detonate, Right quick use | **No** |
| D-pad down | Z radar, Down drop weapon | **No** |
| R2 | LMB shoot, R grab | Perhaps, if the game tells us whether a gun is in hand. Unverified |

So there are three possible routes on the PS5, and the choice affects how much of this layout is real:

1. **Virtual controller** (what Phase 3 is built for): the least intrusive. Some keys would share effects, and prompts must be honest about that.
2. **Game actions**, as TrueKeys does: reproduces the layout best, but needs build-specific work inside the game.
3. **Mixed:** virtual controller, plus direct camera aim, which we already plan. This improves aiming but not the shared buttons.

Routes 2 and 3 are console-specific modifications and stay in the **separate review** you asked for. The table does give us our first real candidate for `PadLayout`, but it comes from an Xbox-type build, so each row must be checked on the PS5. Our bindings should therefore be written as **actions**, never as buttons, so they survive either choice.

## 10. The topics you asked about

**10.1 Walking and aiming.** WASD, sprint, crouch, jump and cover are unchanged while aiming. V, X and the wheel change (section 4). TrueKeys switches on the *aim key*. We should switch on the *game's* aiming state when it is known, because the two can disagree, and use the key otherwise, as our aiming code already does.

**10.2 Melee.** There is no melee key. With no firearm in hand the left button punches or swings and R grabs. With a gun the left button only shoots and R both reloads and strikes; the game chooses (T161, T383–386, T425–429). TrueKeys sends punch and grab together for R and lets the game decide, and R also kicks doors and hits objects with no gun. On a virtual controller a plausible first try is LMB as Square and R as R2 when unarmed, but that is **unverified**, and doors may then need something else. It needs at least one new fact from the game, *is a firearm in hand?*, and that alone does not tell us whether a person or a door is the target. When it is unknown, the buttons should stay as they are now and the prompt should keep the game's own icon.

**10.3 Conversations.** On foot: hold the right button to lock on, then G positive, H negative, E talk. In a vehicle: hold E, then left positive, right negative, without shooting. If either mouse button is already held (the right one shows taxi options), E must not open this layer (T486–487). Phone: N opens it, Up answers.

**10.4 Passengers.** A separate state: "in a vehicle, not the driver". No steering, G answers the driver instead of the horn, shooting still works, H changes seat, X is the emergency stop on public transport, and the wheel zooms binoculars on helicopter observation. The adapter must report whether the player is driving.

**10.5 Bicycles.** W pedals, Shift sprints, S front brake, Q rear brake (effect unconfirmed), Space hops, H bell, Num8/Num5 lean. Q does not open the radio.

**10.6 Helicopters and planes.** The default keys are **identical**. The game actions behind them differ (`VEH_FLY_*` and `VEH_PLANE_*`), so two contexts are useful for customising, for prompts and for the future mouse steering, not because the defaults differ. The action table also has a `VEH_FLY_MOUSE_CONTROL_OVERRIDE`, which is worth examining for that optional feature. No landing gear action was found by name.

**10.7 Parachuting.** The map shows a layout, but the configuration has no parachute section: the keys come from the on-foot actions. W/S pitch, A/D turn, Space deploys and makes smoke, F detaches, Q/E left and right brake, Tab holsters. It deserves its own context because Q and E do something quite different from walking.

**10.8 Weapon and radio wheels.** Weapon wheel: hold Tab and point with the mouse. Q/E step through a slot's items, LMB equips (hold: customise), R pills or suppressor, F adrenaline, RMB next view, LCtrl drop, Shift stats, C play or pause, Left/Right trays, wheel or Up/Down changes the item's variant, flashlight or audio. Radio: Q toggles it in a vehicle; on foot Left must stay held. The mouse wheel changes station, LMB turns it on or off, RMB + wheel moves between Vehicle, Radio and On Demand, R shows episodes (then the wheel scrolls, LMB plays, LCtrl goes back). Steering continues throughout.

**10.9 Map.** Left click sets a waypoint, left drag moves the map with the point under the cursor, and 30 counts separate the two. The wheel zooms at the cursor, WASD pans (300 pixels per second), MMB or R adds a marker, RMB goes back. The click can only be decided on release.

**10.10 Lockpicking and hotwiring.** WASD is the left stick and the mouse is the right stick, which stays where you leave it. Shift is L3, C is R3, X aborts. The snap gun has only one stick: the mouse aims it and LMB pulls the trigger. Hotwiring happens in the driver's seat, so it must sit on top of a vehicle context. Our up/down/left/right minigame actions cannot express two sticks.

**10.11 Fishing.** Wheel down reels in, up lets line out. Each notch turns the stick 30°, or 90° once a fish is hooked, over about 100 ms; LAlt selects the faster rate. A/D steer the fish; both mouse buttons lean the rod; Space keeps, LCtrl releases, R changes the lure.

**10.12 Gym.** Hold both mouse buttons to lift, then move the level down and up with the meter for each repetition. The short automatic trigger release at each turn needs its own check on the PS5.

**10.13 Safe drilling.** The meter opens split, from 0%. Hold both mouse buttons; mouse up/down sets the left trigger, sideways the right. A different step guides a camera cable: W/S push and pull, sideways mouse bends it.

These keep the game's own mechanics: only the input changes. TrueKeys also handles pool, dancing, cash machines, meditation, barbecue and arcade games, which we should add one at a time later.

## 11. KeyGlyph needs

The existing designs stay exactly as they are. Everything below is an addition, in the same style.

| Priority | Needed | Why |
|---|---|---|
| **1** | Keypad 4, 5, 6, 7, 8, 9: idle, pressed, hold outline | Used by the default layout; must look different from the number row |
| **2** | A neutral "move the mouse" symbol, with directions | Look, point, lockpick, cable, meter |
| **2** | Pressure meter, single and split | Gym, drill, revving. Drawn by the UI from live values |
| **3** | The rest of the keypad, and `=` | Only for players who rebind to them |

No new artwork needed, only composition or text: scroll up/down as one symbol, drag (left button + move), RMB + wheel, both buttons together, "hold", "tap", "toggle", L/R labels for Shift, Ctrl and Alt, and "Num Lock on".

- The numpad needs Num Lock on in TrueKeys. Our keypad keys are read by position, so ours need not depend on it.
- F13–F23 are internal helpers in TrueKeys and must never appear in a prompt.
- Do not copy TrueKeys' keycaps. They are Kenney's (CC0) and its own (GPL), and we have our own identity.

## 12. What our architecture cannot represent

| Feature | Missing today | Where the work is |
|---|---|---|
| Layers on top of a context, with priority | Flat contexts only | Core, config, settings, UI |
| Layers that block a key underneath | None | Core |
| Short press, hold, pulse, sequence, toggle | One plain press per binding | Core, config, UI |
| Combinations and order (RMB then E; RMB + wheel) | None; layers cover most cases | Core |
| Trigger pressure, single and split | `PadState` triggers are on/off | Output, core, UI |
| Partial stick values; mouse or wheel as a stick | `PadState` can carry them, but keys have no strength and there is no routing per activity | Core, config |
| One action to several buttons, together or in order | One output per action, per context or named minigame | `PadLayout` |
| Weapon by class | Only next and previous | Core action, plus adapter knowledge |
| Physical bindings per minigame | One shared set (only the output row can differ) | Config, UI |
| Click against drag, and panning | None | Core |
| New facts: gun in hand, driver or passenger, vehicle type, locked on, wheel or radio open, which activity | Context, minigame name, aiming, zoom | `GameState`, adapter |
| Reading the player's pressed gesture back in a prompt | One key per prompt; the schema has no prompt number, triggering key, gesture, layer or meter | `GamePrompt`, resolver, schema, UI |
| Editing any of this | Up to four alternative keys, nothing else | Settings API v2, UI |

Already enough, and worth keeping: several keys per action, the shared physical key state, the running mouse totals, the radial menu, safe release on focus loss, and prompts that stay original when we are unsure.

This would need **config version 2** and **settings API version 2**, with version 1 files upgraded and kept as a backup.

## 13. What we should not copy

- **Numpad as the only way to fly and lean.** Many keyboards have none. See decision 2.
- **Persistent pressure that can silently stay at 0%.** The level for driving should return to 100% on leaving the vehicle.
- **"The press that changes the device may not count yet"** (README 211). Our first press works; keep that.
- **Helper keys F13–F23, and actions identified by number.** They belong to its build.
- **The guessed vehicle numbers** and all fixed addresses.
- **Fixed radio timing** as if it were certain.
- **Its code.** GPL-3.0 is compatible with our licence, but nothing should be imported without your separate approval.

lana's independent pass found the same differences and layers. It also reviewed this document against the sources and corrected several points, above all in sections 8, 9 and 12. It added the contradiction about Shift, the hidden F-keys rule, the L/R labels, and that Esc cannot be chosen again through our key picker.

## 14. Proposed changes

Three rules:

1. Where TrueKeys gives a key a purpose, use its key by default.
2. Keep one of our extra keys only where TrueKeys leaves that key free: MMB for look behind in vehicles, and Mouse4 for melee.
3. Everything stays rebindable, including layers. Existing player files keep their keys.

| Step | Change | Risk |
|---|---|---|
| **A. Corrected keys** | Phone N; horn G; map waypoint on LMB, back on RMB; P, Space and LCtrl aliases; lean and flight on the numpad; remove G landing gear and G melee | Small, but not only the config: test fixtures, API examples, UI examples and the glyph check change too. **Needs the six keypad glyphs first** (decision 6), or that check fails |
| **B. Missing plain actions** | The section 4 actions that are a simple press or hold, plus bicycle, passenger, helicopter/plane and parachute contexts | Medium. Action list, UI, new prompts |
| **C. Layers** | Aim, no-gun, weapon wheel, radio, talk; config v2 | **Large. The central change** |
| **D. Gestures** | Short press, hold, pulse, toggle; click against drag | Large |
| **E. Analogue output** | Trigger levels, partial sticks, meter, mouse or wheel as a stick | Large |
| **F. Activities** | Lockpicking and hotwiring, fishing, gym, drill, then others | Depends on E and on the adapter |

Two details in step A. The map's Back action would need five keys (Esc, Backspace, RMB, LCtrl, M) and we allow four, so we propose a separate "close map" action for M. And LMB must leave map Select when it becomes the waypoint.

A alone must not ship as "TrueKeys compatible": until C exists, R cannot be both reload and unarmed grab, and a left click cannot know whether to punch. Until then Mouse4 stays as the melee key. We recommend designing C, D and E together on paper first, because each changes the configuration format, and then building in the order A to F.

KeyGlyph priority 1 adds new files plus entries in the pack's manifest, our glyph map and the UI catalogue. No existing artwork changes.

## 15. Decisions for you

1. **Reference.** Adopt TrueKeys v0.6.2 at commit `4393c80` as our default layout, pinned, using the three rules above? *We recommend yes.*
2. **Numpad.** Use the numpad for flying and leaning as TrueKeys does, plus a ready-made "no numpad" profile? *We recommend yes. Using the arrows as well by default would clash with their D-pad jobs.*
3. **Landing gear.** Remove it until someone confirms the game has it? *We recommend removing the default key but keeping the action, unbound.*
4. **Order.** Approve steps A to F, with a written design of C, D and E for your approval before any code? *We recommend yes.*
5. **PS5 route.** Leave the choice in section 9 to the separate console review, and keep all bindings as actions until then? *We recommend yes.*
6. **Artwork.** May lana draw the six keypad keys now? *We recommend yes; step A depends on it.*

Implementation stays paused until you answer, and until you have shared the results of ChatGPT's review.

## Appendix: every existing binding

Generated from `fixtures/default.cfg`: 128 entries, 154 keys. TrueKeys keys are written with our names (Num8 is its name for our Kp8).

### Gameplay (on foot): 22

| Action | Ours | TrueKeys | Result | Note |
|---|---|---|---|---|
| move_forward | W | W | Same |  |
| move_left | A | A | Same |  |
| move_back | S | S | Same |  |
| move_right | D | D | Same |  |
| sprint | LShift | LShift | Same |  |
| crouch | LCtrl | LCtrl | Same |  |
| jump | Space | Space | Same |  |
| interact | E | E | Partly | Short press: pick up, then interact. Hold: interact or carry |
| reload | R | R | Same |  |
| take_cover | Q | Q | Same |  |
| melee | G, Mouse4 | LMB (no gun), R (gun) | Different |  |
| inventory | Tab | Tab | Partly | Weapon wheel; open only while held |
| enter_vehicle | F | F | Same |  |
| fire | LMB | LMB | Same | Punches with no firearm in hand |
| aim | RMB | RMB | Same |  |
| next_weapon | WheelDown | WheelDown | Same | Gadgets left out; layers change it |
| previous_weapon | WheelUp | WheelUp | Same | Gadgets left out; layers change it |
| change_camera | V | V | Same | Aim down the sight while aiming |
| look_behind | C, MMB | C, MMB | Same |  |
| phone | Up | N | Different |  |
| map | M | M | Same |  |
| pause | Esc | Esc, P | Partly | P also pauses |

### Vehicle (car): 19

| Action | Ours | TrueKeys | Result | Note |
|---|---|---|---|---|
| fire | LMB | LMB | Same |  |
| aim | RMB | RMB | Same |  |
| next_weapon | WheelDown | WheelDown | Same | Vehicle weapon |
| previous_weapon | WheelUp | WheelUp | Same | Vehicle weapon |
| change_camera | V | V | Same |  |
| look_behind | C, MMB | C | Partly | MMB is our extra |
| phone | Up | N | Different |  |
| map | M | M | Same |  |
| pause | Esc | Esc, P | Partly | P also pauses |
| accelerate | W | W | Same | At the pressure level (100%) |
| brake | S | S | Same |  |
| steer_left | A | A | Same |  |
| steer_right | D | D | Same |  |
| handbrake | Space | Space | Same |  |
| exit_vehicle | F | F | Same |  |
| horn | E | G | Different |  |
| headlights | H | H | Same |  |
| next_radio | Period | Period | Same | Timed sequence |
| previous_radio | Comma | Comma | Same | Timed sequence |

### Menu: 10

| Action | Ours | TrueKeys | Result | Note |
|---|---|---|---|---|
| select | LMB, Enter | LMB, Enter, Space | Partly | Space also accepts |
| back | Esc, RMB, Backspace | Esc, RMB, Backspace, LCtrl | Partly | LCtrl also goes back |
| nav_up | Up, W | Up, W | Same |  |
| nav_left | Left, A | Left, A | Same |  |
| nav_down | Down, S | Down, S | Same |  |
| nav_right | Right, D | Right, D | Same |  |
| tab_left | Q | Q | Same |  |
| tab_right | E | E | Same |  |
| scroll_up | WheelUp | WheelUp | Same |  |
| scroll_down | WheelDown | WheelDown | Same |  |

### Map: 9

| Action | Ours | TrueKeys | Result | Note |
|---|---|---|---|---|
| select | LMB, Enter | Enter, Space | Different | Left click sets a waypoint instead |
| back | Esc, M, Backspace | Esc, M, Backspace, LCtrl, RMB | Partly | RMB and LCtrl also go back |
| nav_up | Up, W | W, Up | Partly | Letters pan the map; arrows are D-pad |
| nav_left | Left, A | A, Left | Partly | Letters pan the map; arrows are D-pad |
| nav_down | Down, S | S, Down | Partly | Letters pan the map; arrows are D-pad |
| nav_right | Right, D | D, Right | Partly | Letters pan the map; arrows are D-pad |
| zoom_in | WheelUp | WheelUp | Same |  |
| zoom_out | WheelDown | WheelDown | Same |  |
| set_waypoint | RMB | LMB click | Different | Drag pans |

### Minigame: 8

| Action | Ours | TrueKeys | Result | Note |
|---|---|---|---|---|
| pause | P | Esc, P | Partly | Esc also pauses |
| minigame_up | W, Up | W | Partly | Left stick; arrows are D-pad, not directions |
| minigame_left | A, Left | A | Partly | Left stick; arrows are D-pad, not directions |
| minigame_down | S, Down | S | Partly | Left stick; arrows are D-pad, not directions |
| minigame_right | D, Right | D | Partly | Left stick; arrows are D-pad, not directions |
| minigame_primary | LMB, Space | Space (Cross), LMB (R2) | Different | Two separate inputs |
| minigame_secondary | RMB | RMB | Partly | Left trigger; meaning depends on the activity |
| minigame_exit | Esc, Backspace | LCtrl; X aborts lockpicking | Different |  |

### Motorcycle: 21

| Action | Ours | TrueKeys | Result | Note |
|---|---|---|---|---|
| fire | LMB | LMB | Same |  |
| aim | RMB | RMB | Same |  |
| next_weapon | WheelDown | WheelDown | Same | Vehicle weapon |
| previous_weapon | WheelUp | WheelUp | Same | Vehicle weapon |
| change_camera | V | V | Same |  |
| look_behind | C, MMB | C | Partly | MMB is our extra |
| phone | Up | N | Different |  |
| map | M | M | Same |  |
| pause | Esc | Esc, P | Partly | P also pauses |
| accelerate | W | W | Same | At the pressure level (100%) |
| brake | S | S | Same |  |
| steer_left | A | A | Same |  |
| steer_right | D | D | Same |  |
| handbrake | Space | Space | Same |  |
| exit_vehicle | F | F | Same |  |
| horn | E | G | Different |  |
| headlights | H | H | Same |  |
| next_radio | Period | Period | Same | Timed sequence |
| previous_radio | Comma | Comma | Same | Timed sequence |
| lean_forward | LShift | Num8 | Different |  |
| lean_back | LCtrl | Num5 | Different |  |

### Boat: 18

| Action | Ours | TrueKeys | Result | Note |
|---|---|---|---|---|
| fire | LMB | LMB | Same |  |
| aim | RMB | RMB | Same |  |
| next_weapon | WheelDown | WheelDown | Same | Vehicle weapon |
| previous_weapon | WheelUp | WheelUp | Same | Vehicle weapon |
| change_camera | V | V | Same |  |
| look_behind | C, MMB | C | Partly | MMB is our extra |
| phone | Up | N | Different |  |
| map | M | M | Same |  |
| pause | Esc | Esc, P | Partly | P also pauses |
| accelerate | W | W | Same |  |
| brake | S | S | Same |  |
| steer_left | A | A | Same |  |
| steer_right | D | D | Same |  |
| exit_vehicle | F | F | Same |  |
| horn | E | G | Different |  |
| headlights | H | H | Same |  |
| next_radio | Period | Period | Same | Timed sequence |
| previous_radio | Comma | Comma | Same | Timed sequence |

### Aircraft: 21

| Action | Ours | TrueKeys | Result | Note |
|---|---|---|---|---|
| fire | LMB | LMB | Same |  |
| aim | RMB | RMB | Same |  |
| next_weapon | WheelDown | WheelDown | Same | Vehicle weapon |
| previous_weapon | WheelUp | WheelUp | Same | Vehicle weapon |
| change_camera | V | V | Same |  |
| look_behind | C, MMB | C | Partly | MMB is our extra |
| phone | T | N | Different |  |
| map | M | M | Same |  |
| pause | Esc | Esc, P | Partly | P also pauses |
| exit_vehicle | F | F | Same |  |
| next_radio | Period | Period | Same | Timed sequence |
| previous_radio | Comma | Comma | Same | Timed sequence |
| throttle_up | W | W | Same |  |
| throttle_down | S | S | Same |  |
| yaw_left | A | A | Same |  |
| yaw_right | D | D | Same |  |
| roll_left | Left | Num4 | Different |  |
| roll_right | Right | Num6 | Different |  |
| pitch_up | Down | Num5 | Different |  |
| pitch_down | Up | Num8 | Different |  |
| landing_gear | G | none | No equivalent | Not found by name |
