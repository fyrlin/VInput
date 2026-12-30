<!-- Copyright (C) 2026 fyrlin -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# Independent PC integration audit

The portable core can be exercised end to end with simulated inputs and outputs. The principal blocker for correct in-game prompts is identifying each live action and confirming its controller mapping on the target build. A picture chosen only by controller button can mislead a player even if the input code is perfect.

Scope is the local source at `ae0a538`, its host tests and the follow-up checks below. Evidence locations use that revision unless marked otherwise. The target in `docs/CONSOLE-INTEGRATION.md:3-17` is the owner's offline GTA VI 01.003.001 on PS5 firmware 14.40. No console, game assets or physical devices were used. Observations from another build cannot establish how this game version handles the controls.

## Findings from the host

The six stress suites passed against this revision in GCC and Clang Release builds and in GCC Debug builds with ASan/UBSan and TSan. This covers the exercised paths only. No desktop or physical input devices were needed. The scenarios in [stress testing](STRESS-TESTING.md) reproduce earlier failures. Separate simulations covered both two-mouse handoffs at the pad. The table distinguishes verified fixes from risks that still need integration tests.

| Area | Evidence and consequence | Integration decision |
|---|---|---|
| Action identity | `include/kbm/game.hpp:54-75,79-96`, `src/game.cpp:84-137`. Layout rows start empty. A prompt needs a distinct ID, an available action and a matching output. A button can serve several actions, and one action can drive several buttons. | Retain the game's icon for unknown or ambiguous actions, mismatches and unrenderable paths. Record every shared button per context and activity. A matching button alone cannot verify the other outputs in a chord. |
| Delivery and display | `src/output.cpp:100-170,191-202`, `src/game.cpp:139-195`. GameLink discards both sink return values, then resolves progress from input. Neutral, failed or delayed sends can coexist with a completed input prompt. | Expose send failures to diagnostics. Use game progress when available. Never infer game acceptance from a local completion count. |
| Layer timing | `src/input.cpp:220-242,261-287`, `src/output.cpp:47-74`, `src/snapshot.cpp:92-144`. For layer-only presses with a mapped, held opener, the output requires the opener in both the previous and current frame. The code can also predict a menu before the game confirms it. | Check press order, actual open/close delays, refused openings and identical buttons across layers. A delivered opener alone cannot establish that the game changed modes. |
| Input history | `include/kbm/snapshot.hpp:72-103`, `src/input.cpp:365-378,652-698`, `src/snapshot.cpp:19-69,92-120`. Recent history holds 64 numbered presses. One report can carry many notches. Input resolves each notch separately when a toggle could change the active layer (`src/input.cpp:578-596`, `tests/game_test.cpp:1340-1354`). If cancellation makes older records uncertain, a reader can lose other unlisted taps. A live hold has special handling. Only three presses per action can queue. | Count dropped or delayed input separately from reads. Exercise long stalls and trigger mashing. Independent readers do not provide unlimited recovery. |
| Two mice in one activity | **Verified at the pad.** With keyboard and mouse control active, PadDriver clears prior mouse IDs before handling disconnects when the stick is centred and no movement remains. After 40 idle frames, disconnecting mouse 1 preserved mouse 2’s x value of 0.25 in lockpicking and 1 in pool. In a second pool test, mouse 1 moved +20 counts over 50 ms, then disconnected. Mouse 2 moved +100 before the next 16 ms frame. The next two x values were both 1, matching the unused mouse control even without an idle frame. | Movement still blends while the stick holds contributions from both mice. Disconnecting either mouse while that movement remains recentres the stick. A speed stick can show zero with counts still saved. See `include/kbm/analog.hpp:10-28`, `src/analog.cpp:14-27`, `src/output.cpp:139-153` and `tests/game_test.cpp:1306-1339`. |
| Focus and hotplug | **Verified on Linux.** The reader counts changes and reopens input even when both off and on arrive between polls. The 50-cycle regression passed ten consecutive runs using a temporary directory, with no `/dev/input` present. See `apps/desktop/main.cpp:142-158`, `platform/linux/evdev_reader.cpp:125-129,149-164,180-186` and `tests/evdev_test.cpp:94-116`. | Check physical reconnects over long sessions. Unplugged descriptors and motion-rate records can accumulate until the reader closes them (`platform/linux/evdev_reader.cpp:189-200,272-275,280-289`). |
| Config and persistence | `src/settings.cpp:249-303,397-455`, `src/config.cpp:513-544,548-579`, `src/config_file.cpp:17-43,45-73,95-114`. Validation, draft ownership, revision checks, capture polling, v1 backup, temporary write and rename are separate. A symlink to the original is rejected as a backup (`tests/config_test.cpp:402-413`). A concurrent file edit can land between the check and the write. Directory sync is best effort. | One writer per file. Preserve explicit bindings when defaults change. Keep I/O off the input thread. A transport still needs ordered replies, unique client IDs, polling and disconnect cleanup. See `docs/SETTINGS-API.md:5-19,38-42,83-98`. |
| Portability | `CMakeLists.txt:31-39`, `src/config_file.cpp:6-12,17-43`. The normal core target includes POSIX storage and filesystem calls. `src/replay.cpp:47-82` replays direct Input events without physical device IDs. | Confirm target storage and timing interfaces independently. Keep the stress seed with device-specific failures. A plain replay cannot express the same history. |

