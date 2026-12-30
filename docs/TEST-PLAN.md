# Test plan

## Host-side checks

Automated; run `ctest --preset debug`, and `asan-ubsan` and `tsan` before merging.

- [x] The six state bugs from the first review, one or more `regression_*` tests each.
- [x] Keys held across context, device, focus and binding changes.
- [x] Aim units, signs, sensitivity, ADS and inversion.
- [x] Cursor centring, clamping, scaling and visibility.
- [x] Wheel notches, fractions and reversal.
- [x] Device thresholds, hysteresis and cooldown.
- [x] Configuration parsing, validation, conflicts and file saving.
- [x] Identical totals at 30, 60 and 120 fps, including a 1000 Hz mouse.
- [x] Concurrent producers and consumers.
- [x] Prompt holds and UI JSON.
- [x] Vehicle profiles, radial menus, key capture and rebinding.
- [x] Several devices, hotplug, lost kernel events and evdev decoding.
- [x] The real kernel path at 1000 Hz, with a virtual device (`-DKBM_UINPUT_TESTS=ON`).
- [x] Regressions from the 0.3.0 review, and from the independent review of phase 3.
- [x] Layers in both opening orders, blocked keys, and what the game says about its menus.
- [x] Short, hold, toggle, click, drag and combinations, exactly at their limits and with interruptions.
- [x] Every path a prompt can show, played back in every context, both keyboard layouts and with other layers open.
- [x] The same with random key bindings and starting states (600 configurations in the suite, 48,000 in a separate run).
- [x] Random input gives the same result whether someone looks every millisecond or only at the end.
- [x] After any random input, unplugging everything leaves nothing on and nothing waiting.
- [x] Unplugging one of two devices, for every trigger, measured at the simulated controller.
- [x] Several devices in one frame, combinations split over two devices, more presses than the core remembers.
- [x] The weapon wheel stops shots in every context that has one.
- [x] Every action reachable in both layouts; the compact one without number pad keys.
- [x] Trigger pressure, sticks from mouse and wheel, at 20 to 250 frames a second.
- [x] The whole way from a simulated game being asked to what reaches the controller, at 30, 60 and 120 fps.
- [x] Version 1 files converted without losing the player's keys.
- [x] USB descriptors and reports, random ones too, against a simulated kernel; recovery after lost reports, also through "too many keys".
- [x] The live settings page over a real local connection, in Firefox.
- [ ] Real hardware, partly done: [HARDWARE-TESTS.md](HARDWARE-TESTS.md).
- [ ] Browser pointer capture on the user's actual Linux desktop.
- [ ] Compare real device-event timing against test fixtures.

## Console checks (pending)

Kernel/payload availability does not establish a game input interface. All console checks remain pending until supported tools and runtime are verified.

- [ ] Physical USB keyboard and mouse detection.
- [ ] Device report accuracy (no dropped releases).
- [ ] Controller fallback and prompt switching.
- [ ] Native camera delta path (no artificial stick dead zone, acceleration or clamping).
- [ ] Safe focus changes between gameplay, menu and map.
- [ ] Original cursor and prompt assets usable with authorized UI integration.
- [ ] Offline gameplay smoke test and restart recovery.

## Number of tests

The count depends on the build. `uinput_loopback` exists only with `-DKBM_UINPUT_TESTS=ON`, because it creates a temporary virtual input device. That is why 0.3.0 has 104 tests by default and 105 with the option. Without SDL3, the desktop test is missing too; off Linux, so are the evdev tests.
