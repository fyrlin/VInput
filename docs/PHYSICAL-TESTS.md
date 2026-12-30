<!-- Copyright (C) 2026 fyrlin -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# Standalone USB diagnostic acceptance checks

## Next runs for the owner

Use the existing test kit, with no game or other keyboard/mouse program
running. Keep a controller available. Use only test inputs and keep the logs
private. **Never provoke a crash, kill the console program or start a second
watch.** If control is lost or a device fails to recover, stop and record
what happened before attempting recovery.

From the kit directory use these two command patterns. Replace `CONSOLE`
locally. Use the matching program and change the **log name** for each run. Each name below denotes a
separate file under `logs/` ending in `.jsonl`. Existing logs are protected
against overwrite. For repeats or a second transport use an unused suffix,
for example `watch6-b.jsonl` or `watch6-cable.jsonl`.

```sh
python3 -B tools/diag_view.py --connect CONSOLE:9021 --send kbm_diag_list.elf --log logs/list2.jsonl
python3 -B tools/diag_view.py --connect CONSOLE:9021 --send kbm_diag_watch.elf --log logs/watch6.jsonl
```

**Before starting**, note cable or receiver and any verified mouse rate.
Find a harmless system screen where Left/Right moves the selection and a
screen where moving the mouse visibly moves a pointer. Check both without
watch. Use these same actions after each run, without reconnecting. If no
screen supports the mouse, mark its functional recovery untested. Record
times on a stopwatch or video next to the log name.

For watch, wait for both devices to show `taken ok=True`, no refused interfaces and
no conflicting driver. Time runs from the second acquisition. Except where
specified, finish by holding Esc for 2.5 s, then wait for both returns and
the final line. Allow for the three-second driver check. Treat a failed
return or an unresponsive device as a failure even if reconnecting fixes it.

| Order and logs | What to do | Pass and fail limits |
| --- | --- | --- |
| 1 · `list2`, `list3` | Leave plugs unchanged. Check both system actions immediately before and after each list. | Both lists start with hello, end with done, agree on all device and interface properties and take nothing. All four checks work with unchanged drivers. Any difference or missed action fails 01 or 02. |
| 2 · `watch6` | Five times, hold W until visible, unplug the keyboard while holding W, then release it unplugged. Move the mouse while the keyboard is absent. Reconnect, wait for a new ID, tap and release W. | Apply the unplug rule below to all five. Budget about 18 s per cycle. |
| 3 · `watch7` | Repeat five times with LMB held. Remove the mouse USB cable or the receiver itself. Release while unplugged. Tap W while the mouse is absent. Reconnect, move and click once. | Apply the same unplug rule. Switching off a wireless mouse leaves the receiver attached and does not count. |
| 4 · `watch8`, `watch9`, `watch10`, `watch11`, `watch12`, `watch13` | In each run keep moving the mouse from before 5 s until after 105 s. Every ten seconds tap W, Shift and Tab, click and roll the wheel both ways. Let each run time out. | Six distinct 100 s trials. Each device needs ≥98 status records per trial, gaps ≤2 s and no increase in lost, failed, stalled or not_understood. Any early exit, gap over the limit or error fails 12. |
| 5 · `watch14` → `list4`, `watch15` → `list5`, `watch16` → `list6` | Three controlled stops. Hold Esc 1 s, release for 1 s, then hold for 2.5 s. Start the recovery timer 2 s into this second hold. Test arrows and pointer immediately when control returns, then run the paired list. | All three must ignore the short hold and end once with escape 2–6 s after the second down. Both returns must have ok and driver true. Both actions must work within 5 s of the stop condition and each list must match the initial drivers. Any miss fails 16 or 18. |
| 6 · `watch17` → `list7` | After 10 s of input, release all keys and press Ctrl+C **on the PC viewer**. Time both system actions from that moment, then list. | Both work unaided within 5 s and the original drivers are back. A late or missing action or driver fails this connection check. A closed connection may omit returned and end. It cannot count toward 18. |
| 7 · `watch18` → `list8` | With nothing held and no unsaved work, use the controller to enter normal rest mode after 10 s. Wake after 30 s. Record whether the viewer resumes or disconnects. If still watching, verify both inputs and end with Esc. Wait for watch to end before listing. | Once the system menu is ready and watch has stopped, both actions must work within 5 s, with drivers confirmed by the list. A hang, loss of control, failed resume of a still-active watch or manual repair fails this rest check. Do not start a new watch to recover. |
| 8 · `watch19` (optional) | Only with 1,000 Hz independently confirmed, move continuously from before 5 s until 18 s. No buttons, keys or wheel during measurement. | Check the next ten complete status intervals after the first mouse status at or after 5 s. At least nine must be 800–1,200 Hz and every gap ≤50,000 µs. Otherwise fail 13. Without a verified setting leave it untested. |

