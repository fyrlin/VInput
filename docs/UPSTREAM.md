# Upstream audit

Read on 2026-12-23 by Claude and checked independently by Codex. The decisions below are proposals; console-specific code also needs the owner's separate review.

## Imported so far

| From | Files | Into | Licence | Changes |
|---|---|---|---|---|
| [TrueKeys](https://github.com/FiveNine/truekeys) v0.6.2, `4393c80` | `meter.rs`, `fishing.rs`, `phone_navigation.rs`, unmodified in `third_party/truekeys/`, not built | `include/kbm/truekeys/`, `src/truekeys/`, `tests/truekeys_test.cpp` | GPL-3.0-only | Rewritten from Rust to C++ on 2026-12-23; each file lists the rest |
| [PS5-Control-Hub](https://github.com/coru182/PS5-Control-Hub) v0.27, `ba8ac62` | `kbm_usbfs`, `hid_boot`, `kbm_hidfix` and the USB test, unmodified in `third_party/control-hub/`; only the header `fake_usb_ioctl.h` is built, in tests | `platform/usb/usbfs.*`, `tests/usbfs_test.cpp` | GPL-3.0-or-later | Rewritten in C++ on 2026-12-24; the header lists the rest |
| [gta6-mnk-mod](https://github.com/PhialsBasement/gta6-mnk-mod), `018011c` | `look_model.py`, `look_sender.py`, their tests and `input_pipeline.md`, unmodified in `third_party/gta6-mnk-mod/`, not built | `include/kbm/mnk/`, `src/mnk/`, `tests/look_stick_test.cpp` | GPL-3.0, no "or later" stated: treated as GPL-3.0-only | Rewritten from Python to C++ on 2026-12-25; the header lists the rest |
| [mkb-global](https://github.com/rbalage/mkb-global) v0.3.1, `ea933e6` | `vpad.c/.h`, `pad.h`, `VDI.md`, unmodified in `third_party/mkb-global/`, not built | `platform/console/hid_pad.*` | GPL-3.0-or-later | Rewritten in C++ on 2026-12-25; the header lists the rest |

| [Controller Icons](https://github.com/thyaguster/gta-vi-controller-icons-mod) `ffaa879` | `gfx.rs`, `prompts.rs`, licence and notices, unmodified in `third_party/controller-icons/`, not built | `include/kbm/gfx/icon_movie.hpp`, `src/gfx/icon_movie.cpp` | GPL-3.0-or-later; adapted there from larp `459db13`, with credits to Darner | Rewritten from Rust to C++ on 2026-12-26: only the reading part. The header lists the rest |
| RawAim, from the owner's copy of 2026-12-26, commit not recorded in it | `kbm_gta6_rawaim.c/.h`, unmodified in `third_party/rawaim/`, not built | `include/kbm/gta6/camera_hook.hpp`, `src/gta6/camera_hook.cpp`, `platform/console/game/` | GPL-3.0-or-later | Machine code unchanged, the rest rewritten in C++ on 2026-12-26; the headers list the changes |
| [RawAim](https://github.com/soldsawn/ps5-gta6-rawaim) v1.2.4, `f81c4a2`, and Control Hub v0.27, `ba8ac62` | Nothing copied. Addresses, field meanings and the layout of the shared data from `kbm_gta6_rawaim.c`, `kbm_gta6.c` and `cave.s` | `include/kbm/gta6/`, `src/gta6/` | GPL-3.0-or-later | Written anew in C++ on 2026-12-26; the header names both |
| Control Hub v0.27, `ba8ac62` | Nothing copied. One fact, that the camera's director has the vehicle at `0x298` (`src/kbm_gta6.c`), used in `src/gta6/more_facts.cpp` |
| [gta6-phone-menu](https://github.com/gabeparra/gta6-phone-menu) `66f2e92` | Nothing copied. Addresses, field offsets, and how the menu functions are called, from `src/gta6_offsets.h`, `src/ps5_injector.c`, `src/cave_ipc.h` and `src/cave_ui.h`, which credit OpenLeonidaLoader | `src/gfx/menu_list.cpp`, `src/gfx/menu_agent.cpp`, `src/gfx/prompt_keys.cpp` | MIT; the combined program there GPL-3.0 | Written anew in C++ on 2026-12-26 |
| [ML6](https://github.com/ClumsyPandal1/ML6) `e876ce5` | Nothing copied. How the game keeps tabs, groups and rows of its Settings, addresses, and which places are free, from `loader/src/g6_hub_rt.c`, `include/gta6/memory_map.h` and `database/memory_map.json` | `include/kbm/gfx/tab_agent.hpp`, `src/gfx/tab_agent.cpp`, `src/gfx/settings_tab.cpp`, `tools/tab_agent.ld` | MIT, some loader files GPL-3.0 | Written anew in C++ on 2026-12-27, with other places for the jumps |

The owner approved gta6-mnk-mod and mkb-global on 2026-12-25. Nothing else from the projects below has been imported.

**Reviewed for reuse on 2026-12-26, aim files:**

| Component | Needs | Decision |
|---|---|---|
| Facts: vehicle flag, lockpick controls | Reading the game's data | **Reused** |
| Data shared with the camera function | Reading and writing 48 bytes of data | **Reused** |
| Holding the camera behind vehicles for 2.5 s | The same | **Reused** |
| Kinds of vehicles learned from the player | Reading data | Later: it needs the player's choices from real play |
| Changing the camera function, and its machine code | Page tables, physical memory | **Reused** since the owner removed the rule against it on 2026-12-26 |
| Log function | Ghostcontrol | **Not needed**, and not authorised |

| Project | Commit | Version | Licence | Authorised by the owner |
|---|---|---|---|---|
| [PS5-Control-Hub](https://github.com/coru182/PS5-Control-Hub) | `ba8ac628a95229783f1052bd5c87853c46d231ae` | v0.27 | GPL-3.0-or-later | Yes |
| [ps5-gta6-rawaim](https://github.com/soldsawn/ps5-gta6-rawaim) | `f81c4a2`, read on 2026-12-26. Before: `43b5350cbac5147097b40ac0e2e7e73a4fed21e9`, v1.2.3 | v1.2.4 | GPL-3.0-or-later where covered | Yes, covered parts |
| [Ghostcontrol](https://github.com/srbraboo/Ghostcontrol-PS5-USB-Controller-Patcher) | `4a670978e488a9c23f94be18a65deb2fd2761f31` | - | README says GPL-3.0-or-later; no licence file | **No.** Control Hub depends on it |

TrueKeys is covered in [TRUEKEYS-REUSE.md](TRUEKEYS-REUSE.md); Controller Icons and FGNG in the [roadmap](ROADMAP.md).

Control Hub builds from whatever Ghostcontrol's newest commit is. We must pin it. RawAim's `PS5-KBM-Bridge/` is an older copy of Control Hub with the aim code added, so Control Hub is the better source for everything except the aim code.

## Control Hub `src/`

| File | Decision | Why |
|---|---|---|
| `kbm_usbfs.c/.h` | **Done**, see [USB.md](USB.md) | Reads USB endpoints with the ioctl passed in; tested on a PC. Compiles unmodified with the PS5 SDK. Limits: 2 endpoints, 64 bytes per report, and one timestamp for each batch of reports. Its tests need their engine, so move the assertions to a plain callback |
| `hid_boot.c/.h` | **Replaced**: ours also finds devices without boot format | Finds the first boot-type keyboard and mouse interface in a USB descriptor, and only those |
| `kbm_hidfix.c/.h` | **Replaced**: ours reads the format instead of guessing it | Handles mice that ignore boot format. Loses motion until it has recognised the format, and can drop fast motion (8-bit clamp, carry limited to 508). Our core takes full-width counts |
| `kbm_pad.c/.h` | **Defer** | Reads Xbox controllers; it does not provide the virtual controller. Tied to their engine and to Ghostcontrol |
| `kbm_gta6.c/.h` | **Data part done**, code change taken from RawAim | See above |
| `kbm_bridge.c` | **Reference only** | 2,513 lines of threads and globals. Good record of USB takeover order and recovery |
| `kbm_engine`, `kbm_config`, `kbm_custom`, `kbm_profiles_io`, `kbm_keys` | **Skip** | Our core already does this, with tests |
| `kbm_http`, `kbm_api`, `web/` | **Skip** | No password: anyone on the network can change settings |
| `kbm_wheel`, `kbm_netin`, `kbm_dsoff` | **Skip for now** | Steering wheels, network input and switching off a controller are outside Phase 3 |
| `kbm_migrate.c/.h` | **Skip** | No licence header, and not needed |
| `launcher/` | **Decide later** | Only needed for a home screen icon |

## RawAim

| Part | Decision | Why |
|---|---|---|
| `PS5-KBM-Bridge/src/kbm_gta6_rawaim.c/.h` | **Done**, not run on a console | See above |
| `gyro/ps5_gta6_gyro.c` | **Reference only** | Has its own licence header. Controller gyro is not a goal |
| `probe/`, `tools/unpack_fself.py` | **Do not copy** | No licence stated |
| `HANDOFF.md` | **Read for facts** | Best description of the game's camera code |

New in v1.2.4: a second change in the code for the camera behind vehicles, and it reads from the game's data whether a lockpick or hotwire minigame is on. The second is used for automatic contexts. Nobody reports it on firmware 14.xx, and changing the code is excluded: [NATIVE-AIM.md](NATIVE-AIM.md).

## How they fit our core

- **Aim matches.** Both keep running totals in radians. Ours is positive to the right, theirs to the left. They restart at 1,000 radians to keep precision; the adapter must do that, not the core.
- **Sensitivity stays ours.** Only their final step, handing over two totals, is needed.
- **Two aim versions, one needed.** Control Hub checks that the game is still alive before writing and stays off if memory is in use. RawAim can choose a free place and restores the original code on exit. Ours changes no code, so neither applies to it.
- **Mouse data is limited.** Control Hub asks for the USB boot format: 8-bit movement per report. Side buttons are parsed if the mouse sends them. Ours reads full reports: [USB.md](USB.md).
- **One keyboard and one mouse at a time.** Our `DeviceHub` allows several.

## PS5 build check

The unmodified core compiles without warnings and links using [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) v0.50 (`ps5-payload-sdk.zip`, SHA-256 `2993a69e52fea04a32bf1753318fc60b3f918ab635bdf946870e7d1849557bb2`) and clang 23.1.7. Five Control Hub files compile too: `kbm_usbfs`, `kbm_hidfix`, `hid_boot`, `kbm_pad`, `kbm_keys`. Repeat with `tools/ps5_build_check.sh SDK_DIR`.

**This proves only that it builds.** Whether threads, exceptions and the C++ library work inside a payload on firmware 14.40 is unknown. SDK v0.50 as released does not support it (found on 2026-12-25): its startup code ends the program before `main()`. `tools/prepare_ps5_sdk.sh` replaces that code with the SDK's own from commit `dfcd88c`, which lists 14.40.

## Unverified

- Upstream states console tests for some parts only. Control Hub lists its own aim port as untested on a console.
- Both target game version `01.002.001` only.
- The owner's Razer Basilisk V3 Pro is in neither project's device list.

## When something is imported

1. Copy it unmodified in its own commit, with notices, the source address and the commit above.
2. Make our changes in later commits, marked in the file with a date, as GPL section 5 requires.
3. Record it here, and bring its tests along.
