# What we can reuse from TrueKeys

Source: [FiveNine/truekeys](https://github.com/FiveNine/truekeys) v0.6.2, commit `4393c80e61ec52fd7d9274233110d6dc6c7fcabd`. Read on 2026-12-23 by Claude and by Codex (lana) separately, then compared. The code was read, not run. The owner accepted GPL-3.0-only for the combined distribution, and **three parts have been ported** ([UPSTREAM.md](UPSTREAM.md)). The key layout itself is in [TRUEKEYS-AUDIT.md](TRUEKEYS-AUDIT.md).

## Result

- **Nothing can be used as it is.** All of it is Rust; our core is C++20, and putting a Rust runtime into a PS5 payload would add a second toolchain for a few hundred lines.
- **Three small calculations are worth porting** instead of inventing again, about 300 lines: trigger pressure, the fishing wheel and moving through the phone. They need no Windows or game calls once trimmed, and come with tests.
- **Others looked reusable but are not:** their stick, pool and map calculations give different results at different frame rates.
- **The big parts (bindings, layers, settings) should be our own.** Theirs are built around Windows key codes and the game's PC action names, and ours already does part of the work. We take the behaviour and the edge cases.
- **The combined program is therefore GPL-3.0-only.** See below.

## Licence

| Part | Licence | Evidence |
|---|---|---|
| The project | **GPL-3.0-only** | `Cargo.toml:8`, `installer/Cargo.toml:6`, `LICENSE`. Source files have no licence header |
| `installer/src/editor/` (`doc`, `model`, `ops`, `swap`) | Ported from ClearW0lf's editor, GPL-3.0-or-later, used here under version 3 | File headers, `THIRD-PARTY.md` |
| Artwork and font data | Kenney CC0; outlines from DejaVu; Noto labels | `THIRD-PARTY.md`. We use none of it |

Ours is GPL-3.0-**or-later**. Copying *or translating* their code is allowed, but then:

- the ported files are GPL-3.0-only and keep their credit;
- our own files stay "or later", but **the finished program as a whole can only be distributed under version 3**.

For this project that costs little: it only rules out a later GPL version. RawAim, Control Hub, Controller Icons and FGNG remain compatible.

**Decided by the owner on 2026-12-23:** accepted. The three parts marked ADAPT live in folders of their own, so that they can be replaced later.

This is our reading of the licences, not legal advice.

## Components

REUSE: directly. ADAPT: port with changes. REIMPLEMENT: our own code, their behaviour. SKIP: not useful here. Paths are in `crates/controls/src/` unless stated.

| Component | Class | Source | Reason and what to take |
|---|---|---|---|
| Binding for each situation | **REIMPLEMENT** | `config.rs` 856-973 | Theirs maps key to game actions, ours maps action to keys, which prompts and the settings page need. Take: the first section that names a key wins; an empty entry hides the key |
| Layers and priority | **REIMPLEMENT** | `config.rs` 943-973; `lib.rs` 2356-2436 | Priority follows from the order of scanning, repeated until stable. We use a fixed order. Take: the wheel switches off aiming, a held mouse button is not stolen by [talk], nested radio layers |
| Key and mouse binding settings | **REIMPLEMENT** | `config.rs` 363-658; `config/truekeys.ini` | Windows key codes, `F13`-`F23` helper keys, game action names. The layout itself is adopted as facts |
| Short press and hold | **REIMPLEMENT** | `tap_hold.rs` (220 lines, 3 tests) | Small, and has two faults for our use (below). Take the values 220 ms and 120 ms, and the tests |
| Toggles | **REIMPLEMENT** | `lib.rs` 2557-2596 | A few lines tied to their loop. Take: cleared on focus loss and state change |
| **Trigger pressure** | **ADAPT** | `meter.rs` 205-252 `Toggle`; 283-418 `Split`, `Repress` (15 tests in the file) | Tested feel: tap or hold, one level or two, a new press after a clear drop. Leave out drawing, and lines 255-281, which know game actions and the drill |
| Partial stick, limited motion | **REIMPLEMENT** | `cable.rs` 23-59 `Stick`; `pool.rs` 53-75 `Cue` | Depends on the frame rate: 7 counts give a push of 0.625 at 16 ms, but nothing at 33 ms if the mouse then stops. `Cue` also adds an unexplained 0.01 to the other axis. Take: the same movement must bend the same amount |
| Wheel zoom | **REIMPLEMENT** | `scope.rs` 32-55 `Zoom` | Ten lines, and it rounds small steps of fine-grained wheels down to 0 for short settings. Take: one continuous press for each spin, at most 4 notches ahead |
| **Wheel as a turning stick** | **ADAPT** | `fishing.rs` 80-125 `FishingWheel` | Limited speed, returns to neutral after 150 ms. The limit of 0.45 radians *per frame* must become one per second. Leave out `FishingPhase`, which reads the game |
| Map movement | **REIMPLEMENT** | `worldmap.rs` 162-169 `zoom_step`, 455-460 `keyboard_pan_step` | A few lines. The zoom covers 0.50 of a notch in one step of 30 ms, but 0.44 in two of 15 ms. The rest of the file is fixed addresses: SKIP |
| **Moving through the phone** | **ADAPT** | `phone_navigation.rs` (97 lines, 3 tests) | Mouse movement to single steps, with repeat. It returns Windows key numbers; ours must return directions |
| Click or drag on the map | **REIMPLEMENT** | `lib.rs` 2033-2057, 2982-3005 | Inside the main loop. Take: `abs(dx) + abs(dy)` added up, above 30 counts, is a drag, the click fires on release |
| Mouse routing | **REIMPLEMENT** | `camera.rs`, `menu.rs`, `confine.rs` | Windows input and fixed addresses. Our running totals already do this |
| Weapon and radio wheels | **REIMPLEMENT** | `weapons.rs` 420-599; `radiomenu.rs`; `truekeys.ini` 448-522 | Needs the game's inventory. Radio stations are stepped by timing (0-650 ms), which is a guess for PS5 |
| Minigames | **REIMPLEMENT** | `lib.rs` 2060-2097, 2895-2918; `truekeys.ini` | The calculations are in the ADAPT rows; the rest depends on what the game reports |
| Choosing prompts | **REIMPLEMENT** | `crates/runtime/src/icons.rs` (11 tests) | Built on Xbox button numbers, and falls back to other states, where we keep the original icon. Take: prefer keys to the wheel, key with the fewest jobs first, layered keys |
| Drawing prompts | **SKIP** | `crates/runtime/src/glyphs.rs` | Hooks and addresses of the PC version |
| Controller or keyboard switching | **SKIP**, tests as reference | `device.rs` (7 tests) | Works around controllers simulated by the PC host, and may lose the first press. Ours keeps it |
| Upgrading settings files | **REIMPLEMENT** | `patcher/ini_upgrade.py`; `installer/src/ini.rs` | Guesses which old defaults a file came from by comparing 61 copies. We avoid the problem by storing what the player set: see the design. Take: backup first, never lose a player's key |
| Applying with a way back | **REIMPLEMENT** | `installer/src/app/engine.rs` 87-207 | Backup, safe write, undo if the game rejects it |
| Settings editor, presets | **REIMPLEMENT** later | `installer/src/editor/` | We have an editor. Ideas: swap two keys, a GTA V style preset |
| Installer, hooks, camera, menus, loaders | **SKIP** | `host/`, `hooks.rs`, `camera.rs`, `menu.rs`, `native_host`, `patcher/truekeys_patch.py` | PC version only |

## Why each component was not taken

Looked at again on 2026-12-23, after the licence was settled. Each has one main reason:

| Component | Reason | In one sentence |
|---|---|---|
| Binding for each situation; key and mouse settings | Architecture | Key to game action, on Windows key codes; prompts and settings need action to keys |
| Layers and priority | Architecture | Priority comes from the order of their scanning loop |
| Short press and hold | Architecture | Looks once per frame; ours goes by the times of the events and does not miss a hold between frames |
| Toggles; click or drag; mouse routing | Existing equivalent | A few lines inside their main loop; ours are in `Input` |
| Partial stick | Architecture | Gives different results at different frame rates; ours (`kbm/analog.hpp`) does not |
| Wheel zoom; map movement | Existing equivalent | Notches already reach the game as separate presses, and keys push the map's stick |
| Weapon and radio wheels | Platform | Need the game's inventory and its PC addresses. The keys were adopted |
| Rest of the minigames | Platform | Read the PC game's list of recently used actions |
| Choosing prompts | Existing equivalent | `prompt_path()` also covers layers and is tested by playing every path back |
| Drawing prompts; hooks, camera, menus, loaders | Platform | Addresses and code of the PC version |
| Device switching | Existing equivalent | Ours also keeps the first press |
| Upgrading settings files | Existing equivalent | We store what the player set, so there is nothing to guess |
| Applying with a way back | Existing equivalent | Checks before applying, safe write, refusal when the file changed |
| Settings editor, presets | Excessive cost | A Rust program for Windows; two ideas are kept for later: swap two keys, a GTA V style preset |
| Meter picture, fonts, artwork | Existing equivalent | We draw our own, in KeyGlyph's style |

No component was refused for its licence.

## Test ideas to bring over

As our own tests, in C++ and in the UI, for both keyboard layouts:

1. Inherited, hidden and nested keys. LMB, RMB and wheel held together. E before a click and a click before E.
2. Short presses in close succession. Release exactly at the limit. Focus loss, rebinding and key repeat in the middle of a press.
3. Pressure: small movements during a tap, both axes apart, starting at zero, rejoining.
4. Same movement at 30, 60 and 120 fps gives the same angle, also for very small movements and at the limits. Reversal. Return to neutral.
5. Map: 30 and 31 counts, a drag that returns to its start, focus loss during a drag, diagonal speed.
6. Weapons: the same slot again, an item that disappeared, gadgets left out.
7. Leaving the hotwire minigame with W held.
8. Prompts: hidden keys, pairs of directions, one key with two jobs.
9. Settings: removed defaults, own keys, edits from outside, failed writes.

## Faults not to copy

Found by lana and confirmed in the source (`tap_hold.rs` 57-122 for the short press):

- A key held longer than the limit, but released before the next frame looked at it, counts as a short press. We compare the times of the events.
- Movement that depends on the frame rate, in the four places named in the table.
- If the key's binding changes to another short/hold binding while it is down, the old one still fires. We cancel it.

And: the pressure level can stay at 0% without the player noticing. Ours returns to 100% when leaving the vehicle.

## Where our two studies differed

| Topic | lana | Claude | Agreed |
|---|---|---|---|
| Layers, short/hold | ADAPT | REIMPLEMENT | REIMPLEMENT: the rules carry over, the code does not fit |
| Device switching | ADAPT the tests | SKIP | SKIP the code, keep the test ideas |
| Sticks, zoom, map movement | ADAPT, later showed the frame rate faults | ADAPT | REIMPLEMENT |
| Upgrading settings | Store version, layout and explicit player choices | Store only what differs from the defaults | lana's: a player's key that equals a default must stay the player's |

"REUSE" stays empty: lana used it for test ideas only, and those are listed above.

## Compatibility with the PS5

- All facts about game actions, timings and menus come from a PC build. None is confirmed for the PS5 version `01.003.001`.
- TrueKeys sends the game's own actions. A virtual controller sends buttons, and several actions share one button. No calculation listed here solves that; see [LAYERS-AND-GESTURES.md](LAYERS-AND-GESTURES.md).
- The ADAPT parts need no game access, so they can be tested on a PC.

## How the import was done

1. Copy each original file unmodified to `third_party/truekeys/`, with `LICENSE`, commit and authors, in a commit of its own. It is not compiled.
2. Port it to C++ in `src/truekeys/`, one file each: `SPDX-License-Identifier: GPL-3.0-only`, the original project named, date and changes listed.
3. Port its tests first. Then add ours: frame rates, time running backwards, focus loss.
4. Record it in [UPSTREAM.md](UPSTREAM.md) and in the README's licence section.
5. All three came with stage E, because they share the routing of the mouse. Tests: `tests/truekeys_test.cpp`.
