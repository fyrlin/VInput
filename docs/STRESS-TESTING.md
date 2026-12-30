<!-- Copyright (C) 2026 fyrlin -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# Host stress tests and performance

These programs use the PC core, a simulated controller layout and synthetic event times. They need no input device, desktop, console or game. No run below measures USB latency or delivery to a game.

## Run

From the repository root with CMake and Ninja, the Release build treats warnings as errors. The benchmark is opt-in. The stress tests also run under the normal CTest presets.

```sh
cmake --preset release -DKBM_DESKTOP_APP=OFF
cmake --build --preset release --target kbm_stress kbm_usb_stress kbm_bench -j 4
ctest --preset release -L stress
cmake-build-release/tests/stress/kbm_stress --quick
cmake-build-release/tests/stress/kbm_stress --seed 800 --runs 40 --steps 5000
cmake-build-release/tests/stress/kbm_stress --suite rate --seed 960 --runs 1 --steps 300000
cmake-build-release/tests/stress/kbm_stress --suite shared --seed 960 --runs 1 --steps 5000
cmake-build-release/bench/kbm_bench 100000
```

For `kbm_stress` the default is three seeds starting at 960, 400 steps each. Each suite restarts the same 32-bit Mersenne Twister per seed. The seed increments once per run and wraps at 32 bits. Steps range from 1 to 1,000,000. Use smaller runs for instrumented builds. The trace lives in memory and scales with steps per run.

| Suite | One step | Independent expectation |
|---|---|---|
| `buttons` | 0–13 key edges and one frame | Two keyboards and two mice. Merge held keys, classify J by elapsed time, apply Ctrl+K toggle or plain K, cancel fire on Tab. Compare the entire sent pad to the expected state every frame, including the up frame between taps and the three-press queue limit. |
| `devices` | 1–12 strokes or reconnects then eight frames | Track both device IDs on combinations. Remove the unplugged device's taps, count rising edges including toggle-on edges and check the final held state. Closing the wheel cancels a late equip sharing R2 with Fire. |
| `mixed` | One event or poll | Switch contexts, game facts, profiles, focus, capture, controller and device ownership. Include rejected sends, missing, old and future game state, fractional scroll, mouse motion and invalid settings. Check neutral output, exactly one send, trigger bits, stick bounds and combat suppression. This suite uses the reported layer for its wheel check. |
| `shared` | 0–7 Tab or mouse edges and one frame | Hold Tab through two delivered L1 frames and check one successful equip first. Fire is bound to an unused key. Every R2 then requires Tab physically down and L1 down in both this and the previous frame. |
| `limits` | One group of probes per 100 steps, rounded up | Exercise the device limit, cancellation near the 64-press history limit, takeover near 12 counts and recovery from invalid edits while a key is held, stale radial selection and a completed hold followed by another tap. |
| `rate` | 8–800 mouse reports and one frame | At 125 µs per report, integrate raw counts, expected yaw, radial direction and scroll independently. Two mice reverse direction, one notch every 250 ms, frame times vary from 1 to 100 ms. Start the clock at 24 hours to expose narrow timestamps. |

A test failure prints the suite, seed, original zero-based event index, replay command and reduced trace. Re-run the printed command on the same source revision. The reducer removes the suffix after the first failure, then deletes progressively smaller chunks, keeping the same failed check and recalculating the expected output. It stops after 512 attempts or the single-event pass. A trace can still contain redundant events. Each line gives the event’s delay parameter in microseconds, operation, device ID, value and optional key. A tap contains down and up, a combo adds the Ctrl device in `value`, and a Tab tap in `devices` includes the equipment click. In `devices`, advance the clock an extra 125 µs before every line, including `drain`. After that advance, `drain` samples eight frames, waiting the printed interval before each. In `rate`, a report block advances 125 µs per report. A boundary probe, report block or positive control reduces as a unit and includes its own timing.

## Evidence

