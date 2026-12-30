# Roadmap

Updated 2026-12-26. The order was approved by the owner. Merging, pushing and publishing always need separate approval.

## Stages

| Stage | Content | State |
|---|---|---|
| Stabilization | Known weaknesses, then the independent review's findings | Done, with a regression test for each finding |
| Final stabilization | The second review, device ownership, stress tests, benchmarks | Done on the PC, tested at the simulated controller. Waits for the owner's review |
| **A** Default keys | TrueKeys layout, with and without number pad | Done |
| **B** Missing actions | Bicycle, passenger, helicopter and plane apart, parachute, phone, simple actions | Core done, simulated only |
| **C** Layers | Aim, no gun, weapon wheel, radio, talk. Settings version 2 | Core done, simulated only |
| **D** Gestures | Short, hold, toggle, click or drag, key combinations | Core done, simulated only |
| **E** Analogue output | Triggers, partial sticks, meter, mouse or wheel as stick | Core done, simulated only |
| **F** Activities | Lockpicking and hotwiring, fishing, gym, drill, then others | Prepared: [MINIGAMES.md](MINIGAMES.md). Buttons need the game |
| Console integration | How it all reaches the game | Separate technical review |

## Phase 4: what can be prepared without the console

| Part | State |
|---|---|
| Phase 3 merged into `phase-3-core` | Done, locally. Rollback: tag `rollback-before-merge-2026-12-24` |
| Tab on foot: tap picks up, hold opens the weapon wheel | Done. The game's side is an assumption |
| USB reports in full width, several interfaces, unplugging: [USB.md](USB.md) | Done against a simulated kernel and the real descriptors of one mouse |
| Worksheet: situation x controller button -> action -> key -> picture, `docs/PROMPT-MAP.md` | Done as a form. 78 of 491 rows are assumed, 413 unknown, **none verified** |
| KeyGlyph as flat shapes with three colours, `tools/glyph_shapes/` | Done as a neutral format. Whether the game accepts such shapes is unknown |
| Checklist for integration: [INTEGRATION-READINESS.md](INTEGRATION-READINESS.md) | Done |
| What Controller Icons and FGNG could give us, `docs/PROMPT-REUSE.md` | Researched only. Importing needs the owner's approval |

## Phase 5: keyboard and mouse in a program of its own

The game is not involved. First milestone: the owner sees their keyboard and mouse in it on the console.

