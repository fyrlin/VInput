# Controller prompt worksheet

**566 situations** · 0 owner_verified · 14 owner_reported · 141 researched · 210 assumed · 201 unknown.

The [controller check](CONTROLLER-CHECK.md) lists the same IDs. The table counts evidence for controller buttons. Reports about a feature or a keyboard preference are kept separately.

The pad direction actions send the buttons themselves. Which game action follows depends on the screen. In hotwiring, pressing the middle mouse button centers the virtual stick locally. It has no controller button.

The binding scope names the section in the table. A `candidate_layer` restricts the controller output further. For example, quick throw is bound on foot but R1 is a candidate only while aiming.

The supplied research draft covers the default preset on foot and the driver of a normal car. It was not tested on `01.002.001` or `01.003.001`. A shared button can have several outcomes. Read the condition before trying any candidate. For each binding, the arrow points to its KeyGlyph asset.

## Observations and conflicts

| Check | Context | Evidence | Source | Scope and open questions |
|---|---|---|---|---|
| C1 | unspecified | owner_reported | owner-report | L1 tap and hold differed in a vehicle. Build, seat and exact outcomes were not recorded. |
| F3 | gameplay | owner_reported | owner-session | Tap Tab for general pickup for now. Hold Tab for the weapon wheel. A pickup prompt may require a different controller button depending on the item. |
| F4 | gameplay | owner_reported | owner-session | E stays for other interactions. Compare a dropped gun, cash and a prompt beside a vehicle. |
| F2 | gameplay | owner_reported | owner-session | No special partial-trigger shot observed. Use full fire. Keep adjustable pressure for driving and minigames. |
| C1 | vehicle | owner_reported | owner-session | Tap Tab to draw or holster. Check aim after drawing, and release the wheel with and without a selection. |
| C3 | vehicle | owner_reported | owner-session | Hold Q for the radio and release to close. A tap of Q is R1, to eat and drink. |
| V5 | motorcycle | owner_verified | owner | The motorcycle handbrake works. The owner did not identify a controller button. |
| F1 | gameplay | researched | research-F1 | Right stick turns and tilts the camera. Check inversion separately. |
| F2 | gameplay | researched | research-F2 | Square can have other uses at a prompt. Reports on partial pulls differ. No measured trigger thresholds. |
| F3 | gameplay | researched | research-F3 | Ordinary loot often uses Triangle. A dropped gun can show L1. Test both near a vehicle, and whether holding L1 also picks up the gun. |
| F3 | gameplay | researched | research-PC | The two TrueKeys PC profiles handle interaction differently. Neither establishes the console control. |
| F4 | gameplay | researched | research-F4 | Unarmed L2 can focus on a person. Triangle is shared, so record the actual prompt and competing actions. |
| C1 | vehicle | researched | research-C1 | Normal car driver only. A drawn weapon may aim automatically. Use the right stick. L2 is the brake, so there is no separate aim button established here. |
| C5 | vehicle | assumed | xbox | The earlier Xbox grouping suggested R2 for fire. It conflicts with R1 in the driver research. Check the normal car separately from passengers and mounted weapons. |
| C5 | vehicle | researched | research-C1 | The driver uses R1 to fire. R2 accelerates and L2 brakes or reverses. Confirm with a weapon drawn. |
| C2 | vehicle | researched | research-C2 | Preserve analog driving controls. No pressure curve measured. |
| C3 | vehicle | researched | research-C3 | Highlight Radio with the right stick if needed. Confirm station directions and focus. A tap of Left may signal a turn. |
| C4 | vehicle | researched | research-C4 | A hold while moving may request a stop first. A double tap may leave the engine running. Verify only the normal exit here. |
| S1 | gameplay | unknown | unobserved | No direct next or previous weapon button established. A PC scroll binding cannot settle this. |
| S1 | gameplay | assumed | workbench | The old R2 wheel equip guess conflicts with selection on release. Observe cancel and release without moving the stick. |
| S1 | vehicle | unknown | unobserved | No direct next or previous weapon button established. A PC scroll binding cannot settle this. |
| S1 | vehicle | assumed | workbench | The old R2 wheel equip guess conflicts with selection on release. Observe cancel and release without moving the stick. |
| S1 | gameplay | researched | research-controls | Triangle may swap weapons while aiming. This is separate from direct next or previous weapon controls. |
| F1 | gameplay | owner_reported | owner-play | 2026-12-26, 01.002.001. WASD movement and mouse camera worked. The mouse felt a little slow. |
| F2 | gameplay | owner_reported | owner-play | 2026-12-26, 01.002.001. Aiming worked. Firing, reloading and cover were not confirmed by this report. |
| S7 | minigame | owner_reported | owner-play | 2026-12-26, 01.002.001. Hotwiring needs both sticks. The new F4 mode has not been tested in the game. |

## Sources

Reference numbers follow the owner's research draft dated 2026-12-25. They identify its sources and do not imply independent checks here.

