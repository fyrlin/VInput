# VInput: keyboard and mouse for GTA VI on PS5

![Keyboard keys and a mouse](docs/screenshots/banner.png)

An offline, single-player mod for GTA VI 01.002.001 on a jailbroken PS5, in C++20. **To play, read the [guide](release/GUIDE.md).** The mouse turns the camera [1:1](docs/NATIVE-AIM.md), the game [shows your keys](docs/INGAME-PROMPTS.md), and there is a [tab in its Settings](docs/INGAME-SETTINGS.md) and a web page. [How a release is made](docs/RELEASE.md).

**Only tested on firmware 14.40 with GTA VI 01.002.001**, on one PS5 Slim. Other firmware and game versions are currently not guaranteed to work.

**Works with** [Leonida Enhanced Edition](https://github.com/lowbit/leonida-enhanced-edition), [Vexx Mod Menu](https://github.com/XyraL/XS-GTA6-PS5) and [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu). **Load VInput last**, after all other mods.

<table>
  <tr>
    <td width="50%"><img src="docs/screenshots/open.jpg" alt="F opens the back of a truck"></td>
    <td width="50%"><img src="release/tab.jpg" alt="The VInput tab in the game's Settings"></td>
  </tr>
  <tr>
    <td width="50%"><img src="release/weapon-wheel.jpg" alt="The weapon wheel with keyboard keys"></td>
    <td width="50%"><img src="docs/screenshots/smash-window.jpg" alt="R smashes a car window"></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/screenshots/hotwire.jpg" alt="Hotwiring a car with W A S D and the mouse"></td>
    <td width="50%"><img src="docs/screenshots/pause-menu.jpg" alt="The pause menu with keyboard and mouse keys"></td>
  </tr>
</table>

The input core also runs and is tested on a PC. No game files, console firmware, exploits or proprietary game assets are included.

## Support the mod

VInput is free. If you like it, you can **[support fyrlin on Ko-fi](https://ko-fi.com/fyrlin)**.

## Open on CachyOS

Extract the archive into your project directory, then run:

```bash
cd ps5-kbm-workbench
sudo pacman -S --needed base-devel cmake ninja
make test all
./build/kbm_probe < fixtures/smoke.txt
```

In CLion, open the root directory. The existing Debug profile works; to use the presets, enable them under **Settings > Build > CMake**. From a terminal:

```bash
cmake --preset debug          # or release, asan-ubsan, tsan, clang
cmake --build --preset debug
ctest --preset debug
```

The Makefile builds without CMake or third-party dependencies.

## Try it with your own keyboard and mouse

```bash
./cmake-build-debug/kbm_desktop         # needs SDL3; see docs/DESKTOP-APP.md
./cmake-build-debug/kbm_desktop --live  # also prints a link to the settings page; this computer only
```

## Replay and configuration

```bash
./build/kbm_probe --fps 30 < fixtures/session.replay        # what a 30 fps game would see
./build/kbm_probe --fps 60 --ui < fixtures/session.replay   # UI state as JSON lines
./build/kbm_probe --print-default-config [compact]          # every action and its keys
./build/kbm_probe --print-config my.cfg                     # the same with your changes
./build/kbm_probe --check-config my.cfg
```

## Input lab

Open `tools/input-lab.html` in Chromium or Firefox. Click **Capture mouse** to check relative motion and WASD, and press Esc to release it. Change context to menu or map to test the cursor. The browser requests unadjusted mouse movement where supported and can fall back to standard pointer lock.

This demo is a separate JavaScript visualization. It does not execute the C++ implementation or control the PS5.

## Layout

- `include/kbm/types.hpp` - keys, actions, contexts, layers and units
- `include/kbm/config.hpp` - settings, bindings, validation, text format
- `include/kbm/input.hpp` - the thread-safe input engine
- `include/kbm/snapshot.hpp` - published state and per-consumer readers
- `include/kbm/ui.hpp` - the interface for the UI
- `include/kbm/settings.hpp` - the settings service
- `include/kbm/game.hpp`, `output.hpp`, `analog.hpp` - what a game adapter needs: state in, controller, camera and prompts out
- `include/kbm/truekeys/`, `src/truekeys/`, `third_party/truekeys/` - three parts from TrueKeys, and their originals
- `include/kbm/replay.hpp`, `tools/probe.cpp` - recorded input and simulated consumers
- `include/kbm/devices.hpp`, `hid.hpp`, `latency.hpp`, `calibration.hpp` - helpers for device adapters
- `platform/linux/` - evdev backend
- `include/kbm/gfx/`, `src/gfx/` - finds the game's button pictures, reading only; `third_party/controller-icons/` has the originals
- `include/kbm/usb.hpp`, `src/usb/`, `platform/usb/` - USB reports, for the console; `third_party/control-hub/` has the originals of the transfer code
- `platform/live/`, `ui/web/` - the settings page and its local server
- `apps/desktop/` - test application
- `ui/keyglyph-map.json` - core glyph ids to KeyGlyph assets
- `tests/` - independent tests, no framework needed
- `fixtures/` - recordings, and `default.cfg` with every default binding
- `tools/input-lab.html`, `assets/` - browser prototype and artwork

Documentation: [architecture](docs/ARCHITECTURE.md), [UI contract](docs/UI-CONTRACT.md), [desktop app](docs/DESKTOP-APP.md), [hardware checklist](docs/HARDWARE-TESTS.md), [replay format](docs/REPLAY-FORMAT.md), [prior art and licensing](docs/PRIOR-ART.md), [console integration](docs/CONSOLE-INTEGRATION.md), **[ready for integration?](docs/INTEGRATION-READINESS.md)**, [USB](docs/USB.md), [how it reaches the game](docs/INTEGRATION-ASSESSMENT.md), [virtual controller test](docs/PAD-TEST.md), [mouse as a stick](docs/MOUSE-TO-STICK.md), [first playable prototype](docs/PLAY.md), [live settings](docs/LIVE-SETTINGS.md), [stress tests](docs/STRESS-TESTING.md), [controller prompts](docs/PROMPT-MAP.md), [controller checks](docs/CONTROLLER-CHECK.md), [upstream audit](docs/UPSTREAM.md), [TrueKeys layout](docs/TRUEKEYS-AUDIT.md), [TrueKeys reuse](docs/TRUEKEYS-REUSE.md), [layers and gestures](docs/LAYERS-AND-GESTURES.md), [minigames](docs/MINIGAMES.md), [assumptions about the game](docs/ASSUMPTIONS.md), [settings messages](docs/SETTINGS-API.md), [roadmap](docs/ROADMAP.md), [in-game prompts](docs/INGAME-PROMPTS.md), [test plan](docs/TEST-PLAN.md), [changelog](CHANGELOG.md).

## Status

The portable core is tested on Linux with GCC 16 and Clang 23. The mod was played on one PS5 Slim with firmware 14.40. What ran there, and what is only simulated, is in the documents of each part. Default controls are in `fixtures/default.cfg`.

## Licence

Copyright (C) 2026 fyrlin

**The program as a whole is licensed under version 3 of the GNU General Public License only**, because it contains parts of [TrueKeys](https://github.com/FiveNine/truekeys) (GPL-3.0-only): `include/kbm/truekeys/`, `src/truekeys/`, `tests/truekeys_test.cpp` and the originals in `third_party/truekeys/`.

All our own files may also be used on their own under any later version, as their headers say. It comes with ABSOLUTELY NO WARRANTY. See [LICENSE](LICENSE).

That includes the original artwork in `assets/` and the KeyGlyph pack. It does not include what the screenshots show of Grand Theft Auto VI, which belongs to Rockstar Games. [docs/UPSTREAM.md](docs/UPSTREAM.md) records what was taken from others and what may be added.