- In an earlier version of the harness on `66e20fd`, `devices` seed 960 reduced an unexpected D-pad Left to Ctrl+E on two keyboards, remove the Ctrl keyboard, drain. Seed 1 reduced a doubled Cross to two Space taps on different keyboards, remove the first, drain.
- On `84f906c`, `shared` seed 960 with 5,000 steps reduced to holding Tab and tapping LMB, sampling two frames, then releasing and pressing Tab again and pressing LMB before the next frame. That frame sent R2 while L1 was up. The same sequence passed on `a828524`.
- On `a828524`, 40 runs of 5,000 steps each passed for buttons, devices, mixed, shared and rate. The 300,000-frame rate session above also passed. The limits probe found that an idle fifteenth device could release the fourteenth device's key.
- On `ae0a538`, all six suites passed the quick test and 40 runs of 5,000 steps, seeds 800–839. The 300,000-frame rate session and the shared-button reproduction from seed 960 passed. The limits probes now check that an additional active device cannot take an occupied slot, that new settings or capture cannot replay a radial choice and that a partially observed hold still counts before the next tap.

The GCC and Clang Release builds each passed 313/313 CTest entries with the desktop app disabled. The six stress cases also passed in GCC Debug with ASan/UBSan and TSan. Sanitizer timings are excluded below.

## Release measurements

One run on a shared x86-64 Linux PC, AMD Ryzen AI 7 PRO 350, GCC 16.2.1, Ninja, CMake Release (`-O3 -DNDEBUG`), core `ae0a538`. Each row warms up for 1,000 calls, then times 100,000 calls with `steady_clock`. Times in nanoseconds include clock overhead, scheduling and any time waiting for the mutex. The percentiles use nearest ranks. Maxima describe this run only.

| Operation | p50 ns | p99 ns | Max ns | Allocations/call |
|---|---:|---:|---:|---:|
| Clock pair | 20 | 31 | 56,987 | 0 |
| DeviceHub mouse | 90 | 101 | 27,592 | 0 |
| DeviceHub key | 180 | 221 | 39,394 | 0 |
| DeviceHub wheel | 130 | 250 | 48,982 | 0 |
| Input view | 210 | 230 | 26,159 | 0 |
| Input UI state | 10,851 | 18,305 | 93,195 | 49 |
| PadDriver update | 1,583 | 3,367 | 78,789 | 0 |
| GameLink update, four prompts | 5,400 | 8,445 | 310,886 | 29 |
| Input mouse | 120 | 131 | 35,186 | 0 |
| Input key | 210 | 330 | 12,554 | 0 |
| Input snapshot | 200 | 310 | 65,693 | 0 |
| Input mouse, two other producers | 421 | 4,899 | 132,650 | 0 |
| Input key, two other producers | 892 | 5,590 | 994,873 | 0 |
| Input snapshot, two other producers | 891 | 5,049 | 558,822 | 0 |

The first group uses simulated times, W held, repeated Space edges or positive wheel turns. The pad row isolates a steady held frame. GameLink includes polling a fake source, applying game state, pad output, aim and four prompt resolutions. Its numbers include copying the source's prompt vector. The last six rows also read a real timestamp inside the timed interval. Each contended row uses the same operation as its single-thread counterpart while a keyboard and mouse producer run without pacing on the same Input. They made 316,327 and 293,562 calls over the loaded phase. This comparison measures the impact of contention on whole calls. It cannot separate mutex wait from scheduler delay.

Only the benchmark executable replaces C++ scalar, array and aligned allocation functions. The CSV reports total successful allocations on the measured thread, excluding warm-up and sample storage. Direct C allocation, producer allocations and first-use costs are outside this count. A zero applies only to the tested path. The hot input calls stayed below the 125,000 ns report interval at p99. All three loaded maxima exceeded it. The simulated 8 kHz test verifies event accounting independently of these timings. Real device measurements remain on the [hardware checklist](HARDWARE-TESTS.md).

## Tab and USB validation

Verified by vito on Linux on 2026-12-24 with the tests from `phase-4-validation`
through `3db4ba8` applied to an archive of `1f6d903`. All events, game facts,
pad assignments and USB data in these new tests are synthetic. The separate
`usbfs_test.cpp` uses an existing descriptor capture and synthetic reports.
In-game behavior, platform calls on PS5 and timing on real hardware remain
unverified.