## Thread ownership and complexity

- Each Input operation acquires its own mutex. Time is clamped forward, so concurrent delivery order matters even without a data race. A view pairs one snapshot with its immutable configuration. Build settings outside the lock and use one view for all frame consumers. See `include/kbm/input.hpp:16-23,186-199` and `src/input.cpp:29-35,770-780,868-882`.
- Applying one game sample calls several separately locked setters. A mouse event can observe a new context with the old ADS multiplier or viewport between calls. If the adapter cannot serialize those events, a single operation for a complete sample would remove the intermediate state. See `src/game.cpp:51-63`, `src/input.cpp:507-523,701-745` and `src/output.cpp:191-202`.
- Keep DeviceHub on one adapter thread. Give each consumer its own reader, queue, drivers and resolver. Serialize GameLink updates and keep the source and sinks alive through the last call. Use a single settings thread. See `include/kbm/devices.hpp:10-28`, `include/kbm/output.hpp:34-60,74-103`, `include/kbm/game.hpp:137-153` and `include/kbm/settings.hpp:14-39`. The Linux reader uses atomics for activity and IDs and a mutex for handoff and diagnostics. Sorting is outside that lock (`platform/linux/evdev_reader.hpp:69-88`, `platform/linux/evdev_reader.cpp:250-277,291-304`).
- FrameReader reports per-device movement, wheel and cancellation bits. PadDriver tracks contributors across frames, clears both masks on a neutral reset and clears a blended stick or wheel when a contributor disconnects. The tests in `tests/game_test.cpp:1280-1339` cover changes of activity or settings and handoff with and without idle frames. See `include/kbm/snapshot.hpp:161-163`, `src/snapshot.cpp:73-87` and `src/output.cpp:117-153`.
- Building UI state while holding the input mutex includes traversing bindings and building vectors. Prefer `view(now)` followed by `make_ui_state(view.snapshot, *view.config)` on the consumer. This keeps the same configuration and shortens the critical section. See `src/input.cpp:873-882`, `src/ui.cpp:157-191` and [host measurements](STRESS-TESTING.md). The measured UI path allocated 49 times per call. Four GameLink prompts cost 29 allocations per call including the simulated source.
- Input dispatch and the prompt walker separately implement layer priority, modifiers, exceptions, and the per-key cap (`src/input.cpp:102-127,167-184,220-287`, `src/ui.cpp:23-98,104-143`). Share the pure binding selection rules and keep independent path replay tests. The 16-entry cap can silently ignore later actions. Two distinct modifiers held together can trigger both combinations by policy. Conflicts stay warnings (`include/kbm/config.hpp:116-120,148-155`, `src/config.cpp:261-279,364-373`).
- FrameReader and prompt accounting separately compute surviving presses from totals, recent records and cancellations (`src/snapshot.cpp:40-71,146-163`). Check both against the same physical sequence. Keep the UI's per-action demonstration prompts separate from per-ID game prompts (`src/input.cpp:87-94,747-768`, `src/game.cpp:101-195`). Duplicate IDs, duplicate actions and already-held keys have different meanings.
- The prompt resolver scans the list for duplicate IDs and repeated actions for each item (`src/game.cpp:113-119,150`). This scales quadratically. Bound the adapter's sample size or pre-count IDs and actions if real captures are large. The UI limit of eight in `include/kbm/snapshot.hpp:13` does not bound `GameState::prompts`.