- **unobserved** — No controller button identified in this situation.
- **xbox** — TrueKeys Xbox button grouping projected to PS labels. A guess for each matching action.
- **workbench** — Workbench guess for the wheel confirmation button.
- **owner** — Owner observation in the unmodified game. Only the described condition is covered.
- **owner-report** — Controller behaviour reported on 2026-12-24 without a specific vehicle or seat.
- **owner-session** — Owner feedback relayed on 2026-12-25 and 2026-12-26. Keyboard choices do not establish controller buttons.
- **ref1** — [Shacknews - PS5 default controls](https://www.shacknews.com/article/151396/gta6-ps5-controls)
- **ref2** — [GTA6VC - layouts and accessibility](https://gta6vcity.com/en/guides/gta6-controls/)
- **ref3** — [PS5 reload test](https://howtovideogame.com/gta-6-reload/)
- **ref4** — [Vice City Support - pickup by object](https://www.vicecitysupport.com/gameplay/how-to-pick-up-items-in-gta-6/)
- **ref5** — [GTA 6 Legit - PS5 wheel and holster](https://gta6legit.com/gta-6-weapon-wheel/)
- **ref6** — [Leonida List - driving and shooting](https://leonidalist.com/en/guides/shoot-from-a-car)
- **ref7** — [Games.gg - radio menu](https://games.gg/grand-theft-auto-vi/guides/gta-6-how-to-turn-on-the-radio/)
- **ref8** — [Output Lag - radio station directions](https://outputlag.com/guides/gta-6-radio-stations-songs/)
- **ref9** — [Vehicle exit gestures](https://gta6guide.help/e/gameplay-systems--leave-car-running)
- **ref10** — [PS5 buttons and menus](https://askpal.ca/guides/controls-ps5-xbox/)
- **ref11** — [Trigger pressure evidence and caveats](https://gta6smash.com/guides/gta-6-one-handed-shooting-half-press/)
- **ref12** — [FiveNine - TrueKeys current config](https://raw.githubusercontent.com/FiveNine/truekeys/main/config/truekeys.ini)
- **ref13** — [Zauuuid - alternate TrueKeys profile](https://github.com/Zauuuid/Vodka-Control/blob/main/ZauuuiD-GTA6-Controls/truekeys.ini)
- **ref14** — [LARP - Classic PC and pad mapping](https://github.com/Guernica4u/GTA6-PC-Port-Archive/blob/main/larp/docs/controls-and-input.md)
- **ref15** — [GTA Six Tools - vehicle help transcription](https://gtasix.tools/guides/gta-6-controls/)
- **research-F1** — Supplied GTA-VI-controller-check.md, F1. References ref1, ref2.
- **research-F2** — Supplied GTA-VI-controller-check.md, F2. References ref1, ref2, ref3, ref11.
- **research-F3** — Supplied GTA-VI-controller-check.md, F3. References ref1, ref4, ref5, ref12.
- **research-F4** — Supplied GTA-VI-controller-check.md, F4. References ref1, ref2, ref4, ref14.
- **research-F5** — Supplied GTA-VI-controller-check.md, F5. References ref1, ref2, ref10.
- **research-C1** — Supplied GTA-VI-controller-check.md, C1. References ref1, ref5, ref6, ref15.
- **research-C2** — Supplied GTA-VI-controller-check.md, C2. References ref1, ref2, ref6.
- **research-C3** — Supplied GTA-VI-controller-check.md, C3. References ref7, ref8, ref12.
- **research-C4** — Supplied GTA-VI-controller-check.md, C4. References ref1, ref9, ref15.
- **research-PC** — Supplied GTA-VI-controller-check.md, PC. References ref12, ref13, ref14.
- **research-controls** — Supplemental default control research relayed on 2026-12-25. References ref1, ref2, ref10.
- **ref16** — [AllThings.How - map, destination and marker](https://allthings.how/gta-6-open-map-set-destination-marker/)
- **ref17** — [XboxPlay - map zoom](https://xboxplay.games/gta-6/gta-6-how-to-zoom-in-and-out-of-map-ps5-xbox-77469)
- **research-map** — Read on 2026-12-26. References ref16, ref17.
- **ref18** — [The Click - Focus](https://www.theclick.gg/gta-6-focus-ability/)
- **ref19** — [GITM - Focus](https://gitm.gg/guides/gta-6-focus/)
- **ref20** — [GTA Playbook - weapon wheel](https://gtaplaybook.com/gta6/gameplay/the-weapon-wheel/)
- **ref21** — [GAMES.GG - radio](https://games.gg/grand-theft-auto-vi/guides/gta-6-how-to-turn-on-the-radio/)
- **ref22** — [GTASix.tools - controls](https://gtasix.tools/guides/gta-6-controls/)
- **research-radio** — Read on 2026-12-26. References ref21, ref22.
- **research-focus** — Read on 2026-12-26. References ref18, ref19.
- **research-wheel** — Read on 2026-12-26. Reference ref20.
- **research-melee** — Read on 2026-12-26. References ref1, ref10, ref15. The Classic control scheme may use another button.
- **research-cycle** — Supplemental bicycle controls relayed on 2026-12-25. References ref1, ref10.
- **car-projection** — Normal car candidate reused for a motorcycle pending a separate button check.
- **foot-projection** — On-foot button reused for a driver pending a separate check in a car.
- **menu-convention** — Conventional controller navigation chosen for a reversible preview. Check each menu, phone or map prompt.
- **research-steering** — Supplemental bicycle steering research relayed on 2026-12-25. Reference ref1.
- **owner-play** — Owner's first play session, 2026-12-26. PS5 Slim, firmware 14.40, PPSA38500 01.002.001. Feature observations only.
- **research-hotwire** — Hotwiring only. See mkb-global ea933e6 docs/GTA6.md and the TrueKeys audit section 10.10. The owner reported needing both sticks.
- **direct-pad** — Direct D-pad output in the prototype. The effect of each direction still needs checking in the game.
- **wheel-direction** — Directional pad navigation in the weapon wheel is a candidate. Check tray and variant changes separately.
- **research-scheme** — Names of the game's own texts on its page Control Scheme, calculated from their numbers in the owner's log of 2026-12-28. docs/INGAME-SETTINGS.md
- **scheme-projection** — From a button known elsewhere, or GTA V, for a situation the page Control Scheme shows without a text for it.

## Record a controller check

Use the unmodified game. Record the version, preset, seat, layer, prompt, gesture and result. Only the owner can verify a button. A report that a feature works leaves its button unknown until that button is identified. Keep each action scoped to the situation tested.

Edit [the data](../data/prompt-map.json) to change evidence. `owner_verified` needs source `owner`, the exact button, `build` and `observation`. `owner_reported` and `researched` need the source and a condition in `note`. An `assumed` button comes from the workbench, Xbox projection, menu conventions or another context. An `unknown` button is null with source `unobserved`. `+` joins simultaneous buttons.

Use `python3 tools/check_prompt_map.py build/kbm_probe --write` to regenerate both worksheets. Omit `--write` to detect drift. The checker compares the candidate layout with the scoped data. Use a Phase 6 probe. The notes sections survive regeneration.

## Buttons needing several pictures

Each entry below groups every use of one physical button in that context, including components of chords and actions in different layers. These are potential conflicts across situations, without any claim that the prompts appear together. Distinct triggers count even with identical artwork. Both layouts and alternate keys are listed in the full tables. Rebinding can split any shared group.

| Context | Button | Layer / action | Standard / Compact preferred pictures |
|---|---|---|---|
| gameplay | Circle | base/crouch · base/rest · weapon_wheel/wheel_drop | ctrl · backspace · ctrl |
| gameplay | Cross | base/jump · radio/radio_power · weapon_wheel/wheel_equip | space · mouse_left · space |
| gameplay | D-pad down | base/drop_weapon · base/radar · base/pad_down · weapon_wheel/wheel_variant_down | arrow_down · Z · arrow_down · arrow_down |
| gameplay | L1 | base/pick_up · base/inventory · base/holster · radio/previous_radio | tab:short · tab:hold · X · mouse_wheel_up |
| gameplay | L2 | base/aim · weapon_wheel/wheel_previous_item | mouse_right · mouse_wheel_up |
| gameplay | L3 | base/sprint · base/focus_mode | shift · caps |
| gameplay | R3 | base/focus_mode · base/ping · base/look_behind · aiming/aim_down_sight | caps · B · C · V |
| gameplay | D-pad left | base/radio_menu · base/pad_left · aiming/switch_shoulder · weapon_wheel/wheel_tray_left | arrow_left · arrow_left · X · arrow_left |
| gameplay | R1 | base/take_cover · base/quick_throw · radio/next_radio · weapon_wheel/wheel_next_view | Q · G · mouse_wheel_down · Q |
| gameplay | R2 | base/fire · no_gun/grab · weapon_wheel/wheel_next_item | mouse_left · R · mouse_wheel_down |
| gameplay | D-pad right | base/detonate · base/quick_use · base/pad_right · weapon_wheel/wheel_tray_right | T · arrow_right · arrow_right · arrow_right |
| gameplay | Square | base/reload · base/reply_negative · base/change_camera · radio/radio_episodes · weapon_wheel/wheel_pills | R · H · V · R · R |
| gameplay | Triangle | base/interact · base/enter_vehicle · weapon_wheel/wheel_adrenaline | E · F · F |
| gameplay | D-pad up | base/phone · base/pad_up · weapon_wheel/wheel_variant_up | N · arrow_up · arrow_up |
| vehicle | Circle | base/close_phone · base/headlights · base/duck · weapon_wheel/wheel_drop | ctrl · H · X · ctrl |
| vehicle | Cross | base/handbrake · radio/radio_power · weapon_wheel/wheel_equip | space · mouse_left · space |
| vehicle | D-pad down | base/radar · base/pad_down · weapon_wheel/wheel_variant_down | Z · arrow_down · arrow_down |
| vehicle | L1 | base/inventory · base/draw_weapon · radio/previous_radio | tab:hold · tab:short · mouse_wheel_up |
| vehicle | L3 | base/horn · base/focus_mode | G · caps |
| vehicle | R3 | base/focus_mode · base/look_behind | caps · C |
| vehicle | D-pad left | base/indicator_left · base/radio_menu · base/pad_left · weapon_wheel/wheel_tray_left | arrow_left · Q:hold · arrow_left · arrow_left |
| vehicle | R1 | base/fire · base/consume · radio/next_radio · weapon_wheel/wheel_next_view | mouse_left · Q:short · mouse_wheel_down · Q |
| vehicle | D-pad right | base/talk · base/indicator_right · base/pad_right · weapon_wheel/wheel_tray_right | E · arrow_right · arrow_right · arrow_right |
| vehicle | Square | base/change_camera · base/vehicle_melee · talking/reply_negative · radio/radio_episodes · weapon_wheel/wheel_pills | V · R · mouse_right · R · R |
| vehicle | D-pad up | base/phone · base/pad_up · weapon_wheel/wheel_variant_up | N · arrow_up · arrow_up |
| map | Circle | base/map · base/back | M · esc |
| map | Cross | base/select · base/set_waypoint | enter · mouse_left:click |
| motorcycle | Circle | base/close_phone · base/headlights · weapon_wheel/wheel_drop | backspace · H · ctrl |
| motorcycle | Cross | base/handbrake · radio/radio_power · weapon_wheel/wheel_equip | space · mouse_left · space |
| motorcycle | D-pad down | base/radar · base/pad_down · weapon_wheel/wheel_variant_down | Z · arrow_down · arrow_down |
| motorcycle | L1 | base/inventory · base/draw_weapon · radio/previous_radio | tab:hold · tab:short · mouse_wheel_up |
| motorcycle | L3 | base/horn · base/focus_mode | G · caps |
| motorcycle | R3 | base/focus_mode · base/look_behind | caps · C |
| motorcycle | D-pad left | base/indicator_left · base/radio_menu · base/pad_left · weapon_wheel/wheel_tray_left | arrow_left · Q:hold · arrow_left · arrow_left |
| motorcycle | R1 | base/fire · base/consume · radio/next_radio · weapon_wheel/wheel_next_view | mouse_left · Q:short · mouse_wheel_down · Q |
| motorcycle | D-pad right | base/talk · base/indicator_right · base/pad_right · weapon_wheel/wheel_tray_right | E · arrow_right · arrow_right · arrow_right |
| motorcycle | Square | base/change_camera · base/vehicle_melee · talking/reply_negative · radio/radio_episodes · weapon_wheel/wheel_pills | V · R · mouse_right · R · R |
| motorcycle | D-pad up | base/phone · base/pad_up · weapon_wheel/wheel_variant_up | N · arrow_up · arrow_up |
| boat | D-pad down | base/radar · base/pad_down · weapon_wheel/wheel_variant_down | Z · arrow_down · arrow_down |
| boat | R3 | base/focus_mode · base/look_behind | caps · C |
| boat | R2 | base/fire · weapon_wheel/wheel_equip | mouse_left · space |
| boat | D-pad right | base/talk · base/pad_right · weapon_wheel/wheel_tray_right | E · arrow_right · arrow_right |
| boat | Square | base/change_camera · talking/reply_negative | V · mouse_right |
| helicopter | Circle | base/close_phone · base/yaw_right · weapon_wheel/wheel_drop | backspace · E · ctrl |
| helicopter | D-pad down | base/radar · base/pad_down · weapon_wheel/wheel_variant_down | Z · arrow_down · arrow_down |
| helicopter | L1 | base/inventory · base/draw_weapon · radio/previous_radio | tab:hold · tab:short · mouse_wheel_up |
| helicopter | D-pad left | base/radio_menu · base/pad_left · weapon_wheel/wheel_tray_left | R · arrow_left · arrow_left |
| helicopter | R1 | base/fire · radio/next_radio · weapon_wheel/wheel_next_view | mouse_left · mouse_wheel_down · Q |
| helicopter | Square | base/change_camera · base/yaw_left · radio/radio_episodes · weapon_wheel/wheel_pills | V · Q · R · R |
| helicopter | D-pad up | base/phone · base/pad_up · weapon_wheel/wheel_variant_up | N · arrow_up · arrow_up |
| helicopter | Cross | radio/radio_power · weapon_wheel/wheel_equip | mouse_left · space |
| plane | Circle | base/close_phone · base/yaw_right · weapon_wheel/wheel_drop | backspace · E · ctrl |
| plane | D-pad down | base/radar · base/pad_down · weapon_wheel/wheel_variant_down | Z · arrow_down · arrow_down |
| plane | L1 | base/inventory · base/draw_weapon · radio/previous_radio | tab:hold · tab:short · mouse_wheel_up |
| plane | D-pad left | base/radio_menu · base/pad_left · weapon_wheel/wheel_tray_left | R · arrow_left · arrow_left |
| plane | R1 | base/fire · radio/next_radio · weapon_wheel/wheel_next_view | mouse_left · mouse_wheel_down · Q |
| plane | Square | base/change_camera · base/yaw_left · radio/radio_episodes · weapon_wheel/wheel_pills | V · Q · R · R |
| plane | D-pad up | base/phone · base/pad_up · weapon_wheel/wheel_variant_up | N · arrow_up · arrow_up |
| plane | Cross | radio/radio_power · weapon_wheel/wheel_equip | mouse_left · space |
| bicycle | Circle | base/close_phone · base/bicycle_hop · weapon_wheel/wheel_drop | backspace · space · ctrl |
| bicycle | Cross | base/sprint · weapon_wheel/wheel_equip | shift · space |
| bicycle | D-pad down | base/radar · base/pad_down · weapon_wheel/wheel_variant_down | Z · arrow_down · arrow_down |
| bicycle | L1 | base/inventory · base/draw_weapon | tab:hold · tab:short |
| bicycle | R1 | base/fire · weapon_wheel/wheel_next_view | mouse_left · Q |
| bicycle | Square | base/change_camera · base/vehicle_melee · weapon_wheel/wheel_pills | V · R · R |
| bicycle | D-pad up | base/phone · base/pad_up · weapon_wheel/wheel_variant_up | N · arrow_up · arrow_up |
| passenger | D-pad down | base/radar · base/pad_down · weapon_wheel/wheel_variant_down | Z · arrow_down · arrow_down |
| passenger | R2 | base/fire · weapon_wheel/wheel_equip | mouse_left · space |
| passenger | D-pad right | base/talk · base/pad_right · weapon_wheel/wheel_tray_right | E · arrow_right · arrow_right |
| passenger | Square | base/change_camera · talking/reply_negative | V · mouse_right |
| parachute | Cross | base/chute_deploy · radio/radio_power · weapon_wheel/wheel_equip | space · mouse_left · space |
| parachute | L1 | base/inventory · base/holster · radio/previous_radio | tab:hold · tab:short · mouse_wheel_up |
| parachute | R1 | base/fire · radio/next_radio · weapon_wheel/wheel_next_view | mouse_left · mouse_wheel_down · Q |
| parachute | Square | base/change_camera · radio/radio_episodes · weapon_wheel/wheel_pills | V · R · R |
| parachute | D-pad up | base/phone · base/pad_up · weapon_wheel/wheel_variant_up | N · arrow_up · arrow_up |

**Shared with the same preferred picture** until a binding changes.

- vehicle · Triangle — base/exit_vehicle, weapon_wheel/wheel_adrenaline → F
- motorcycle · Triangle — base/exit_vehicle, weapon_wheel/wheel_adrenaline → F
- boat · D-pad left — base/pad_left, weapon_wheel/wheel_tray_left → arrow_left
- boat · D-pad up — base/pad_up, weapon_wheel/wheel_variant_up → arrow_up
- helicopter · D-pad right — base/pad_right, weapon_wheel/wheel_tray_right → arrow_right
- helicopter · Triangle — base/exit_vehicle, weapon_wheel/wheel_adrenaline → F
- plane · D-pad right — base/pad_right, weapon_wheel/wheel_tray_right → arrow_right
- plane · Triangle — base/exit_vehicle, weapon_wheel/wheel_adrenaline → F
- bicycle · D-pad left — base/pad_left, weapon_wheel/wheel_tray_left → arrow_left
- bicycle · D-pad right — base/pad_right, weapon_wheel/wheel_tray_right → arrow_right
- bicycle · Triangle — base/exit_vehicle, weapon_wheel/wheel_adrenaline → F
- passenger · D-pad left — base/pad_left, weapon_wheel/wheel_tray_left → arrow_left
- passenger · D-pad up — base/pad_up, weapon_wheel/wheel_variant_up → arrow_up
- parachute · D-pad down — base/pad_down, weapon_wheel/wheel_variant_down → arrow_down
- parachute · D-pad left — base/radio_menu, base/pad_left, weapon_wheel/wheel_tray_left → arrow_left
- parachute · D-pad right — base/pad_right, weapon_wheel/wheel_tray_right → arrow_right
- parachute · Triangle — base/chute_detach, weapon_wheel/wheel_adrenaline → F

**Across all contexts**, one fixed picture would also have to cover the following variants.

- Circle — E, H, M, X, backspace, ctrl, esc, space
- Cross — enter, mouse_left, mouse_left:click, shift, space
- D-pad down — Z, arrow_down
- L1 — Q, X, mouse_wheel_up, tab:hold, tab:short
- L2 — Q, S, ctrl, mouse_right, mouse_wheel_down, mouse_wheel_up, page_up
- L3 — C, G, caps, shift
- R3 — B, C, V, caps
- D-pad left — Q:hold, R, X, arrow_left
- LeftStickDown — S, numpad_5 / K, numpad_5 / ctrl
- LeftStickUp — W, numpad_8 / I, numpad_8 / shift
- R1 — E, G, Q, Q:short, mouse_left, mouse_wheel_down
- R2 — E, R, W, mouse_left, mouse_wheel_down, mouse_wheel_up, page_down, shift, space
- D-pad right — E, T, arrow_right
- Square — H, Q, R, V, mouse_middle, mouse_right
- Triangle — E, F, Y
- D-pad up — N, arrow_up

## On foot (`gameplay`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `crouch` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | researched · research-controls · Crouch on foot. | F6 |
| Circle | `rest` | `Backspace` → `backspace` | `Backspace` → `backspace` | assumed · xbox | F6 |
| Cross | `jump` | `Space` → `space` | `Space` → `space` | researched · research-controls · Jump on foot. | F6 |
| D-pad down | `drop_weapon` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · xbox | S2 |
| D-pad down | `radar` | `Z` → `Z` | `Z` → `Z` | assumed · xbox | D1 |
| D-pad down | `pad_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| L1 | `pick_up` | `Tab:short` → `tab` | `Tab:short` → `tab` | researched · research-F3 · Tap only at a dropped gun prompt. Ordinary loot can require Triangle. Do not generalize. | F3 |
| L1 | `inventory` | `Tab:hold` → `tab` | `Tab:hold` → `tab` | researched · research-F3 · Hold for the wheel, point the right stick and release to select. | F3 |
| L1 | `holster` | `X` → `X` | `X` → `X` | researched · research-F3 · Tap away from a pickup prompt. May redraw. | F3 |
| L2 | `aim` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | researched · research-F2 · Hold with a weapon. | F2 |
| L3 | `sprint` | `LShift` → `shift` | `LShift` → `shift` | researched · research-controls · Click to run, then click again to sprint. Releasing Shift may not stop it. | F6 |
| L3 + R3 | `focus_mode` | `CapsLock` → `caps` | `CapsLock` → `caps` | researched · research-focus · Both at once. Slowing down combat needs a gun aimed and comes with Down to Earth. | D3 |
| D-pad left | `radio_menu` | `Left` → `arrow_left` | `Left` → `arrow_left` | researched · research-radio · Held, with headphones. | F10 |
| D-pad left | `pad_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| LeftStickDown | `move_back` | `S` → `S` | `S` → `S` | researched · research-F1 · Left stick movement. | F1 |
| LeftStickLeft | `move_left` | `A` → `A` | `A` → `A` | researched · research-F1 · Left stick movement. | F1 |
| LeftStickRight | `move_right` | `D` → `D` | `D` → `D` | researched · research-F1 · Left stick movement. | F1 |
| LeftStickUp | `move_forward` | `W` → `W` | `W` → `W` | researched · research-F1 · Left stick movement. | F1 |
| Options | `pause` | `Esc` → `esc`, `P` → `P` | `Esc` → `esc`, `P` → `P` | researched · research-F5 · Press to pause. | F5 |
| R1 | `take_cover` | `Q` → `Q` | `Q` → `Q` | researched · research-F2 · Tap for cover. | F2 |
| R1 | `quick_throw` | `G` → `G` | `G` → `G` | researched · research-F2 · only in aiming · Hold while aiming. Check priority against cover. | S2 |
| R2 | `fire` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | researched · research-F2 · Fire with a weapon. | F2 |
| R3 | `ping` | `B` → `B` | `B` → `B` | assumed · xbox | F9 |
| R3 | `look_behind` | `C` → `C`, `MMB` → `mouse_middle` | `C` → `C`, `MMB` → `mouse_middle` | researched · research-controls · Look behind on foot. | D1 |
| D-pad right | `detonate` | `T` → `T` | `T` → `T` | assumed · xbox | S2 |
| D-pad right | `quick_use` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · xbox | F9 |
| D-pad right | `pad_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| Square | `reload` | `R` → `R` | `R` → `R` | researched · research-F2 · Tap with room in the magazine and no competing prompt. | F2 |
| Square | `reply_negative` | `H` → `H` | `H` → `H` | assumed · xbox | F9 |
| Square | `change_camera` | `V` → `V` | `V` → `V` | assumed · xbox | D1 |
| Touchpad | `map` | `M` → `M` | `M` → `M` | researched · research-F5 · Press to open. | F5 |
| Triangle | `interact` | `E` → `E` | `E` → `E` | researched · research-F4 · Object prompt. Can compete with pickup and entry. | F4 |
| Triangle | `enter_vehicle` | `F` → `F` | `F` → `F` | researched · research-F4 · Entry prompt. Check nearby objects. | F4 |
| D-pad up | `phone` | `N` → `N` | `N` → `N` | researched · research-F5 · Tap. A hold may differ. | F5 |
| D-pad up | `pad_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| ? | `precise` | `Grave` → `grave` | `Grave` → `grave` | unknown · unobserved | F6 |
| ? | `melee` | `Mouse4` → `mouse_side_1` | `Mouse4` → `mouse_side_1` | unknown · unobserved | F8 |
| ? | `next_weapon` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S1 |
| ? | `previous_weapon` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S1 |
| ? | `weapon_unarmed` | `1` → `digit_1` | `1` → `digit_1` | unknown · unobserved | S2 |
| ? | `weapon_melee` | `2` → `digit_2` | `2` → `digit_2` | unknown · unobserved | S2 |
| ? | `weapon_sidearm` | `3` → `digit_3` | `3` → `digit_3` | unknown · unobserved | S2 |
| ? | `weapon_gadget` | `4` → `digit_4` | `4` → `digit_4` | unknown · unobserved | S2 |
| ? | `weapon_long` | `5` → `digit_5` | `5` → `digit_5` | unknown · unobserved | S2 |
| ? | `weapon_other` | `6` → `digit_6` | `6` → `digit_6` | unknown · unobserved | S2 |
| ? | `reply_positive` | `G` → `G` | `G` → `G` | unknown · unobserved | F9 |
| ? | `answer_phone` | `Up` → `arrow_up` | `Up` → `arrow_up` | unknown · unobserved | D1 |

### No gun in hand (`no_gun`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| R2 | `grab` | `R` → `R` | `R` → `R` | assumed · xbox | F8 |
| ? | `punch` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | unknown · unobserved | F8 |

### Aiming (`aiming`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| D-pad left | `switch_shoulder` | `X` → `X` | `X` → `X` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | F7 |
| R3 | `aim_down_sight` | `V` → `V` | `V` → `V` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | F7 |
| ? | `zoom_in` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | F7 |
| ? | `zoom_out` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | F7 |

### Radio menu (`radio`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Cross | `radio_power` | `LMB` → `mouse_left`, `Space` → `space` | `LMB` → `mouse_left`, `Space` → `space` | researched · research-radio · Radio open. | S3 |
| L1 | `previous_radio` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | researched · research-radio · Radio open. Direction pending confirmation. | F10 |
| R1 | `next_radio` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | researched · research-radio · Radio open. Direction pending confirmation. | F10 |
| Square | `radio_episodes` | `R` → `R` | `R` → `R` | researched · research-radio · Only in the On Demand row. | S3 |
| ? | `radio_category` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | S3 |

### Radio categories (`radio_categories`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| ? | `category_up` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S3 |
| ? | `category_down` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S3 |

### Weapon wheel (`weapon_wheel`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `wheel_drop` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | owner_reported · owner-session · Only with the weapon wheel open. The in-game effect still needs a check. | S1 |
| Cross | `wheel_equip` | `Space` → `space` | `Space` → `space` | researched · research-wheel · Only with the weapon wheel open. | S1 |
| D-pad down | `wheel_variant_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · wheel-direction | S1 |
| L2 | `wheel_previous_item` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | researched · research-wheel · Another gun in the same slot. Which of L2 and R2 is next is not stated. | S1 |
| D-pad left | `wheel_tray_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · wheel-direction | S1 |
| R1 | `wheel_next_view` | `Q` → `Q` | `Q` → `Q` | owner_reported · owner-session · Only with the weapon wheel open. A guide calls it the Items tab. | S1 |
| R2 | `wheel_next_item` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | researched · research-wheel · Another gun in the same slot. Which of L2 and R2 is next is not stated. | S1 |
| D-pad right | `wheel_tray_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · wheel-direction | S1 |
| Square | `wheel_pills` | `R` → `R` | `R` → `R` | owner_reported · owner-session · Healing item. Only with the weapon wheel open. | S1 |
| Triangle | `wheel_adrenaline` | `F` → `F` | `F` → `F` | owner_reported · owner-session · Healing item. Only with the weapon wheel open. | S1 |
| D-pad up | `wheel_variant_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · wheel-direction | S1 |
| ? | `wheel_stats` | `LShift` → `shift` | `LShift` → `shift` | unknown · unobserved | S1 |
| ? | `wheel_play_pause` | `C` → `C` | `C` → `C` | unknown · unobserved | S1 |

## Car (`vehicle`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `close_phone` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | owner_reported · owner-session · Close the phone as the driver of a car. With the phone closed, Circle also controls headlights. | C7 |
| Circle | `headlights` | `H` → `H` | `H` → `H` | researched · research-controls · Tap. A hold can duck. | C7 |
| Circle | `duck` | `X` → `X` | `X` → `X` | researched · research-controls · Hold. A tap can change the lights. | C7 |
| Cross | `handbrake` | `Space` → `space` | `Space` → `space` | researched · research-C2 · Car only. Motorcycle button unknown. | C2 |
| D-pad down | `radar` | `Z` → `Z` | `Z` → `Z` | assumed · xbox | D1 |
| D-pad down | `pad_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| L1 | `inventory` | `Tab:hold` → `tab` | `Tab:hold` → `tab` | researched · research-C1 · Hold for the wheel, select and release. | C1 |
| L1 | `draw_weapon` | `Tab:short` → `tab` | `Tab:short` → `tab` | researched · research-C1 · Tap to draw. Tap again to holster. | C1 |
| L2 | `brake` | `S` → `S` | `S` → `S` | researched · research-C2 · Brake or reverse. Do not assign aim here. | C2 |
| L3 | `horn` | `G` → `G` | `G` → `G` | researched · research-controls · Normal car horn. | C7 |
| L3 + R3 | `focus_mode` | `CapsLock` → `caps` | `CapsLock` → `caps` | researched · research-focus · One guide used it on a motorcycle. No report from a car. | D3 |
| D-pad left | `indicator_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | C7 |
| D-pad left | `radio_menu` | `Q:hold` → `Q` | `Q:hold` → `Q` | researched · research-C3 · Hold, then release to keep the selection. | C3 |
| D-pad left | `pad_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| LeftStickLeft | `steer_left` | `A` → `A` | `A` → `A` | researched · research-C2 · Left stick. | C2 |
| LeftStickRight | `steer_right` | `D` → `D` | `D` → `D` | researched · research-C2 · Left stick. | C2 |
| Options | `pause` | `Esc` → `esc`, `P` → `P` | `Esc` → `esc`, `P` → `P` | assumed · foot-projection | D2 |
| R1 | `fire` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | researched · research-C1 · Normal car driver with weapon drawn. Conflicts with earlier R2 assumption. | C5 |
| R1 | `consume` | `Q:short` → `Q` | `Q:short` → `Q` | owner_reported · owner-session · Food and drink at the wheel. With a weapon drawn R1 shoots. | C7 |
| R2 | `accelerate` | `W` → `W` | `W` → `W` | researched · research-C2 · Analog throttle. | C2 |
| R3 | `look_behind` | `C` → `C`, `MMB` → `mouse_middle` | `C` → `C`, `MMB` → `mouse_middle` | assumed · foot-projection | D1 |
| D-pad right | `talk` | `E` → `E` | `E` → `E` | assumed · xbox | D4 |
| D-pad right | `indicator_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | C7 |
| D-pad right | `pad_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| Square | `change_camera` | `V` → `V` | `V` → `V` | assumed · xbox | D1 |
| Square | `vehicle_melee` | `R` → `R` | `R` → `R` | researched · research-melee · Hits with the car door. Reload is not established. | C7 |
| Touchpad | `map` | `M` → `M` | `M` → `M` | assumed · foot-projection | D2 |
| Triangle | `exit_vehicle` | `F` → `F` | `F` → `F` | researched · research-C4 · Tap at a stop. | C4 |
| D-pad up | `phone` | `N` → `N` | `N` → `N` | assumed · foot-projection | D2 |
| D-pad up | `pad_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| ? | `precise` | `Grave` → `grave` | `Grave` → `grave` | unknown · unobserved | D5 |
| ? | `aim` | Unbound | Unbound | unknown · unobserved | C5 |
| ? | `next_weapon` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S1 |
| ? | `previous_weapon` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S1 |
| ? | `answer_phone` | `Up` → `arrow_up` | `Up` → `arrow_up` | unknown · unobserved | D1 |
| ? | `boost` | `B` → `B` | `B` → `B` | unknown · unobserved | C7 |
| ? | `arm_up` | `Kp8` → `numpad_8` | `I` → `I` | unknown · unobserved | S4 |
| ? | `arm_down` | `Kp5` → `numpad_5` | `K` → `K` | unknown · unobserved | S4 |
| ? | `next_radio` | `Period` → `period` | `Period` → `period` | unknown · unobserved | C6 |
| ? | `previous_radio` | `Comma` → `comma` | `Comma` → `comma` | unknown · unobserved | C6 |
| ? | `pressure` | `LAlt` → `alt` | `LAlt` → `alt` | unknown · unobserved | D5 |

### Talking from a vehicle (`talking`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Square | `reply_negative` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | assumed · xbox | D4 |
| ? | `reply_positive` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | unknown · unobserved | D4 |

### Radio menu (`radio`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Cross | `radio_power` | `LMB` → `mouse_left`, `Space` → `space` | `LMB` → `mouse_left`, `Space` → `space` | researched · research-C3 · Toggle inside Radio. | S3 |
| L1 | `previous_radio` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | researched · research-C3 · Radio focused. Direction pending confirmation. | C3 |
| R1 | `next_radio` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | researched · research-C3 · Radio focused. Direction pending confirmation. | C3 |
| Square | `radio_episodes` | `R` → `R` | `R` → `R` | researched · research-radio · Only in the On Demand row. | S3 |
| ? | `radio_category` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | S3 |

### Radio categories (`radio_categories`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| ? | `category_up` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S3 |
| ? | `category_down` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S3 |

### Weapon wheel (`weapon_wheel`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `wheel_drop` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | owner_reported · owner-session · Only with the weapon wheel open. The in-game effect still needs a check. | S1 |
| Cross | `wheel_equip` | `Space` → `space` | `Space` → `space` | owner_reported · owner-session · On the page of items, such as the helmet. Only with the weapon wheel open. | S1 |
| D-pad down | `wheel_variant_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · wheel-direction | S1 |
| D-pad left | `wheel_tray_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · wheel-direction | S1 |
| R1 | `wheel_next_view` | `Q` → `Q` | `Q` → `Q` | owner_reported · owner-session · Only with the weapon wheel open. A guide calls it the Items tab. | S1 |
| D-pad right | `wheel_tray_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · wheel-direction | S1 |
| Square | `wheel_pills` | `R` → `R` | `R` → `R` | owner_reported · owner-session · Healing item. Only with the weapon wheel open. | S1 |
| Triangle | `wheel_adrenaline` | `F` → `F` | `F` → `F` | owner_reported · owner-session · Healing item. Only with the weapon wheel open. | S1 |
| D-pad up | `wheel_variant_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · wheel-direction | S1 |
| ? | `wheel_next_item` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | unknown · unobserved | S1 |
| ? | `wheel_previous_item` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | unknown · unobserved | S1 |
| ? | `wheel_stats` | `LShift` → `shift` | `LShift` → `shift` | unknown · unobserved | S1 |
| ? | `wheel_play_pause` | `C` → `C` | `C` → `C` | unknown · unobserved | S1 |

## Menu (`menu`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `back` | `Esc` → `esc`, `RMB` → `mouse_right`, `Backspace` → `backspace`, `LCtrl` → `ctrl` | `Esc` → `esc`, `RMB` → `mouse_right`, `Backspace` → `backspace`, `LCtrl` → `ctrl` | assumed · menu-convention | P2 |
| Cross | `select` | `LMB` → `mouse_left`, `Enter` → `enter`, `Space` → `space` | `LMB` → `mouse_left`, `Enter` → `enter`, `Space` → `space` | assumed · menu-convention | P2 |
| D-pad down | `nav_down` | `Down` → `arrow_down`, `S` → `S` | `Down` → `arrow_down`, `S` → `S` | assumed · menu-convention | P2 |
| L1 | `tab_left` | `Q` → `Q` | `Q` → `Q` | owner_reported · owner-session · Switch tabs in the menu. | P2 |
| L2 | `sub_tab_left` | `PageUp` → `page_up` | `PageUp` → `page_up` | assumed · menu-convention | P2 |
| L3 | `map_recentre` | `C` → `C` | `C` → `C` | researched · research-map · The pause menu opens on the map. | P2 |
| D-pad left | `nav_left` | `Left` → `arrow_left`, `A` → `A` | `Left` → `arrow_left`, `A` → `A` | assumed · menu-convention | P2 |
| R1 | `tab_right` | `E` → `E` | `E` → `E` | owner_reported · owner-session · Switch tabs in the menu. | P2 |
| R2 | `sub_tab_right` | `PageDown` → `page_down` | `PageDown` → `page_down` | assumed · menu-convention | P2 |
| R3 | `map_flat_view` | `V` → `V` | `V` → `V` | researched · research-map · The pause menu opens on the map. | P2 |
| D-pad right | `nav_right` | `Right` → `arrow_right`, `D` → `D` | `Right` → `arrow_right`, `D` → `D` | assumed · menu-convention | P2 |
| Square | `menu_option` | `R` → `R` | `R` → `R` | owner_reported · owner-session · Photo Studio in the pause menu shows Square. | P2 |
| Triangle | `menu_extra` | `Y` → `Y`, `Tab` → `tab` | `Y` → `Y`, `Tab` → `tab` | assumed · menu-convention | P2 |
| D-pad up | `nav_up` | `Up` → `arrow_up`, `W` → `W` | `Up` → `arrow_up`, `W` → `W` | assumed · menu-convention | P2 |
| ? | `menu_delete` | `Delete` → `delete` | `Delete` → `delete` | unknown · unobserved | P2 |
| ? | `scroll_up` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | P2 |
| ? | `scroll_down` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | P2 |

## Map (`map`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `map` | `M` → `M` | `M` → `M` | researched · research-map · Close the map. Whether the touchpad closes it too is unknown. | P3 |
| Circle | `back` | `Esc` → `esc`, `RMB` → `mouse_right`, `Backspace` → `backspace`, `LCtrl` → `ctrl` | `Esc` → `esc`, `RMB` → `mouse_right`, `Backspace` → `backspace`, `LCtrl` → `ctrl` | researched · research-map · Close the map. | P3 |
| Cross | `select` | `Enter` → `enter`, `Space` → `space` | `Enter` → `enter`, `Space` → `space` | researched · research-map · Set the destination under the ring. | P3 |
| Cross | `set_waypoint` | `LMB:click` → `mouse_left` | `LMB:click` → `mouse_left` | researched · research-map · Set the destination under the ring. | P3 |
| D-pad down | `nav_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · menu-convention | P3 |
| L1 | `tab_left` | `Q` → `Q`, `Mouse4` → `mouse_side_1` | `Q` → `Q`, `Mouse4` → `mouse_side_1` | researched · research-map · Map, Brief and Progress. | P3 |
| L2 | `zoom_out` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | researched · research-map · One source only. | P3 |
| L3 | `map_recentre` | `C` → `C` | `C` → `C` | researched · research-map · One source only. | P3 |
| D-pad left | `nav_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · menu-convention | P3 |
| LeftStickDown | `pan_down` | `S` → `S` | `S` → `S` | researched · research-map · Moves the map under a ring in the middle. | P3 |
| LeftStickLeft | `pan_left` | `A` → `A` | `A` → `A` | researched · research-map · Moves the map under a ring in the middle. | P3 |
| LeftStickRight | `pan_right` | `D` → `D` | `D` → `D` | researched · research-map · Moves the map under a ring in the middle. | P3 |
| LeftStickUp | `pan_up` | `W` → `W` | `W` → `W` | researched · research-map · Moves the map under a ring in the middle. | P3 |
| R1 | `tab_right` | `E` → `E`, `Mouse5` → `mouse_side_2` | `E` → `E`, `Mouse5` → `mouse_side_2` | researched · research-map · Map, Brief and Progress. | P3 |
| R2 | `zoom_in` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | researched · research-map · One source only. | P3 |
| R3 | `map_flat_view` | `V` → `V` | `V` → `V` | researched · research-map · Flat or 3D. The owner's map shows R3. | P3 |
| D-pad right | `nav_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · menu-convention | P3 |
| Square | `map_marker` | `MMB` → `mouse_middle`, `R` → `R` | `MMB` → `mouse_middle`, `R` → `R` | researched · research-map · Add a marker, without a route. | P3 |
| D-pad up | `nav_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · menu-convention | P3 |
| ? | `menu_extra` | `Y` → `Y`, `Tab` → `tab` | `Y` → `Y`, `Tab` → `tab` | unknown · unobserved | P3 |
| ? | `drag_map` | `LMB:drag` → `mouse_left` | `LMB:drag` → `mouse_left` | unknown · unobserved | P3 |

## Minigame (`minigame`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `minigame_exit` | `LCtrl` → `ctrl`, `Backspace` → `backspace` | `LCtrl` → `ctrl`, `Backspace` → `backspace` | assumed · menu-convention | S7 |
| Cross | `minigame_confirm` | `Space` → `space`, `Enter` → `enter` | `Space` → `space`, `Enter` → `enter` | assumed · menu-convention | S7 |
| LeftStickDown | `minigame_down` | `S` → `S`, `Down` → `arrow_down` | `S` → `S`, `Down` → `arrow_down` | researched · research-hotwire · The owner needed both sticks for hotwiring on 01.002.001. Check this direction in the game. | S7 |
| LeftStickLeft | `minigame_left` | `A` → `A`, `Left` → `arrow_left` | `A` → `A`, `Left` → `arrow_left` | researched · research-hotwire · The owner needed both sticks for hotwiring on 01.002.001. Check this direction in the game. | S7 |
| LeftStickRight | `minigame_right` | `D` → `D`, `Right` → `arrow_right` | `D` → `D`, `Right` → `arrow_right` | researched · research-hotwire · The owner needed both sticks for hotwiring on 01.002.001. Check this direction in the game. | S7 |
| LeftStickUp | `minigame_up` | `W` → `W`, `Up` → `arrow_up` | `W` → `W`, `Up` → `arrow_up` | researched · research-hotwire · The owner needed both sticks for hotwiring on 01.002.001. Check this direction in the game. | S7 |
| Options | `pause` | `Esc` → `esc`, `P` → `P` | `Esc` → `esc`, `P` → `P` | assumed · menu-convention | S7 |
| ? | `precise` | `Grave` → `grave` | `Grave` → `grave` | unknown · unobserved | S7 |
| ? | `pressure` | `LAlt` → `alt` | `LAlt` → `alt` | unknown · unobserved | S7 |
| ? | `minigame_primary` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | unknown · unobserved | S7 |
| ? | `minigame_secondary` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | S7 |
| ? | `minigame_option` | `R` → `R` | `R` → `R` | unknown · unobserved | S7 |
| ? | `minigame_extra` | `E` → `E` | `E` → `E` | unknown · unobserved | S7 |
| ? | `minigame_previous` | `Tab` → `tab` | `Tab` → `tab` | unknown · unobserved | S7 |
| ? | `minigame_next` | `Q` → `Q` | `Q` → `Q` | unknown · unobserved | S7 |
| ? | `minigame_press_left` | `LShift` → `shift` | `LShift` → `shift` | unknown · unobserved | S7 |
| ? | `minigame_press_right` | `C` → `C` | `C` → `C` | unknown · unobserved | S7 |
| ? | `minigame_reel` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S7 |
| ? | `minigame_unreel` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S7 |
| ? | `minigame_abort` | `X` → `X` | `X` → `X` | unknown · unobserved | S7 |
| ? | `minigame_recentre` | `MMB` → `mouse_middle` | `MMB` → `mouse_middle` | unknown · unobserved | S7 |

## Motorcycle (`motorcycle`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `close_phone` | `Backspace` → `backspace` | `Backspace` → `backspace` | assumed · scheme-projection | V12 |
| Circle | `headlights` | `H` → `H` | `H` → `H` | assumed · scheme-projection | V4 |
| Cross | `handbrake` | `Space` → `space` | `Space` → `space` | assumed · scheme-projection | V5 |
| D-pad down | `radar` | `Z` → `Z` | `Z` → `Z` | assumed · xbox | D1 |
| D-pad down | `pad_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| L1 | `inventory` | `Tab:hold` → `tab` | `Tab:hold` → `tab` | assumed · scheme-projection | V1 |
| L1 | `draw_weapon` | `Tab:short` → `tab` | `Tab:short` → `tab` | assumed · scheme-projection | V1 |
| L2 | `brake` | `S` → `S` | `S` → `S` | assumed · scheme-projection | V3 |
| L3 | `horn` | `G` → `G` | `G` → `G` | assumed · scheme-projection | V4 |
| L3 + R3 | `focus_mode` | `CapsLock` → `caps` | `CapsLock` → `caps` | assumed · scheme-projection | D3 |
| D-pad left | `indicator_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · scheme-projection | V5 |
| D-pad left | `radio_menu` | `Q:hold` → `Q` | `Q:hold` → `Q` | assumed · scheme-projection | V10 |
| D-pad left | `pad_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| LeftStickDown | `lean_back` | `Kp5` → `numpad_5`, `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | assumed · scheme-projection | V6 |
| LeftStickLeft | `steer_left` | `A` → `A` | `A` → `A` | assumed · scheme-projection | V3 |
| LeftStickRight | `steer_right` | `D` → `D` | `D` → `D` | assumed · scheme-projection | V3 |
| LeftStickUp | `lean_forward` | `Kp8` → `numpad_8`, `LShift` → `shift` | `LShift` → `shift` | assumed · scheme-projection | V6 |
| Options | `pause` | `Esc` → `esc`, `P` → `P` | `Esc` → `esc`, `P` → `P` | assumed · scheme-projection | D2 |
| R1 | `fire` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | assumed · scheme-projection | V2 |
| R1 | `consume` | `Q:short` → `Q` | `Q:short` → `Q` | assumed · scheme-projection | V13 |
| R2 | `accelerate` | `W` → `W` | `W` → `W` | assumed · scheme-projection | V3 |
| R3 | `look_behind` | `C` → `C`, `MMB` → `mouse_middle` | `C` → `C`, `MMB` → `mouse_middle` | assumed · scheme-projection | D1 |
| D-pad right | `talk` | `E` → `E` | `E` → `E` | assumed · xbox | D4 |
| D-pad right | `indicator_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · scheme-projection | V5 |
| D-pad right | `pad_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| Square | `change_camera` | `V` → `V` | `V` → `V` | assumed · xbox | D1 |
| Square | `vehicle_melee` | `R` → `R` | `R` → `R` | researched · research-melee · Kicks whoever is beside. Reload is not established. | V5 |
| Touchpad | `map` | `M` → `M` | `M` → `M` | assumed · scheme-projection | D2 |
| Triangle | `exit_vehicle` | `F` → `F` | `F` → `F` | assumed · scheme-projection | V2 |
| D-pad up | `phone` | `N` → `N` | `N` → `N` | assumed · scheme-projection | D2 |
| D-pad up | `pad_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| ? | `precise` | `Grave` → `grave` | `Grave` → `grave` | unknown · unobserved | D5 |
| ? | `aim` | Unbound | Unbound | unknown · unobserved | V2 |
| ? | `next_weapon` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S1 |
| ? | `previous_weapon` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S1 |
| ? | `answer_phone` | `Up` → `arrow_up` | `Up` → `arrow_up` | unknown · unobserved | D1 |
| ? | `next_radio` | `Period` → `period` | `Period` → `period` | unknown · unobserved | V10 |
| ? | `previous_radio` | `Comma` → `comma` | `Comma` → `comma` | unknown · unobserved | V10 |
| ? | `pressure` | `LAlt` → `alt` | `LAlt` → `alt` | unknown · unobserved | D5 |

### Talking from a vehicle (`talking`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Square | `reply_negative` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | assumed · xbox | D4 |
| ? | `reply_positive` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | unknown · unobserved | D4 |

### Radio menu (`radio`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Cross | `radio_power` | `LMB` → `mouse_left`, `Space` → `space` | `LMB` → `mouse_left`, `Space` → `space` | assumed · scheme-projection | S3 |
| L1 | `previous_radio` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | assumed · scheme-projection | V10 |
| R1 | `next_radio` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | assumed · scheme-projection | V10 |
| Square | `radio_episodes` | `R` → `R` | `R` → `R` | assumed · scheme-projection | S3 |
| ? | `radio_category` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | S3 |

### Radio categories (`radio_categories`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| ? | `category_up` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S3 |
| ? | `category_down` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S3 |

### Weapon wheel (`weapon_wheel`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `wheel_drop` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | assumed · scheme-projection | S1 |
| Cross | `wheel_equip` | `Space` → `space` | `Space` → `space` | assumed · scheme-projection | S1 |
| D-pad down | `wheel_variant_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · wheel-direction | S1 |
| D-pad left | `wheel_tray_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · wheel-direction | S1 |
| R1 | `wheel_next_view` | `Q` → `Q` | `Q` → `Q` | assumed · scheme-projection | S1 |
| D-pad right | `wheel_tray_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · wheel-direction | S1 |
| Square | `wheel_pills` | `R` → `R` | `R` → `R` | assumed · scheme-projection | S1 |
| Triangle | `wheel_adrenaline` | `F` → `F` | `F` → `F` | assumed · scheme-projection | S1 |
| D-pad up | `wheel_variant_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · wheel-direction | S1 |
| ? | `wheel_next_item` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | unknown · unobserved | S1 |
| ? | `wheel_previous_item` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | unknown · unobserved | S1 |
| ? | `wheel_stats` | `LShift` → `shift` | `LShift` → `shift` | unknown · unobserved | S1 |
| ? | `wheel_play_pause` | `C` → `C` | `C` → `C` | unknown · unobserved | S1 |

## Boat (`boat`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| D-pad down | `radar` | `Z` → `Z` | `Z` → `Z` | assumed · xbox | D1 |
| D-pad down | `pad_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| L1 | `inventory` | `Tab:hold` → `tab` | `Tab:hold` → `tab` | assumed · xbox | V1 |
| L3 + R3 | `focus_mode` | `CapsLock` → `caps` | `CapsLock` → `caps` | assumed · xbox | D3 |
| D-pad left | `pad_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| R2 | `fire` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | assumed · xbox | V2 |
| R3 | `look_behind` | `C` → `C`, `MMB` → `mouse_middle` | `C` → `C`, `MMB` → `mouse_middle` | assumed · xbox | D1 |
| D-pad right | `talk` | `E` → `E` | `E` → `E` | assumed · xbox | D4 |
| D-pad right | `pad_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| Square | `change_camera` | `V` → `V` | `V` → `V` | assumed · xbox | D1 |
| D-pad up | `pad_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| ? | `precise` | `Grave` → `grave` | `Grave` → `grave` | unknown · unobserved | D5 |
| ? | `aim` | Unbound | Unbound | unknown · unobserved | V2 |
| ? | `draw_weapon` | `Tab:short` → `tab` | `Tab:short` → `tab` | unknown · unobserved | V1 |
| ? | `next_weapon` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S1 |
| ? | `previous_weapon` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S1 |
| ? | `phone` | `N` → `N` | `N` → `N` | unknown · unobserved | D2 |
| ? | `close_phone` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | unknown · unobserved | V12 |
| ? | `answer_phone` | `Up` → `arrow_up` | `Up` → `arrow_up` | unknown · unobserved | D1 |
| ? | `map` | `M` → `M` | `M` → `M` | unknown · unobserved | D2 |
| ? | `pause` | `Esc` → `esc`, `P` → `P` | `Esc` → `esc`, `P` → `P` | unknown · unobserved | D2 |
| ? | `accelerate` | `W` → `W` | `W` → `W` | unknown · unobserved | V3 |
| ? | `brake` | `S` → `S` | `S` → `S` | unknown · unobserved | V3 |
| ? | `steer_left` | `A` → `A` | `A` → `A` | unknown · unobserved | V3 |
| ? | `steer_right` | `D` → `D` | `D` → `D` | unknown · unobserved | V3 |
| ? | `sharp_turn` | `Space` → `space` | `Space` → `space` | unknown · unobserved | V7 |
| ? | `exit_vehicle` | `F` → `F` | `F` → `F` | unknown · unobserved | V2 |
| ? | `horn` | `G` → `G` | `G` → `G` | unknown · unobserved | V4 |
| ? | `headlights` | `H` → `H` | `H` → `H` | unknown · unobserved | V4 |
| ? | `strafe_left` | `R` → `R` | `R` → `R` | unknown · unobserved | V7 |
| ? | `strafe_right` | `X` → `X` | `X` → `X` | unknown · unobserved | V7 |
| ? | `radio_menu` | `Q:hold` → `Q` | `Q:hold` → `Q` | unknown · unobserved | V10 |
| ? | `next_radio` | `Period` → `period` | `Period` → `period` | unknown · unobserved | V10 |
| ? | `previous_radio` | `Comma` → `comma` | `Comma` → `comma` | unknown · unobserved | V10 |
| ? | `pressure` | `LAlt` → `alt` | `LAlt` → `alt` | unknown · unobserved | D5 |

### Talking from a vehicle (`talking`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Square | `reply_negative` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | assumed · xbox | D4 |
| ? | `reply_positive` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | unknown · unobserved | D4 |

### Radio menu (`radio`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| ? | `next_radio` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | V10 |
| ? | `previous_radio` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | V10 |
| ? | `radio_power` | `LMB` → `mouse_left`, `Space` → `space` | `LMB` → `mouse_left`, `Space` → `space` | unknown · unobserved | S3 |
| ? | `radio_episodes` | `R` → `R` | `R` → `R` | unknown · unobserved | S3 |
| ? | `radio_category` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | S3 |

### Radio categories (`radio_categories`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| ? | `category_up` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S3 |
| ? | `category_down` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S3 |

### Weapon wheel (`weapon_wheel`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| D-pad down | `wheel_variant_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · wheel-direction | S1 |
| D-pad left | `wheel_tray_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · wheel-direction | S1 |
| R2 | `wheel_equip` | `Space` → `space` | `Space` → `space` | assumed · workbench | S1 |
| D-pad right | `wheel_tray_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · wheel-direction | S1 |
| D-pad up | `wheel_variant_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · wheel-direction | S1 |
| ? | `wheel_next_item` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | unknown · unobserved | S1 |
| ? | `wheel_previous_item` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | unknown · unobserved | S1 |
| ? | `wheel_pills` | `R` → `R` | `R` → `R` | unknown · unobserved | S1 |
| ? | `wheel_adrenaline` | `F` → `F` | `F` → `F` | unknown · unobserved | S1 |
| ? | `wheel_next_view` | `Q` → `Q` | `Q` → `Q` | unknown · unobserved | S1 |
| ? | `wheel_drop` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | unknown · unobserved | S1 |
| ? | `wheel_stats` | `LShift` → `shift` | `LShift` → `shift` | unknown · unobserved | S1 |
| ? | `wheel_play_pause` | `C` → `C` | `C` → `C` | unknown · unobserved | S1 |

## Helicopter (`helicopter`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `close_phone` | `Backspace` → `backspace` | `Backspace` → `backspace` | assumed · scheme-projection | V12 |
| Circle | `yaw_right` | `E` → `E` | `E` → `E` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| D-pad down | `radar` | `Z` → `Z` | `Z` → `Z` | assumed · xbox | D1 |
| D-pad down | `pad_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| L1 | `inventory` | `Tab:hold` → `tab` | `Tab:hold` → `tab` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V11 |
| L1 | `draw_weapon` | `Tab:short` → `tab` | `Tab:short` → `tab` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V11 |
| L2 | `throttle_down` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| L3 | `landing_gear` | `G` → `G` | `G` → `G` | assumed · scheme-projection | S5 |
| D-pad left | `radio_menu` | `R` → `R`, `Left` → `arrow_left` | `R` → `R`, `Left` → `arrow_left` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V10 |
| D-pad left | `pad_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| LeftStickDown | `pitch_up` | `S` → `S`, `Kp5` → `numpad_5` | `S` → `S` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| LeftStickLeft | `roll_left` | `A` → `A`, `Kp4` → `numpad_4` | `A` → `A` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| LeftStickRight | `roll_right` | `D` → `D`, `Kp6` → `numpad_6` | `D` → `D` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| LeftStickUp | `pitch_down` | `W` → `W`, `Kp8` → `numpad_8` | `W` → `W` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| Options | `pause` | `Esc` → `esc`, `P` → `P` | `Esc` → `esc`, `P` → `P` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D2 |
| R1 | `fire` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V2 |
| R2 | `throttle_up` | `LShift` → `shift` | `LShift` → `shift` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| R3 | `look_behind` | `C` → `C`, `MMB` → `mouse_middle` | `C` → `C`, `MMB` → `mouse_middle` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D1 |
| D-pad right | `pad_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| Square | `change_camera` | `V` → `V` | `V` → `V` | assumed · xbox | D1 |
| Square | `yaw_left` | `Q` → `Q` | `Q` → `Q` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| Touchpad | `map` | `M` → `M` | `M` → `M` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D2 |
| Triangle | `exit_vehicle` | `F` → `F` | `F` → `F` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V2 |
| D-pad up | `phone` | `N` → `N` | `N` → `N` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D2 |
| D-pad up | `pad_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| ? | `aim` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | V2 |
| ? | `next_weapon` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S1 |
| ? | `previous_weapon` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S1 |
| ? | `answer_phone` | `Up` → `arrow_up` | `Up` → `arrow_up` | unknown · unobserved | D1 |
| ? | `next_radio` | `Period` → `period` | `Period` → `period` | unknown · unobserved | V10 |
| ? | `previous_radio` | `Comma` → `comma` | `Comma` → `comma` | unknown · unobserved | V10 |
| ? | `target_left` | `Kp7` → `numpad_7` | `U` → `U` | unknown · unobserved | S5 |
| ? | `target_right` | `Kp9` → `numpad_9` | `O` → `O` | unknown · unobserved | S5 |
| ? | `flight_mode` | Unbound | Unbound | unknown · unobserved | S5 |

### Radio menu (`radio`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Cross | `radio_power` | `LMB` → `mouse_left`, `Space` → `space` | `LMB` → `mouse_left`, `Space` → `space` | assumed · scheme-projection | S3 |
| L1 | `previous_radio` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | assumed · scheme-projection | V10 |
| R1 | `next_radio` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | assumed · scheme-projection | V10 |
| Square | `radio_episodes` | `R` → `R` | `R` → `R` | assumed · scheme-projection | S3 |
| ? | `radio_category` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | S3 |

### Radio categories (`radio_categories`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| ? | `category_up` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S3 |
| ? | `category_down` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S3 |

### Weapon wheel (`weapon_wheel`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `wheel_drop` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | assumed · scheme-projection | S1 |
| Cross | `wheel_equip` | `Space` → `space` | `Space` → `space` | assumed · scheme-projection | S1 |
| D-pad down | `wheel_variant_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · wheel-direction | S1 |
| D-pad left | `wheel_tray_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · wheel-direction | S1 |
| R1 | `wheel_next_view` | `Q` → `Q` | `Q` → `Q` | assumed · scheme-projection | S1 |
| D-pad right | `wheel_tray_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · wheel-direction | S1 |
| Square | `wheel_pills` | `R` → `R` | `R` → `R` | assumed · scheme-projection | S1 |
| Triangle | `wheel_adrenaline` | `F` → `F` | `F` → `F` | assumed · scheme-projection | S1 |
| D-pad up | `wheel_variant_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · wheel-direction | S1 |
| ? | `wheel_next_item` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | unknown · unobserved | S1 |
| ? | `wheel_previous_item` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | unknown · unobserved | S1 |
| ? | `wheel_stats` | `LShift` → `shift` | `LShift` → `shift` | unknown · unobserved | S1 |
| ? | `wheel_play_pause` | `C` → `C` | `C` → `C` | unknown · unobserved | S1 |

## Plane (`plane`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `close_phone` | `Backspace` → `backspace` | `Backspace` → `backspace` | assumed · scheme-projection | V12 |
| Circle | `yaw_right` | `E` → `E` | `E` → `E` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| D-pad down | `radar` | `Z` → `Z` | `Z` → `Z` | assumed · xbox | D1 |
| D-pad down | `pad_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| L1 | `inventory` | `Tab:hold` → `tab` | `Tab:hold` → `tab` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V11 |
| L1 | `draw_weapon` | `Tab:short` → `tab` | `Tab:short` → `tab` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V11 |
| L2 | `throttle_down` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| L3 | `landing_gear` | `G` → `G` | `G` → `G` | assumed · scheme-projection | S5 |
| D-pad left | `radio_menu` | `R` → `R`, `Left` → `arrow_left` | `R` → `R`, `Left` → `arrow_left` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V10 |
| D-pad left | `pad_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| LeftStickDown | `pitch_up` | `S` → `S`, `Kp5` → `numpad_5` | `S` → `S` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| LeftStickLeft | `roll_left` | `A` → `A`, `Kp4` → `numpad_4` | `A` → `A` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| LeftStickRight | `roll_right` | `D` → `D`, `Kp6` → `numpad_6` | `D` → `D` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| LeftStickUp | `pitch_down` | `W` → `W`, `Kp8` → `numpad_8` | `W` → `W` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| Options | `pause` | `Esc` → `esc`, `P` → `P` | `Esc` → `esc`, `P` → `P` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D2 |
| R1 | `fire` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V2 |
| R2 | `throttle_up` | `LShift` → `shift` | `LShift` → `shift` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| R3 | `look_behind` | `C` → `C`, `MMB` → `mouse_middle` | `C` → `C`, `MMB` → `mouse_middle` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D1 |
| D-pad right | `pad_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| Square | `change_camera` | `V` → `V` | `V` → `V` | assumed · xbox | D1 |
| Square | `yaw_left` | `Q` → `Q` | `Q` → `Q` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S5 |
| Touchpad | `map` | `M` → `M` | `M` → `M` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D2 |
| Triangle | `exit_vehicle` | `F` → `F` | `F` → `F` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V2 |
| D-pad up | `phone` | `N` → `N` | `N` → `N` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D2 |
| D-pad up | `pad_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| ? | `aim` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | V2 |
| ? | `next_weapon` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S1 |
| ? | `previous_weapon` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S1 |
| ? | `answer_phone` | `Up` → `arrow_up` | `Up` → `arrow_up` | unknown · unobserved | D1 |
| ? | `next_radio` | `Period` → `period` | `Period` → `period` | unknown · unobserved | V10 |
| ? | `previous_radio` | `Comma` → `comma` | `Comma` → `comma` | unknown · unobserved | V10 |
| ? | `target_left` | `Kp7` → `numpad_7` | `U` → `U` | unknown · unobserved | S5 |
| ? | `target_right` | `Kp9` → `numpad_9` | `O` → `O` | unknown · unobserved | S5 |
| ? | `flight_mode` | Unbound | Unbound | unknown · unobserved | S5 |

### Radio menu (`radio`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Cross | `radio_power` | `LMB` → `mouse_left`, `Space` → `space` | `LMB` → `mouse_left`, `Space` → `space` | assumed · scheme-projection | S3 |
| L1 | `previous_radio` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | assumed · scheme-projection | V10 |
| R1 | `next_radio` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | assumed · scheme-projection | V10 |
| Square | `radio_episodes` | `R` → `R` | `R` → `R` | assumed · scheme-projection | S3 |
| ? | `radio_category` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | S3 |

### Radio categories (`radio_categories`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| ? | `category_up` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S3 |
| ? | `category_down` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S3 |

### Weapon wheel (`weapon_wheel`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `wheel_drop` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | assumed · scheme-projection | S1 |
| Cross | `wheel_equip` | `Space` → `space` | `Space` → `space` | assumed · scheme-projection | S1 |
| D-pad down | `wheel_variant_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · wheel-direction | S1 |
| D-pad left | `wheel_tray_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · wheel-direction | S1 |
| R1 | `wheel_next_view` | `Q` → `Q` | `Q` → `Q` | assumed · scheme-projection | S1 |
| D-pad right | `wheel_tray_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · wheel-direction | S1 |
| Square | `wheel_pills` | `R` → `R` | `R` → `R` | assumed · scheme-projection | S1 |
| Triangle | `wheel_adrenaline` | `F` → `F` | `F` → `F` | assumed · scheme-projection | S1 |
| D-pad up | `wheel_variant_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · wheel-direction | S1 |
| ? | `wheel_next_item` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | unknown · unobserved | S1 |
| ? | `wheel_previous_item` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | unknown · unobserved | S1 |
| ? | `wheel_stats` | `LShift` → `shift` | `LShift` → `shift` | unknown · unobserved | S1 |
| ? | `wheel_play_pause` | `C` → `C` | `C` → `C` | unknown · unobserved | S1 |

## Bicycle (`bicycle`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `close_phone` | `Backspace` → `backspace` | `Backspace` → `backspace` | assumed · scheme-projection | V12 |
| Circle | `bicycle_hop` | `Space` → `space` | `Space` → `space` | researched · research-cycle · Bunny hop. | V8 |
| Cross | `sprint` | `LShift` → `shift` | `LShift` → `shift` | researched · research-cycle · Sprint while cycling. | V8 |
| D-pad down | `radar` | `Z` → `Z` | `Z` → `Z` | assumed · xbox | D1 |
| D-pad down | `pad_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| L1 | `inventory` | `Tab:hold` → `tab` | `Tab:hold` → `tab` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V1 |
| L1 | `draw_weapon` | `Tab:short` → `tab` | `Tab:short` → `tab` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V1 |
| L2 | `brake` | `S` → `S` | `S` → `S` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V3 |
| L3 | `bicycle_bell` | `G` → `G` | `G` → `G` | researched · research-cycle · Ring the bell. | V8 |
| D-pad left | `pad_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| LeftStickDown | `lean_back` | `Kp5` → `numpad_5` | `K` → `K` | assumed · scheme-projection | V6 |
| LeftStickLeft | `steer_left` | `A` → `A` | `A` → `A` | researched · research-steering · Left stick steering. Check lean separately. | V3 |
| LeftStickRight | `steer_right` | `D` → `D` | `D` → `D` | researched · research-steering · Left stick steering. Check lean separately. | V3 |
| LeftStickUp | `lean_forward` | `Kp8` → `numpad_8` | `I` → `I` | assumed · scheme-projection | V6 |
| Options | `pause` | `Esc` → `esc`, `P` → `P` | `Esc` → `esc`, `P` → `P` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D2 |
| R1 | `fire` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | V2 |
| R2 | `accelerate` | `W` → `W` | `W` → `W` | researched · research-cycle · Pedal. | V3 |
| R3 | `look_behind` | `C` → `C`, `MMB` → `mouse_middle` | `C` → `C`, `MMB` → `mouse_middle` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D1 |
| D-pad right | `pad_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| Square | `change_camera` | `V` → `V` | `V` → `V` | assumed · xbox | D1 |
| Square | `vehicle_melee` | `R` → `R` | `R` → `R` | researched · research-melee · Kicks whoever is beside. Reload is not established. | V8 |
| Touchpad | `map` | `M` → `M` | `M` → `M` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D2 |
| Triangle | `exit_vehicle` | `F` → `F` | `F` → `F` | researched · research-cycle · Dismount. | V2 |
| D-pad up | `phone` | `N` → `N` | `N` → `N` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | D2 |
| D-pad up | `pad_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| ? | `precise` | `Grave` → `grave` | `Grave` → `grave` | unknown · unobserved | V8 |
| ? | `aim` | Unbound | Unbound | unknown · unobserved | V2 |
| ? | `next_weapon` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S1 |
| ? | `previous_weapon` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S1 |
| ? | `answer_phone` | `Up` → `arrow_up` | `Up` → `arrow_up` | unknown · unobserved | D1 |
| ? | `rear_brake` | `Q` → `Q` | `Q` → `Q` | unknown · unobserved | V8 |

### Weapon wheel (`weapon_wheel`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `wheel_drop` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | assumed · scheme-projection | S1 |
| Cross | `wheel_equip` | `Space` → `space` | `Space` → `space` | assumed · scheme-projection | S1 |
| D-pad down | `wheel_variant_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · wheel-direction | S1 |
| D-pad left | `wheel_tray_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · wheel-direction | S1 |
| R1 | `wheel_next_view` | `Q` → `Q` | `Q` → `Q` | assumed · scheme-projection | S1 |
| D-pad right | `wheel_tray_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · wheel-direction | S1 |
| Square | `wheel_pills` | `R` → `R` | `R` → `R` | assumed · scheme-projection | S1 |
| Triangle | `wheel_adrenaline` | `F` → `F` | `F` → `F` | assumed · scheme-projection | S1 |
| D-pad up | `wheel_variant_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · wheel-direction | S1 |
| ? | `wheel_next_item` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | unknown · unobserved | S1 |
| ? | `wheel_previous_item` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | unknown · unobserved | S1 |
| ? | `wheel_stats` | `LShift` → `shift` | `LShift` → `shift` | unknown · unobserved | S1 |
| ? | `wheel_play_pause` | `C` → `C` | `C` → `C` | unknown · unobserved | S1 |

## Passenger (`passenger`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| D-pad down | `radar` | `Z` → `Z` | `Z` → `Z` | assumed · xbox | D1 |
| D-pad down | `pad_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| L1 | `inventory` | `Tab:hold` → `tab` | `Tab:hold` → `tab` | assumed · xbox | V1 |
| D-pad left | `pad_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| R2 | `fire` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | assumed · xbox | V2 |
| R3 | `look_behind` | `C` → `C`, `MMB` → `mouse_middle` | `C` → `C`, `MMB` → `mouse_middle` | assumed · xbox | D1 |
| D-pad right | `talk` | `E` → `E` | `E` → `E` | assumed · xbox | D4 |
| D-pad right | `pad_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| Square | `change_camera` | `V` → `V` | `V` → `V` | assumed · xbox | D1 |
| D-pad up | `pad_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · direct-pad · Sends the D-pad button itself. | D1 |
| ? | `aim` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | V2 |
| ? | `draw_weapon` | `Tab:short` → `tab` | `Tab:short` → `tab` | unknown · unobserved | V1 |
| ? | `next_weapon` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S1 |
| ? | `previous_weapon` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S1 |
| ? | `reply_positive` | `G` → `G` | `G` → `G` | unknown · unobserved | V9 |
| ? | `phone` | `N` → `N` | `N` → `N` | unknown · unobserved | D2 |
| ? | `answer_phone` | `Up` → `arrow_up` | `Up` → `arrow_up` | unknown · unobserved | D1 |
| ? | `map` | `M` → `M` | `M` → `M` | unknown · unobserved | D2 |
| ? | `pause` | `Esc` → `esc`, `P` → `P` | `Esc` → `esc`, `P` → `P` | unknown · unobserved | D2 |
| ? | `exit_vehicle` | `F` → `F` | `F` → `F` | unknown · unobserved | V2 |
| ? | `change_seat` | `H` → `H` | `H` → `H` | unknown · unobserved | V9 |
| ? | `emergency_stop` | `X` → `X` | `X` → `X` | unknown · unobserved | V9 |
| ? | `radio_menu` | `Q:hold` → `Q` | `Q:hold` → `Q` | unknown · unobserved | V10 |
| ? | `next_radio` | `Period` → `period` | `Period` → `period` | unknown · unobserved | V10 |
| ? | `previous_radio` | `Comma` → `comma` | `Comma` → `comma` | unknown · unobserved | V10 |

### Talking from a vehicle (`talking`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Square | `reply_negative` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | assumed · xbox | D4 |
| ? | `reply_positive` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | unknown · unobserved | D4 |

### Radio menu (`radio`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| ? | `next_radio` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | V10 |
| ? | `previous_radio` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | V10 |
| ? | `radio_power` | `LMB` → `mouse_left`, `Space` → `space` | `LMB` → `mouse_left`, `Space` → `space` | unknown · unobserved | S3 |
| ? | `radio_episodes` | `R` → `R` | `R` → `R` | unknown · unobserved | S3 |
| ? | `radio_category` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | S3 |

### Radio categories (`radio_categories`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| ? | `category_up` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S3 |
| ? | `category_down` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S3 |

### Weapon wheel (`weapon_wheel`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| D-pad down | `wheel_variant_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · wheel-direction | S1 |
| D-pad left | `wheel_tray_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · wheel-direction | S1 |
| R2 | `wheel_equip` | `Space` → `space` | `Space` → `space` | assumed · workbench | S1 |
| D-pad right | `wheel_tray_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · wheel-direction | S1 |
| D-pad up | `wheel_variant_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · wheel-direction | S1 |
| ? | `wheel_next_item` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | unknown · unobserved | S1 |
| ? | `wheel_previous_item` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | unknown · unobserved | S1 |
| ? | `wheel_pills` | `R` → `R` | `R` → `R` | unknown · unobserved | S1 |
| ? | `wheel_adrenaline` | `F` → `F` | `F` → `F` | unknown · unobserved | S1 |
| ? | `wheel_next_view` | `Q` → `Q` | `Q` → `Q` | unknown · unobserved | S1 |
| ? | `wheel_drop` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | unknown · unobserved | S1 |
| ? | `wheel_stats` | `LShift` → `shift` | `LShift` → `shift` | unknown · unobserved | S1 |
| ? | `wheel_play_pause` | `C` → `C` | `C` → `C` | unknown · unobserved | S1 |

## Parachute (`parachute`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Cross | `chute_deploy` | `Space` → `space` | `Space` → `space` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| D-pad down | `pad_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · direct-pad · Sends the D-pad button itself. | S6 |
| L1 | `inventory` | `Tab:hold` → `tab` | `Tab:hold` → `tab` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| L1 | `holster` | `Tab:short` → `tab` | `Tab:short` → `tab` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| L2 | `chute_brake_left` | `Q` → `Q` | `Q` → `Q` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| D-pad left | `radio_menu` | `Left` → `arrow_left` | `Left` → `arrow_left` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| D-pad left | `pad_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · direct-pad · Sends the D-pad button itself. | S6 |
| LeftStickDown | `chute_back` | `S` → `S` | `S` → `S` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| LeftStickLeft | `chute_left` | `A` → `A` | `A` → `A` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| LeftStickRight | `chute_right` | `D` → `D` | `D` → `D` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| LeftStickUp | `chute_forward` | `W` → `W` | `W` → `W` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| Options | `pause` | `Esc` → `esc`, `P` → `P` | `Esc` → `esc`, `P` → `P` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| R1 | `fire` | `LMB` → `mouse_left` | `LMB` → `mouse_left` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| R2 | `chute_brake_right` | `E` → `E` | `E` → `E` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| R3 | `look_behind` | `C` → `C`, `MMB` → `mouse_middle` | `C` → `C`, `MMB` → `mouse_middle` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| D-pad right | `pad_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · direct-pad · Sends the D-pad button itself. | S6 |
| Square | `change_camera` | `V` → `V` | `V` → `V` | assumed · xbox | S6 |
| Touchpad | `map` | `M` → `M` | `M` → `M` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| Triangle | `chute_detach` | `F` → `F` | `F` → `F` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| D-pad up | `phone` | `N` → `N` | `N` → `N` | researched · research-scheme · On the game's own page for this situation. Not pressed yet to see it. | S6 |
| D-pad up | `pad_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · direct-pad · Sends the D-pad button itself. | S6 |

### Radio menu (`radio`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Cross | `radio_power` | `LMB` → `mouse_left`, `Space` → `space` | `LMB` → `mouse_left`, `Space` → `space` | assumed · scheme-projection | S8 |
| L1 | `previous_radio` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | assumed · scheme-projection | S8 |
| R1 | `next_radio` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | assumed · scheme-projection | S8 |
| Square | `radio_episodes` | `R` → `R` | `R` → `R` | assumed · scheme-projection | S8 |
| ? | `radio_category` | `RMB` → `mouse_right` | `RMB` → `mouse_right` | unknown · unobserved | S8 |

### Radio categories (`radio_categories`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| ? | `category_up` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | S8 |
| ? | `category_down` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | S8 |

### Weapon wheel (`weapon_wheel`)

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `wheel_drop` | `LCtrl` → `ctrl` | `LCtrl` → `ctrl` | assumed · scheme-projection | S8 |
| Cross | `wheel_equip` | `Space` → `space` | `Space` → `space` | assumed · scheme-projection | S8 |
| D-pad down | `wheel_variant_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · scheme-projection | S8 |
| D-pad left | `wheel_tray_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · scheme-projection | S8 |
| R1 | `wheel_next_view` | `Q` → `Q` | `Q` → `Q` | assumed · scheme-projection | S8 |
| D-pad right | `wheel_tray_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · scheme-projection | S8 |
| Square | `wheel_pills` | `R` → `R` | `R` → `R` | assumed · scheme-projection | S8 |
| Triangle | `wheel_adrenaline` | `F` → `F` | `F` → `F` | assumed · scheme-projection | S8 |
| D-pad up | `wheel_variant_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · scheme-projection | S8 |
| ? | `wheel_next_item` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | `WheelDown` → `mouse_wheel_down`, `LMB` → `mouse_left`, `E` → `E` | unknown · unobserved | S8 |
| ? | `wheel_previous_item` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | `WheelUp` → `mouse_wheel_up`, `RMB` → `mouse_right` | unknown · unobserved | S8 |
| ? | `wheel_stats` | `LShift` → `shift` | `LShift` → `shift` | unknown · unobserved | S8 |
| ? | `wheel_play_pause` | `C` → `C` | `C` → `C` | unknown · unobserved | S8 |

## Phone (`phone`)

### Base

| Button | Action | Standard | Compact | Status · source | Check |
|---|---|---|---|---|---|
| Circle | `back` | `Esc` → `esc`, `RMB` → `mouse_right`, `Backspace` → `backspace`, `LCtrl` → `ctrl` | `Esc` → `esc`, `RMB` → `mouse_right`, `Backspace` → `backspace`, `LCtrl` → `ctrl` | assumed · menu-convention | P1 |
| Cross | `select` | `LMB` → `mouse_left`, `Enter` → `enter`, `Space` → `space` | `LMB` → `mouse_left`, `Enter` → `enter`, `Space` → `space` | assumed · menu-convention | P1 |
| D-pad down | `nav_down` | `Down` → `arrow_down` | `Down` → `arrow_down` | assumed · menu-convention | P1 |
| D-pad left | `nav_left` | `Left` → `arrow_left` | `Left` → `arrow_left` | assumed · menu-convention | P1 |
| D-pad right | `nav_right` | `Right` → `arrow_right` | `Right` → `arrow_right` | assumed · menu-convention | P1 |
| D-pad up | `nav_up` | `Up` → `arrow_up` | `Up` → `arrow_up` | assumed · menu-convention | P1 |
| ? | `move_forward` | `W` → `W` | `W` → `W` | unknown · unobserved | P1 |
| ? | `move_left` | `A` → `A` | `A` → `A` | unknown · unobserved | P1 |
| ? | `move_back` | `S` → `S` | `S` → `S` | unknown · unobserved | P1 |
| ? | `move_right` | `D` → `D` | `D` → `D` | unknown · unobserved | P1 |
| ? | `phone` | `N` → `N` | `N` → `N` | unknown · unobserved | P1 |
| ? | `scroll_up` | `WheelUp` → `mouse_wheel_up` | `WheelUp` → `mouse_wheel_up` | unknown · unobserved | P1 |
| ? | `scroll_down` | `WheelDown` → `mouse_wheel_down` | `WheelDown` → `mouse_wheel_down` | unknown · unobserved | P1 |

<!-- Owner notes below this line survive --write -->

## Owner notes

| Build | Context / layer | Icon | Tap or hold | Action text and result | Other prompts |
|---|---|---|---|---|---|
| | | | | | |
