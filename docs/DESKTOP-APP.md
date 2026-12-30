# Desktop test application

`kbm_desktop` feeds a real keyboard and mouse into the input core and shows the result. It is a diagnostic tool, plain on purpose. It needs Linux, CMake and SDL3 (`sudo pacman -S --needed sdl3`).

```bash
cmake --preset debug && cmake --build --preset debug
./cmake-build-debug/kbm_desktop
```

In CLion, pick the `kbm_desktop` target and run it.

**Click the window to capture the mouse. F10 releases it.** Compositor shortcuts keep working, so Super-based niri bindings always get you out.

| Key | Page or action |
|---|---|
| F1 | Monitor: actions, open layers, trigger pressure, axes, prompts, weapon wheel, cursor |
| F2 | Aim: compass to judge sensitivity. `[ ]` sensitivity, `- =` ADS, `I` invert, Backspace recentre |
| F3 | Calibrate: measure DPI with a ruler, then choose cm per full turn |
| F4 | Bindings: arrows select, Enter rebinds, Delete removes, Tab changes context or layer. Triggers and combinations are shown, and set in the file: the browser page has no connection to this app yet |
| F5 | Latency, report rate, connected devices. `R` resets |
| F6 | Next context, through all of them |
| F9 | Switch the default keys between keyboards with and without a number pad |
| F8 | Save to `~/.config/kbm-workbench/kbm.cfg` (or `--config FILE`) |
| F10, Ctrl+Q | Capture or release; quit |

A small stand-in for a game changes context on F1 and F2: F enters and leaves a vehicle, M opens the map, Esc the menu, N the phone, holding Tab the weapon wheel.

## Backends

| | `evdev` | `wayland` |
|---|---|---|
| Source | `/dev/input`, straight from the kernel | SDL3: `wl_keyboard` and relative-pointer |
| Mouse units | The device's own counts | As passed on by the compositor |
| Permission | Read access to `/dev/input` (`input` group) | None |
| Timestamps | Kernel | SDL |
| Per-device unplugging | Yes | Only when the last keyboard or mouse goes |
| Touchpad | Not supported | Yes |

`--backend auto`, the default, uses evdev when a keyboard and a mouse are both readable.

## Privacy

evdev shows a program every key typed, whichever window has focus. So the application opens devices **only while its window is focused and has captured the pointer**, and closes them on release. If the pointer cannot be captured, nothing is read. It never grabs a device, and it neither logs nor saves key presses.

## What the latency numbers mean

- **Kernel to core**: from the kernel's timestamp until the core has the event.
- **Kernel to present**: from the oldest event in a frame until that frame was handed to the display system.

The mouse's own delay, USB, compositing after the hand-over and the display are not included. Measuring those takes a high-speed camera or a light sensor. None of these numbers predict latency on a PS5.

## Checks without a person

```bash
kbm_desktop --list-devices              # what could be opened; reads no input
kbm_desktop --self-check                # opens a window and captures the pointer for half a second
cmake --preset debug -DKBM_UINPUT_TESTS=ON   # adds a test with a virtual device
```
