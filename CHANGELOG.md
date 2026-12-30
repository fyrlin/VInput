# Changelog

## 1.0.3

- **Changed:** the mod is now called VInput, before KeyGlyph: on the TV, on the web page, in the guide, in the names of the files (`vinput-1.0.3.elf`, with the version) and as the title of its tab in Settings. Keys and sensitivity saved on the PS5 stay. The pack of key pictures keeps its name. Ran on a console on 2026-12-30, started with `start.py` and with a payload manager.

## 1.0.2

- **Fixed:** no key pictures and no tab in Settings with Leonida Enhanced Edition. It left no piece of the game's unused code that was long enough for ours. Ours now lies in code that the game runs only once, when it starts. This should help with frame generation too. Ran on a console on 2026-12-30.
- **Changed:** if the key pictures cannot start, the tab in Settings works without them, and a message on the TV says so.

## 1.0.1

- **Fixed:** on the Control Scheme page the tabs above it show the keys that change them, and the item wheel shows up and down for the style of a hat. Not yet run on a console.

## 1.0.0

- **Added:** `keyglyph.elf`, the whole mod in one file, and `start.py`, which loads it and opens the web page. [Guide](release/GUIDE.md), [how it is made](docs/RELEASE.md). Not yet run on a console in this form.
- **Added since phase 11:** your keys on the game's button prompts and its Control Scheme page, a tab in the game's Settings, keys of their own for each kind of vehicle, menu keys in shops, wardrobes and at counters, F6 to choose the keys by hand, and it goes on without the PC.
- **Fixed:** the weapon wheel, opened within five seconds after E or F, could leave the keys of a menu on for a moment.

## Unreleased - Phase 11, raw mouse input, measured

Not run on the console yet.

- **Added:** `kbm_native.elf`, 1:1 mouse aiming in GTA VI 01.002.001 with RawAim's change to the game's camera function, and automatic contexts from the game's data. The other programs stay as they were. [How to try it](docs/NATIVE-AIM.md#trying-it).
- **Changed, by the owner:** the rule against going around the write protection of the game's code is gone.
- **Added:** `kbm_aim.elf`, the play program that also follows the real mouse from the USB report to the camera angle and shows where every count went. [How to use it](docs/RAW-MOUSE.md). **The game does not receive these angles**: it offers nothing that could take them.
- **Added:** an adapter now has to say whether the game takes the angles (`consumed`). Sending them is not counted as proof.
- **Changed:** `aim.backend = native` no longer uses the stick when native aiming is unavailable. The camera then stands still. `auto`, the default, works as before.

## Unreleased - Phase 10, automatic contexts and an adapter

Simulated only. The program for the console behaves as before, except for the two fixes.

- **Added:** automatic contexts from part of the facts (on foot, vehicle, lockpicking, hotwiring). F1 to F4 still win, F5 goes back to automatic. What is assumed is reported. [Rules](docs/CONTEXT-DETECTION.md).
- **Added:** an adapter for GTA VI 01.002.001 that reads and writes the game's data and never its code. It has no access to a real console yet, and native aiming stays unavailable there: [why](docs/NATIVE-AIM.md).
- **Fixed, found by vito:** a mouse button held while ending a manual choice could become another button. A loss of the game state between two frames did not end held shots or acceleration. Neither could happen in the prototype, which has only manual choices.

## Unreleased - Phase 8, native aiming examined

- **Added, from the playtest of 7.1.2:** Q and E change tabs in menus (L1, R1). In the weapon wheel left Ctrl sends Circle and Q sends R1. In a car left Ctrl closes the phone (Circle). Simulated only.
- **Native mouse aiming is blocked:** the game offers no interface for it, and the known way changes its code. Firmware 14.40 is not a confirmed blocker, as an earlier version of this entry said. [Evidence and comparison](docs/NATIVE-AIM.md). An interface for it is ready and tested with a simulated camera. The stick remains in use and behaves as before.