| Part | State |
|---|---|
| Two diagnostic programs: [DIAGNOSTIC.md](DIAGNOSTIC.md) | **Run on the console**: input, unplugging a keyboard, both ways to stop and giving the devices back. [Results and what is untested](DIAGNOSTIC.md#results-on-the-console) |
| An SDK that starts on 14.40 | Prepared by a script from an unreleased fix |
| A viewer on the PC, and acceptance criteria | Done: [UI.md](UI.md), [PHYSICAL-TESTS.md](PHYSICAL-TESTS.md) |
| Test on the console | First milestone reached on 2026-12-25. Reliability checks are untested |

## Phase 6: the first playable version, through a virtual controller

| Part | State |
|---|---|
| How it reaches the game, and what is missing: [INTEGRATION-ASSESSMENT.md](INTEGRATION-ASSESSMENT.md) | Done |
| Mouse to stick, with settings: [MOUSE-TO-STICK.md](MOUSE-TO-STICK.md) | Done, simulated only |
| Virtual controller and its test without a game: [PAD-TEST.md](PAD-TEST.md) | **Both passed on the console**, without a game |
| Trying it in the game | Needs a review of its own |
| Direct aiming (RawAim) | A long-term goal, confirmed by the owner on 2026-12-25. The stick's limit of about 210° per second is accepted for the first prototype only. `AimSink` stays. Examined on 2026-12-26: **no supported interface**; the known way changes the game's code. Firmware 14.40 itself is not a confirmed blocker. Our side is ready and simulated. [NATIVE-AIM.md](NATIVE-AIM.md) |

## Phase 7: the first playable prototype

| Part | State |
|---|---|
| Program for use beside the game: [PLAY.md](PLAY.md) | **Played in GTA VI 01.002.001 on 2026-12-26.** The owner calls it genuinely playable |
| 7.1: minigame mode on F4, arrow keys, sensitivity profiles, safer switching | Built, simulated only |
| 7.1: rules for automatic contexts: [CONTEXT-DETECTION.md](CONTEXT-DETECTION.md) | Built with a simulated game. Reading the real one needs a review |
| 7.1.1: fixes after an independent review; pedals always need a new press | Built, part of 7.1.2 |
| 7.1.2: fixes after a second review | **Passed all 26 checks in the game** on 2026-12-26: [results](PLAY.md#results) |
| 8: menu tabs, two weapon wheel keys, closing the phone in a car, native aiming interface | Built, simulated only |
| 10: automatic contexts with F5 and an adapter for 01.002.001 | In `kbm_native.elf`. Tried once in the game on 2026-12-26: "seemed great". The owner will look again |
| 10: native aiming | **Works in the game on the owner's console** (2026-12-26). **Complete**: [NATIVE-AIM.md](NATIVE-AIM.md#result-on-the-console) |
| 11: raw mouse measured on the console, strict `native`: [RAW-MOUSE.md](RAW-MOUSE.md) | Built and simulated. `kbm_aim.elf` waits for the owner's review |
| **Mandatory later** | **Automatic contexts in the real game**, step by step as described there |
| Later | Keyboard and mouse button prompts in the game, a pointer, settings in the game's menu, starting without a PC |

## What remains before console work

**The owner, with a PC or a normal controller**

1. Do the [controller checks](CONTROLLER-CHECK.md) in the unmodified game: which button does what, and whether tap and hold differ. This gives the first `PadLayout`.
2. The open checks in [HARDWARE-TESTS.md](HARDWARE-TESTS.md), above all 19, 23 to 27.

**On the PC, optional**

3. Descriptors of the other keyboards and mice the owner wants to use, as test data.
4. A dry run of prompt replacement with made-up icon files. Easier with the parser of Controller Icons, if its reuse is approved.
5. Optional aircraft steering with the mouse, off by default.

**Then the console review**, a separate decision. Proposed order; the conditions for each step are in [INTEGRATION-READINESS.md](INTEGRATION-READINESS.md):

1. Which tools run on 14.40, and whether our C++ code runs at all: threads, exceptions, clock.
2. A test program that finds USB devices and shows what they send. It changes nothing in the game. *Built in Phase 5, see above.*
3. A virtual controller, tried in a harmless place first.
4. Reading what the game is doing. Without it, contexts must be switched by hand.
5. Camera, prompts and a settings page in the game, for `01.003.001`.

**Unknown until then:** all buttons and timings in [ASSUMPTIONS.md](ASSUMPTIONS.md), delay on the console, and whether the game's prompts can be told apart.

UI state: [UI.md](UI.md). Design of C to E: [LAYERS-AND-GESTURES.md](LAYERS-AND-GESTURES.md).

## What other projects can give us

"Approved" means the owner allowed reuse. Every import still follows [UPSTREAM.md](UPSTREAM.md), and console code waits for its own review.

| Project | Licence | What for | Stage | State |
|---|---|---|---|---|
| [Control Hub](https://github.com/coru182/PS5-Control-Hub) | GPL-3.0-or-later | USB transfers; later raw aim | Console | **USB transfers ported**: [USB.md](USB.md) |
| [RawAim](https://github.com/soldsawn/ps5-gta6-rawaim) | GPL-3.0-or-later where stated | Raw camera aim | Console | Approved for the covered parts |
| [mkb-global](https://github.com/rbalage/mkb-global) | GPL-3.0-or-later | Virtual controller; later the vehicle flag | Console | **Virtual controller ported**: [PAD-TEST.md](PAD-TEST.md) |
| [gta6-mnk-mod](https://github.com/PhialsBasement/gta6-mnk-mod) | GPL-3.0 | Mouse to stick | Console | **Ported**: [MOUSE-TO-STICK.md](MOUSE-TO-STICK.md) |
| [TrueKeys](https://github.com/FiveNine/truekeys) | **GPL-3.0-only** | Key layout (adopted). Trigger pressure, phone movement, fishing wheel | A, then E and F | **Three parts ported**, licence accepted: [TRUEKEYS-REUSE.md](TRUEKEYS-REUSE.md) |
| [Controller Icons](https://github.com/thyaguster/gta-vi-controller-icons-mod) | Prompt code GPL-3.0-or-later, installer MIT, art CC0 | Replacing the game's button icons with KeyGlyph: movie parser and icon replacement | Prompts in the game | Approved on 2026-12-26; the reading part is in use: [INGAME-PROMPTS.md](INGAME-PROMPTS.md). Made for the Xbox build on PC, so the address part cannot carry over |
| [FGNG](https://github.com/Swordpdf/ps5-fgng) | GPL-3.0-or-later, some shaders MIT | Drawing over the game, a tab in its Settings menu, reading patch files | Prompts and settings in the game | On the roadmap; reuse not approved yet. Made for `01.002.001` |

Not used: Ghostcontrol and VI-Patch, which have no licence file. We read VI-Patch for facts only.

## Prompts in the game

This is a main goal, separate from the browser page. The first steps need no console: turn KeyGlyph pictures into the game's icon format, and test them with made-up files. Details: [INGAME-PROMPTS.md](INGAME-PROMPTS.md).

## Settings inside the game, and living with other mods

Future objectives. They do not hold up the work above, and all need the console review first.

| Objective | What the core already has | What is missing |
|---|---|---|
| A Keyboard & Mouse tab in the game's Settings | `SettingsService`: labels, bounds, checks, layouts, layers, all from `describe` | A way to add a tab on `01.003.001` |
| Rebinding in the game | `capture_start`, `rebind`, `reset`, conflict warnings | The page itself |
| Changing sensitivity while playing | `apply` takes effect at once, with no restart | The page itself |
| Settings that survive a restart | Safe saving, detection of edits from outside | A place on the console the mod may write to |
| Working beside other mod menus | - | Knowing whether another menu is open |
| Adjustable shortcuts for our own menu | Key combinations and holds | An action for it, and a check against the shortcuts below |
| One owner of the input at a time | `focus_lost` releases everything and fires nothing | A signal from the other menu. No common one exists |
| The game does not react while a menu is used | The same, or the context `menu` | The same signal |

What the other projects say (their documentation, read on 2026-12-23 by lana; nothing was run):

| Project | Game version | Relevant facts | Licence |
|---|---|---|---|
| [Leonida Enhanced Edition](https://github.com/lowbit/leonida-enhanced-edition) `976b9915` | **`01.003.001`** | Native LEONIDA rows in the menu, marked as live or next start. R3 with D-pad right or left is taken. No promise about who owns the input | No licence for the whole: facts only |
| [ML6](https://github.com/ClumsyPandal1/ML6) `e876ce5d` | `01.002.001` | Native MODS and MOD OPTIONS tabs, where other mods can add sliders and switches. One shared message area with an owner (`g6_ui_owner`). L1 with touchpad, held, is its panic reset | MIT, with GPL-3.0-only parts |
| [FGNG](https://github.com/Swordpdf/ps5-fgng) `d0417f5a` | `01.002.001` | Own tab; changes from outside appear when the tab is built again. No protocol for shortcuts or ownership | GPL-3.0-or-later, some parts apart |
| [GrandTheftMenu](https://github.com/APOTHEKKER/GrandTheftMenu) `a8fc97a8` | `01.002.001` | Native PATCHES tab and a menu of its own on L3+R3+L1+R1, adjustable. Its changelog records shortcuts leaking into the game | No general licence: facts only |

Conclusions so far:

- **ML6's MOD OPTIONS is the most promising place** for our settings if it reaches `01.003.001`: it is meant for other mods, and its licence fits. Leonida proves that native rows work on the owner's version, but its code cannot be used.
- **There is no common rule for who owns the input.** Until there is, the safe behaviour is ours: when unsure, send nothing.
- Our own shortcut must avoid those above and be adjustable. A keyboard key avoids them all.

## Known gaps

- Next and previous weapon, and other actions, may have no button on the PS5: [ASSUMPTIONS.md](ASSUMPTIONS.md).
- Only one program may write the settings file at a time. This is documented, not enforced; edits made by others are noticed.
- If the desktop refuses to lock the pointer later on, the test application does not notice.
- The list of radio episodes has no layer of its own: how the PS5 version moves through it is unknown.
- "Pick up weapon" and landing gear have no default key until someone has seen how the game handles them.
- One minigame directly after another keeps the level of the pressure meter.
- `StickSpeed` starts at a quarter of the stick to get past the game's dead zone. That is a guess, and there is no page to measure it: it needs the game.
- An adapter that calls `apply_game_state` while input arrives on another thread can see one event between two of its facts. The next update puts it right.
- Every update of the prompts builds strings and lists (29 allocations for four prompts), and compares each prompt with all others. Harmless on a PC; measure on the console before changing it.
- The way to an action is worked out twice, in `Input` and for prompts in `src/ui.cpp`. Random tests play every shown path back to keep them alike.
- A prompt for `aim` while driving keeps the controller icon, because no key does only that: it is a drawn weapon that aims.
- On a PS5 only the diagnostic programs have run, without a game. Nothing has controlled GTA VI.
