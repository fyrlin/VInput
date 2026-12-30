# Prior art review

Reviewed 2026-12-23 from each project's public README, changelog, credits, build docs and technical notes, plus file listings. **Their source code was not read or imported**, so this core stays independently written. Claims about behaviour are theirs; nothing was tested here. This is not legal advice.

| | ps5-gta6-rawaim | PS5-Control-Hub |
|---|---|---|
| Revision | `43b5350` | `ba8ac62` |
| Purpose | GTA VI raw aim on top of a fork of the bridge | General keyboard, mouse, pad and wheel support |
| Language | C | C, with a web settings page |
| GTA VI version | 01.002.001 | 01.002.001 for 1:1 aim |
| Firmware reported by users | 10.60 (issue report) | 5.02, 10.60, 11.60 |

**Neither documents support for our targets: GTA VI 01.003.001 and firmware 14.40.**

## Licensing

- **PS5-Control-Hub**: GPL-3.0 licence file; its credits say GPL-3.0-or-later. Its title database is MIT and its launcher tooling is GPL-3.0-or-later.
- **ps5-gta6-rawaim**: no licence file at the repository root. `PS5-KBM-Bridge/` contains the GPL-3.0 text, and the README names GPL-3.0-or-later in its credits. `gyro/ps5_gta6_gyro.c` carries its own GPL-3.0-or-later header. The licence of `probe/`, `tools/unpack_fself.py` and `HANDOFF.md` is not stated clearly. Ask the author before reusing those parts. See [UPSTREAM.md](UPSTREAM.md) for the audit by file.
- **PS5 Payload SDK**: GPL-3.0-or-later, according to its README, except for its FreeBSD headers.

Copying or linking GPL code into something we distribute means distributing that whole work under the GPL, with source. Private use does not trigger this. Facts and ideas, such as "accumulate motion as totals", are generally not covered by copyright, but their text and code are.

This repository is GPL-3.0-or-later; see `LICENSE`. Compatibility of what we use today:

| Dependency | Used by | Licence | With GPL-3.0-or-later |
|---|---|---|---|
| SDL3 | `kbm_desktop` only | Zlib | Compatible |
| Linux input headers | `platform/linux` only | GPL-2.0 with the syscall exception | Compatible: the exception covers ordinary programs |
| GCC runtime libraries | Everything | GPL-3.0 with the runtime exception | Compatible |
| KeyGlyph 0.4 | UI | Our own work, GPL-3.0-or-later | Compatible. The pack itself is unchanged and holds no notice; the README states its licence. |
| PS5 Payload SDK | Build check only | GPL-3.0-or-later | Compatible |

Nothing found so far blocks GPL-3.0-or-later.

## Components that look portable

Judged from documentation and file layout only.

| Component | Where | Value to us |
|---|---|---|
| USB HID report parsing, with fixes for real devices | `src/hid_boot`, `src/kbm_hidfix` | High. We have no HID layer. Known problems: 16-bit motion behind a boot-protocol claim, receivers with several interfaces, macro interfaces. |
| Simulated USB tests | `tests/test_usbfs.c` | High, as a model for our adapter tests |
| Simulated game process tests | `tests/test_gta6_sim.c` | Medium, as an idea for a fake consumer |
| Profile format and per-game key data | `docs/custom-profiles.md`, `data/profiles` | Medium. Useful for checking our defaults. |
| Web settings page | `web/` | Low. Our UI is designed separately. |

Not portable, and out of scope for this phase: USB access on the console, the virtual controller, and everything that touches the game's memory.

## Architectural differences

| Topic | Theirs | Ours |
|---|---|---|
| Output | Virtual controller, plus a direct camera path in GTA VI | Controller state and camera angles through interfaces; nothing implements them on a console |
| Aim | Running totals in radians that the consumer differences | The same principle, arrived at for the same reason |
| Contexts | On foot, vehicle, bike, aircraft; menu inferred from the camera hook going quiet | Gameplay, car, motorcycle, boat, aircraft, menu, map, minigame, set explicitly |
| Keys per action | 2 | 4 |
| One key, two actions | Refused within a mode | Allowed with a warning |
| ADS | One flat multiplier; their notes list FOV scaling as future work | Multiplier plus a run-time `aim_scale` for FOV |
| Physical controller | Must be off or disconnected; the game keeps using it otherwise | Only modelled as device switching. **The real constraint is not solved here.** |

## Lessons to carry forward

- **Vehicles are not one context.** Their users asked for separate bike and aircraft controls, and a wheelchair counts as a vehicle.
- **Minigames need a held stick direction.** Relative mouse motion snaps back to centre. This affected lockpicking and hotwiring.
- **Radial menus** (weapon wheel, radio) need the mouse to act as a stick while a key is held.
- **Version checks matter.** Every address they document is for 01.002.001 and must be assumed wrong for 01.003.001.

## In-game prompts

See [INGAME-PROMPTS.md](INGAME-PROMPTS.md), which corrects the earlier view that no in-game route is known.
