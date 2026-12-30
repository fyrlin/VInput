# From mkb-global

Unmodified files from [rbalage/mkb-global](https://github.com/rbalage/mkb-global), commit `ea933e6dba7a895bd2bdca301811496aa0ffc4ab`, copied on 2026-12-25. Licence: GPL-3.0-or-later (`LICENSE` here and the file headers). Their own sources are in `CREDITS.md`.

They are kept to compare with, and are **not built**. The virtual controller was rewritten in C++ in `platform/console/hid_pad.*`; the header there lists what changed.

| File | What it is |
|---|---|
| `src/vpad/vpad.c`, `vpad.h` | Virtual controller through `/dev/hid` |
| `src/common/pad.h` | Its buttons |
| `docs/VDI.md` | Their notes on the interface |
