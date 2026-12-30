# Console integration plan

Target: personally owned PS5 on firmware 14.40, GTA VI 01.002.001 since 2026-12-25, with 01.003.001 still supported, offline gameplay. The specific release and console capabilities must be checked first. User-mode homebrew, kernel privileges, game plugin support and hypervisor access are separate capabilities.

## Adapter boundary

The only part that reaches into the game is `platform/console/game/` with `src/gta6/`, for one version: [NATIVE-AIM.md](NATIVE-AIM.md). Addresses in that version are included, proprietary code or Sony binaries are not, except the 24 bytes of the game that are recognised and restored.

| Component | Responsibility |
|---|---|
| Device adapter | Report key transitions, relative mouse counts, mouse buttons, wheel, disconnect/focus events. Suppress key autorepeat and device noise. |
| Input core | Resolve context-sensitive bindings, normalize WASD, accumulate mouse deltas once, track held/pressed/released actions. |
| Game adapter | Translate Frame into supported movement, camera and UI actions via legitimate game-mod interfaces if available. |
| UI adapter | Choose prompt and cursor assets from the active input device. |
| Diagnostics | Measure event frequency, frame timing, disconnects, and action delivery. |

The frame result is an intent, not an actual PS5 input injection mechanism. Keep device acquisition and game-specific integration separate. Give each consumer its own `FrameReader`, so motion is applied exactly once per consumer. For any future game-adapter work, start with an authorized interface, SDK, homebrew application, or documented mod API.

## Before the first test

- [ ] Verify the actual developer release and exact 14.40 compatibility; distinguish kernel exploit and kstuff availability.
- [ ] Record console model, firmware, jailbreak version, public SDK version and supported features.
- [ ] Preserve saves and avoid firmware changes while checking compatibility.
- [ ] Identify whether a supported homebrew SDK exposes direct USB keyboard and mouse events on this firmware.
- [ ] Build a harmless standalone input-test application first, if supported.
- [ ] Verify key down/up, mouse relative coordinates, wheel, simultaneous buttons, disconnect and reconnection.
- [ ] Measure input cadence and confirm that the cursor does not remain captured on exit.
- [ ] Identify whether the game exposes a supported offline mod interface for camera and movement.
- [ ] Evaluate feasibility before implementing a game adapter. If direct game integration is unavailable, record the missing dependency.
- [ ] Test prompts, map cursor and interactions only after basic input is reliable.
- [ ] Keep all game-specific test data, offsets and private console details out of the public repository.

The order of the steps, what counts as success, and what is still missing: [INTEGRATION-READINESS.md](INTEGRATION-READINESS.md). How USB reports are read: [USB.md](USB.md).

Nothing here promises that an interface to the game or usable USB input exists on this firmware.
