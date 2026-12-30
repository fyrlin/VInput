# Diagnostic programs

Two programs of our own that show USB keyboards and mice. They have nothing to do with the game. Both have run on the owner's console: [results](#results-on-the-console).

| Program | What it does | What it changes |
|---|---|---|
| `kbm_diag_list.elf` | Lists USB devices, their interfaces and report formats, and whether the system's own driver holds them. Then ends | Nothing |
| `kbm_diag_watch.elf` | Takes keyboards and mice from the system, shows what they send, and gives them back | Meanwhile the console does not react to them |

Only one `kbm_diag_watch` can run at a time. **Stop other keyboard and mouse programs first, such as PS5 Control Hub:** we cannot tell whether one of them holds a device.

They read `/dev/ugen*`, FreeBSD's documented USB interface. Our code does not use kernel memory, attach to other processes, or touch any game file. If the system refuses access, it says so.

**The SDK's startup code does more**, as in every program built with it. Before our first line runs, it uses the kernel access it gets from the ELF loader to look up addresses and to change the rights of its own process (`crt/patch.c`). Those addresses are listed for each firmware. A wrong one could crash the console.

`kbm_diag_watch` ends after 120 seconds, when Esc is held for 2 seconds, when the PC closes the connection or stops reading for 5 seconds, or on a signal. It takes only devices it calls `usable`: nothing made by Sony, nothing with a game controller in it, and nothing it cannot fully read.

## If it does not give a device back

Unplug it and plug it in again; if that does not help, restart the console. This is needed if the program is killed by force or crashes: the system closes the file, but its own driver stays detached until then.

## Running it

```bash
tools/prepare_ps5_sdk.sh ~/ps5-sdk-1440             # once
tools/build_console_diag.sh ~/ps5-sdk-1440 dist/console
socat -t 9999999 - TCP:CONSOLE:9021 < dist/console/kbm_diag_list.elf | tee list.jsonl
```

This needs an ELF loader listening on the console. Port 9021 is the usual one of `elfldr`.

**The SDK as released, v0.50, does not work on firmware 14.40.** It knows versions up to 14.22, and on any other the program ends before `main()` without a word. Support for 14.40 came to the SDK on 2026-12-23 and is not released yet; `prepare_ps5_sdk.sh` takes it from there. It uses the same addresses as for 14.00 to 14.23. We have not checked them.

If not even the `hello` line arrives, the program did not get as far as our code: loader, SDK or firmware.

## Results on the console

2026-12-25, by the owner. Firmware 14.40, ElNiño (presumed), ReSo72's kstuff, loader version unknown, no game running. Code `42a8d89`. Keyboard `331a:501b`, Basilisk V3 Pro `1532:00ab`.

| Seen | Evidence |
|---|---|
| Programs built with the prepared SDK start, and `/dev/ugen*` can be read | One list run, five watch runs |
| Descriptions and the order of the mouse's interfaces are as captured on the PC | List |
| Both devices can be taken; the system does not take them back meanwhile, and its menu does not react to the keyboard | Watch, 24 s, 96 s and 76 s; the owner |
| 15 keys, up to four at once, five mouse buttons, fast movement and wheel in both directions; nothing lost or failed | 14,754 reports |
| Holding Esc ends the program: `returned` with `system_driver` true for both devices, then `end` with `escape` | Fourth watch run |
| Keyboard unplugged with W held: `gone`, and W released, less than 0.9 s after W went down. Plugged in again it got a new `id`, was taken and worked. The mouse worked afterwards without being taken again | Fifth watch run, once |
| The time limit ends the program: `end` with `time` 123.8 s after the start, both devices returned, also the keyboard plugged in again | Fifth watch run |
| After the PC closed the connection, the system's driver was back on every interface by the next run, twice. The keyboard works in the menu again without replugging | Logs; the owner |

**Untested**, and not to be read as working:

- Unplugging several times in a row, or unplugging the mouse
- Ten minutes of input in total
- The mouse working in the system afterwards. Only its driver was seen to be back
- The keyboard working in the menu after the run with unplugging. After earlier runs it did
- Rest mode, a crash of our program, a mouse set to 1,000 Hz, other devices, a running game

The checks and their thresholds: [PHYSICAL-TESTS.md](PHYSICAL-TESTS.md).

**Report rate:** fast movement without the wheel gives up to 500 reports a second. The mouse's description allows 1,000. By the times in the log our loop looks about every 1.05 ms, so if it missed every second report it could not pass about 480. The mouse is therefore probably set to 500 Hz; the setting itself has not been read. Seconds with the wheel turning reach 527, probably because another interface of the mouse reports too. A mouse known to be set to 1,000 Hz has not been tried.

## Output, version 1

One JSON object per line, in UTF-8. Every object has `diag` (1), `type` and `time_us`, a clock that starts anywhere and never goes back. Readers must ignore lines that are not JSON, unknown types and unknown fields. **`system_driver` can be null (not known) wherever it appears.** `id` counts up and is never used twice in one run.

| `type` | Fields |
|---|---|
| `hello` | `mode` `"list"` or `"watch"`, `version`, `seconds` (limit, 0 for list), `system` (name and release as the system reports them) |
| `device` | `id`, `path`, `vendor`, `product` (numbers), `usable`, `interfaces`. If not usable, `why`: `sony`, `controller`, `no_keys_or_mouse`, or `unclear` (a part that is neither a simple keyboard nor mouse could not be read) |
| `taken` | `id`, `ok`, `system_driver` (true if it still holds an interface), `refused` (interfaces that could not be opened; the others are read) |
| `input` | `id`, `keys` (names of all that are down), `motion` `[x, y]` and `wheel`: totals since taken, y towards the user, wheel positive away. `reports`, `lost`: totals |
| `status` | About once a second for each taken device: `id`, `rate_hz` (reports in the last second), `longest_gap_us` (within it), `reports`, `lost`, `stalled`, `failed`, `not_understood`, `system_driver` |
| `gone` | `id`: unplugged, or no longer readable; then an `error` comes before it and `returned` after it. Everything it held is released |
| `returned` | Only if something had been changed. `id`, `ok`, `system_driver`: true if **every** interface in `interfaces` that had the system's driver before has it again; null if not known, had none, or something else is plugged in there now. `ok` only says that the system accepted the request to restart the device. Neither proves that the device works again: try it |
| `error` | `where`, `errno`, `text`, and `id` if it is about one device |
| `end` | `reason`: `done`, `time`, `escape`, `output_closed`, `signal`, `nothing_to_read` |

Each entry of `interfaces`: `number`, `endpoint`, `max_packet`, `interval`, `keyboard`, `mouse`, `boot`, `longest_report` (bytes), `described` (false: its description could not be read, so the simple boot format is used), `system_driver`.

`input` is written at once when a key changes, and at most 60 times a second for movement. Key names are those of `kbm_probe --list-keys`. A key pressed and released between two looks at the device, normally about a millisecond, can be missing.

**Do not type passwords while it runs:** it shows every key. Serial numbers are never read.
