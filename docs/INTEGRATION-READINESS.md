# Ready for integration?

2026-12-25. For a personally owned PS5, firmware 14.40, GTA VI `01.002.001` (`01.003.001` stays supported), offline. **The PC side is ready for a console review. The integration itself is not ready to start**: it lacks the owner's button checks and a decision on how to reach the game. **A program of its own shows keyboard and mouse on the console, without the game** (2026-12-25): [results](DIAGNOSTIC.md#results-on-the-console).

How sure we are:

- **Tested**: automated, on a PC
- **Simulated**: against a stand-in; the real thing may differ
- **Owner**: seen by the owner with real devices, on a PC
- **Unknown**: nobody has seen it

## Gates

Nothing in a later gate starts before the earlier ones are closed.

### Gate 1: PC side

| ✓ | Item | Proof |
|---|---|---|
| ☑ | Input core: bindings, layers, gestures, contexts, several devices, unplugging | Tested, stress tests; first round by the owner |
| ☑ | Controller and camera output through interfaces, never sent when in doubt | Simulated |
| ☑ | Settings: file, service, live page on this computer | Tested; owner satisfied |
| ☑ | USB reports in full width, recovery after lost reports | Simulated kernel, real descriptors of one mouse, no recorded reports |
| ☑ | Prompts choose the key that really works, or keep the controller icon | Simulated |
| ☑ | Core and USB code compile and link with the PS5 SDK | Build only. The released SDK v0.50 cannot start on 14.40, see below |
| ☑ | A program that lists and shows USB devices and gives them back: [DIAGNOSTIC.md](DIAGNOSTIC.md) | Simulated bus; run by the owner on 14.40, some checks open |
| ☑ | Licences and origins recorded | [UPSTREAM.md](UPSTREAM.md), [TRUEKEYS-REUSE.md](TRUEKEYS-REUSE.md) |
| ☐ | Open device checks, above all Tab on foot (27), vehicles (23 to 25) and F4 (26) | [HARDWARE-TESTS.md](HARDWARE-TESTS.md) |

### Gate 2: what each button does, by the owner with a normal controller

No mod is needed, only the unmodified game.

| ✓ | Item | Why it blocks |
|---|---|---|
| ☐ | The essential part of the [controller checks](CONTROLLER-CHECK.md) | Without buttons there is no `PadLayout`, and nothing is sent |
| ☐ | Where tap and hold differ: on foot and in vehicles, L1 first | Decides Tab: pick up, draw, weapon wheel |
| ☐ | Is there a button for next and previous weapon? | If not, a virtual controller cannot offer it |
| ☐ | Write down the game's version with each result | Results count for that version only |

### Gate 3: decisions by the owner

| ✓ | Decision |
|---|---|
| ☑ | Test a program of our own on the console, without the game (2026-12-25) |
| ☐ | Start the review for the game itself |
| ☐ | Which way in is acceptable: tools, risk to saves and to the console, how to get back |
| ☐ | Reuse of Controller Icons' parser and of parts of FGNG: [PROMPT-REUSE.md](PROMPT-REUSE.md) |
| ☑ | Reuse of the camera code in RawAim, for `01.002.001`, also around the write protection (2026-12-26) |

### Gate 4: the console, one harmless step at a time

| ✓ | Step | Done when | If it fails |
|---|---|---|---|
| ☐ | Saves are backed up, firmware and tools are written down | It can be undone | Stop |
| ☐ | The core runs as a program of its own: threads, exceptions, clock, writing a file | Its own tests pass there | Find out which part of C++ is missing |
| ☐ | A program lists USB devices and shows their reports. The game is not involved | Keys, side buttons and fast movement are right for 10 minutes; unplugging is noticed | Boot format, or another way to read USB |
| ☐ | Our program lets go of the devices when it ends or crashes | The console works as before, without a restart | Stop until solved |
| ☐ | A virtual controller, tried in the system menu. Works from keyboard and mouse, some buttons not tried yet: [PAD-TEST.md](PAD-TEST.md) | Each button arrives once | No integration this way |
| ☐ | The game's state can be read: context, aiming, weapon in hand, menus | It agrees with the screen for a whole session | Change contexts by hand; layers follow the keys |
| ☐ | Walking and driving in the game | No button stays down after unplugging, pausing or leaving the game | Stop |
| ☐ | Camera without a stick | The same hand movement turns by the same angle at any frame rate | Mouse through the stick, clearly worse |
| ☐ | Prompts, cursor, settings in the game | | The original icons stay; settings through the browser |

## What the first console test depends on

| Needed | State |
|---|---|
| An SDK that starts on 14.40 | v0.50, the latest release, ends the program before `main()` there. `tools/prepare_ps5_sdk.sh` takes the SDK's own fix of 2026-12-23. It starts on the owner's console |
| Compiler for the startup code | The SDK itself uses clang 18. With a newer one a crash was reported on 14.23, cause unproven. Built with clang 23, it starts on 14.40 |
| An ELF loader that works on 14.40 | The owner's. `elfldr` v0.28 is older than the SDK's support for 14.40, but the owner's starts our programs. Version unknown |
| The right to open `/dev/ugen*`, to detach drivers and to restart a device | Granted on the owner's console |
| The console's USB calls behave as in FreeBSD 11 | Control Hub's author reports it for 5.02, 10.60 and 11.60, and what we use works on 14.40. Unplugging a keyboard was noticed, tried once |
| kstuff | Our program does not use it. Whether the loader or the jailbreak needs it: the owner's setup |

## What the core needs from an adapter

| Interface | Direction | Must provide |
|---|---|---|
| `usb::Reader` | in | An open device, its descriptors, one call for each poll, the time |
| `DeviceHub`, `focus_lost`, `focus_gained` | in | Whether the game is in front and has the input. When unsure: lost |
| `GameStateSource` | in | What the game is doing. An empty field means unknown, never "no" |
| `PadLayout` | in | Gate 2. There is no default |
| `PadSink` | out | One controller frame; must report failure |
| `AimSink` | out | Total rotation, and giving the camera back |
| Result of `GameLink::update` | out | Drawing the key it names for each prompt, or leaving the original icon |

One clock for all of them. Which thread may do what: [ARCHITECTURE.md](ARCHITECTURE.md#threads).

## Rules for the first run in the game

1. Offline, with a copy of the save.
2. The normal controller stays connected and takes over at once.
3. When something is unknown, late or fails, we send neutral.
4. One new thing at a time, and written down with version, date and result.
5. Results are recorded here as verified only when a person has seen them on the console.