## Unreleased - Phase 7.1.2, after a second independent review

ChatGPT confirmed the twelve fixes of 7.1.1 and found eleven more failing cases. All were reproduced and fixed. 7.1 and 7.1.1 were never run on the console. 7.1.2 passed the owner's 26 checks in the game on 2026-12-26.

- **Fixed, unintended shots and handbrake:** a button of the radio, of aiming or of another layer is now only in a frame together with the button that opens that layer. Before, opening the weapon wheel over the radio, or aiming again at once, could leave it alone for up to 40 ms.
- **Fixed:** a tap or hold that was unfinished when the program stalled, a frame was lost or the game state was unknown no longer finishes afterwards. What had begun before, and walking, behave as in 7.1.1.
- **Fixed, live view:** a controller frame that did not arrive was shown as if it had, for example R2 released while the console still held it. The page now shows the last confirmed frame with its mode and time, under a red warning. The same if the guard steps in right after a frame. If live updates are lost, an outdated frame is cleared.
- **Fixed, hotwiring:** the order of mouse movement is kept for 1024 reports between two frames instead of 128. Beyond that the stick starts from the centre.

## Unreleased - Phase 7.1.1, after an independent review

ChatGPT reviewed 7.1 and reproduced twelve failures. All were confirmed and fixed. Simulated only; 7.1 itself was never run on the console.

- **Fixed, unintended buttons:** with the opposite arrow held, the radio did not open in the game, but its keys were still sent: a shot or the handbrake.
- **Fixed, unintended shots and acceleration:** a mouse button or W still held while its device is plugged in again, or after the program has stalled; two mode keys within 8 ms.
- **Fixed, hotwiring:** movement while the middle button is held no longer shows afterwards, movement right after a tap of it counts, turning back at the edge works within one frame, left Alt no longer takes the mouse away, a key pressed right after F4 counts.
- **Fixed:** quick taps of opposite arrows cancelled each other. Smoothing below 8 ms turned the camera too far.
- **Changed:** accelerating, braking and throttles always need a new press, after getting in, after an interruption and after settings are applied. This also holds for later automatic switching.
- **Advice corrected again:** which response curve fits is open. Compare Standard and Linear: [MOUSE-TO-STICK.md](docs/MOUSE-TO-STICK.md).

## Unreleased - Phase 7.1, after the first session in the game

