# Native mouse aiming

Can the mouse turn the camera of GTA VI directly, without the detour through the stick? Third version, 2026-12-26, for PPSA38500 01.002.001 as an installed FPKG on a PS5 Slim with firmware 14.40.

**It works on the owner's console**, firmware 14.40, since 2026-12-26: [result](#result-on-the-console). **The owner has declared 1:1 aiming complete.** It stays part of the mod, and is not changed without their word. `kbm_native.elf` changes the camera function of the running game so that it adds our angles, the way RawAim does. The code is write-protected, and the change goes through physical memory, around that protection. The project had a rule against that. **The owner removed the rule on 2026-12-26.** The newest firmware with a report of such aiming in play is 13.40. For 14.xx we found none but our own, and RawAim did not respond at all when the owner tried it on 14.40.

**Corrected:** the first study called firmware 14.xx the blocker and said its evidence was about purchased copies. The main report, kstuff issue 20, was about an installed FPKG, and it described how the code is marked, not whether it can be read. Later tests showed that the two differ.

## What was compared

Sources were read, not run.

| | [RawAim](https://github.com/soldsawn/ps5-gta6-rawaim) v1.2.4, `f81c4a2` | [Control Hub](https://github.com/coru182/PS5-Control-Hub) v0.27, `ba8ac62` | [gta6-mnk-mod](https://github.com/PhialsBasement/gta6-mnk-mod) `018011c` | Our virtual controller |
|---|---|---|---|---|
| How it aims | Changes the game's camera function so that it adds our angles | The same change, with more safety checks | Right stick over Remote Play, calculated from a model of the game's response. Optional changes in the game's memory raise its limits | Right stick, same model, no change to the game |
| 1:1 aiming | Its author says so, tested on a console | One user reports it in play on 13.40. Its author has not tested it | No, but closer with the changes | No, at most about 210° per second |
| Changes the game's code | Yes, two places | Yes | For the turning limit. The other changes are to data | No |
| Game version | 01.002.001 only. For 01.003.001 there is an unverified proposal | 01.002.001 only | Its changes: 01.002.001 only | Any that accepts a controller |
| Firmware named by its authors or testers | 11.60, also 5.02 and 5.50; none on 14.xx | **13.40 for aiming.** 5.02, 10.60 and 11.60 for other parts | None on 14.xx for its memory changes | **14.40, by the owner** |
| Weapon wheel | Changes to the stick | Changes to the stick | Stick throughout | Stick throughout |
| Radio wheel | Changes to the stick | Not described | Stick throughout | Stick throughout |
| Minigames | Lockpicking and hotwiring change to the stick by themselves, others with F7 | F7 by hand | Stick throughout | F4 by hand |
| Settings for aiming | General 1 to 50, vertical, ADS 25 to 400%, invert vertical | The same | Its model's | General, vertical, ADS, vehicles, invert; smoothing and acceleration if native |
| Camera in vehicles | Holds back the game's turning for 2.5 s after the mouse moved | The same | Not described | The game turns it back as with a controller |
| Licence | GPL-3.0-or-later for the bridge and gyro files. `probe/` and `tools/` have none | GPL-3.0-or-later, but depends on Ghostcontrol, which is not authorised | GPL-3.0 | GPL-3.0 as a combined program |

ViceFX and ViceTuner change the game as well and offer no camera interface. [ViceKBM](https://github.com/Eckanom/ViceKBM) and VISE are made for the PC version. ViceKBM states no licence.

## What the reports establish

| Report | Setup | Observed | Shows |
|---|---|---|---|
| [kstuff-ng 20](https://github.com/Fenix46/kstuff-ng-14.xx/issues/20) | FPKG, 14.42 and 14.23 | The code is marked execute-only | The mark alone. Still open on 2026-12-26 |
| [Control Hub 4](https://github.com/coru182/PS5-Control-Hub/issues/4) and [6](https://github.com/coru182/PS5-Control-Hub/issues/6) | **PPSA38500 01.002.001**, 13.40, v0.19 with a fix for the mouse, kind of package not stated, one user | The mouse aims in play, "1:1"; changing between on foot and car works | **Confirmed there:** the method works with our game version. No measurement, not 14.xx |
| [ViceTuner 129, comment](https://github.com/HSgod/ViceTuner/issues/129#issuecomment-8070399962), repeated in 132 | FPKG PPSA38500 01.003.002, 14.23, one user | With a small change of the user's own to v2.4.3, the code could be read despite the mark and ViceTuner's changes applied. More than 6 minutes without a crash | **Confirmed there:** the mark does not prove that code is unreadable |
| [ViceTuner 134](https://github.com/HSgod/ViceTuner/issues/134) | FPKG PPSA38500 01.003.001, 14.42, PS5 Pro, another user. Both also wrote in kstuff-ng 20 | v2.4.3b ran in Full Mode in play | **Confirmed there** |
| [ViceTuner v2.4.3b](https://github.com/HSgod/ViceTuner/releases/tag/v2.4.3b) | FPKG, "e.g. 14.40 / 14.42" | The author's statement. We found no user's log for an FPKG on 14.40 | Suggests it for 14.40 |
| [nexHEN 163](https://github.com/ItsJokerZz/nexHEN/pull/163) by ReSo72 | **14.40, PPSA38500 01.002.001**, kind of package not stated | A patch at the start of the game applied, the game booted and closed normally | Closest to our setup. Suggests it, does not concern aiming |
| [vicefx 41](https://github.com/windystrife/ps5-vicefx/pull/41) | 14.42 | ViceFX's loader, built with SDK v0.50, ended before it started | That loader only. We found the same limit in SDK v0.50 for 14.40, so how an aiming program is built matters there |

Only the report from 13.40 is about aiming. Purchased copies from the store or a disc still run only in the limited mode, according to the notes of ViceTuner. That conclusion of the first study stays, for those copies.

| Question | Answer | Kind |
|---|---|---|
| Does the purchased-copy conclusion apply to this FPKG? | No, it cannot be carried over | Confirmed |
| Is the code of this installation readable? | Unknown. The reports from 14.23, 14.42 and the author suggest it | Untested |
| Does RawAim work on 14.xx? | Not for the owner on 14.40: neither keyboard nor mouse responded, cause unknown. The keyboard does not need the change to the camera, so this does not show whether that change works there | Tried once, unexplained |
| Does Control Hub's aiming work on 14.xx? | No report found. It works for one user on 13.40; its [own list](https://github.com/coru182/PS5-Control-Hub/blob/main/docs/tested.md) covers only simulated tests | Untested |
| Is there a supported interface for camera angles? | None found | The code must be changed |
| May we change the game's code the way both projects do? | Yes, since 2026-12-26 | Decision of the owner |

ViceTuner working says nothing about RawAim: they change different places, write in different ways and are built differently.

## Without native aiming

**Automatic contexts do not depend on it.** Some states are in the game's data, which ViceTuner uses on 14.xx even in its limited mode. Whether these particular states can be read on 14.40 is untested. RawAim reads on foot or in a vehicle, and lockpicking or hotwiring; Control Hub also tells classes of vehicles apart and remembers which keys the player chose for each; it does not know what the classes are. The addresses are for 01.002.001. RawAim's author reports lockpicking and hotwiring working on a console, and a user reports the change between on foot and vehicle, both without naming the firmware. RawAim's menu detection depends on its change in the code, so menus, map and phone have no known source. Reading the game's memory still needs its own review: [CONTEXT-DETECTION.md](CONTEXT-DETECTION.md).

## Risks

- The game crashes at the start or in play. ViceTuner had crashes at the start and while loading on 14.xx.
- Every update moves the addresses. A wrong one changes something unrelated.
- Two mods can want the same place in the code. RawAim can move its part for that reason.
- Saved games could be affected. We did not find reports either way.
- RawAim lists open problems of its own: sensitivity with scopes, and a wheelchair counting as a vehicle.

## Two smaller options, both open

**Motion aiming.** If the game offered aiming by tilting the controller, the virtual controller might deliver mouse movement that way without touching the game. We found no reliable evidence that GTA VI has it: [one guide](https://gyroscopetest.com/learners-corner/gta-6-gyro/) and [a petition asking for it](https://www.change.org/p/add-optional-dualsense-gyro-aiming-support-to-grand-theft-auto-vi) contradict each other. The owner can settle this by looking for "motion" or "gyro" in the game's controller settings. Even then, how the virtual controller reports motion is unknown.

**Changing only data.** The addresses in gta6-mnk-mod point to settings in the game's data that hold back the stick: turn acceleration, slow build-up, snapping to the axes and a speed factor. ViceTuner shows that data can be written on 14.xx. It would make the stick faster and more even, not 1:1. It is still an unverified change to a running game with addresses for one version, so it is **not built** and needs a separate decision by the owner.

## What is built

```
mouse → Input (totals in radians) → GameLink ─ route ─┬─ Native → filter → AimDriver → gta6::Adapter → Ps5Game → the changed camera function
                                                      └─ Stick  → PadDriver → virtual controller
```

**The adapter** (`include/kbm/gta6/adapter.hpp`) reads and writes only the 48 bytes of data that the changed camera function of RawAim and Control Hub shares with their programs. It writes the totals and one switch, nothing else. Without that changed function in the running game it reports `Unavailable`, writes nothing, and the stick aims. Installing the function is the task of `CameraHook`, below. Any version other than PPSA38500 01.002.001 is left alone.

**The change** (`include/kbm/gta6/camera_hook.hpp`, machine code from RawAim) is made when the right game runs, and taken back when the program ends:

- The game must be PPSA38500 01.002.001, and the bytes at the camera function must be the known ones. Otherwise nothing is written. If the system's file with the version cannot be read, the code at both places decides.
- The added code goes into unused room at the end of the game's code, and only where 16 bytes on both sides are free as well, because other mods use that room.
- It is written and read back first. The jump to it comes last, as one write of 8 aligned bytes, of which 5 change. RawAim replaces all 13.
- A second change stops the game from turning the camera back behind vehicles for 2.5 s after the mouse moved. If it cannot be made, aiming works without it.
- A change that RawAim or an earlier run left behind is recognised, used and removed. **Do not run RawAim or Control Hub at the same time**: both would write the angles.

`Ps5Game` (`platform/console/game/`) is the only part that reaches the game, and only `kbm_native.elf` contains it. Before every access it checks that the same process still runs. The check and the access are not one step, so a game that ends in exactly that moment is a remaining risk.

Two differences from both projects:

- The totals go back to zero from 8 radians on, not 1,000, because large numbers lose small movements. That happens only while the mouse rests, and each step waits until the game has seen the one before.
- If the program is killed, the game keeps the last switch. The camera then stands still under the mouse, but in a vehicle the game may stop turning it back until it is restarted.

The input core does not change for another adapter. Each implements `AimSink`:

| | |
|---|---|
| `status()` | `Unavailable`, `Available` or `Failed`. It must say `Unavailable` until it has recognised the game and its exact version |
| `publish(total, epoch)` | Angles since the epoch began. Only differences within an epoch count, and a new epoch never turns the camera. After a failed call or a pause of more than 100 ms a new one begins: that movement is dropped instead of causing a jump |
| `release()` | The game has the camera again |

**One way at a time.** `GameLink` decides for every frame:

| Situation | Camera |
|---|---|
| On foot, vehicles, parachute, with an available adapter | Native |
| Weapon wheel, radio wheel | Stick. Movement made while the wheel is open never turns the camera natively, even if it closes before the next frame |
| Minigames | Not turned. The mouse moves the right stick directly |
| Menus, map, phone, unknown state | None |
| No adapter, wrong version, or 25 frames failed in a row (0.2 s at 8 ms per frame) | Stick. After failures it tries again once the adapter has reported something else than `Available` |
| The same, but the player chose `native` | None. The status says why |
| The player chose the stick | Stick |

**Settings.** `aim.backend` is `auto`, `stick` or `native`. `auto` is the default. `auto` uses the stick while no adapter works. **`native` never uses the stick for the camera** (since phase 11): without an adapter the mouse then does not turn it at all. Wheels and minigames keep the stick. Horizontal and vertical sensitivity, aiming, vehicles and inverted axes are shared. `[native_aim]` adds smoothing and acceleration, both off. Off means every count arrives unchanged while aiming goes on without interruption. The response curve, smoothing and carry of the stick never apply to native aiming. Older profiles load as before.

## Checked, in simulation only

- **The same movement gives the same angle at any speed.** 5,000 counts in 20 ms, 50 ms, 200 ms, 1 s and 10 s, at 30, 60 and 120 pictures per second: the camera ends within a twentieth of a count each time. vito measured the same with a separate simulation: 96 of 96 runs, 8 ms to 2 s, ended at one angle.
- Diagonal movement and the way back end where they began. The camera stops with the mouse.
- About a million counts in one direction, with interruptions, lose less than 5.
- Wheels and minigames get the stick, and nothing of a wheel turns the camera afterwards.
- Losing the adapter changes to the stick and back without a jump.
- Smoothing delays movement but loses none, unless aiming is interrupted. Turning smoothing off during a turn causes no jump.

**The hook, with its real machine code:** the tests put it into a made-up program with the same bytes at the same places and run it on a PC. 5,000 counts in 20 ms, 200 ms and 2 s end within a twentieth of a count, two blended cameras get the same turn, and the original code is back afterwards. A failure of any single write never leaves a jump to unfinished code.

This shows that our side is exact. **It says nothing about the game, and nothing here was physically validated.** The simulated camera follows our reading of the other projects' sources. The part that shares data with the game was tested only by its author, romi.

## Result on the console

2026-12-26, PS5 Slim, 14.40, GTA VI 01.002.001, `kbm_native.elf` built from `1ac90f7`. The owner: "Game runs and feels GREAT". From the logs of the first session: the change was made, the game took the angles (`consumed=yes`), no USB report was lost, F10 ended it and the original code was restored.

Not established: a measured comparison of slow and fast, vehicles, zoom, wheels, and automatic contexts, because the keys were chosen by hand with F1 and F2. The camera changed to the stick for a while when the game's camera stood still, as intended in menus. Whether each of those times was a menu is not recorded.

## Trying it

The owner decides, and runs it.

1. **Back up the saves.** Stay offline, in story mode. Remove RawAim, Control Hub and ViceTuner for the first try.
2. Build: `tools/build_pad_test.sh SDK_DIR OUTPUT_DIR`. Start the game and wait until you can walk.
3. From the output folder, with the console's address instead of `CONSOLE`:

   ```sh
   python3 -B /path/to/tools/diag_view.py --web --connect CONSOLE:9021 --send kbm_native.elf --log native-1.jsonl
   ```
4. Look for **Game camera | change in place**, in the terminal or on the page. Any other text says why not. Then the stick aims with `aim.backend = auto` (the default) or `stick`; with `native` the mouse does not turn the camera. The page shows the way in use separately ("Native selected"), and only the turn in the game itself shows that it works.
5. The keys are automatic from the start. To choose them by hand press **F6**, then F1 to F4, and F6 again to go back. This chooses keys, not the way of aiming. Turn slowly, then fast, by the same distance on the desk: the camera should end at the same place. `consumed=yes` means that the game took the angles.
6. **F10** ends it. The last lines must say **original code restored**. If not, close the game.

If the program is killed, the change stays in the running game: the next start uses and removes it, and so does closing the game. It has no time limit: [PLAY.md](PLAY.md#how-it-ends).
