# The virtual controller test

Two programs of our own that make a virtual controller, without any game. Both **have run on the owner's console**: [results](#results-on-the-console). They answer one question: does the PS5 on firmware 14.40 accept a controller from us, and does it let go of it again?

| Program | What it does | How long |
|---|---|---|
| `kbm_pad_steps.elf` | Adds a controller, waits, then moves right, left, right, left, and removes it | 17 seconds |
| `kbm_pad_keys.elf` | The same controller, driven by your keyboard and mouse through the whole core | 3 minutes, or Esc held for 2 seconds |

## What it touches

- `/dev/hid`, the console's own interface for controllers. The method is from [mkb-global](https://github.com/rbalage/mkb-global), whose author ran it on firmware **11.20**, also in GTA VI. For 14.40 the only report we know of is [ours](#results-on-the-console).
- `kbm_pad_keys` also takes keyboard and mouse, as `kbm_diag_watch` does: [DIAGNOSTIC.md](DIAGNOSTIC.md).
- Our code attaches to no other process, reads and writes no game memory and changes no file. The SDK's startup code does more, as in the diagnostic programs: [DIAGNOSTIC.md](DIAGNOSTIC.md).

`kbm_pad_steps` only ever sends directions: never Cross, Options or the PS button. In `kbm_pad_keys` the keys decide, so Enter does press Cross.

## What could go wrong

| Risk | What we did | What remains |
|---|---|---|
| A virtual controller outlives its program, with its last buttons down | Removed at every end, also after a crash. A timer makes it neutral after 0.1 seconds without a frame, and removes it after 3 | If the program is killed by force, or the console refuses to remove it, **restart the console**. After a crash, also plug keyboard and mouse in again. All of this is tested on a PC only |
| The console refuses, or a call behaves differently on 14.40 | Errors are shown and end the program | A wrong call into the system could crash the console. Save your work first |
| It is not assigned to your user | The first run shows it | Then nothing moves although `sent` counts up. That is a useful result |
| The console asks who is using the controller | Use your real controller to answer or cancel | Write down what it asked |
| Two controllers disturb each other | Switch the real one off before you start | Upstream says the same |

## Before you start

1. Close every game and save everything. Stop other keyboard, mouse or controller programs.
2. Go to the home screen, onto a game icon in the middle of the row.
3. Have your controller within reach. Switch it off when the command is ready to send.

## Running it

```bash
tools/build_pad_test.sh ~/ps5-sdk-1440 dist/pad-test                 # or with a profile of your own at the end
python3 -B tools/diag_view.py --connect CONSOLE:9021 --send dist/pad-test/kbm_pad_steps.elf --log logs/pad1.jsonl
```

**First `kbm_pad_steps`**, twice. Passed if:

- `pad_added` says `ok`
- the selection moves right, left, right, left, once each, when the text says so
- `failed` stays 0 and `pad_removed` says `ok`
- your real controller works afterwards, without a restart

If any of this fails, stop there and keep the log.

**Then `kbm_pad_keys`**, still without a game. Hands off until the program has started. The console will probably ask who is using the controller: arrows move, Enter is Cross and confirms, Esc is Circle and cancels. Do not answer with both controllers at once, or the virtual one may stay without a user. The program cannot see the question, and `sent` counts up either way.

| Do | Expect |
|---|---|
| Arrow keys and WASD in the home screen | One place for each press. The wheel has no button in menus yet |
| Enter and Esc in Settings | Opens, goes back |
| Hold an arrow key and pull the keyboard's plug | The selection stops at once |
| Plug it in again, press an arrow | Works again |
| F2, then W and the mouse. The screen shows little, the log shows it | `left` goes to `[128,0]`, `right` follows the mouse and returns to `[128,128]` |
| F3, then W, S, A, D | `r2`, `l2` and `left` change |
| F1, then hold Esc for 2 seconds. It also sends Circle first | `pad_removed` ok, both devices `returned`, everything works as before |

F1 (menus), F2 (on foot) and F3 (car) stand in for what the game will have to tell us.

The log names the buttons sent, not the keys typed. It still shows what you did, so keep it private.

## Results on the console

2026-12-25, `kbm_pad_steps`, by the owner. Firmware 14.40, no game. Code `e0e4328`.

| Seen | Evidence |
|---|---|
| Right, left, right, left, each worked: two with the directional pad, two with the left stick | The owner |
| No frame refused; the longest gap between two frames was 9.6 ms, the longest call 0.4 ms | Logs of three runs, 1,808 to 1,810 frames each at the last count |
| `pad_removed` ok and `pad_end` with `done` | Logs, three times |
| The real controller worked afterwards, without a restart | The owner |
| **The console asked which user the controller belongs to** | The owner |

The owner described one result; the logs show three runs. What the screen showed in each of them is not recorded.

**Why it asks for a user.** Expected: [AnyController](https://github.com/BallerIsLeet/AnyController) (`2eec5ec`) uses the same interface and says the user picker appears "the same as with a real DualSense". The user number 1 that we send does not choose a user. According to the comments in [PoorDS4](https://github.com/a-ddr/PoorDS4) (`767c937`), a new controller belongs to nobody until the question is answered. That project avoids the question by attaching to the console's interface process. We do not do that.

### `kbm_pad_keys`

2026-12-25, by the owner, the same setup and code. Three runs; the third is the main one, 73 seconds.

| Seen | Evidence |
|---|---|
| The keyboard moves the selection on the home screen | The owner, WASD. The log shows left and right there; up and down do not appear in it, but it shows at most ten changes a second and can miss some |
| Mouse to right stick, in all directions and back to the centre | Log only: x 0 to 254, y 58 to 211. Not visible without a game |
| On foot: left stick to all four edges. In a car: both triggers from 0 to 255, steering both ways | Log only |
| Cross, Circle, L1, L3, Options and left on the directional pad were sent | Log only |
| 141 keyboard and 1,154 mouse reports, none lost, stalled, failed or misunderstood | Log |
| 8,217 controller frames at the last count, none refused | Log |
| One pause of 79 ms, only while the devices are taken at the start. Later at most 18 ms | Log. The same start in the two other runs |
| Esc ends it: controller removed, both devices back with the system's driver | Log, runs 1 and 3 |
| The limit of 3 minutes ends it the same way | Log, run 2, 20,118 frames |

Holding Esc to end the program first sends what Esc does: Circle in menus, **Options** on foot and in a car.

**Untested:** unplugging with the virtual controller present (no run contains it), up and down in menus as seen in a log, R1, R3, Square, Triangle and the touchpad, a crash, more than 3 minutes, any game.

## On a PC

`kbm_pad_simulated steps` and `kbm_pad_simulated keys 10` run the same program against a simulated console. `tests/pad_test.cpp` covers refused calls, crashes, hangs, unplugging and every way to end.
