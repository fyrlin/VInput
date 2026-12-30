# How the mod reaches the game

2026-12-25. For firmware 14.40, GTA VI 01.002.001 (target since 2026-12-25; 01.003.001 stays supported), a purchased copy, offline. The virtual controller is the approved way for the first playable version.

How sure: **seen** by the owner on this console, **reported** by others on another version, **unknown**.

## Ways in

| Part | Way | How sure | If it fails |
|---|---|---|---|
| Read keyboard and mouse | `/dev/ugen*` | **Seen**, without a game | - |
| Buttons, movement, triggers | Virtual controller, `/dev/hid` | **Seen** on this console without a game. In the game **reported** on 11.20, with GTA VI | No playable version this way |
| Camera and aiming | Mouse to right stick | **Reported** on 01.002.001 through Remote Play | Own calibration |
| Camera, later | Direct aiming, RawAim | Patches the game's code. Allowed since 2026-12-26. Unverified on 14.40 | Built, not run: [NATIVE-AIM.md](NATIVE-AIM.md) |
| On foot or in a vehicle | Read one flag in the game's data | **Reported** on 01.002.001; an address for 01.003.001 exists, untested here | Switch by key: F1, F2, F3 |
| Menus, map, aiming, minigames | No source known | **Unknown** | Layers follow the keys; switch by key |
| Prompts with keyboard pictures | Replace icon files or draw over the game | **Unknown** | The controller icons stay |

## The contract

| Interface | Promise |
|---|---|
| `PadSink` | One controller frame. Says whether it arrived. Neutral by itself after 0.1 seconds of silence. `console::HidPad` does this |
| `GameStateSource` | What the game is doing. Empty means unknown, never "no". Older than 0.25 seconds counts as unknown |
| `AssumableSource` | The player chooses the context while the game does not say. The game's own answer always wins |
| `AimSink` | Total rotation. Optional: without it the mouse uses the stick |
| `PadLayout` | Which button does what, and that a press lasts at least 34 ms, one frame at 30 per second |

## Interrupted

| What happens | Result |
|---|---|
| Device unplugged | Everything it held is let go with the next frame. The other device goes on |
| Unknown or old game state | Neutral |
| Change of context | One neutral frame. Then every held key goes on that still has a meaning, also shooting: W and the left mouse button held from F2 to F3 accelerate and shoot. Let go before changing |
| The program hangs | Neutral after about 0.12 seconds, controller removed after 3 |
| It crashes | Controller removed. Keyboard and mouse must be plugged in again |
| The connection to the PC is lost | The program ends normally |
| It is killed by force | The virtual controller stays until the console restarts |

## Which user, and two controllers

The console asks who uses the virtual controller, as it does for a new DualSense. Seen by the owner on 2026-12-25; AnyController describes the same. The number 1 in our request is what AnyController and mkb-global send too. It does not answer the question. Avoiding it would mean attaching to the console's own processes, which we do not do.

- Answer it with Home in front, not over the running game. For the first session the game is already loaded and paused, because loading would use up the ten minutes.
- The game follows the user's first controller. mkb-global's author: switch the real one off, or the game may follow that.
- What the game does when the real one comes back, or the virtual one disappears, is **unknown**. Expected: a pause.

## Compatibility

- With the frame rate tools the owner looked at (ViceTuner, ViceFX): neither uses `/dev/hid` or USB as far as their code shows. Running together is untested, so both stay off in the first test.
- Other keyboard and mouse tools (Control Hub, mkb-global) must not run at the same time.
- A game update changes the address of the vehicle flag, not the virtual controller.

## From here to the first playable version

| # | Step | Needs |
|---|---|---|
| 1 | Virtual controller without a game: [PAD-TEST.md](PAD-TEST.md) | **Done** on 2026-12-25. Unplugging with it present is still open |
| 2 | The prototype in the game, contexts by F1 to F3: [PLAY.md](PLAY.md) | The owner's approval; a copy of the save; the settings from [MOUSE-TO-STICK.md](MOUSE-TO-STICK.md) |
| 3 | Check the button table in play. All rows are researched or assumed | [CONTROLLER-CHECK.md](CONTROLLER-CHECK.md) |
| 4 | Calibrate the camera on foot, aiming, in a car | Step 2 |
| 5 | Change between on foot and vehicle automatically | Reading one value of the running game: a separate decision |
| 6 | Settings on the console, starting without a PC | A place for the file, a launcher |