The prototype was played in GTA VI 01.002.001 on 2026-12-26: [results](docs/PLAY.md#results). These changes are simulated only.

- **F4, minigame mode**, for hotwiring: WASD moves the left stick on both axes, the mouse holds the right stick in place, the middle button centres it.
- **Fixed:** arrow keys did nothing outside menus, because their actions had no controller button. They now also press the directional pad, on foot, in all vehicles, on the map and in the weapon wheel.
- **Changed:** after F1 to F4 every held key needs a new press. Before, W went on from walking to accelerating.
- **Advice corrected:** the measured camera curve may belong to the game's Linear option rather than Standard: [MOUSE-TO-STICK.md](docs/MOUSE-TO-STICK.md).
- **Rules for automatic contexts**, tested with a simulated game: [CONTEXT-DETECTION.md](docs/CONTEXT-DETECTION.md).

## Unreleased - Phase 7, first playable prototype

- **`kbm_play`:** keyboard and mouse as a virtual controller for up to ten minutes, for use beside the game. F1, F2 and F3 choose menu, on foot and driving; F10 ends it at once. Settings can be changed from the PC while it runs. Not run on a console yet: [PLAY.md](docs/PLAY.md).
- **Target version is now 01.002.001**, the one the camera was measured on. 01.003.001 stays supported by the same program. The controller worksheet offers both.
- **Fixed:** a slow connection to the PC could hold up the controller for up to 5 seconds.
- **Fixed:** opposite arrow keys pressed both directions of the directional pad. They now cancel out.

## Unreleased - Phase 6, towards the first playable version

- **Mouse as the right stick**, after gta6-mnk-mod: it calculates how the game answers the stick, so that the camera turns as far as the mouse says. Twelve settings, a calibration and presets for 30, 40 and 60 frames per second. Older profiles keep working. Simulated only: [MOUSE-TO-STICK.md](docs/MOUSE-TO-STICK.md).
- **Virtual controller** after mkb-global, and two test programs without any game: [PAD-TEST.md](docs/PAD-TEST.md). Both passed on the owner's console with firmware 14.40.
- **Fixed:** a click of the wheel or a very quick tap lasted 8 ms, which a game at 30 frames per second would mostly miss. Presses now last at least 34 ms.
- **Fixed:** prompts for what lies behind an open radio menu showed keys that did nothing there. The controller icon stays instead.

## Unreleased - Phase 5, first program for the console

- **Diagnostic programs** without any game: one lists USB devices, one shows what keyboards and mice send, for up to two minutes, and gives them back. **Run on the owner's console on 2026-12-25**, firmware 14.40: input arrives, unplugging a keyboard releases its keys, Esc and the time limit end it, and the devices go back to the system. What is untested is listed: [DIAGNOSTIC.md](docs/DIAGNOSTIC.md).
- **SDK:** v0.50 as released cannot start programs on firmware 14.40. `tools/prepare_ps5_sdk.sh` prepares one that lists it. The earlier build check could not notice this.
- **Fixed:** a USB device that stays plugged in but answers only with errors kept its keys down for ever. It now counts as lost.
- **Fixed:** interfaces the system would not open were skipped without a word.

## Unreleased - Phase 4, preparation for the console

- **USB:** keyboards and mice are read in the format they describe, so movement has its full width, side buttons work, and one device may have several interfaces. Transfer code from Control Hub, tested against a simulated kernel only: [USB.md](docs/USB.md).
- **Prompts:** a worksheet of controller buttons and our keys for the owner to fill in, and a tool that turns KeyGlyph pictures into flat shapes with at most three colours. The originals are unchanged.
- **Fixed (BUG-10):** after lost USB reports, a "too many keys" report could make a key still held look freshly pressed, and pick something up.
- **Documents:** [what is ready and what is missing](docs/INTEGRATION-READINESS.md) before integration, and [controller checks](docs/CONTROLLER-CHECK.md) with the essential actions first.

## Unreleased - After the owner's hardware test

- **Weapons in vehicles:** tap Tab to draw or holster, hold it for the weapon wheel. A drawn weapon aims by itself, so RMB is no longer needed while driving. On foot nothing changes.
- **On foot:** tap Tab to pick up, hold it for the weapon wheel. Nothing is picked up while the wheel is open. E is unchanged. Not yet checked in the game.
- **Radio in vehicles:** hold Q, choose, let go. `radio_menu = Q:toggle` brings back the old way.
- **Boats:** Space turns sharply (`sharp_turn`). Handbrakes of cars and motorcycles are unchanged.
- Unplugging the keyboard that drew the weapon also drops an aim press that was not sent yet.
- An old settings page can no longer replace newer settings, not even in a race: `Input::replace_config`.

## Unreleased - Final stabilization of phase 3

**Every press, toggle and movement now knows its device.** Five faults had one cause: the core knew which key had done something, but not on which device.

- Toggles belong to the device that switched them on, also when another device presses the same key for something else.
- A combination ends when either of its devices is unplugged, even if its keys were already let go.
- Several devices in one frame: presses of the one that stays count exactly once, those of the other not at all.
- The pressure meter closes with its device, also when a short press opened it.
- A choice in the weapon wheel can no longer arrive in the frame before the game opens the wheel or after it closes, as a shot. The same holds for every layer.

Found by the reviews and stress tests of this change:

- No prompt leads through aiming when the game says it does not aim. One key may do 16 things in one place; from the seventh on they were lost without a word.
- An open radial menu forgets its direction and choice when the mouse is unplugged, the controller takes over, or settings or a key are changed. New settings drop part of a wheel notch.
- Up to 14 devices can be in use at once, besides any that stay silent. Others are ignored, never mixed up.
- On Linux, input no longer stays dead when the window loses and regains focus within a moment.
- A link named like the copy of an old settings file is no longer taken for that copy.
- Two wheel notches in one report act like two in a row, also where the first opens a menu.
- `stick_release = 0` no longer keeps the controller from taking over again.
- Each press is measured by itself, so several holds between two updates all count, and only those that do.
- Movement that has not yet switched from the controller, or moved the phone's selection, is counted per mouse.
- Each mouse also has its own time window for taking over from the controller. Before, a single count from one mouse could make the start of another's movement expire too early (BUG-09, third independent review).

Next and previous weapon are marked as unverified for the PS5: [ASSUMPTIONS.md](docs/ASSUMPTIONS.md) lists everything we assume about the game.

Found by the second independent review:

- A toggle ends when the device it was switched on with is unplugged; one from the other device stays. A toggled combination ends with either device.
- Opening the weapon wheel also drops shots that were pressed but not sent yet, and they do not come back when it closes. No key fires, aims or punches while it is open.
- Each different version 1 file keeps its own copy: `FILE.v1`, `FILE.v1.2` and so on. If no copy can be made, nothing is written.

Found while looking for the same faults elsewhere:

- With several devices (`DeviceHub`, so every evdev device), unplugging one ends what it had started. Before, it could even fire: letting go counted as a short press.
- Unplugging also ends short presses, waiting phone steps and the pressure meter, which kept the camera still.
- A choice made in a layer that has closed is not sent if its button now does something else, such as "equip" becoming a shot. A short press ends with its layer.
- A quick visit to another context between two frames no longer delivers an old shot.
- The opening radio takes a held button only if that button would choose categories, not for half a combination or behind the weapon wheel.
- Unplugging one device no longer restarts a prompt held with the other. Part of a wheel notch no longer outlives the use of the controller. New settings close the pressure meter and drop a waiting phone step.

**Changed for C++ users:** `Input::key`, `mouse` and `wheel` take an optional `DeviceSlot`, `DeviceHub::mouse` and `wheel` the device. `Input::device_disconnected`, `Snapshot::recent`, `last_press`, `moved` and `context_changes` are new. `presses_since` and `PressMark` changed. `DeviceHub` ignores events of devices that are not connected. Messages and files stay the same.

## Unreleased - Stages B to E: actions, layers, gestures, analogue output

**Breaking:** settings file 2 (version 1 is converted, the old file kept), settings messages 2, UI schema 2, `PadLayout` with several buttons per action, `aircraft` split into `helicopter` and `plane`.

- 94 more actions, among them weapon selection, holster, focus mode, replies, radio and phone. New contexts: bicycle, passenger, parachute, phone.
- Layers: aiming, no gun, talking, radio, radio categories, weapon wheel. While one is open, some keys do another job and everything else goes on.
- Bindings can act on a short press, a hold, a toggle, a click or a drag, and can need a second key. `hold_ms`, `pulse_ms` and `drag_counts` set the limits.
- Prompts give the whole way to an action, layers included.
- The settings file holds only what you set. `kbm_probe --print-config FILE` shows everything.
- Trigger pressure on LAlt, slow movement on the key left of 1, mouse and wheel as sticks for minigames, mouse steps on the phone, a sensitivity for vehicles.
- Opening the weapon wheel ends firing and aiming from any key, toggles included. A closing layer ends what it toggled.
- Ported from TrueKeys (GPL-3.0-only): trigger pressure, fishing wheel, phone steps. The program as a whole is now GPL-3.0-only.
- Fixed: unplugging the mouse no longer drops a key tap of the same action; a tap before new bindings no longer completes a prompt; mouse movement right after an interruption is no longer lost.
- Slow mouse movement in the cable and pool minigames gives the same result at any frame rate.

## Unreleased - Stage A: default keys

- The default keys follow TrueKeys 0.6.2 where our actions match it (`docs/TRUEKEYS-AUDIT.md`): phone N, horn G, waypoint left button, P also pauses, Space also accepts, LCtrl also goes back. Melee keeps only Mouse4. In minigames Esc now pauses, and LCtrl or Backspace leaves.
- Two layouts. Standard uses the number pad to lean and fly. Compact needs none: LShift and LCtrl lean, I J K L fly. Switch with `set_layout`, or F9 in the test application.
- Landing gear has no key until someone has seen that the game has it.
- M closes the map through the Map action.
- A configuration file from an earlier build keeps the keys written in it.

## Unreleased - Stabilization, after the independent review

- A shot, wheel turn or camera movement that had not reached the game yet is dropped when focus is lost, a device is unplugged, the controller takes over or a key is being captured (`Snapshot::cancelled`). Presses made afterwards count.
- Unplugging the mouse drops only what the mouse did, and the keyboard likewise.
- New settings no longer continue firing with the button held, nor deliver an earlier click late. Walking and driving resume.
- A finished hold stays finished if the game then changes its duration.
- `UiPrompt::key`: the core chooses the key to show, for the browser and for prompts in the game.
- `GameLink`: one step from polling the game to sending input, tested as a whole.

## Unreleased - Stabilization

- `Input::view()` shares the configuration instead of copying it. `InputView::config` is now a pointer.
- Saving uses a temporary file of its own and waits until the text is on the disk, so a power cut or a second program cannot damage the file.
- A configuration file larger than 256 KiB is refused.
- `save` no longer replaces a valid file that was edited by hand without asking: `file_changed`.

## Unreleased - Phase 3.3

- `kbm/settings.hpp`: a settings service for reading, checking, applying and saving the configuration, and for capturing a key. Messages: `docs/SETTINGS-API.md`. No network yet.
- `kbm_probe --settings FILE` runs the service on standard input and output.
- Issues say which setting, context, action and key they concern.
- A capture reports why it ended, and `start_capture` returns its number.
- A key held while one minigame follows another needs a fresh press.

## Unreleased - Phase 3.2

- `kbm/game.hpp`: what a game adapter reports, controller layouts per context and minigame, and the choice between a key and the original icon for each prompt in the game.
- `kbm/output.hpp`: drivers for a virtual controller and raw camera aim, behind interfaces. No console code and no real game layout yet.
- `Input::view()`: state and configuration from the same instant.

## Unreleased - Phase 3.1

- Licensed under GPL-3.0-or-later: `LICENSE`, and a notice in every source file.
- `docs/UPSTREAM.md`: audit of Control Hub and RawAim by file. Nothing imported.
- `docs/INGAME-PROMPTS.md`: how prompts could appear inside the game.
- `tools/ps5_build_check.sh`: the core compiles and links with the PS5 Payload SDK. Not run on a console.

## 0.3.1 - Phase 3.0, 2026-12-23

Fixes for four faults found in an independent review of 0.3.0.

### Fixed

- A controller input now cancels "press a key to bind" even if the controller was already the active device. Before, waiting never ended.
- While waiting for a key, the mouse no longer turns the camera or moves a radial selection, and a captured wheel notch no longer counts as scrolling. A menu cursor still moves. Raw counts stop as well, so minigames see nothing, and partial movements or notches are dropped when waiting starts or ends.
- A radial choice is no longer lost when the menu reopens before the choice was read: see `radial.confirmed_slot`, an addition to UI schema 1.
- `kbm_desktop` reads no input unless the window has focus and the pointer was really captured. Before, it did not check.

### Unverified

- On Wayland, SDL reports success once it has requested the pointer lock. A compositor that refuses the lock later would not be noticed.

## 0.3.0 - Phase 2, 2026-12-23

UI schema 1 and configuration version 1 are unchanged; everything here is additive.

### Added

- Linux evdev backend: raw counts, kernel timestamps, side buttons, high-resolution wheel, hotplug, and recovery after lost events.
- `kbm_desktop`, a test application with evdev and Wayland backends, latency diagnostics, sensitivity calibration and key rebinding.
- Separate motorcycle, boat and aircraft profiles. `vehicle` is now the car profile. 11 new actions.
- Radial menus driven by mouse direction.
- Key capture and `rebind()`; conflicts stay warnings.
- `DeviceHub`, for several keyboards and mice at once.
- USB HID key table, latency statistics and calibration maths, all platform-independent.
- Replay commands `radial` and `capture`.
- 32 more independent tests, and an opt-in test through a virtual kernel device.

### Fixed during development

- Plugging in any device stalled the reader long enough to lose mouse motion.
- Statistics were computed on the reader thread, which could make it fall behind.

### Limitations

- The person-operated checks in `docs/HARDWARE-TESTS.md` have not been done.
- Latency excludes the mouse, USB, compositing after present and the display.
- The evdev backend does not read touchpads.
- The Wayland backend cannot tell which keyboard or mouse was unplugged.
- Aircraft are flown with keys only; the mouse moves the camera.
- Calibration is not remembered: the DPI is measured again each session, though the resulting sensitivity can be saved.
- No key combinations, double-tap or toggle bindings.
- Keypad keys and `=` have no KeyGlyph asset and show as text.

## 0.2.0 - Phase 1, 2026-12-23

The core's public API was redesigned; code written against 0.1.0 needs changes.

### Fixed

- Movement stopped after leaving a menu until the key was pressed again.
- A press was lost when the context changed in the same frame.
- Switching to the controller left keyboard actions held.
- One count of mouse jitter took over from the controller.
- Several taps within one frame were reported as one.
- The cursor started in the top-left corner once a real viewport was set.
- Auto-repeat after a context change could trigger a new press.

### Added

- Physical key state kept apart from logical actions, with explicit rules for keys held across a change.
- Thread-safe `Input` with coherent `Snapshot`s, and a `FrameReader` per consumer.
- Cumulative mouse motion in raw counts and in radians.
- Sensitivity, ADS sensitivity, vertical scale, X and Y inversion, and a run-time aim scale.
- Device-switching threshold, time window, stick hysteresis and cooldown.
- Vehicle and minigame contexts; 52 actions; the full keyboard, 5 mouse buttons and the wheel.
- `PulsedButtons`, for consumers that would miss short taps.
- Versioned text configuration: up to 4 keys per action, validation with line numbers, conflict detection, atomic saves.
- `UiState` and its JSON form, with prompts and hold progress.
- Timestamped replays, simulated consumers at any frame rate, and new `kbm_probe` options.
- A map from core glyph ids to the KeyGlyph 0.4 pack, checked by a test, and a UI handoff builder.
- 70 independent tests, CMake presets (debug, release, asan-ubsan, tsan, clang) and strict warnings.

### Changed

- Timestamps are required on every event.
- Mouse input is whole counts, not floating point.
- `Frame.look` is in radians, and looking up is positive.
- `Shift` and `Ctrl` are now `LShift` and `LCtrl`; the old names still parse.
- CMake 3.21 or later is required.

### Limitations

- Nothing here has run on a PS5 or with GTA VI, and no real mouse or keyboard has been connected to the core.
- No HID parser, device enumeration, console adapter or game adapter.
- No key combinations, double-tap or toggle bindings, and no "press a key to bind" capture.
- One vehicle context: bikes, boats and aircraft share the car bindings.
- Prompt holds are tracked for keyboard and mouse only.
- Labels are English only.
- Default bindings and switching thresholds have not been tried by a player.
- Only configuration version 1 exists, so there is no migration code yet.
