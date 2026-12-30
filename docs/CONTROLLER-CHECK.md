# Controller check

**Back up your saves first.** Use your own controller in the unmodified game, version `01.002.001` or `01.003.001`. Leave the USB diagnostic closed. Use a fresh sheet for each build and control preset.

[Open the offline worksheet](../ui/web/controller-check.html) in Firefox. You can copy the HTML file by itself. Check the game version and local date, then enter the control preset. Choose **Print** for a blank one-page first pass or for the current group with notes.

Open **Evidence** on any row for the existing candidates, source IDs and conflicting observations. These come from [the prompt map](PROMPT-MAP.md#sources). The editable columns are for a fresh test on this build. `researched` refers to the supplied draft, which was not tested on this build.

## First pass

Start in a parked car as the driver. **Try L1 first.** Tap once, reset the starting state, then hold and release. Repeat on foot. Include the vehicle, seat, item, open menu or wheel and the exact prompt. Note whether the action starts on press, while held or on release. For a combination, use `+` for buttons pressed together and give the order for a sequence.

For **S1**, start with several weapons available. Test each direction with the wheel closed. Check whether gadgets or thrown items are skipped. If the only way you found was the wheel, record how you opened it, which stick selected a slot and how you confirmed or cancelled. Keep the car result separate from the on-foot result.

Leave a field empty if you did not try it. If you tried it and saw no change, write that down. Every row starts **untested**. Entering text marks it **notes** for review. One observation never confirms other actions or contexts.

| ID | Where | What to do | What to note | Button / stick | Tap | Hold / release | Status |
|---|---|---|---|---|---|---|---|
| C1 | Car | Park as the driver. Tap L1, then try a hold. | Vehicle, seat, starting weapon and release effect. | | | | untested |
| F3 | On foot | Repeat L1 on foot by an item. Try pickup and holster. | Prompt, item, wheel stick and release effect. | | | | untested |
| S1 | On foot | With the wheel closed, try next and previous weapon. | Button for each, skipped items or wheel only. | | | | untested |
| S1 | Car | With the wheel closed, try next and previous weapon. | Button for each, skipped items or wheel only. | | | | untested |
| C2 | Car | Start, steer both ways, brake and use the handbrake. | Stick, half and full pulls, reverse and combinations. | | | | untested |
| C3 | Car | Open radio. Step both ways, then close it. | Opener, stick, station buttons and release. | | | | untested |
| C4 | Car | Stop, then try leaving the car. | Exit prompt and when you leave the seat. | | | | untested |
| F1 | On foot | Walk in four directions. Look both ways and up/down. | Stick for each, directions and inversion. | | | | untested |
| F2 | On foot | Aim, fire, reload and take cover separately. | Half and full pulls, shared buttons and cues. | | | | untested |
| F4 | On foot | Use an object, then try entering a car. | Both prompts. Compare with pickup in F3. | | | | untested |
| F5 | On foot | Open phone, map and pause separately from play. | Button for each, touchpad press or swipe. | | | | untested |
| P2 | Menu | Navigate, select, go back and switch tabs. | D-pad or stick, repeat and both tab buttons. | | | | untested |
| P3 | Map | Pan, zoom both ways, set a waypoint and leave. | Map stick, drag modifier, zoom and back. | | | | untested |
| P1 | Phone | Navigate, select, scroll both ways and close. | Buttons, repeat and movement with phone up. | | | | untested |

<details>
<summary>Evidence by situation</summary>

**C1 · Car**

- owner_reported · owner-session · Tap Tab to draw or holster. Check aim after drawing, and release the wheel with and without a selection.
- researched · research-C1 · Normal car driver only. A drawn weapon may aim automatically. Use the right stick. L2 is the brake, so there is no separate aim button established here.
- researched · research-C1 · inventory → L1. Hold for the wheel, select and release.
- researched · research-C1 · draw_weapon → L1. Tap to draw. Tap again to holster.
- owner_reported · owner-report · L1 tap and hold differed in a vehicle. Build, seat and exact outcomes were not recorded.

**F3 · On foot**

- owner_reported · owner-session · Tap Tab for general pickup for now. Hold Tab for the weapon wheel. A pickup prompt may require a different controller button depending on the item.
- researched · research-F3 · Ordinary loot often uses Triangle. A dropped gun can show L1. Test both near a vehicle, and whether holding L1 also picks up the gun.
- researched · research-PC · The two TrueKeys PC profiles handle interaction differently. Neither establishes the console control.
- researched · research-F3 · pick_up → L1. Tap only at a dropped gun prompt. Ordinary loot can require Triangle. Do not generalize.
- researched · research-F3 · inventory → L1. Hold for the wheel, point the right stick and release to select.
- researched · research-F3 · holster → L1. Tap away from a pickup prompt. May redraw.

**S1 · On foot**

- unknown · unobserved · No direct next or previous weapon button established. A PC scroll binding cannot settle this.
- assumed · workbench · The old R2 wheel equip guess conflicts with selection on release. Observe cancel and release without moving the stick.
- researched · research-controls · Triangle may swap weapons while aiming. This is separate from direct next or previous weapon controls.
- researched · research-wheel · weapon_wheel/wheel_next_item → R2. Another gun in the same slot. Which of L2 and R2 is next is not stated.
- researched · research-wheel · weapon_wheel/wheel_previous_item → L2. Another gun in the same slot. Which of L2 and R2 is next is not stated.
- researched · research-wheel · weapon_wheel/wheel_equip → Cross. Only with the weapon wheel open.
- owner_reported · owner-session · weapon_wheel/wheel_pills → Square. Healing item. Only with the weapon wheel open.
- owner_reported · owner-session · weapon_wheel/wheel_adrenaline → Triangle. Healing item. Only with the weapon wheel open.
- owner_reported · owner-session · weapon_wheel/wheel_next_view → R1. Only with the weapon wheel open. A guide calls it the Items tab.
- owner_reported · owner-session · weapon_wheel/wheel_drop → Circle. Only with the weapon wheel open. The in-game effect still needs a check.
- assumed · wheel-direction · weapon_wheel/wheel_tray_left → D-pad left
- assumed · wheel-direction · weapon_wheel/wheel_tray_right → D-pad right
- assumed · wheel-direction · weapon_wheel/wheel_variant_up → D-pad up
- assumed · wheel-direction · weapon_wheel/wheel_variant_down → D-pad down
- unknown · unobserved · 4 unmapped.

**S1 · Car**

- unknown · unobserved · No direct next or previous weapon button established. A PC scroll binding cannot settle this.
- assumed · workbench · The old R2 wheel equip guess conflicts with selection on release. Observe cancel and release without moving the stick.
- owner_reported · owner-session · weapon_wheel/wheel_equip → Cross. On the page of items, such as the helmet. Only with the weapon wheel open.
- owner_reported · owner-session · weapon_wheel/wheel_pills → Square. Healing item. Only with the weapon wheel open.
- owner_reported · owner-session · weapon_wheel/wheel_adrenaline → Triangle. Healing item. Only with the weapon wheel open.
- owner_reported · owner-session · weapon_wheel/wheel_next_view → R1. Only with the weapon wheel open. A guide calls it the Items tab.
- owner_reported · owner-session · weapon_wheel/wheel_drop → Circle. Only with the weapon wheel open. The in-game effect still needs a check.
- assumed · wheel-direction · weapon_wheel/wheel_tray_left → D-pad left
- assumed · wheel-direction · weapon_wheel/wheel_tray_right → D-pad right
- assumed · wheel-direction · weapon_wheel/wheel_variant_up → D-pad up
- assumed · wheel-direction · weapon_wheel/wheel_variant_down → D-pad down
- unknown · unobserved · 6 unmapped.

**C2 · Car**

- researched · research-C2 · Preserve analog driving controls. No pressure curve measured.
- researched · research-C2 · accelerate → R2. Analog throttle.
- researched · research-C2 · brake → L2. Brake or reverse. Do not assign aim here.
- researched · research-C2 · steer_left → LeftStickLeft. Left stick.
- researched · research-C2 · steer_right → LeftStickRight. Left stick.
- researched · research-C2 · handbrake → Cross. Car only. Motorcycle button unknown.

**C3 · Car**

- owner_reported · owner-session · Hold Q for the radio and release to close. A tap of Q is R1, to eat and drink.
- researched · research-C3 · Highlight Radio with the right stick if needed. Confirm station directions and focus. A tap of Left may signal a turn.
- researched · research-C3 · radio_menu → D-pad left. Hold, then release to keep the selection.
- researched · research-C3 · radio/next_radio → R1. Radio focused. Direction pending confirmation.
- researched · research-C3 · radio/previous_radio → L1. Radio focused. Direction pending confirmation.

**C4 · Car**

- researched · research-C4 · A hold while moving may request a stop first. A double tap may leave the engine running. Verify only the normal exit here.
- researched · research-C4 · exit_vehicle → Triangle. Tap at a stop.

**F1 · On foot**

- researched · research-F1 · Right stick turns and tilts the camera. Check inversion separately.
- owner_reported · owner-play · 2026-12-26, 01.002.001. WASD movement and mouse camera worked. The mouse felt a little slow.
- researched · research-F1 · move_forward → LeftStickUp. Left stick movement.
- researched · research-F1 · move_left → LeftStickLeft. Left stick movement.
- researched · research-F1 · move_back → LeftStickDown. Left stick movement.
- researched · research-F1 · move_right → LeftStickRight. Left stick movement.

**F2 · On foot**

- owner_reported · owner-session · No special partial-trigger shot observed. Use full fire. Keep adjustable pressure for driving and minigames.
- researched · research-F2 · Square can have other uses at a prompt. Reports on partial pulls differ. No measured trigger thresholds.
- owner_reported · owner-play · 2026-12-26, 01.002.001. Aiming worked. Firing, reloading and cover were not confirmed by this report.
- researched · research-F2 · reload → Square. Tap with room in the magazine and no competing prompt.
- researched · research-F2 · take_cover → R1. Tap for cover.
- researched · research-F2 · fire → R2. Fire with a weapon.
- researched · research-F2 · aim → L2. Hold with a weapon.

**F4 · On foot**

- owner_reported · owner-session · E stays for other interactions. Compare a dropped gun, cash and a prompt beside a vehicle.
- researched · research-F4 · Unarmed L2 can focus on a person. Triangle is shared, so record the actual prompt and competing actions.
- researched · research-F4 · interact → Triangle. Object prompt. Can compete with pickup and entry.
- researched · research-F4 · enter_vehicle → Triangle. Entry prompt. Check nearby objects.

**F5 · On foot**

- researched · research-F5 · phone → D-pad up. Tap. A hold may differ.
- researched · research-F5 · map → Touchpad. Press to open.
- researched · research-F5 · pause → Options. Press to pause.

**P2 · Menu**

- assumed · menu-convention · select → Cross
- assumed · menu-convention · back → Circle
- assumed · menu-convention · nav_up → D-pad up
- assumed · menu-convention · nav_left → D-pad left
- assumed · menu-convention · nav_down → D-pad down
- assumed · menu-convention · nav_right → D-pad right
- owner_reported · owner-session · tab_left → L1. Switch tabs in the menu.
- owner_reported · owner-session · tab_right → R1. Switch tabs in the menu.
- assumed · menu-convention · sub_tab_left → L2
- assumed · menu-convention · sub_tab_right → R2
- owner_reported · owner-session · menu_option → Square. Photo Studio in the pause menu shows Square.
- assumed · menu-convention · menu_extra → Triangle
- researched · research-map · map_recentre → L3. The pause menu opens on the map.
- researched · research-map · map_flat_view → R3. The pause menu opens on the map.
- unknown · unobserved · 3 unmapped.

**P3 · Map**

- researched · research-map · map → Circle. Close the map. Whether the touchpad closes it too is unknown.
- researched · research-map · select → Cross. Set the destination under the ring.
- researched · research-map · back → Circle. Close the map.
- assumed · menu-convention · nav_up → D-pad up
- assumed · menu-convention · nav_left → D-pad left
- assumed · menu-convention · nav_down → D-pad down
- assumed · menu-convention · nav_right → D-pad right
- researched · research-map · tab_left → L1. Map, Brief and Progress.
- researched · research-map · tab_right → R1. Map, Brief and Progress.
- researched · research-map · pan_up → LeftStickUp. Moves the map under a ring in the middle.
- researched · research-map · pan_left → LeftStickLeft. Moves the map under a ring in the middle.
- researched · research-map · pan_down → LeftStickDown. Moves the map under a ring in the middle.
- researched · research-map · pan_right → LeftStickRight. Moves the map under a ring in the middle.
- researched · research-map · zoom_in → R2. One source only.
- researched · research-map · zoom_out → L2. One source only.
- researched · research-map · set_waypoint → Cross. Set the destination under the ring.
- researched · research-map · map_marker → Square. Add a marker, without a route.
- researched · research-map · map_recentre → L3. One source only.
- researched · research-map · map_flat_view → R3. Flat or 3D. The owner's map shows R3.
- unknown · unobserved · 2 unmapped.

**P1 · Phone**

- assumed · menu-convention · select → Cross
- assumed · menu-convention · back → Circle
- assumed · menu-convention · nav_up → D-pad up
- assumed · menu-convention · nav_left → D-pad left
- assumed · menu-convention · nav_down → D-pad down
- assumed · menu-convention · nav_right → D-pad right
- unknown · unobserved · 7 unmapped.

</details>

## Save and share

The page saves edits in this browser for this file path when storage is available. **Export JSON** before moving the page or switching browsers. Send the JSON file for review. It contains the version, date, preset and all groups, including untested rows. Use **Import JSON** to resume from that file. Export current notes before replacing a draft. If storage is blocked, rely on the exported file.

The [prompt map](PROMPT-MAP.md) links all 566 situations to these check IDs. Match the ID, context, layer and exact action before recording evidence for `PadLayout`. F1 camera movement is a note only. Neither filling the page nor importing a file changes a binding.

## Optional checks

Use the group selector in the page for these checks. Record each seat and vehicle separately. Read any delete prompt without confirming it.

<details>
<summary>Other vehicles</summary>

| ID | Where | What to do | What to note | Button / stick | Tap | Hold / release | Status |
|---|---|---|---|---|---|---|---|
| S1 | Motorcycle | With the wheel closed, try next and previous weapon. | Button for each, skipped items or wheel only. | | | | untested |
| S1 | Boat | With the wheel closed, try next and previous weapon. | Button for each, skipped items or wheel only. | | | | untested |
| S1 | Bicycle | With the wheel closed, try next and previous weapon. | Button for each, skipped items or wheel only. | | | | untested |
| S1 | Passenger | With the wheel closed, try next and previous weapon. | Button for each, skipped items or wheel only. | | | | untested |
| S1 | Helicopter | With the wheel closed, try next and previous weapon. | Button for each, skipped items or wheel only. | | | | untested |
| S1 | Plane | With the wheel closed, try next and previous weapon. | Button for each, skipped items or wheel only. | | | | untested |
| V1 | Motorcycle | Repeat the L1 tap, hold and release comparison in each role reached. Record each outcome separately. | Vehicle, seat, starting state and all three outcomes. | | | | untested |
| V1 | Boat | Repeat the L1 tap, hold and release comparison in each role reached. Record each outcome separately. | Vehicle, seat, starting state and all three outcomes. | | | | untested |
| V1 | Bicycle | Repeat the L1 tap, hold and release comparison in each role reached. Record each outcome separately. | Vehicle, seat, starting state and all three outcomes. | | | | untested |
| V1 | Passenger | Repeat the L1 tap, hold and release comparison in each role reached. Record each outcome separately. | Vehicle, seat, starting state and all three outcomes. | | | | untested |
| V2 | Motorcycle | Check aiming, firing and exit in this role. | Seat, trigger pressure and exit prompt. | | | | untested |
| V2 | Boat | Check aiming, firing and exit in this role. | Seat, trigger pressure and exit prompt. | | | | untested |
| V2 | Bicycle | Check aiming, firing and exit in this role. | Seat, trigger pressure and exit prompt. | | | | untested |
| V2 | Passenger | Check aiming, firing and exit in this role. | Seat, trigger pressure and exit prompt. | | | | untested |
| V2 | Helicopter | Check aiming, firing and exit in this role. | Seat, trigger pressure and exit prompt. | | | | untested |
| V2 | Plane | Check aiming, firing and exit in this role. | Seat, trigger pressure and exit prompt. | | | | untested |
| V3 | Motorcycle | Start, turn both ways and brake. | Stick, directions, trigger depth and reverse. | | | | untested |
| V3 | Boat | Start, turn both ways and brake. | Stick, directions, trigger depth and reverse. | | | | untested |
| V3 | Bicycle | Start, turn both ways and brake. | Stick, directions, trigger depth and reverse. | | | | untested |
| V4 | Motorcycle | Check horn and lights. | Which buttons work and whether lights cycle. | | | | untested |
| V4 | Boat | Check horn and lights. | Which buttons work and whether lights cycle. | | | | untested |
| V5 | Motorcycle | Check signals, melee and handbrake. | Buttons, directions and any held modifier. | | | | untested |
| V6 | Motorcycle | Lean both ways. | Stick or buttons and both directions. | | | | untested |
| V6 | Bicycle | Lean both ways. | Stick or buttons and both directions. | | | | untested |
| V7 | Boat | Distinguish a sharp turn from moving sideways. | Stick, modifier, direction and visible movement. | | | | untested |
| V8 | Bicycle | Try the rear brake, bell, sprint, slow movement, hop and kick. | Each button, repeated presses and any shared controls. | | | | untested |
| V9 | Passenger | Try seat change, emergency stop and a positive response outside the talking layer. | Seat before and after, button and prompt. | | | | untested |
| V10 | Motorcycle | Check station changes with radio closed, then open it and try both directions again. | Seat, opener, station buttons, stick and release effect. | | | | untested |
| V10 | Boat | Check station changes with radio closed, then open it and try both directions again. | Seat, opener, station buttons, stick and release effect. | | | | untested |
| V10 | Passenger | Check station changes with radio closed, then open it and try both directions again. | Seat, opener, station buttons, stick and release effect. | | | | untested |
| V10 | Helicopter | Check station changes with radio closed, then open it and try both directions again. | Seat, opener, station buttons, stick and release effect. | | | | untested |
| V10 | Plane | Check station changes with radio closed, then open it and try both directions again. | Seat, opener, station buttons, stick and release effect. | | | | untested |
| V11 | Helicopter | Check the wheel opener, including L1 tap and hold if present. Note other effects separately. | Vehicle, opener, stick, confirm and cancel. | | | | untested |
| V11 | Plane | Check the wheel opener, including L1 tap and hold if present. Note other effects separately. | Vehicle, opener, stick, confirm and cancel. | | | | untested |
| V12 | Motorcycle | Close the open phone. Then press the same button without the phone. | Vehicle, button and its other effect. | | | | untested |
| V12 | Boat | Close the open phone. Then press the same button without the phone. | Vehicle, button and its other effect. | | | | untested |
| V12 | Bicycle | Close the open phone. Then press the same button without the phone. | Vehicle, button and its other effect. | | | | untested |
| V12 | Helicopter | Close the open phone. Then press the same button without the phone. | Vehicle, button and its other effect. | | | | untested |
| V12 | Plane | Close the open phone. Then press the same button without the phone. | Vehicle, button and its other effect. | | | | untested |
| V13 | Motorcycle | Eat or drink while riding. | Item, button and starting weapon. | | | | untested |

<details>
<summary>Evidence by situation</summary>

**S1 · Motorcycle**

- assumed · scheme-projection · weapon_wheel/wheel_equip → Cross
- assumed · scheme-projection · weapon_wheel/wheel_pills → Square
- assumed · scheme-projection · weapon_wheel/wheel_adrenaline → Triangle
- assumed · scheme-projection · weapon_wheel/wheel_next_view → R1
- assumed · scheme-projection · weapon_wheel/wheel_drop → Circle
- assumed · wheel-direction · weapon_wheel/wheel_tray_left → D-pad left
- assumed · wheel-direction · weapon_wheel/wheel_tray_right → D-pad right
- assumed · wheel-direction · weapon_wheel/wheel_variant_up → D-pad up
- assumed · wheel-direction · weapon_wheel/wheel_variant_down → D-pad down
- unknown · unobserved · 6 unmapped.

**S1 · Boat**

- assumed · workbench · weapon_wheel/wheel_equip → R2
- assumed · wheel-direction · weapon_wheel/wheel_tray_left → D-pad left
- assumed · wheel-direction · weapon_wheel/wheel_tray_right → D-pad right
- assumed · wheel-direction · weapon_wheel/wheel_variant_up → D-pad up
- assumed · wheel-direction · weapon_wheel/wheel_variant_down → D-pad down
- unknown · unobserved · 10 unmapped.

**S1 · Bicycle**

- assumed · scheme-projection · weapon_wheel/wheel_equip → Cross
- assumed · scheme-projection · weapon_wheel/wheel_pills → Square
- assumed · scheme-projection · weapon_wheel/wheel_adrenaline → Triangle
- assumed · scheme-projection · weapon_wheel/wheel_next_view → R1
- assumed · scheme-projection · weapon_wheel/wheel_drop → Circle
- assumed · wheel-direction · weapon_wheel/wheel_tray_left → D-pad left
- assumed · wheel-direction · weapon_wheel/wheel_tray_right → D-pad right
- assumed · wheel-direction · weapon_wheel/wheel_variant_up → D-pad up
- assumed · wheel-direction · weapon_wheel/wheel_variant_down → D-pad down
- unknown · unobserved · 6 unmapped.

**S1 · Passenger**

- assumed · workbench · weapon_wheel/wheel_equip → R2
- assumed · wheel-direction · weapon_wheel/wheel_tray_left → D-pad left
- assumed · wheel-direction · weapon_wheel/wheel_tray_right → D-pad right
- assumed · wheel-direction · weapon_wheel/wheel_variant_up → D-pad up
- assumed · wheel-direction · weapon_wheel/wheel_variant_down → D-pad down
- unknown · unobserved · 10 unmapped.

**S1 · Helicopter**

- assumed · scheme-projection · weapon_wheel/wheel_equip → Cross
- assumed · scheme-projection · weapon_wheel/wheel_pills → Square
- assumed · scheme-projection · weapon_wheel/wheel_adrenaline → Triangle
- assumed · scheme-projection · weapon_wheel/wheel_next_view → R1
- assumed · scheme-projection · weapon_wheel/wheel_drop → Circle
- assumed · wheel-direction · weapon_wheel/wheel_tray_left → D-pad left
- assumed · wheel-direction · weapon_wheel/wheel_tray_right → D-pad right
- assumed · wheel-direction · weapon_wheel/wheel_variant_up → D-pad up
- assumed · wheel-direction · weapon_wheel/wheel_variant_down → D-pad down
- unknown · unobserved · 6 unmapped.

**S1 · Plane**

- assumed · scheme-projection · weapon_wheel/wheel_equip → Cross
- assumed · scheme-projection · weapon_wheel/wheel_pills → Square
- assumed · scheme-projection · weapon_wheel/wheel_adrenaline → Triangle
- assumed · scheme-projection · weapon_wheel/wheel_next_view → R1
- assumed · scheme-projection · weapon_wheel/wheel_drop → Circle
- assumed · wheel-direction · weapon_wheel/wheel_tray_left → D-pad left
- assumed · wheel-direction · weapon_wheel/wheel_tray_right → D-pad right
- assumed · wheel-direction · weapon_wheel/wheel_variant_up → D-pad up
- assumed · wheel-direction · weapon_wheel/wheel_variant_down → D-pad down
- unknown · unobserved · 6 unmapped.

**V1 · Motorcycle**

- assumed · scheme-projection · inventory → L1
- assumed · scheme-projection · draw_weapon → L1

**V1 · Boat**

- assumed · xbox · inventory → L1
- unknown · unobserved · 1 unmapped.

**V1 · Bicycle**

- researched · research-scheme · inventory → L1. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · draw_weapon → L1. On the game's own page for this situation. Not pressed yet to see it.

**V1 · Passenger**

- assumed · xbox · inventory → L1
- unknown · unobserved · 1 unmapped.

**V2 · Motorcycle**

- assumed · scheme-projection · fire → R1
- assumed · scheme-projection · exit_vehicle → Triangle
- unknown · unobserved · 1 unmapped.

**V2 · Boat**

- assumed · xbox · fire → R2
- unknown · unobserved · 2 unmapped.

**V2 · Bicycle**

- researched · research-scheme · fire → R1. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-cycle · exit_vehicle → Triangle. Dismount.
- unknown · unobserved · 1 unmapped.

**V2 · Passenger**

- assumed · xbox · fire → R2
- unknown · unobserved · 2 unmapped.

**V2 · Helicopter**

- researched · research-scheme · fire → R1. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · exit_vehicle → Triangle. On the game's own page for this situation. Not pressed yet to see it.
- unknown · unobserved · 1 unmapped.

**V2 · Plane**

- researched · research-scheme · fire → R1. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · exit_vehicle → Triangle. On the game's own page for this situation. Not pressed yet to see it.
- unknown · unobserved · 1 unmapped.

**V3 · Motorcycle**

- assumed · scheme-projection · accelerate → R2
- assumed · scheme-projection · brake → L2
- assumed · scheme-projection · steer_left → LeftStickLeft
- assumed · scheme-projection · steer_right → LeftStickRight

**V3 · Boat**

- unknown · unobserved · 4 unmapped.

**V3 · Bicycle**

- researched · research-cycle · accelerate → R2. Pedal.
- researched · research-scheme · brake → L2. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-steering · steer_left → LeftStickLeft. Left stick steering. Check lean separately.
- researched · research-steering · steer_right → LeftStickRight. Left stick steering. Check lean separately.

**V4 · Motorcycle**

- assumed · scheme-projection · horn → L3
- assumed · scheme-projection · headlights → Circle

**V4 · Boat**

- unknown · unobserved · 2 unmapped.

**V5 · Motorcycle**

- owner_verified · owner · The motorcycle handbrake works. The owner did not identify a controller button.
- assumed · scheme-projection · handbrake → Cross
- researched · research-melee · vehicle_melee → Square. Kicks whoever is beside. Reload is not established.
- assumed · scheme-projection · indicator_left → D-pad left
- assumed · scheme-projection · indicator_right → D-pad right

**V6 · Motorcycle**

- assumed · scheme-projection · lean_forward → LeftStickUp
- assumed · scheme-projection · lean_back → LeftStickDown

**V6 · Bicycle**

- assumed · scheme-projection · lean_forward → LeftStickUp
- assumed · scheme-projection · lean_back → LeftStickDown

**V7 · Boat**

- unknown · unobserved · 3 unmapped.

**V8 · Bicycle**

- researched · research-cycle · sprint → Cross. Sprint while cycling.
- researched · research-cycle · bicycle_hop → Circle. Bunny hop.
- researched · research-cycle · bicycle_bell → L3. Ring the bell.
- researched · research-melee · vehicle_melee → Square. Kicks whoever is beside. Reload is not established.
- unknown · unobserved · 2 unmapped.

**V9 · Passenger**

- unknown · unobserved · 3 unmapped.

**V10 · Motorcycle**

- assumed · scheme-projection · radio_menu → D-pad left
- assumed · scheme-projection · radio/next_radio → R1
- assumed · scheme-projection · radio/previous_radio → L1
- unknown · unobserved · 2 unmapped.

**V10 · Boat**

- unknown · unobserved · 5 unmapped.

**V10 · Passenger**

- unknown · unobserved · 5 unmapped.

**V10 · Helicopter**

- researched · research-scheme · radio_menu → D-pad left. On the game's own page for this situation. Not pressed yet to see it.
- assumed · scheme-projection · radio/next_radio → R1
- assumed · scheme-projection · radio/previous_radio → L1
- unknown · unobserved · 2 unmapped.

**V10 · Plane**

- researched · research-scheme · radio_menu → D-pad left. On the game's own page for this situation. Not pressed yet to see it.
- assumed · scheme-projection · radio/next_radio → R1
- assumed · scheme-projection · radio/previous_radio → L1
- unknown · unobserved · 2 unmapped.

**V11 · Helicopter**

- researched · research-scheme · inventory → L1. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · draw_weapon → L1. On the game's own page for this situation. Not pressed yet to see it.

**V11 · Plane**

- researched · research-scheme · inventory → L1. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · draw_weapon → L1. On the game's own page for this situation. Not pressed yet to see it.

**V12 · Motorcycle**

- assumed · scheme-projection · close_phone → Circle

**V12 · Boat**

- unknown · unobserved · 1 unmapped.

**V12 · Bicycle**

- assumed · scheme-projection · close_phone → Circle

**V12 · Helicopter**

- assumed · scheme-projection · close_phone → Circle

**V12 · Plane**

- assumed · scheme-projection · close_phone → Circle

**V13 · Motorcycle**

- assumed · scheme-projection · consume → R1

</details>

</details>

<details>
<summary>Everyday follow-up</summary>

| ID | Where | What to do | What to note | Button / stick | Tap | Hold / release | Status |
|---|---|---|---|---|---|---|---|
| F6 | On foot | Try sprint, slow movement, crouch, jump and rest. | Direction, repeated taps and movement speed. | | | | untested |
| F7 | On foot | While aiming, check sights, shoulder and zoom. | Held aim control and each additional button. | | | | untested |
| F8 | On foot | Try melee. With no gun, distinguish punch from grab. | Weapon state, prompt and control for each action. | | | | untested |
| F9 | On foot | Try a conversation, ping and quick use. | Prompt text, available choices and modifiers. | | | | untested |
| C5 | Car | Check aim and fire from the driver's seat. | Seat, weapon, trigger depth and any modifiers. | | | | untested |
| C6 | Car | With radio closed, can a button change stations directly? | Next and previous buttons with the radio closed. | | | | untested |
| C7 | Car | Try horn, lights, signals, duck, boost and melee where available. Compare Circle with the phone open and closed. | Vehicle, buttons, combinations and unavailable prompts. | | | | untested |
| F10 | On foot | Can the radio open on foot? Check station selection inside it. | Opener, station buttons, selection stick and close. | | | | untested |
| D1 | On foot | Check camera switch, look behind, radar, an incoming call and each D-pad direction. | Record each direction separately, including any view change or phone prompt. | | | | untested |
| D1 | Car | Check camera switch, look behind, radar, an incoming call and each D-pad direction. | Record each direction separately, including any view change or phone prompt. | | | | untested |
| D1 | Motorcycle | Check camera switch, look behind, radar, an incoming call and each D-pad direction. | Record each direction separately, including any view change or phone prompt. | | | | untested |
| D1 | Boat | Check camera switch, look behind, radar, an incoming call and each D-pad direction. | Record each direction separately, including any view change or phone prompt. | | | | untested |
| D1 | Bicycle | Check camera switch, look behind, radar, an incoming call and each D-pad direction. | Record each direction separately, including any view change or phone prompt. | | | | untested |
| D1 | Passenger | Check camera switch, look behind, radar, an incoming call and each D-pad direction. | Record each direction separately, including any view change or phone prompt. | | | | untested |
| D1 | Helicopter | Check camera switch, look behind, radar, an incoming call and each D-pad direction. | Record each direction separately, including any view change or phone prompt. | | | | untested |
| D1 | Plane | Check camera switch, look behind, radar, an incoming call and each D-pad direction. | Record each direction separately, including any view change or phone prompt. | | | | untested |
| D2 | Car | Check opening phone, map and pause in this situation. | Seat, opener for each and any control shared with driving. | | | | untested |
| D2 | Motorcycle | Check opening phone, map and pause in this situation. | Seat, opener for each and any control shared with driving. | | | | untested |
| D2 | Boat | Check opening phone, map and pause in this situation. | Seat, opener for each and any control shared with driving. | | | | untested |
| D2 | Bicycle | Check opening phone, map and pause in this situation. | Seat, opener for each and any control shared with driving. | | | | untested |
| D2 | Passenger | Check opening phone, map and pause in this situation. | Seat, opener for each and any control shared with driving. | | | | untested |
| D2 | Helicopter | Check opening phone, map and pause in this situation. | Seat, opener for each and any control shared with driving. | | | | untested |
| D2 | Plane | Check opening phone, map and pause in this situation. | Seat, opener for each and any control shared with driving. | | | | untested |
| D3 | On foot | Try focus mode. Record buttons pressed together. | Both buttons, order and when the effect ends. | | | | untested |
| D3 | Car | Try focus mode. Record buttons pressed together. | Both buttons, order and when the effect ends. | | | | untested |
| D3 | Motorcycle | Try focus mode. Record buttons pressed together. | Both buttons, order and when the effect ends. | | | | untested |
| D3 | Boat | Try focus mode. Record buttons pressed together. | Both buttons, order and when the effect ends. | | | | untested |
| D4 | Car | Start a conversation and check both responses while talking. | Seat, opener, response buttons and release effect. | | | | untested |
| D4 | Motorcycle | Start a conversation and check both responses while talking. | Seat, opener, response buttons and release effect. | | | | untested |
| D4 | Boat | Start a conversation and check both responses while talking. | Seat, opener, response buttons and release effect. | | | | untested |
| D4 | Passenger | Start a conversation and check both responses while talking. | Seat, opener, response buttons and release effect. | | | | untested |
| D5 | Car | Check slow control and whether trigger pressure has its own prompt. | Trigger, pressure threshold and any second button. | | | | untested |
| D5 | Motorcycle | Check slow control and whether trigger pressure has its own prompt. | Trigger, pressure threshold and any second button. | | | | untested |
| D5 | Boat | Check slow control and whether trigger pressure has its own prompt. | Trigger, pressure threshold and any second button. | | | | untested |

<details>
<summary>Evidence by situation</summary>

**F6 · On foot**

- researched · research-controls · sprint → L3. Click to run, then click again to sprint. Releasing Shift may not stop it.
- researched · research-controls · crouch → Circle. Crouch on foot.
- researched · research-controls · jump → Cross. Jump on foot.
- assumed · xbox · rest → Circle
- unknown · unobserved · 1 unmapped.

**F7 · On foot**

- researched · research-scheme · aiming/aim_down_sight → R3. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · aiming/switch_shoulder → D-pad left. On the game's own page for this situation. Not pressed yet to see it.
- unknown · unobserved · 2 unmapped.

**F8 · On foot**

- assumed · xbox · no_gun/grab → R2
- unknown · unobserved · 2 unmapped.

**F9 · On foot**

- assumed · xbox · quick_use → D-pad right
- assumed · xbox · ping → R3
- assumed · xbox · reply_negative → Square
- unknown · unobserved · 1 unmapped.

**C5 · Car**

- assumed · xbox · The earlier Xbox grouping suggested R2 for fire. It conflicts with R1 in the driver research. Check the normal car separately from passengers and mounted weapons.
- researched · research-C1 · The driver uses R1 to fire. R2 accelerates and L2 brakes or reverses. Confirm with a weapon drawn.
- researched · research-C1 · fire → R1. Normal car driver with weapon drawn. Conflicts with earlier R2 assumption.
- unknown · unobserved · 1 unmapped.

**C6 · Car**

- unknown · unobserved · 2 unmapped.

**C7 · Car**

- owner_reported · owner-session · close_phone → Circle. Close the phone as the driver of a car. With the phone closed, Circle also controls headlights.
- owner_reported · owner-session · consume → R1. Food and drink at the wheel. With a weapon drawn R1 shoots.
- researched · research-controls · horn → L3. Normal car horn.
- researched · research-controls · headlights → Circle. Tap. A hold can duck.
- researched · research-controls · duck → Circle. Hold. A tap can change the lights.
- researched · research-melee · vehicle_melee → Square. Hits with the car door. Reload is not established.
- researched · research-scheme · indicator_left → D-pad left. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · indicator_right → D-pad right. On the game's own page for this situation. Not pressed yet to see it.
- unknown · unobserved · 1 unmapped.

**F10 · On foot**

- researched · research-radio · radio_menu → D-pad left. Held, with headphones.
- researched · research-radio · radio/next_radio → R1. Radio open. Direction pending confirmation.
- researched · research-radio · radio/previous_radio → L1. Radio open. Direction pending confirmation.

**D1 · On foot**

- assumed · xbox · radar → D-pad down
- assumed · xbox · change_camera → Square
- researched · research-controls · look_behind → R3. Look behind on foot.
- assumed · direct-pad · pad_up → D-pad up. Sends the D-pad button itself.
- assumed · direct-pad · pad_down → D-pad down. Sends the D-pad button itself.
- assumed · direct-pad · pad_left → D-pad left. Sends the D-pad button itself.
- assumed · direct-pad · pad_right → D-pad right. Sends the D-pad button itself.
- unknown · unobserved · 1 unmapped.

**D1 · Car**

- assumed · xbox · radar → D-pad down
- assumed · xbox · change_camera → Square
- assumed · foot-projection · look_behind → R3
- assumed · direct-pad · pad_up → D-pad up. Sends the D-pad button itself.
- assumed · direct-pad · pad_down → D-pad down. Sends the D-pad button itself.
- assumed · direct-pad · pad_left → D-pad left. Sends the D-pad button itself.
- assumed · direct-pad · pad_right → D-pad right. Sends the D-pad button itself.
- unknown · unobserved · 1 unmapped.

**D1 · Motorcycle**

- assumed · xbox · radar → D-pad down
- assumed · xbox · change_camera → Square
- assumed · scheme-projection · look_behind → R3
- assumed · direct-pad · pad_up → D-pad up. Sends the D-pad button itself.
- assumed · direct-pad · pad_down → D-pad down. Sends the D-pad button itself.
- assumed · direct-pad · pad_left → D-pad left. Sends the D-pad button itself.
- assumed · direct-pad · pad_right → D-pad right. Sends the D-pad button itself.
- unknown · unobserved · 1 unmapped.

**D1 · Boat**

- assumed · xbox · radar → D-pad down
- assumed · xbox · change_camera → Square
- assumed · xbox · look_behind → R3
- assumed · direct-pad · pad_up → D-pad up. Sends the D-pad button itself.
- assumed · direct-pad · pad_down → D-pad down. Sends the D-pad button itself.
- assumed · direct-pad · pad_left → D-pad left. Sends the D-pad button itself.
- assumed · direct-pad · pad_right → D-pad right. Sends the D-pad button itself.
- unknown · unobserved · 1 unmapped.

**D1 · Bicycle**

- assumed · xbox · radar → D-pad down
- assumed · xbox · change_camera → Square
- researched · research-scheme · look_behind → R3. On the game's own page for this situation. Not pressed yet to see it.
- assumed · direct-pad · pad_up → D-pad up. Sends the D-pad button itself.
- assumed · direct-pad · pad_down → D-pad down. Sends the D-pad button itself.
- assumed · direct-pad · pad_left → D-pad left. Sends the D-pad button itself.
- assumed · direct-pad · pad_right → D-pad right. Sends the D-pad button itself.
- unknown · unobserved · 1 unmapped.

**D1 · Passenger**

- assumed · xbox · radar → D-pad down
- assumed · xbox · change_camera → Square
- assumed · xbox · look_behind → R3
- assumed · direct-pad · pad_up → D-pad up. Sends the D-pad button itself.
- assumed · direct-pad · pad_down → D-pad down. Sends the D-pad button itself.
- assumed · direct-pad · pad_left → D-pad left. Sends the D-pad button itself.
- assumed · direct-pad · pad_right → D-pad right. Sends the D-pad button itself.
- unknown · unobserved · 1 unmapped.

**D1 · Helicopter**

- assumed · xbox · radar → D-pad down
- assumed · xbox · change_camera → Square
- researched · research-scheme · look_behind → R3. On the game's own page for this situation. Not pressed yet to see it.
- assumed · direct-pad · pad_up → D-pad up. Sends the D-pad button itself.
- assumed · direct-pad · pad_down → D-pad down. Sends the D-pad button itself.
- assumed · direct-pad · pad_left → D-pad left. Sends the D-pad button itself.
- assumed · direct-pad · pad_right → D-pad right. Sends the D-pad button itself.
- unknown · unobserved · 1 unmapped.

**D1 · Plane**

- assumed · xbox · radar → D-pad down
- assumed · xbox · change_camera → Square
- researched · research-scheme · look_behind → R3. On the game's own page for this situation. Not pressed yet to see it.
- assumed · direct-pad · pad_up → D-pad up. Sends the D-pad button itself.
- assumed · direct-pad · pad_down → D-pad down. Sends the D-pad button itself.
- assumed · direct-pad · pad_left → D-pad left. Sends the D-pad button itself.
- assumed · direct-pad · pad_right → D-pad right. Sends the D-pad button itself.
- unknown · unobserved · 1 unmapped.

**D2 · Car**

- assumed · foot-projection · phone → D-pad up
- assumed · foot-projection · map → Touchpad
- assumed · foot-projection · pause → Options

**D2 · Motorcycle**

- assumed · scheme-projection · phone → D-pad up
- assumed · scheme-projection · map → Touchpad
- assumed · scheme-projection · pause → Options

**D2 · Boat**

- unknown · unobserved · 3 unmapped.

**D2 · Bicycle**

- researched · research-scheme · phone → D-pad up. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · map → Touchpad. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · pause → Options. On the game's own page for this situation. Not pressed yet to see it.

**D2 · Passenger**

- unknown · unobserved · 3 unmapped.

**D2 · Helicopter**

- researched · research-scheme · phone → D-pad up. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · map → Touchpad. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · pause → Options. On the game's own page for this situation. Not pressed yet to see it.

**D2 · Plane**

- researched · research-scheme · phone → D-pad up. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · map → Touchpad. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · pause → Options. On the game's own page for this situation. Not pressed yet to see it.

**D3 · On foot**

- researched · research-focus · focus_mode → L3 + R3. Both at once. Slowing down combat needs a gun aimed and comes with Down to Earth.

**D3 · Car**

- researched · research-focus · focus_mode → L3 + R3. One guide used it on a motorcycle. No report from a car.

**D3 · Motorcycle**

- assumed · scheme-projection · focus_mode → L3 + R3

**D3 · Boat**

- assumed · xbox · focus_mode → L3 + R3

**D4 · Car**

- assumed · xbox · talk → D-pad right
- assumed · xbox · talking/reply_negative → Square
- unknown · unobserved · 1 unmapped.

**D4 · Motorcycle**

- assumed · xbox · talk → D-pad right
- assumed · xbox · talking/reply_negative → Square
- unknown · unobserved · 1 unmapped.

**D4 · Boat**

- assumed · xbox · talk → D-pad right
- assumed · xbox · talking/reply_negative → Square
- unknown · unobserved · 1 unmapped.

**D4 · Passenger**

- assumed · xbox · talk → D-pad right
- assumed · xbox · talking/reply_negative → Square
- unknown · unobserved · 1 unmapped.

**D5 · Car**

- unknown · unobserved · 2 unmapped.

**D5 · Motorcycle**

- unknown · unobserved · 2 unmapped.

**D5 · Boat**

- unknown · unobserved · 2 unmapped.

</details>

</details>

<details>
<summary>Rare or specialised</summary>

| ID | Where | What to do | What to note | Button / stick | Tap | Hold / release | Status |
|---|---|---|---|---|---|---|---|
| S2 | On foot | Check direct class selection, drop, quick throw and detonation prompts. | Weapon type, highlighted item and exact prompt. | | | | untested |
| S3 | On foot | In radio, check power, episodes and category selection, then navigate categories. | Opener, category button, navigation and close. | | | | untested |
| S3 | Car | In radio, check power, episodes and category selection, then navigate categories. | Opener, category button, navigation and close. | | | | untested |
| S3 | Motorcycle | In radio, check power, episodes and category selection, then navigate categories. | Opener, category button, navigation and close. | | | | untested |
| S3 | Boat | In radio, check power, episodes and category selection, then navigate categories. | Opener, category button, navigation and close. | | | | untested |
| S3 | Passenger | In radio, check power, episodes and category selection, then navigate categories. | Opener, category button, navigation and close. | | | | untested |
| S3 | Helicopter | In radio, check power, episodes and category selection, then navigate categories. | Opener, category button, navigation and close. | | | | untested |
| S3 | Plane | In radio, check power, episodes and category selection, then navigate categories. | Opener, category button, navigation and close. | | | | untested |
| S4 | Car | If a vehicle has a movable arm, raise and lower it. | Vehicle, both buttons or axis and release effect. | | | | untested |
| S5 | Helicopter | Check flight axes, targets, flight mode and gear if available. | Vehicle, axis directions, buttons and trigger depth. | | | | untested |
| S5 | Plane | Check flight axes, targets, flight mode and gear if available. | Vehicle, axis directions, buttons and trigger depth. | | | | untested |
| S6 | Parachute | Check deployment, steering, brakes, detach and other prompts in flight. | Stage of flight, directions, buttons and trigger depth. | | | | untested |
| S8 | Parachute | Open the weapon wheel and the radio with the parachute open. | Whether they open, and which buttons do something then. | | | | untested |
| S7 | Minigame | Name the activity. Record controls only for its visible prompts, including cancel and exit. | For hotwiring, check both left axes, the held right stick and middle-click to center it. Record other activities separately. | | | | untested |

<details>
<summary>Evidence by situation</summary>

**S2 · On foot**

- assumed · xbox · drop_weapon → D-pad down
- researched · research-F2 · quick_throw → R1. Hold while aiming. Check priority against cover.
- assumed · xbox · detonate → D-pad right
- unknown · unobserved · 6 unmapped.

**S3 · On foot**

- researched · research-radio · radio/radio_power → Cross. Radio open.
- researched · research-radio · radio/radio_episodes → Square. Only in the On Demand row.
- unknown · unobserved · 3 unmapped.

**S3 · Car**

- researched · research-C3 · radio/radio_power → Cross. Toggle inside Radio.
- researched · research-radio · radio/radio_episodes → Square. Only in the On Demand row.
- unknown · unobserved · 3 unmapped.

**S3 · Motorcycle**

- assumed · scheme-projection · radio/radio_power → Cross
- assumed · scheme-projection · radio/radio_episodes → Square
- unknown · unobserved · 3 unmapped.

**S3 · Boat**

- unknown · unobserved · 5 unmapped.

**S3 · Passenger**

- unknown · unobserved · 5 unmapped.

**S3 · Helicopter**

- assumed · scheme-projection · radio/radio_power → Cross
- assumed · scheme-projection · radio/radio_episodes → Square
- unknown · unobserved · 3 unmapped.

**S3 · Plane**

- assumed · scheme-projection · radio/radio_power → Cross
- assumed · scheme-projection · radio/radio_episodes → Square
- unknown · unobserved · 3 unmapped.

**S4 · Car**

- unknown · unobserved · 2 unmapped.

**S5 · Helicopter**

- researched · research-scheme · throttle_up → R2. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · throttle_down → L2. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · yaw_left → Square. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · yaw_right → Circle. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · roll_left → LeftStickLeft. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · roll_right → LeftStickRight. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · pitch_up → LeftStickDown. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · pitch_down → LeftStickUp. On the game's own page for this situation. Not pressed yet to see it.
- assumed · scheme-projection · landing_gear → L3
- unknown · unobserved · 3 unmapped.

**S5 · Plane**

- researched · research-scheme · throttle_up → R2. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · throttle_down → L2. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · yaw_left → Square. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · yaw_right → Circle. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · roll_left → LeftStickLeft. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · roll_right → LeftStickRight. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · pitch_up → LeftStickDown. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · pitch_down → LeftStickUp. On the game's own page for this situation. Not pressed yet to see it.
- assumed · scheme-projection · landing_gear → L3
- unknown · unobserved · 3 unmapped.

**S6 · Parachute**

- researched · research-scheme · inventory → L1. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · fire → R1. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · holster → L1. On the game's own page for this situation. Not pressed yet to see it.
- assumed · xbox · change_camera → Square
- researched · research-scheme · look_behind → R3. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · phone → D-pad up. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · map → Touchpad. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · pause → Options. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · radio_menu → D-pad left. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · chute_forward → LeftStickUp. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · chute_back → LeftStickDown. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · chute_left → LeftStickLeft. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · chute_right → LeftStickRight. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · chute_deploy → Cross. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · chute_detach → Triangle. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · chute_brake_left → L2. On the game's own page for this situation. Not pressed yet to see it.
- researched · research-scheme · chute_brake_right → R2. On the game's own page for this situation. Not pressed yet to see it.
- assumed · direct-pad · pad_up → D-pad up. Sends the D-pad button itself.
- assumed · direct-pad · pad_down → D-pad down. Sends the D-pad button itself.
- assumed · direct-pad · pad_left → D-pad left. Sends the D-pad button itself.
- assumed · direct-pad · pad_right → D-pad right. Sends the D-pad button itself.

**S8 · Parachute**

- assumed · scheme-projection · radio/next_radio → R1
- assumed · scheme-projection · radio/previous_radio → L1
- assumed · scheme-projection · radio/radio_power → Cross
- assumed · scheme-projection · radio/radio_episodes → Square
- assumed · scheme-projection · weapon_wheel/wheel_equip → Cross
- assumed · scheme-projection · weapon_wheel/wheel_pills → Square
- assumed · scheme-projection · weapon_wheel/wheel_adrenaline → Triangle
- assumed · scheme-projection · weapon_wheel/wheel_next_view → R1
- assumed · scheme-projection · weapon_wheel/wheel_drop → Circle
- assumed · scheme-projection · weapon_wheel/wheel_tray_left → D-pad left
- assumed · scheme-projection · weapon_wheel/wheel_tray_right → D-pad right
- assumed · scheme-projection · weapon_wheel/wheel_variant_up → D-pad up
- assumed · scheme-projection · weapon_wheel/wheel_variant_down → D-pad down
- unknown · unobserved · 7 unmapped.

**S7 · Minigame**

- owner_reported · owner-play · 2026-12-26, 01.002.001. Hotwiring needs both sticks. The new F4 mode has not been tested in the game.
- assumed · menu-convention · pause → Options
- researched · research-hotwire · minigame_up → LeftStickUp. The owner needed both sticks for hotwiring on 01.002.001. Check this direction in the game.
- researched · research-hotwire · minigame_left → LeftStickLeft. The owner needed both sticks for hotwiring on 01.002.001. Check this direction in the game.
- researched · research-hotwire · minigame_down → LeftStickDown. The owner needed both sticks for hotwiring on 01.002.001. Check this direction in the game.
- researched · research-hotwire · minigame_right → LeftStickRight. The owner needed both sticks for hotwiring on 01.002.001. Check this direction in the game.
- assumed · menu-convention · minigame_confirm → Cross
- assumed · menu-convention · minigame_exit → Circle
- unknown · unobserved · 14 unmapped.

</details>

</details>

<!-- Owner notes below this line survive --write -->

## Results

Keep notes below this heading. They survive regeneration. Copy only directly observed results to the [matching rows](PROMPT-MAP.md#record-a-controller-check).

| ID | Date / build / preset | Context / layer / seat | Button or axis | Tap, hold or release | Prompt and outcome |
|---|---|---|---|---|---|
| | | | | | |
