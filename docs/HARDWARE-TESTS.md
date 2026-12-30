# Checks that need your hands

## Results of the owner's test, 2026-12-24

Built-in keyboard of a ThinkPad with the Compact layout, Razer Basilisk V3 Pro at 500 Hz, CachyOS, niri, evdev backend. Core before the changes of checks 16 and 22 to 26. Also confirmed there, in the simulation: movement and combat.

**Second round, same day:** after trying the merged version and the live settings page, the owner called the result satisfactory. No single checks were reported, so the table below still shows the first round. Tab on foot (27) came afterwards.

Nothing here was tested with the game or a PS5. "Untested" means that nobody has reported a result, not that it fails.

Automated tests cover the logic, and a virtual device covers the kernel path. These checks need a person, a real mouse and real keys. Run `kbm_desktop` and note the result.

| # | Do this | Expect | Result |
|---|---|---|---|
| 1 | F1. Press every key and mouse button you plan to use | "Last press" shows the right action. Test unbound keys on F4. | **Partly.** Both devices were found and the side buttons work. Not every key was reported |
| 2 | F4. Rebind an action to each side button | `Mouse4` for back, `Mouse5` for forward | **Pass** (Mouse4 and Mouse5) |
| 3 | F1. Scroll slowly, then fast, both ways | "wheel" moves by one per notch; up is positive | Untested |
| 4 | F5. Move the mouse quickly for 10 s | Report rate matches the mouse's setting; resyncs stay 0 | **Pass.** 500 Hz, 8,122 reports, 0 resyncs |
| 5 | F5, `R`, play for a minute, once per backend | Note median and p99 of all rows | **Partly.** evdev: median 0.024 ms from kernel to core. p99, and the Wayland backend: not recorded |
| 6 | F3. Measure 10 cm three times | Results within about 3% of each other, and near the mouse's DPI setting | **Partly.** Calibration works; the three measurements were not recorded |
| 7 | F3 apply, then F2: recentre and move the target distance | The compass returns to 0 | **Partly.** Aiming works after calibration; the compass was not reported |
| 8 | F2. Move very slowly, then flick | No stutter, no acceleration: the same distance gives the same angle | Untested |
| 9 | Hold W, unplug the keyboard (or switch the mouse off while firing) | The action is released at once; F5 counts an unplug | **Pass** for the mouse. Unplugging a keyboard: untested |
| 10 | Plug it back in while aiming with another device | It works without restarting, and aim does not hitch | **Pass** for the mouse |
| 11 | Hold W and switch window with a niri shortcut | W is released; typing elsewhere does nothing here | **Pass** |
| 12 | F1. Hold Tab until the wheel opens, push the mouse, release | The slot you pushed towards is chosen | Untested |
| 13 | F4. Bind one key to two actions | A warning is shown and both work | Untested |
| 14 | F6 through every vehicle and drive the keys | The defaults of every vehicle feel sensible | **Partly.** Switching vehicles, talking to people and the motorcycle handbrake work. The owner asked for changes: checks 23 to 26 |
| 15 | Suspend and resume the laptop while captured | Input still works, or works after F10 twice | Untested |
| 16 | F1 in a car: hold Q, turn the wheel, let go of Q | "Layers" shows the radio, the station changes, then the wheel changes weapons again | Untested |
| 17 | F1 in a car: tap LAlt, move the mouse up and down, tap LAlt | The pressure changes and the camera stands still; afterwards the camera moves and the level stays | **Pass** |
| 18 | F1 on foot: hold RMB, press V and X | Aim down the sight and switch shoulder instead of camera and holster | **Pass** |
| 19 | F1 on foot: tap and hold Tab at your natural speed, several times | 220 ms feels right. If taps often become holds, raise `hold_ms` | Untested |
| 20 | F6 to the phone: move the mouse gently | One step at a time, without overshooting | **Pass** |
| 21 | F9 to compact, then play every page of F4 | Everything you need is reachable without a number pad, and comfortable | **Partly.** Compact was used for the whole test |
| 22 | F1 in a car: hold Q so that the radio opens, then unplug the keyboard. Plug it in again | "Layers" shows none. After plugging in, holding Q opens the radio | Untested |
| 23 | F1 in a car: tap Tab, wait, tap Tab | Aim stays held after the first tap and ends with the second | Untested |
| 24 | F1 in a car: hold Tab, let go; then tap it and hold it again | The wheel opens both times. The first hold draws nothing. After the second, aim comes back | Untested |
| 25 | F6 to the boat: press Space | "Sharp turn". In a car and on a motorcycle still "Handbrake" | Untested |
| 26 | F4: choose an action, press Enter, then Tab. The same with an arrow key, F1 and Enter | The key is bound, and neither the page, the profile nor the row changes | Untested |
| 27 | F1 on foot: tap Tab, then hold it | "Pick up item", then the weapon wheel after a moment. Holding never picks up | Untested |

If the mouse has software that remaps its buttons (openrazer, for instance), its side buttons may arrive as keyboard keys. Tests 1 and 2 will show that.