## Action inventory and missing evidence

Each row names every stable action ID in the indicated inclusive lines of `include/kbm/types.hpp`. The 157 entries include internal controls. `ctx` masks define availability and the last flag defines automatic resumption (`include/kbm/types.hpp:94-110`). Actual bindings come from `src/config.cpp:81-196`. Both standard and compact are proposed PC layouts. For every game-facing action the existence, context, button or chord, hold duration, analog range, release behavior, shared meaning and prompt ID on the target remain unknown. An empty binding for pickup or landing gear records uncertainty. It does not establish that the action is absent.

| Lines | Action IDs | What needs verification |
|---|---|---|
| 111–116 | `move_forward`, `move_left`, `move_back`, `move_right`, `sprint`, `precise` | Walking and sprint resumption, diagonal normalization, phone movement and precise scaling. Precise is a local modifier. |
| 117–123 | `crouch`, `jump`, `interact`, `pick_up`, `reload`, `take_cover`, `melee` | Dive versus crouch, covers, vehicle interactions, contextual pickups and reload versus melee. Pickup has no default key. |
| 124–129 | `inventory`, `enter_vehicle`, `fire`, `aim`, `next_weapon`, `previous_weapon` | Opening the wheel, entering a vehicle while firing, aim behavior and whether weapon cycling is direct. |
| 130–141 | `weapon_unarmed`, `weapon_melee`, `weapon_sidearm`, `weapon_gadget`, `weapon_long`, `weapon_other`, `holster`, `drop_weapon`, `quick_throw`, `detonate`, `quick_use`, `focus_mode` | Slot order, weapon classes, holster and drop semantics, thrown items, quick use, detonation and focus. |
| 142–148 | `ping`, `radar`, `rest`, `reply_positive`, `reply_negative`, `punch`, `grab` | Ping, radar, rest, positive and negative responses, bare hands versus gun state. Quick throw and positive reply share G by design. |
| 149–156 | `aim_down_sight`, `switch_shoulder`, `change_camera`, `look_behind`, `phone`, `answer_phone`, `map`, `pause` | Camera and shoulder controls, aim-layer overrides, phone answer, map and pause availability. |
| 157–165 | `accelerate`, `brake`, `steer_left`, `steer_right`, `handbrake`, `rear_brake`, `bicycle_hop`, `bicycle_bell`, `exit_vehicle` | Continuous and discrete vehicle controls, bicycle differences, trigger scaling and braking in reverse. |
| 166–174 | `horn`, `headlights`, `talk`, `duck`, `boost`, `vehicle_melee`, `indicator_left`, `indicator_right`, `arm_up` | Horn, lights, talk, duck, boost, melee, indicators and special vehicle arms. Confirm which models expose each. |
| 175–179 | `arm_down`, `strafe_left`, `strafe_right`, `change_seat`, `emergency_stop` | Lowering a vehicle arm, boat strafing, switching seats and emergency stop for a passenger. |
| 180–188 | `radio_menu`, `next_radio`, `previous_radio`, `radio_power`, `radio_episodes`, `radio_category`, `category_up`, `category_down`, `pressure` | Radio access, station sequence, episodes and category nesting. Pressure is a local trigger-level control. |
| 189–194 | `lean_forward`, `lean_back`, `throttle_up`, `throttle_down`, `yaw_left`, `yaw_right` | Bike lean and aircraft throttle and yaw axes, signs, range and automatic resumption. |
| 195–202 | `roll_left`, `roll_right`, `pitch_up`, `pitch_down`, `target_left`, `target_right`, `flight_mode`, `landing_gear` | Roll and pitch, target cycling and mode switching. Landing gear has no default key. |
| 203–210 | `chute_forward`, `chute_back`, `chute_left`, `chute_right`, `chute_deploy`, `chute_detach`, `chute_brake_left`, `chute_brake_right` | Parachute direction, smoke, deploy, detach and independent brakes. Confirm the transition back to walking. |
| 211–217 | `wheel_next_item`, `wheel_previous_item`, `wheel_equip`, `wheel_pills`, `wheel_adrenaline`, `wheel_next_view`, `wheel_drop` | Wheel item order, equip versus customization, health items, suppressors, view switching and dropping. |
| 218–223 | `wheel_stats`, `wheel_play_pause`, `wheel_tray_left`, `wheel_tray_right`, `wheel_variant_up`, `wheel_variant_down` | Wheel statistics, audio, trays and variants. Check whether each needs a modifier or a different menu. |
| 224–232 | `select`, `back`, `nav_up`, `nav_left`, `nav_down`, `nav_right`, `tab_left`, `tab_right`, `sub_tab_left` | Selection and back across map, menu and phone, navigation directions, tab order and subtabs. |
| 233–238 | `sub_tab_right`, `menu_option`, `menu_extra`, `menu_delete`, `scroll_up`, `scroll_down` | Subtab direction, option and extra meanings, delete behavior and whether scrolling selects or moves content. |
| 239–246 | `pan_up`, `pan_left`, `pan_down`, `pan_right`, `zoom_in`, `zoom_out`, `set_waypoint`, `drag_map` | Map pan axes, zoom versus aimed zoom, waypoint clicks and drag behavior. |
| 247–249 | `map_marker`, `map_recentre`, `map_flat_view` | Map markers, recentering and view modes. |
| 250–258 | `minigame_up`, `minigame_left`, `minigame_down`, `minigame_right`, `minigame_primary`, `minigame_secondary`, `minigame_confirm`, `minigame_option`, `minigame_extra` | Per-activity directions, primary and secondary triggers, confirmation and additional controls. |
| 259–266 | `minigame_previous`, `minigame_next`, `minigame_press_left`, `minigame_press_right`, `minigame_reel`, `minigame_unreel`, `minigame_abort`, `minigame_exit` | Per-activity cycling, stick clicks, reeling direction, abort versus exit and pause behavior. |
| 267 | `nothing` | Internal block for a key claimed by a layer. No game button should be assigned. |

