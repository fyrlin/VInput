# USB keyboards and mice

How raw USB reports become input. Written for the console, where no operating system does this for us. The PC keeps using evdev. It has run on one PS5, firmware 14.40, in the diagnostic program only: [results](DIAGNOSTIC.md#results-on-the-console).

```
USB_FS calls --> UsbFs --> Reader --> HidDevice --> DeviceHub --> Input
                 platform/usb/        include/kbm/usb.hpp (no system calls)
```

| Part | Does | Tested with |
|---|---|---|
| `find_interfaces` | Finds the interfaces of a device that send HID reports, with or without boot format | A real mouse's descriptor, made-up and damaged ones |
| `ReportFormat::parse` | Reads from the report descriptor where keys, buttons and movement are | The same |
| `HidDevice` | Turns reports into presses, movement and wheel notches of **one** device | The same, made-up reports |
| `UsbFs`, `Reader` | Fetch the reports, several endpoints of one open file | A simulated kernel only |

## What it can read

- Movement in the full width the device sends, up to 32 bits. 8-bit boot reports would cut fast movement off at 127 counts.
- Left, right, middle and both side buttons; the wheel; several report IDs on one interface.
- Keyboards with a list of six or more keys, or a bitmap of all keys.
- If a report descriptor cannot be read, `boot_keyboard()` and `boot_mouse()` describe the simple format. The device must then be switched to it.

## Rules

- **One plugged-in device is one `DeviceHub` id**, with all its interfaces. A key is down while any of its interfaces says so. Unplugging ends exactly what that device had started.
- **A failed transfer counts like unplugging and plugging in again**: everything is let go, nothing fires, and keys still down need a fresh press. Buttons and Ctrl, Shift and Alt count again from the next report. Listed keys do only from the next readable one, so "too many keys at once" cannot make a held key look pressed.
- A report too short to hold all its keys is ignored. Missing movement at its end is just missing.
- "Too many keys at once" keeps the keys from the last good report.
- Changes in one report happen in this order: keys let go, keys pressed (Ctrl, Shift and Alt first), movement, wheel.
- Only relative movement counts. Touchpads in absolute mode, joysticks and gamepads are not mice.
- One wheel count is one notch. The finer steps some mice offer must be switched on by the host, which we do not do.
- Damaged descriptors are refused as a whole. Limits: 4,096 bytes for a descriptor, 1,024 for a report, 8 endpoints for a device.

## Test data

`fixtures/usb/razer-basilisk-v3-pro.txt` holds the descriptors of the owner's mouse, read on Linux on 2026-12-24. They show 16-bit movement, five buttons, a wheel, and two more interfaces with keys. Descriptors only: **no reports of this mouse were recorded**, and the tests make their own in its format.

## Left for the console review

1. Finding, opening, taking and giving back devices: written on 2026-12-25 in `platform/console/ugen.cpp` for the [diagnostic](DIAGNOSTIC.md), and run on the console. FreeBSD's driver calls want the interface's place in the descriptor, not its number. Detaching always reports success, so the result is checked. Closing the file does not bring the system's driver back; only restarting the device does.
2. The system lets us do that on 14.40: [results](DIAGNOSTIC.md#results-on-the-console). With a game running it is untested.
3. The calls we use behave on 14.40 as in FreeBSD 11, as far as tried. Stalled or failed transfers did not occur there.
4. Real delay. Report rates above 527 a second.