**Unplug rule (15).** Time from physical removal. In all five cycles per
device the held input must clear and `gone` must arrive within 2 s, with no
further input for that ID. The other device must respond under its original
ID. The reconnected device needs a new ID, no stuck input and working press and
release. Any miss fails that series. If time runs short, end cleanly and
finish the remaining cycles in a new log. Keep the earlier watch5 observation
separate from these two fresh series.

For the remaining [counted input trials](#input-and-timing) use
`watch20` (06, keys), `watch21` (07, chord if supported), `watch22`
(08, W and side buttons), `watch23` (09, buttons), `watch24` (10, strokes),
`watch25` (11, wheel) and `watch26` (14, five seconds of movement plus
counted key transitions). Keep cable and receiver results separate.

## Results through watch5

Owner observations on 2026-12-25, firmware 14.40, code `42a8d89`,
keyboard `331a:501b`, mouse `1532:00ab`. Sources are the
[console notes](DIAGNOSTIC.md#results-on-the-console) and private
`list1.jsonl` and `watch1.jsonl` through `watch5.jsonl`. The first three
watch logs have no final record. Watch2 ends at acquisition. A missing
observation stays open. Host passes concern only the simulator.

| Check | Result | Evidence and remaining work |
| --- | --- | --- |
| 00 | Passed | list1 opens with one valid v1 list hello, version 0.3.1, system and time present, seconds 0. |
| 01 | Partly | list1 has three devices, no acquisition and one done. A second unchanged list is missing. |
| 02 | Untested | No paired before/after system actions around two lists. |
| 03 | Passed | Initial device properties match list1. In watch1 and watch4 only IDs 2 and 3 were taken, once each, with zero refused. Across those runs the keys, five buttons, movement and wheel responded. |
| 04 | Passed | Host only. Partial and all-endpoint refusals exercised. Remaining inputs worked, open and close counts matched, and changed drivers returned. |
| 05 | Passed | Host only. The rejected second reader opened nothing. The first kept W until release, with its endpoint intact. |
| 06 | Partly | watch4 recorded W, Tab, LCtrl and LShift with 4, 6, 4 and 3 paired presses respectively. The isolated 40-pair trial remains. |
| 07 | Untested | No verified eight-letter chord trial. Four simultaneous keys in watch4 do not meet the threshold. |
| 08 | Untested | No five presses of each side button while W was held. |
| 09 | Partly | All five buttons appear across watch1, watch3 and watch4. No stationary ten-pair series for each button. |
| 10 | Partly | Fast swipes in watch4. No reference directions and counts for all 60 movements. |
| 11 | Partly | Both wheel directions seen. Three counted pairs of ten and the separate tilt trial remain. |
| 12 | Partly | No reported loss or failure. watch3 lasted 96.051 s. watch5 included unplugging. No qualifying series of six mixed trials. |
| 13 | Untested | Up to 500 reports/s without wheel input. Configured rate and ten controlled windows unverified. |
| 14 | Partly | Motion updates and key transitions present. No timed five-second reference with a manual transition count. |
| 15 | Partly | Keyboard 1/5 in watch5. W cleared with gone 0.832 s after key down, ID 2 became ID 4 and mouse ID 3 worked afterwards. No mouse removal trial. |
| 16 | Partly | watch4 ended with escape 5.818 s after Esc down. No preceding short hold or three complete sequences. |
| 17 | Passed | watch5 ended once with time at 123.818736 s, inside the 120–125 s window. |
| 18 | Partly | watch4 and watch5 each show two successful returns with drivers true. Earlier menu use was reported. Arrow keys after watch5, system mouse use and three timed functional recoveries are unconfirmed. |
| 19 | Passed | Host only. A blocked pipe, closed reader and termination signal ended in 8.024 s, 3.000 s and 3.001 s. Each restored the simulated driver once with zero remaining handles or transfers. |
| 20 | Untested | No observed crash. Never force one. |

Connection closure has two earlier observations of drivers present by the
next run. Neither times both system functions. Rest mode is untested.

## Check a saved watch log offline

From a checkout or kit with both Python tools, run these commands against
your local recordings. No console connection is made.

```sh
python3 -B tools/check_watch.py logs/watch5.jsonl
python3 -B tools/check_watch.py --mixed logs/watch8.jsonl logs/watch9.jsonl logs/watch10.jsonl logs/watch11.jsonl logs/watch12.jsonl logs/watch13.jsonl
python3 -B tools/check_watch.py --hz 1000 logs/watch19.jsonl
```

The checker reads one recording at a time and prints no input text. It
flags incomplete or invalid evidence, error counters and uncertain returns.
A nonzero exit means review the log, including the expected cut-off in
watch17. It can judge the timeout, show Esc timing and count unplug events.
For 12 and 13 it checks the log limits for each run. Confirm six distinct
mixed trials, physical actions, continuous movement, configured rate and
post-run system behavior separately. Driver flags alone never establish
functional recovery. For synthetic checker tests in the source checkout run
`python3 -B tests/stress/check_watch_test.py`.

## Record one run

| Date and tester | Diagnostic commit and version | Firmware and reported system | Mode and end reason |
| --- | --- | --- | --- |
| | | | |

| Device and transport | VID/PID and path | Interface numbers, endpoints and report sizes | Configured rate and evidence |
| --- | --- | --- | --- |
| | | | |

| Check | Attempt | Evidence file, ID and time range | Measured value | Pass, fail or untested |
| --- | --- | --- | --- | --- |
| | | | | |

Keep logs local. Use only the test keys. Never enter passwords, personal
text or account information while logging. Verify the normal system input
path first in a harmless local screen. Keep an independent control available
to leave that screen. If the device has no observable system function, mark
the functional return check **untested**. Stop on lost system control,
unintended driver changes or failure to restore an attached device. Record
any recovery separately. Recovery by reconnect or restart still fails the
automatic return check.

Repeat separately with the cable and receiver. Identify the connection
physically. The saved 1532:00ab descriptor in
[`fixtures/usb`](../fixtures/usb/razer-basilisk-v3-pro.txt) supplies three
report formats, but the file does not record the transport. The host
samples assume a receiver for 00ab and a cable for 00aa based on
[OpenRazer's device list](https://github.com/openrazer/openrazer/blob/master/driver/razermouse_driver.h).
Record the observed IDs even if they differ. A receiver left plugged in
when a wireless mouse is switched off is a different test from removing
the USB receiver.

## Reading the evidence

Use one log per run. Group by `id`, never just `path`. Compare the set in
`input.keys` between records. Movement, wheel, reports and loss are totals,
so subtract the starting value from the ending value for each interval.
Use `time_us` differences within a run. For physical unplug and normal
system recovery, use video showing the device and display or a stopwatch
on the same timeline. An unobservable event or missing reference means
**untested**. A missing required diagnostic event in an otherwise complete
record is a failure.

## Startup

| No. | Method | Pass | Fail | Does not prove |
| --- | --- | --- | --- | --- |
| 00 | Capture the first line from `kbm_diag_list`, including on a system with no keyboard or mouse. | A complete JSON `hello` arrives first with `diag` 1, `mode` list, `seconds` 0, `time_us`, `version` and `system`. | Missing, malformed or different first record. Stop here. If no output arrives, check startup, loader, SDK, firmware and the output path before drawing any USB conclusions. | USB enumeration, input or driver access works. |

## Enumeration and ownership

Start with list mode. Proceed to watch only for the intended devices once
their identities and the return path have been reviewed. The host-only
checks use a simulated kernel. A watch run may include a three-second
driver check before its final line. Do not force a crash or provoke competing
owners on the console.

| No. | Method | Pass | Fail | Does not prove |
| --- | --- | --- | --- | --- |
| 01 | Run list twice with unchanged connections. Compare device IDs within each run, VID/PID, interfaces, endpoint, direction, size, interval, boot and described flags. | Two complete lists agree on those device properties. Each starts with one hello and ends with a single end record with reason done. Zero taken events. | Any missing device, duplicate ID within a run, unexplained difference or takeover. | The listed report format decodes real input. |
| 02 | Check the normal system input before and after each list. Compare the attached-driver flags on both lists. | All four normal-input checks succeed and zero observed driver changes. | One missed check or one changed driver. | No brief change occurred between observations. |
| 03 | For each supported device compare the list with watch. Check an input from every intended function. Keep unrelated controllers out of the selected set. | Exactly one successful taken event per intended device, zero unexpected acquisitions, every intended function responds. | Missing function, conflicting driver, extra target or any refused intended interface. | Exclusive access across all processes. |
| 04 | Host only. Deny one endpoint of a composite device, then all endpoints. Record which transfers opened and closed. | Partial access reports ok and one refused endpoint, and the remaining inputs work. Zero open endpoints means unsuccessful acquisition. On exit every open endpoint closes once and every changed driver returns. | Any false success, missing close or unreturned interface. | The target reports the same error codes. |
| 05 | Host only. Hold W in reader A. Refuse reader B on the same simulated file. Use distinct IDs, then release W in A. | Zero B reports and zero new W edges while B fails. A sees one release and stays usable. | B receives input, changes A's state or closes A's endpoint. | Two independent operating-system handles cannot read one device. |

## Input and timing

Use separate trials where needed to stay below the watch time limit.
For each manual key or button trial hold for 250–500 ms and leave it up
for at least 250 ms. Start and finish with an empty set. Compare only
deliberate transitions, since later reports can repeat the current set.

| No. | Method | Pass | Fail | Does not prove |
| --- | --- | --- | --- | --- |
| 06 | On a boot keyboard press and release W, Tab, left Ctrl and left Shift ten times each. | 40 correct downs, 40 matching ups, zero other keys. | Any wrong, missing, duplicate or stuck transition. | Every key code or sub-poll taps work. |
| 07 | On a keyboard independently known to support the chord, hold eight letter keys for one second, release in reverse, repeat five times. | All eight names present simultaneously in 5/5 trials. Five empty final sets. | Fewer or extra names, or a stale final key in any trial. | Full bitmap coverage or rollover on another keyboard. |
| 08 | Hold W on the keyboard while moving the mouse and pressing and releasing each side button five times. Include a composite keyboard if available. | W stays down for all ten presses, both button names are distinct and W clears once at release. | W vanishes early, a button aliases another or a release is missing. | Correct identification of every interface. |
| 09 | Press each of LMB, RMB, MMB, Mouse4 and Mouse5 ten times with the mouse stationary. | 50 correct downs and 50 ups. No unintended button remains. | Any wrong button or count. | A different onboard button profile behaves identically. |
| 10 | Make ten straight strokes in each direction and ten fast sweeps on each axis. Compare movement totals at the ends. | 40/40 strokes and 20/20 sweeps have the expected dominant axis and sign. Right and toward the user are positive. | A zero, inverted or wrong dominant delta. | Individual 16-bit samples survived without clipping. Totals can combine many reports. |
| 11 | In detented mode roll ten steps away, then ten toward. Repeat three times. If tilt is available, tilt five times each way separately. | Three pairs of +10 and −10 vertical deltas. Tilt contributes zero vertical steps. | Any wrong count or sign. | Horizontal events reach an application or a high-resolution feature is enabled. |
| 12 | During a mixed 100 s trial inspect status and input totals. Repeat six times per setup. | 600 s observed, at least 98 status records per trial, no gaps over 2 s between them and zero new lost, failed, stalled or not_understood counts. | Any error increase, missing status window or early exit. | One uninterrupted ten-minute session. The watch limit is 120 s. |
| 13 | With a separately verified configured rate R, collect ten complete one-second windows of continuous movement. Exclude startup and idle. | At least 9/10 rates within 80–120% of R and every longest gap at most 50,000 µs. | Two or more outlying rates or any longer gap. | USB bus timing, sensor polling or end-to-end latency. Device-wide rates mix interfaces. The gap counter omits pauses of 100 ms or more. |
| 14 | Compare key-free motion lines over five complete seconds of continuous movement. Compare successive key changes separately. | Motion-only updates at most 60 per second on average and at least one per active second. No manual key transition lost. | More than 300 motion-only lines, an empty active second or a missed manual transition. | Every physical report has a separate line. |

## Exit, loss and recovery

For normal exit, check both the JSON result and the same harmless
system function that worked before watch. Compare to the original driver
state. A null value means unknown. A successful re-enumeration request
does not confirm restoration. Check the physical device, VID/PID and
every previously attached interface in a fresh list. A reused path alone
cannot identify a device. A new list alone cannot prove that normal system
input works. Count each device separately.

| No. | Method | Pass | Fail | Does not prove |
| --- | --- | --- | --- | --- |
| 15 | Unplug one USB device with a key or button held while another remains active. Reconnect and repeat five times. | 5/5 gone events within 2 s, no later input for those IDs, the other device stays responsive and each newly enumerated connection has a fresh ID. | Late or missing gone, old state carried over or another device loses input. | Powering off the mouse disconnects its receiver. |
| 16 | Hold Esc for 1 s, release for 1 s, then hold for 2.5 s. Repeat three times. | No early exit. Each long hold produces one escape end 2–6 s after the second down, including the driver check. | Early exit, no exit by 6 s or a different reason. | Other stop paths work. |
| 17 | Let a watch session reach its declared time limit. Compare hello and end times. | One time end between the announced limit and 5 s after it, including the driver check. | Early, wrong or missing end past that deadline. | The clock is synchronized to another machine. |
| 18 | After each controlled exit compare returned records, the original and new lists and normal device input. Time recovery from the stop condition. Repeat for three exits per transport. | All still-attached devices have one successful return, original driver state and normal input within 5 s, without intervention. | Any unsuccessful return, driver mismatch or missed functional deadline. Unknown driver state or ambiguous identity blocks a pass. | An abrupt termination follows the same cleanup path. |
| 19 | Host only. Stop consuming output until the writer blocks, close the receiving end in another run, then request normal termination in a third. Observe cleanup independently of the stream. | 3/3 terminate and release all simulated resources. Limit 10 s from sustained blockage and 5 s from closure or stop. | A missed deadline, residual ownership or stuck input. | A closed connection can deliver a final JSON line. |
| 20 | If an unexpected crash or forced termination occurs, record normal system input and driver state afterwards. Do not deliberately induce one. | All previously attached functions recover within 5 s without intervention on that observed occurrence. | Any unavailable function, persistent driver change or need to reconnect or restart. Without an observation leave untested. | Recovery from future crashes or other firmware. |

A host pass, successful list or recovered trial never certifies compatibility.
Keep failed and untested rows visible alongside successful rows.