I compared the 597 archive and test files with their Git blobs. Release,
debug, Clang, ASan/UBSan and TSan each built the desktop and passed 395
selected CTest entries with warnings treated as errors. I used the same
device restrictions as the [merge audit](INTEGRATION-AUDIT.md#integration-audit-of-63a07cb).
Both headless Firefox suites passed on release, as did the six original
stress suites at seeds 800–839 and the two longer seed 960 checks above.

### Pickup

I tested the stock assignments for Tab and E in all 13 contexts on both
layouts. The timing tests cover one microsecond before, exactly at and one
microsecond after 50, 220 and 2,000 ms with 10, 120 and 1,000 ms pulses.
They run with and without a reading between press and release. Separate
cases cover other held keys, shared keyboards, unplug, focus, capture,
controller takeover, changed settings and game-reported wheel state.

I reproduced three unwanted pickups on `02e4a20`. The wheel opened and
closed during a pending tap, a tap landed inside an open wheel, or an
unread tap reached the pad as the wheel opened. Those regressions passed
after `c234af3`. The live test uses the real loopback server, a temporary
configuration and a private runtime directory. It exercises the label,
defaults, apply during a tap, capture and save. The older randomized
button model uses a custom Ctrl+E pickup and immediate Tab wheel.

### USB reports and simulated reader

I wrote the fixtures in `tests/stress/usb_fixtures.hpp` using
[USB HID 1.11](https://www.usb.org/sites/default/files/hid1_11.pdf)
sections 6.2.2, 8 and Appendix B, and the
[HID Usage Tables 1.7](https://www.usb.org/sites/default/files/hut1_7.pdf).
The tests cover boot reports, padding, a 64-bit key bitmap, arrays, rollover,
multiple interfaces and report IDs, unaligned signed 12-bit movement,
16-bit limits and side buttons. Horizontal pan leaves the vertical total
alone. The simulated host leaves the Resolution Multiplier feature untouched.
One count then gives one vertical notch in the workbench.

On `280bff8` a lost report during a short Tab press triggered pickup, and a
mouse with only variable button fields failed mouse detection. I verified
both corrections on `39d6135`. The rate check runs one simulated second
at each rate and reconnects a mouse under the same ID every 100 reports.

```sh
nice cmake --preset release -DKBM_UINPUT_TESTS=OFF
nice cmake --build --preset release --target kbm_tests kbm_live kbm_usb_stress kbm_usb_bench -j4
nice ctest --preset release -R '^(usb_|pickup_|stress_usb)' --output-on-failure
for seed in $(seq 800 839)
do
    nice cmake-build-release/tests/stress/kbm_usb_stress "$seed" 5000
done
nice cmake-build-release/bench/kbm_usb_bench
```

Each seed starts two deterministic streams. The first mutates configuration
and report descriptors, then submits three reports per accepted format.
It checks report bounds, rejection without key changes and agreement between
device and hub. The second models a keyboard through the simulated kernel,
checking key state, a separate keyboard, error counters, cleanup and reuse.
Events include empty transfers, stalls, other failed completions, interrupted
calls, invalid indices, refused starts and unplug. A failure reports the
stream, seed, zero-based step and check. Repeat with the same seed and step
count.

I ran seeds 800–839 for 5,000 steps per stream in GCC release, Clang
debug and ASan/UBSan. The totals agreed across all three builds. Of 200,000 descriptor pairs,
80,244 report descriptors parsed and 167,917 reports were accepted.
The 200,000 reader events covered 19,905 sessions and 40,049 failed or
stalled transfers. These counts describe the generated cases, with repeats.

### USB and evdev timing on Linux

I used GCC 16.2.1 release on an AMD Ryzen AI 7 PRO 350, pinned to logical
CPU 3. Each row gives the median of three runs of the indicated percentile
and the highest single observation in those runs. Each run warmed up on
1,024 reports and measured 100,096 more. The measured thread made zero
C++ allocation calls in every row, with the limitations described above.

| Path | Simulated Hz | Stream | p50 ns | p99 ns | Highest ns |
| --- | ---: | --- | ---: | ---: | ---: |
| USB | 1,000 | Motion | 170 | 261 | 17,603 |
| evdev | 1,000 | Motion | 141 | 220 | 28,845 |
| USB | 1,000 | Mixed | 171 | 931 | 20,148 |
| evdev | 1,000 | Mixed | 150 | 491 | 28,904 |
| USB | 8,000 | Motion | 161 | 261 | 16,531 |
| evdev | 8,000 | Motion | 141 | 190 | 20,419 |
| USB | 8,000 | Mixed | 160 | 922 | 34,546 |
| evdev | 8,000 | Mixed | 130 | 480 | 22,863 |

I timed one `HidDevice::report` or the matching evdev events through
`SYN_REPORT`, including hub and input processing. Each moved (+3, −2).
The mixed stream changed a side button every 16 reports and turned the wheel
every 128. Both paths agreed on motion, wheel total, held state and action
edges. Timestamps advance by 1,000 or 125 microseconds while calls run
back to back. Scheduling, USB transfers, kernel reads and device latency
are outside this comparison. The gap between runs makes small differences
in medians unsuitable for ranking devices.

## Phase 5 standalone diagnostic baseline

Verified by vito on 2026-12-25 in a fresh Linux export of `b1c6bf4`.
All 610 tracked files matched their Git blobs before and after the checks.
The rollback tag `rollback-before-phase-5-2026-12-25` resolved to that commit.

| Check | Result |
| --- | --- |
| Release, debug, Clang, ASan/UBSan and TSan | Same 402 of 402 selected cases passed in each preset |
| Make | 388 of 388 passed |
| Firefox with the probe and with the loopback server | 10 and 3 groups passed |
| Worksheet and shape tests | 6 and 7 passed |
| Original six stress suites and USB stress | Seeds 800–839 passed at 5,000 steps. The extra shared and rate checks at seed 960 passed |

All five builds linked the desktop. I excluded the desktop startup case
from the 403 registered tests because it probes `/dev/input`. I disabled
uinput and used private runtime, configuration and build directories. The
five ownership tests below are additions after this baseline.

### Ownership review and reproductions

Vito reviewed `src/usb/` and `platform/usb/` at `b1c6bf4`. Reproduce the
new host tests in a private build with the commands below. The stand-in
kernel has an in-memory transfer queue. No driver is detached.

```sh
nice cmake --preset release -DKBM_UINPUT_TESTS=OFF
nice cmake --build --preset release --target kbm_tests -j4
nice ctest --preset release -R '^usb_(captured_receiver|partial_open|reader_that|second_reader|unplug_with)' --output-on-failure
```

**Verified with the simulated kernel.** I also tested the failure cases
below in a private harness using `Kernel`, `razer()` and `Rig` from
`tests/usbfs_test.cpp`. They describe the baseline. The diagnostic layer
must account for them independently.

| Case and reproduction | Observed on the host | Consequence for the caller |
| --- | --- | --- |
| Read `razer-basilisk-v3-pro.txt` with `find_interfaces` | Configuration order is 0, 1, 2, 4, 3. The captured report formats for 0, 1 and 2 have maximum lengths 8, 16 and 8 bytes. | Preserve the descriptor number and the system interface index separately. A list filtered to HID endpoints can omit other interfaces entirely. |
| Return `EBUSY` from `USB_FS_OPEN` for the first of three endpoints, then for all three | The reader opened two and zero respectively. In both cases `service()` returned true and `last_error` stayed zero. The partial reader routed the remaining keyboard correctly and stopped and closed just its two endpoints. | Check the complete intended set before announcing success. Unwind partial ownership on failure. |
| Hold W on reader 7. Make a second reader fail `USB_FS_INIT` with `EBUSY`, then destroy it | A distinct ID 8 preserved reader 7. Reusing ID 7 removed the hub entry and released W even though the first reader still reported it. `HidDevice` connects before initialization. | Reserve a unique ID for every attempt. A separate ID alone cannot arbitrate access between processes. |
| Hold W, then return `EIO` from `USB_FS_COMPLETE` for 1,000 polls spaced 1 ms apart | Every service call returned true. W remained held. The failed-transfer counter stayed zero while `last_error` recorded EIO. | Distinguish a persistent completion-queue error from an idle endpoint. A bounded failure path must clear stale state. |
| Queue a mouse completion, simulate unplug with `ENXIO`, then create another reader with a new ID | The old button cleared, the queued movement never arrived, and destroying the old reader left the new button held. | A logical unplug is testable here. Physical re-enumeration and return to the OS still require observation. |
| Parse a Generic Desktop Game Pad application with one keyboard W field. Repeat with Joystick | Both formats advertised a keyboard. A keyboard page can appear on a controller. | Treat format flags as decoding capabilities. Establish device eligibility separately before taking any interface. |

The last descriptor is synthetic. The fourth byte is 05 for Game Pad and
04 for Joystick.

```text
05 01 09 05 a1 01 05 07 09 1a 15 00 25 01 75 01 95 01 81 02 95 07 81 01 c0
```

**Verified by source inspection.** The baseline `Reader` borrows an open
file through a callback. Its destructor disconnects the logical device.
`UsbFs` requests stop, drains completions without delivery, closes endpoints
and uninitializes transfers. Its destructor ignores teardown failures.
Neither class owns the file or tracks system driver state. A forced exit
cannot rely on destructor calls.

**Reference only.** In FreeBSD stable/11, the
[claim and driver cases](https://github.com/freebsd/freebsd-src/blob/stable/11/sys/dev/usb/usb_generic.c#L2236-L2277)
leave claim and release unimplemented, use an interface index for driver
operations and defer reattachment after detach. The
[close path](https://github.com/freebsd/freebsd-src/blob/stable/11/sys/dev/usb/usb_generic.c#L211-L231)
cleans up transfers. It gives no assurance that a driver has returned.
The [initialization checks](https://github.com/freebsd/freebsd-src/blob/stable/11/sys/dev/usb/usb_generic.c#L2305-L2340)
cover the open FIFO. They cannot establish cross-process exclusion on a
different system. PS5 ownership, driver restoration and crash recovery
remain unverified. See [physical tests](PHYSICAL-TESTS.md).

## Standalone diagnostic tests

With the diagnostic sources present, run the six `usb_diagnostic_` tests
against the in-memory bus. For example, after a release build use
`ctest --preset release -R '^usb_diagnostic_'`. The tests read the
diagnostic's JSON lines and check the values, types and time order.
The pre-diagnostic Makefile can also compile the validation branch alone.
In that case the diagnostic tests are absent.

- The empty list still has to start with a valid hello.
- The [saved Basilisk configuration](../fixtures/usb/razer-basilisk-v3-pro.txt)
  and the report descriptors for interfaces 0 through 2 supply the receiver example. The descriptors
  for interfaces 3 and 4 are simulated. The test mixes pointer, button
  and keyboard state across endpoints and report IDs, then checks the
  count of unknown reports. A separate run refuses only endpoint 0x82.
- The cable example assumes report ID 7, five buttons, 16-bit motion and
  two wheel fields. It exercises extremes and a reconnect. Both transport
  labels are assumptions as described in [physical checks](PHYSICAL-TESTS.md).
- A boot keyboard with no available report descriptor runs alongside a
  composite keyboard with a ten-key chord and two other report IDs.
- The clock advances by 125 µs and then 1 ms per report for one simulated
  second each. Verify both window rates, the gap counter and the accumulated
  motion after output coalescing. This tests the arithmetic only.

All input bytes, timings, file behavior and driver state are synthetic.
The [viewer samples](../tests/stress/diagnostic/README.md) include
deliberately malformed input. Keep their results separate from device logs.
## Phase 6 controller scenarios

`tests/scenario_test.cpp` uses a fake game state source and controller and
camera sinks. Assertions compare delivered `PadState` values including both
sticks, both trigger levels and every button. The tests use the candidate
layout except where a synthetic row isolates an action. Mapping evidence
remains in [the prompt map](../data/prompt-map.json). All runs are on a PC.

```sh
cmake --preset release -DKBM_DESKTOP_APP=OFF -DKBM_UINPUT_TESTS=OFF
cmake --build --preset release --target kbm_tests kbm_link_bench -j 4
ctest --preset release -R '^scenario_' --output-on-failure
cmake-build-release/bench/kbm_link_bench
```

| Path | Observation required |
| --- | --- |
| Walking, sprint, jump, cover, aim, fire and reload | Whole frames agree, including full trigger levels. Releasing Shift ends the outgoing press. Whether the game toggles sprint is still open. |
| Pickup, inventory, wheels, menu, map and phone | A short Tab press differs from a hold. Dragging the map changes the stick. A short Q press in a car does nothing. Layer buttons appear only in the intended layer. |
| Held W during car entry | With F released or still held, one neutral frame precedes acceleration alone. No jump, shot, horn or immediate exit. Releasing W stops acceleration. |
| Random transitions | Seed 62501 selects 2,048 transitions covering all 156 directed changes between 13 contexts. Each context gets a distinct test output. A direct transition may keep the same action on the same held key. Unknown, stale, future and expired cached state must interrupt it. |
| Controller takeover, focus loss, unplug and missing reports | Cancel the departing source and its queued events. Preserve the other source. Never replay a failed press. The first successful delivery after a send failure is neutral. |
| Stop and restart | Check pad and camera failures independently. Retry stop, discard cached state and resume held movement only after a fresh answer and neutral frame. A held shot needs a fresh press. The simulated sink enforces neutral after 100 ms of silence. A real sink must establish this independently. |
| Prompts and context | Follow custom bindings to their delivered buttons. A wrong button, closed layer or assumed context keeps the original icon. An observed answer overrides a manual choice. |
| Camera stick | The current candidate puts the camera on the right stick. A raw aim sink or an explicitly cleared camera binding suppresses the stick. No residual deflection after interruption or mouse removal. |

**Owner decision.** Holding W through entry can move a car before the player
makes a separate driving input. Keeping the current behavior preserves
continuous movement. Requiring a fresh W press would prevent that initial
acceleration. The tests document the current behavior. No driving policy
was changed.

### PC processing time from raw HID report to controller frame

The same `bench/link.cpp` runs on both revisions. The clock starts immediately
before `HidDevice::report` and stops on entry to `PadSink::send` inside
`GameLink::update`. Each sample supplies one prebuilt report, one fresh game
state and one update. Every emitted frame is checked outside the timed span.
The motion case uses report ID 7 with signed 16-bit axes. Mixed alternates
keyboard W and mouse reports with changing fire state. The rates below set
synthetic timestamps. No physical polling, frame wait, rendering, network,
console or game latency is measured.

Build the same benchmark in two separate exports. Copy `bench/link.cpp` and
`bench/CMakeLists.txt` from this branch into the baseline export at
`b0a2eb6`. Use the release commands above for both. Then run

```sh
python3 -B bench/compare_link.py BASE/cmake-build-release/bench/kbm_link_bench NEW/cmake-build-release/bench/kbm_link_bench
```

The comparison runs eight pairs, alternating which build runs first. Each
case warms up for 2,048 reports and measures 65,536. The table gives the
median of the eight run medians and of the eight run p99 values, followed
by the largest single sample across all runs. All times are nanoseconds.

On this shared x86-64 Linux PC (AMD Ryzen AI 7 PRO 350, GCC 16.2.1,
Release, `-O3 -DNDEBUG`), I pinned the comparison to logical CPU 3 with
`taskset -c 3`. Both builds use the original camera sink, with no camera
stick or active prompts. This isolates the path common to both revisions.

| Hz | Report | b0a2eb6 p50 | p99 | Max | 5be3a00 p50 | p99 | Max | Pairs with higher p99 |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1,000 | Motion | 2369.5 | 2970.5 | 34415 | 2670 | 3661.5 | 98506 | 8/8 |
| 1,000 | Mixed | 2504.5 | 3692 | 36349 | 2840 | 4263 | 45505 | 6/8 |
| 8,000 | Motion | 2385 | 3171 | 55495 | 2730 | 4017.5 | 58550 | 8/8 |
| 8,000 | Mixed | 2499.5 | 3707 | 344549 | 2880 | 3812 | 35998 | 5/8 |

The median rose by 300.5–380.5 ns (13–15%) and p99 by 105–846.5 ns.
The motion-only p99 increase repeated in every pair. The mixed increase
was less consistent. Every p99 remained below 4.3 µs. One baseline maximum
exceeded the 125 µs interval between 8 kHz reports. The shared PC, clock
calls and scheduler affect these tails. No worst-case bound follows.

At `5be3a00`, each of GCC Release, GCC Debug, Clang Debug, ASan/UBSan
and TSan passed 464/464 CTest cases, including all 20 scenarios. The desktop
application and uinput tests were off.

### Mouse to right stick and first game read

**PC simulation only, core `eaa86cd`.** The input clock and game clock
are synthetic. This measures the wait for their next ticks. It excludes
CPU processing, USB transport, rendering, display delay and scheduling
jitter. The timing table above separately measures a different PC path.

```sh
cmake --build --preset release --target kbm_stick_reads kbm_tests
ctest --preset release -R '^(scenario_|simulated_stick_)'
cmake-build-release/tests/stress/kbm_stick_reads
cmake-build-release/tests/stress/kbm_stick_reads --exact
```

[The model](../tests/stress/stick.cpp) uses the forward equations in
[the 01.002.001 notes](../third_party/gta6-mnk-mod/notes/input_pipeline.md)
sections 1, 2, 4 and 5. We have no measurements for 01.003.001. Both
models include byte conversion, radial deadzone 0.01, scale 1, max
sensitivity and the set 1 response. Free aim assumes no target slowdown.
The ideal model omits axis snapping and changes speed instantly. The
unpatched model adds the 10°/20° snap, 8.4/s rise, 9/s fall and reversal
brake once per game frame. Neither models sustained edge acceleration.
Corresponding compensation is enabled only in the unpatched run.

A simulated HID report moves right by one count. The first clock records
the first active right stick delivered by GameLink. The second records
the first game read producing a turn, measured from the **same report**.
A write wins a tie with a read. Each row samples 21 arrival offsets and
120 game phases. Times are p50 / p95 / maximum in milliseconds for a
continuous stream of one count per controller tick. No first turn was
missed in this stream. At the intended **4 ms** tick a single isolated
count gave the same times.

| Stick tick | To stick | To game at 30 FPS | At 40 FPS | At 60 FPS |
| --- | --- | --- | --- | --- |
| 1 ms | 0.50 / 0.95 / 1.00 | 17.02 / 32.02 / 34.05 | 12.89 / 24.14 / 25.79 | 8.76 / 16.26 / 17.53 |
| 4 ms | 2.00 / 3.80 / 4.00 | 18.52 / 33.54 / 37.05 | 14.38 / 25.74 / 28.79 | 10.26 / 18.04 / 20.53 |
| 8 ms | 4.00 / 7.60 / 8.00 | 20.52 / 36.09 / 41.05 | 16.39 / 28.50 / 32.79 | 12.26 / 21.05 / 24.53 |

**Single counts.** Every isolated count reached the stick and a game
read in the sweep. Before the preset change, with a 1 ms controller tick
and exactly 33 ms of smoothing at 30 FPS, one of 120 game phases missed
the entire pulse (21/2520 trials). A read can be 33.33 ms away. Rounding
the interval up to tenths of a millisecond removed that miss.

For accuracy, five six-second motions use 0.022° per count. They cover
1 count every 8 ms, 3 counts/ms, a diagonal, a shallow angle and slow
diagonal aim. The error is the distance between integrated and requested
turn vectors divided by requested length. Each cell below shows the
largest error of the phase-averaged vector and the largest error at one
phase, across all profiles and 30/40/60 FPS. The rounded presets are
33.4/25/16.7 ms.

| Tick | Ideal, rounded | Unpatched, rounded | Ideal, exact | Unpatched, exact |
| --- | --- | --- | --- | --- |
| 1 ms | 0.23% / 3.27% | 0.24% / 3.27% | 0.23% / 3.36% | 0.24% / 3.36% |
| 4 ms | 0.23% / 0.88% | 0.27% / 0.85% | 0.23% / 0.76% | 0.26% / 0.72% |
| 8 ms | 0.25% / 0.56% | 0.33% / 0.53% | 0.26% / 0.56% | 0.32% / 0.53% |

The 2% target passed for all phase averages and for every sampled phase
at 4 and 8 ms. At 1 ms some phases exceeded it even with exact smoothing.
The largest miss was slow diagonal aim at 30 FPS. The tests enforce 2%
on all phase averages and each 4 ms phase, and print the other extremes.
The largest direction error of any phase average was 0.13°.

The read model also checks alternating 90° flicks every 80 ms. Every
sampled frame turned in the new direction. GameLink tests separately cover
twelve diagonal reversals on consecutive ticks, centering by the carry
limit plus two smoothing windows, unplug with a queued delta, pad button
and stick takeover, and a fresh single count after returning to mouse
control. During an open radio the custom Fire and handbrake keys send no
extra buttons and retain the original game icons.

### Short taps at game speed

At 1, 4 and 8 ms controller ticks, the menu received each of three wheel
notches in one report and each of three 5 ms key taps spaced 10 ms apart.
Every press and every gap between them lasted at least one full game
frame at 30, 40 and 60 FPS. This establishes visibility for any read
phase at a fixed frame rate. The tests cover the three-event queue limit.
Larger bursts, missed game frames and actual console scheduling remain
outside this result.

An unplug or a context switch discards the queued notches. We also tried
a 5 ms press starting 0–60 ms before the weapon wheel or radio categories
opened at each controller tick. The two layers have no confirmed layout,
so we assigned synthetic buttons that deliberately overlap. No old press
continued into the new layer. A separate vehicle case reproduces the short
shot immediately before opening the radio that had changed stations on
`bb2728a`. It passed after the fix in `eaa86cd`.