## Behavior that still depends on the target

| Dependency | Current host behavior and evidence | What remains unknown |
|---|---|---|
| Input ownership | `src/devices.cpp:13-55`, `include/kbm/snapshot.hpp:72-75`, `src/input.cpp:391-467,558-613,616-650`. Fourteen hub slots plus two defaults. A first event claims a free slot. Excess devices are ignored while all slots are occupied. Deliberate presses take over immediately. Motion uses 12 net counts per mouse within a 100 ms window. Stick thresholds are 0.35 and 0.20 with a 250 ms cooldown. | Raw counts, wheel fractions, physical key coverage, rollover, disconnect ordering, stick drift and simultaneous controller use. Whether another menu can reliably signal exclusive focus is unknown. |
| Context and time | `include/kbm/game.hpp:86-107`, `src/game.cpp:47-63`, `src/output.cpp:8-10,100-137,191-202`. The last sample is reused for up to 250 ms on a common monotonic clock. Future, stale or unknown context blocks output. A context or configuration change normally inserts a neutral frame. A send failure forces another neutral attempt. | A reliable source for all 13 contexts and transitions, activity identity, load screens, pause, viewport and ADS. Whether a polling gap can hide a change and whether one neutral frame is long enough. |
| Binding transitions | `include/kbm/types.hpp:65-104,348-380`, `src/input.cpp:167-218,220-287,320-335,701-715,770-794`. Walking and driving can resume, the same held action can cross contexts, a new configuration stops firing. A partial wheel notch can cross a context change. The wheel suppresses Fire, Aim, Punch and Grab. Talk depends on mouse order. Radio can take a held mouse button. Unconfirmed closure has a 500 ms grace period. | Which contexts and layers actually coexist, which actions should carry through a menu or car transition, gun state, taxi behavior, radio categories and real opener timing. Verify weapon cycling separately from weapon selection. See [the project's assumptions](ASSUMPTIONS.md). |
| Gesture and sampling | `include/kbm/config.hpp:27-51`, `src/input.cpp:37-85,167-197,469-497`, `include/kbm/snapshot.hpp:198-214`. Hold starts at 220 ms, short pulse lasts 120 ms and drag starts above 30 counts. Combinations prefer a held modifier. Time-based actions can complete between frames. | Which actions the game times itself, actual detection windows for taps, repeats and chords, drag conventions and whether delayed one-frame pulses are accepted. |
| Pad and analog values | `src/output.cpp:14-43,77-98,139-170`, `src/analog.cpp:8-28`, `include/kbm/types.hpp:348-355`. Triggers use the largest requested value. Pressure scales acceleration and the two primary activity triggers. Directions normalize to a unit stick and precise mode uses 0.35. Keys take priority over mouse motion on the same stick except for a radial override. | Controller reporting cadence, simultaneous outputs, dead zones, axis orientation and range, partial trigger support and whether the physical pad can regain control without residual motion. |
| Camera and pointing | `include/kbm/config.hpp:14-24`, `src/input.cpp:469-524,717-745,821-839`, `src/output.cpp:173-189`. Aim starts at 0.022 degrees/count, has separate zoom, vehicle and vertical factors and accumulates radians per epoch. Cursor speed scales with height relative to 1080 pixels. Radials use 2–16 clockwise slots, 150 counts to the edge and 0.35 for selection. | Direct camera rotation and signs, FOV/ADS changes, rebasing, pointer support, scaling, radial slot shape and confirmation. A wheel layer and an open radial are separate. GameState has no radial slot count. An adapter must supply it or leave the radial inactive. |
| Phone, map and meter | `src/input.cpp:494-556`, `include/kbm/truekeys/phone_navigation.hpp:14-25`, `include/kbm/truekeys/pressure.hpp:15-56`, `src/truekeys/pressure.cpp:11-69`. Phone uses 36 counts, 65 ms pulses and 120 ms repeat. Map dragging pushes the opposite direction. A pressure tap lasts under 300 ms and 40 counts of slop. Full travel is 500 counts with split motion and a timed trigger release for repetitions. | Genuine phone navigation, drag versus waypoint behavior, meter reset and splitting, per-trigger signs and actual repetition detection. |
| Activities | `src/game.cpp:7-11,25-45`, `src/output.cpp:77-98,161-170,191-197`, `src/truekeys/fishing_wheel.cpp:12-27`. Hotwire and lockpicking use stick position. Cable and pool use speed. Fishing and fighting use 30° and 90° turns per notch. Gym requests fresh presses, safe drill splits pressure. An unknown name can fall back to the general activity row. | All eight names, transitions and inputs, especially hotwire versus driving. Verify the fallback row for every activity that can reach it. Default motion mappings can move a stick even with empty button rows. See [minigames](MINIGAMES.md). |
| In-game prompts | `include/kbm/ui.hpp:15-39`, `src/ui.cpp:104-155`, `src/game.cpp:84-195`, `docs/INGAME-PROMPTS.md:32-46`. Paths can include a modifier or opener. In-game paths are limited to two keys. Shared-action prompts suppress progress. Controller use, focus loss and capture preserve the original icon. | Availability of prompt IDs and actions, whether a view can render gestures and ordered paths, fit and legibility, animated icons, hold rings, rebinding while visible, immediate restoration on handoff and original prompt lifetime. |

## Readiness

The host checks support further PC integration. They leave the settings transport, hardware checklist and target adapter unverified. In particular, check the layer and activity motion defaults separately from the empty button rows. For each observed context, record the controller output, physical response, shared meanings and prompt identity together. An unknown action should keep the original controller icon. See [hardware checks](HARDWARE-TESTS.md) and [the integration boundary](CONSOLE-INTEGRATION.md).

## Integration audit of 63a07cb

Verified by vito on 2026-12-24 in a clean Git archive on the Linux host.
The results below apply to this merge, before the change to Tab and before USB.

### Tree comparison

I checked ancestry with `git merge-base --is-ancestor` for the rollback point
`84ff949` and all four incoming tips. The local tag
`rollback-before-merge-2026-12-24` resolved to `84ff949`. For each merge I
compared `git ls-tree -r` with both parents and their merge base, including
file modes, blob IDs and missing paths. All unchanged and one-sided changes
matched. For the two paths changed on both sides, `diff3 -m` on the first
parent, base and second parent reproduced the merged bytes exactly.

| Merge | Incoming tip | Base | Paths changed on both sides |
| --- | --- | --- | --- |
| d327309 | f739bb4 | 9f6aa7d | CMakeLists.txt |
| 851b228 | 138fa06 | 0e9f400 | apps/desktop/main.cpp |
| 0eb42c2 | e254afc | 9f6aa7d | None |
| 63a07cb | 19fa686 | 80bd710 | None |

All 571 paths in the final tree were accounted for. The comparison checks
what was committed. It cannot establish that every combination of features works.

### Host checks

I enabled the SDL desktop build, disabled uinput and used temporary home,
configuration, data, cache and runtime directories. Each preset built the
desktop and passed all 361 selected tests. The 354 cases in the first group
included six stress suites and the glyph check. The seven serial cases were
the real loopback server, three core UI tests and three Node suites.

| Preset | First group | Serial group |
| --- | ---: | ---: |
| release | 354/354 | 7/7 |
| debug | 354/354 | 7/7 |
| clang | 354/354 | 7/7 |
| asan-ubsan | 354/354 | 7/7 |
| tsan | 354/354 | 7/7 |

I excluded `desktop_reads_nothing_without_pointer_capture` because desktop
startup calls `evdev::probe_access()`. No desktop launch, real device input,
console output or in-game behavior was tested.

To repeat in an isolated checkout of this commit, set `p` to a preset above.

```sh
nice cmake --preset "$p" -DKBM_UINPUT_TESTS=OFF -DKBM_DESKTOP_APP=ON
nice cmake --build --preset "$p" -j4
nice ctest --preset "$p" -j3 -E '^desktop_reads_nothing_without_pointer_capture$|^ui_|^live_loopback$'
nice ctest --preset "$p" -j1 -R '^ui_|^live_loopback$'
```

I also ran both Firefox suites with a temporary profile against the release
binaries. Both passed. The six release stress suites passed seeds 800 through
839 with 5,000 steps each. The two longer checks at seed 960 passed as well.

```sh
b=cmake-build-release
nice python3 tests/ui/browser_test.py "$b/kbm_probe"
nice python3 tests/ui/live_test.py "$b/kbm_live"
nice "$b/tests/stress/kbm_stress" --seed 800 --runs 40 --steps 5000
nice "$b/tests/stress/kbm_stress" --suite shared --seed 960 --runs 1 --steps 5000
nice "$b/tests/stress/kbm_stress" --suite rate --seed 960 --runs 1 --steps 300000
```
