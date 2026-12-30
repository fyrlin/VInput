# From PS5 Control Hub

Unmodified files from [coru182/PS5-Control-Hub](https://github.com/coru182/PS5-Control-Hub) v0.27, commit `ba8ac628a95229783f1052bd5c87853c46d231ae`, copied on 2026-12-24. Licence: GPL-3.0-or-later (`LICENSE` here, and the header of each file). Author: coru182, "code written with help from Claude (Anthropic)" according to its `CREDITS.md`. That file also says that `tests/fake_usb_ioctl.h` repeats the shape of structures from FreeBSD's `usb_ioctl.h` (BSD-2-Clause); its numbers are made up.

They are kept to compare with, and are **not built**, except `tests/fake_usb_ioctl.h` in our tests.

| File | What became of it |
|---|---|
| `kbm_usbfs` | Rewritten in C++ in `platform/usb/usbfs`, which lists the changes |
| `tests/test_usbfs.c` | Its model of the kernel is the start of ours, in `tests/usbfs_test.cpp` |
| `hid_boot` | Not used. Its rules (interface class, interrupt input, alternate 0) are in `src/usb/descriptor.cpp`, which also finds devices without boot format |
| `kbm_hidfix` | Not used. It guesses a mouse's format; ours reads the format from the device. Its two lessons are test cases: a mouse that says "boot" and sends 16-bit movement, and keyboard reports of the wrong length |
