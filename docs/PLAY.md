# The first playable prototype

`kbm_play.elf` is the tested controller program ([PAD-TEST.md](PAD-TEST.md)) made ready for use beside the game. **Played on 2026-12-26 in GTA VI 01.002.001**: [results](#results). Version 7.1.2 passed all 26 checks there. What changed since is marked "new" below and has not run on a console. It drives a virtual controller and nothing else: it does not look for the game, and reads or changes nothing in it.

## Keys of its own

**The mod for the game (`kbm_native.elf`) starts in Automatic, and F1 to F5 do nothing** (since `play-native-44`, asked for by the owner on 2026-12-29). **F6** allows switching by hand: F1 to F4 as below, F5 back to Automatic. **F6 again** goes back to Automatic and locks them. F6 alone lets go of nothing. The PS5 may ask who the new controller belongs to while the game behind it says that the player walks. So **Enter is Cross there too for the first minute**, or later until it was used once, unless Enter has a job in that mode or another button is held. Actions that were on F1 to F6 or F10 before lose that key; one without another key gets its usual one back. Without automatic modes, as in `kbm_play.elf`, F1 to F4 always choose and F6 does nothing:

| Key | Effect |
|---|---|
| F1 | Menu keys |
| F2 | On foot |
| F3 | Driving |
| F4 | Minigames with two sticks, made for hotwiring |
| **F10** | Stops the controller on the next input check, without sending Options or Circle |
| Esc held for 2 seconds | Ends it too, but the game gets Options or Circle first |

**The program does not know what the game is doing.** After getting in or out of a car, or opening a menu, choose the keys yourself, and let go of everything first. With the wrong choice buttons mean something else. The worst is R2: in a car it is the accelerator, on foot it shoots. So W with F3 chosen while on foot can fire a drawn weapon.

Switching with F1 to F4 lets go of everything. Keys you still hold do nothing until you press them again, so W cannot turn from walking into accelerating. The change counts at once: a key pressed after it is a new one.

Keys and mouse buttons held while a device is plugged in do nothing until they are let go. The pedals also need a new press after settings are applied and after a failed send.

## F4: hotwiring

| | Sends |
|---|---|
| W A S D or arrows | Left stick, both axes |
| Mouse | Moves the right stick, and it **stays where you leave it**. At the edge it turns back at once |
| Middle mouse button | Right stick back to the centre |
| Space or Enter, left Ctrl or Backspace | Cross, Circle (assumed) |
| Esc, P | Options |

`analog.stick_sensitivity` sets how far the mouse moves the stick. At 1, 400 counts go from the centre to the edge. Changing a setting, unplugging the mouse and changing to another mode centre the stick. The camera does not move in this mode, and left Alt has no effect.

## What should work

L means the controller output appeared in a standalone test log. Those logs omit the keys pressed. S means we have only simulated the output. In the game the owner confirmed walking, camera and aiming on 01.002.001; the other rows are unverified there, and all of them on 01.003.001. [mkb-global](UPSTREAM.md) uses the same buttons in 01.002.001, except Square instead of Triangle for interaction on foot.

| | Keys | Sends | |
|---|---|---|---|
| Walk | W A S D | Left stick | L |
| Camera | Mouse | Right stick | L |
| Sprint | Left Shift | L3. It is a click there: letting go may not end it | L |
| Jump, crouch | Space, left Ctrl | Cross, Circle | L |
| Aim, shoot | Right, left mouse button | L2, R2, fully pressed | S |
| Reload, cover | R, Q | Square, R1 | S |
| Pick up a gun, put it away | Tap Tab, X | L1 | L |
| Other loot, talk, use | E | Triangle | S |
| Weapon wheel | Hold Tab and move the mouse | L1 stays down. The right stick recentres when the mouse stops, even while Tab stays down | S |
| Enter and leave a vehicle | F | Triangle | S |
| Accelerate, brake, steer | W, S, A, D | R2, L2, left stick | L |
| Handbrake | Space | Cross | S |
| Draw and shoot while driving | Tap Tab, left mouse button | L1, R1 | L1: L, R1: S |
| Hit with the car door, kick from a motorcycle or bicycle | R | Square, from published control lists | S, new |
| Eat, drink or use while driving | Tap Q | R1. With a weapon drawn that is a shot. The left mouse button is R1 too, for as long as it is held | S, new |
| Radio | Hold Q and turn the wheel | Left on the directional pad. Wheel up adds L1, wheel down adds R1 | S |
| In the weapon wheel | Left Ctrl, Q | Circle, R1 (weapons or items), with L1 still down | S |
| In the weapon wheel, on foot | Left and right mouse button, or the wheel | R2, L2: other guns in the same slot. Not in a car, where these are the pedals | S, new |
| Equip or use in the weapon wheel | Space | Cross, with L1 still down. On foot, and in a car for the items, such as the helmet | S, new |
| Scroll on the phone | Turn the wheel | Right stick up and down, softly, while the phone shows its prompt for it | S, new |
| Go through the apps on the phone | Turn the wheel | Each notch is one press of the directional pad up or down, while the phone is open without that prompt | S, new |
| Zoom a scope or binoculars | Aim and turn the wheel, or the up and down arrows | Directional pad up and down, held. The game's own picture there shows left and right; ours shows the keys that zoom | S, new |
| Healing items in the weapon wheel | R, F | Square, Triangle, with L1 still down | S, new |
| In the radio menu | Left mouse button or Space, R | Cross, Square, with Left still down | S, new |
| Left arrow while aiming on foot | Hold the right mouse button, tap the left arrow | Left on the directional pad, still aiming. A published guide: the other shoulder. Before, this ended the aiming | S, new |
| Radio on foot | Hold the left arrow and turn the wheel | As in a car, from published control lists; one says it needs headphones | S, new |
| Focus | Caps Lock, without Shift | L3 and R3 together | S, new |
| Phone, map, pause | N, M, Esc | Up, touchpad, Options | S |
| Close the phone in a car | Left Ctrl | Circle. Without the phone that is the headlights | S, new |
| Directional pad | Arrow keys, on foot and in vehicles | Directional pad. On foot down may drop the weapon, right may use an item. In a car left is also the radio: use Q for that | S |
| Other buttons in menus | R, Y or Tab, Page Up, Page Down | Square (Photo Studio in the pause menu), Triangle, L2, R2 | S, new |
| Menus, after F1 | WASD or arrows, Enter, Esc | Directional pad, Cross, Circle | Partly L |
| Right stick in menus | Mouse | Right stick, for as long as it moves | S, new |
| Stick clicks in menus | C, V | L3, R3, as on the map | S, new |
| Menu tabs, after F1 | Q, E | L1, R1 | S, new |

## The map

M opens it. The game shows only that its camera stopped, not why. So in Automatic, a camera that stops within 2 seconds of the map button means the map, and any other stop means a menu. With the key prompts running, the game's own map prompts say so too, also when the map was opened from the pause menu (new, not yet seen on a console). Without them, M switches to the map keys there. With F1, M does the same.

| | Sends |
|---|---|
| Mouse, or W A S D | Left stick. The map moves under a ring in the middle |
| Hold the left button and move | The same, the other way: it pulls the map |
| Click, Enter, Space | Cross: destination |
| Middle button, R | Square: marker |
| Wheel | R2, L2: zoom. Turning goes on as one pull of the trigger that ends softly |
| C | L3: back to the character |
| V | R3: flat map or 3D |
| Q, E | L1, R1: tabs |
| M, Esc, right button | Circle: close |

From published guides, so far only simulated.

## What will not

- No automatic change between on foot, driving and menus.
- The game shows controller buttons, not keys.
- In menus there is no mouse pointer and the wheel does not scroll. A pointer that can click exists unfinished and is switched off: [MENU-POINTER.md](MENU-POINTER.md)
- No PS button. Switch the DualSense on for that.
- Turning is limited to about 210° per second: [MOUSE-TO-STICK.md](MOUSE-TO-STICK.md). In vehicles nobody has measured the camera.
- For the radio by keyboard use Q. The arrow keys press the same button, but the wheel then does not change the station.
- Motorcycles, boats and aircraft have no key of their own to choose them. Bicycles neither.
- Keyboard to DualSense and back without ending the program.

## Results

**7.1.2, checked by the owner** on 2026-12-26, same console and game version: all 26 points of the gameplay checklist passed. Missing were L1 and R1 in menus, Circle and R1 in the weapon wheel, and Circle to close the phone while driving. Aiming works but does not feel natural yet; Standard and Linear differ little, Linear is perhaps slightly better.

The rest describes the first session, before 7.1.

**Seen by the owner** on 2026-12-26: PS5 Slim, firmware 14.40, PPSA38500 01.002.001.

- The game accepts the virtual controller. WASD, camera and aiming with the mouse work. It is playable, and aiming feels better than with ConsoleMouse streaming.
- The camera is slightly too slow.
- Arrow keys do nothing.
- Hotwiring needs both axes of the left stick, which F3 does not give, and a right stick that stays in place.
- Not everything was tried.

**From the log** of the same session: 600 s, ended by the time limit. 74,904 controller frames, none failed, on average every 8.0 ms, longest gap 14.1 ms after the start. No lost or misunderstood USB reports. 12 s in F1, 403 s in F2, 186 s in F3. Controller removed, keyboard and mouse returned. The log names buttons, not keys, so it cannot show the arrow keys themselves.

**Not shown by either:** F10 in the game, unplugging, a lost connection, changing settings from the PC.

## Settings while it runs

The PC can send a profile over the open connection. It takes effect at once; one that is not valid changes nothing. The loader passes data on this way: seen on the owner's console on 2026-12-26 with the sensitivity, not yet with a whole profile. You can also build the profile in: `tools/build_pad_test.sh SDK OUTPUT PROFILE.cfg`.

**Mouse sensitivity** is on the page of `diag_view.py --web`: one value for normal, one for aiming, from 0.1 to 5, with 1.7 and 1.2 as the default: the owner's choice from playing. They are built into the play programs, except the measuring one `kbm_aim.elf`; until 2026-12-27 `kbm_native.elf` also began with 1 and got them from the PC. They do not depend on each other; vehicles follow the normal one. Only these two settings change. The page shows "In use" once the program has confirmed them. The PC keeps them in `~/.config/kbm-workbench/play-sensitivity.json` and sends them when the next session begins. With `--profile`, or a profile built in, the profile decides: a value it leaves out is 1. With `--profile` the page only shows the values. On 2026-12-26 the owner's console took these changes while the game ran.

**The same two values are in the game's Settings**, in the tab "VInput" (called "Keyboard and mouse" before 1.0.3; works on the console since 2026-12-28; docs/INGAME-SETTINGS.md). The tab comes with the key prompts. What is set there is used at once, saved on the console and shown on the page. Changing them no longer lets go of keys that are held. Below them are your keys: choose On foot, Driving or Wheels, then a page such as Movement, then an action. "Tap a controller button", "Hold a controller button", "D-pad" and "Sticks" put a key on the button itself. Each page, each section and the sensitivity can be reset; press Enter twice. Enter on one of its keys replaces it, Backspace removes it, "Add a key" adds one (up to four), and "Reset to default" is there once something was changed. Esc goes one page back.

**Keys** are on the same page, as a keyboard: what each key does in each mode, which button that sends, and which keys are down. Keys can be added, removed and put back to the default. The owner changed keys on the console on 2026-12-26 and it worked. Each change goes to the program at once and changes only the keys. The program checks it, so one that is not possible changes nothing. The PC keeps what the program accepted in `~/.config/kbm-workbench/play-keys.json` and sends it when the next session begins. F1 to F5 and F10 belong to the program.

**Kept on the console: works.** Proven in the mod on the console on 2026-12-27 (kit `play-native-13`, two sessions of 2.7 and 1.4 minutes): no file at first, then the PC's keys and sensitivity were saved after 0.6 s, a change was saved half a second later, and the next session began with the saved keys and sensitivity. All six writes worked and no report to the controller failed. The first run on the console, 2026-12-27 (kit `play-native-12`): the file was looked for and none found, the PC's keys and sensitivity were taken, and the last line of the program came about 0.1 s after the start. It never sent its first status line, due after one second. The first writing was due after half a second. The next start was refused with `already_running`, so the program was still there. The likely cause: a thread gets as much memory for its stack as the system gives by default, and on the PS5 that is 64 KB (measured with the check). One `Config` is 76 KB and saving has several, so with a stack of 64 KB the program crashes at the first save, and with 128 KB it does not. On a PC it is 8 MB, so no test showed it. The thread now asks for 1 MB. `tools/settings_check.py` with `kbm_settings_check.elf` (`tools/build_settings_check.sh`) tries the same code on the console without controller, USB or game. `play-native-11` is without saving.

What it does: `kbm_play.elf` and `kbm_native.elf` keep the keys and the two sensitivities in `/data/kbm-workbench/settings.cfg`, and nothing else of the settings.

- They are read before the controller is made. If there are some, they count, and the PC does not send its own. If there are none, or the file cannot be used, the PC sends its own, keys and sensitivity in one piece, and the console keeps those.
- A change is written about half a second later, by a thread of its own, so a slow disk does not hold up the controller. What is left is written at the end, after the controller is gone; a disk that does not answer is given two seconds. If the program is killed, the last half second may be missing.
- A new file replaces the old one in one step. A file that cannot be used stays until then, and is kept as `settings.cfg.invalid`, one of them.
- If writing fails, the terminal and the page say so. The change still works until the program ends, and the PC still has it.
- To start afresh, delete the file on the console. Only the keys, the keyboard layout and the two sensitivities are read from it; the other sections have no effect there.
- With a profile built in, nothing is read or kept. A profile sent with `--profile` works, but is not kept.
- The programs change no other file.

## How it ends

**`kbm_native.elf` goes on without the PC** (new, only simulated so far). It has no time limit, and a closed terminal, page or connection does not end it. It ends with F10, by holding Esc for two seconds, by the stop button of a page that is still connected, or about ten seconds after the game has closed. If the game was never found, it ends once the PC is gone. Then it removes the controller, gives the keyboard and mouse back and puts the game's camera code back. If it hangs or crashes, the timer that watches the controller works as before (`pad_guard.hpp`).

- The PC still starts it, both programs. Wait for "Prompts: active" before you leave.
- A page that was closed cannot connect again. To change keys or sensitivity, press F10 and start again.
- The prompts follow the mod directly: it sends which key each button has to a port of the console itself, within about 10 ms of a change and twice a second (`apps/console/prompt_link.hpp`). It never waits for that. If the prompts hear nothing for ten seconds, or the mod says that it ends, they put the game back.
- Rest mode is untested. Press F10 before it.
- `pad_hello` has `"seconds":0` for this. The rest of this section is about `kbm_play.elf`.

**Your keys on the prompts in the game** (new, not yet run on a console together with the program): add `--prompts kbm_prompt_keys.elf` to the command with `--send` and `--log`. This changes the running game, in its memory only: save first, and restart the game before each session. A second log is written beside the first, ending in `.prompts.jsonl`. If the prompts fail, the keyboard and mouse go on without them.

Press F10 to stop, or hold Esc for two seconds. The PC stop button works only if the loader passes commands through. The program also stops after ten minutes, when it detects a closed connection, or when queued output makes no progress for five seconds. A slow connection can drop live updates while the controller keeps working.

On a normal exit the program sends neutral and removes the controller before giving the keyboard and mouse back. The USB devices took about four seconds to return in standalone tests. Releasing the controls does not apply the brakes. Stop the car before ending the session and have the DualSense ready.

If it hangs or crashes: [what then](INTEGRATION-ASSESSMENT.md#interrupted).

## Privacy

The live view shows the keys that are down. They are not put into the log. Do not type passwords while it runs.
