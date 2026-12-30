<!-- Copyright (C) 2026 fyrlin -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->

# Diagnostic viewer samples

Vito hand-authored these synthetic version 1 streams for the host viewer.
No recorded input or console results. Each hello identifies synthetic data.
The working contract is `docs/DIAGNOSTIC.md` at `d50efb3`.

* `list.jsonl` lists four usable devices and one unusable device, then
  exits without taking any device.
* `good.jsonl` shows live input. Device 1 loses a report and resumes.
  Unplugging with Mouse5 down must clear it. Device 4 reuses its path
  with fresh counters. Its first motion is (−512, 256). Device 2 uses
  boot fallback. Device 3 has ten keys down while its pointer moves.
  Its next report releases the keys. Three devices return before exit.
* `broken.jsonl` deliberately mixes invalid lines and fields, an unknown
  event, control characters encoded as JSON escapes and an input after
  unplug. Display error text as inert text. The valid W press and release
  must still be visible. The final device fails acquisition and its driver
  status is unknown on return.

For device 1, VID/PID, interface order, endpoint addresses, packet sizes
and intervals come from `fixtures/usb/razer-basilisk-v3-pro.txt`. Only
interfaces 0, 1 and 2 have report descriptors there. The other two use assumed vendor-only
formats, matching the host simulator. [OpenRazer's device list](https://github.com/openrazer/openrazer/blob/master/driver/razermouse_driver.h)
labels 1532:00ab wireless and 1532:00aa wired. The transport is inferred from those labels.
The fixture omits transport. The wired layout, other devices, driver states,
rates, timings and every input value are assumed. No result here establishes
console compatibility.
