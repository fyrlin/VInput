# Release

`tools/build_release.sh SDK OUTPUT` makes two archives from the commit that is checked out. It uploads nothing.

- `VInput-VERSION.zip`, for players: `vinput-VERSION.elf`, `start.py`, `GUIDE.md`, `CREDITS.md`, `LICENSE`, the web page and the scripts for it.
- `VInput-VERSION-source.zip`: this repository without its history. The GPL asks for the source, and the history has private mail addresses. **So do not push the history; begin a new repository from this archive.**

Texts and the picture are in `release/`, the version is in `CMakeLists.txt`.

## One file

`vinput-VERSION.elf` (`vinput.elf` in the build) is `kbm_native.elf` with `kbm_prompt_keys.elf` inside (`KBM_ALONE` in `apps/console/pad_main.cpp`). What is different from the kits:

- It looks for the game first, for at most ten seconds, and takes no keyboard or mouse without it.
- Once the camera is ready it gives the second program to the loader of the same console, `127.0.0.1:9021`, as the PC does it for the kits (`apps/console/carried.hpp`). It never waits for that. If the game was not ready it tries again after ten seconds. If it fails, playing goes on.
- What the second program says is passed on to the PC, so there is one log.
- It tells the player on the TV: on, off, already on, no game, wrong game, no key pictures.
- `start.py` sends it and opens the page. `tools/play.sh` and the kits stay as they were.

Tested against a pretend loader on a PC: `tests/carried_test.cpp` and `tests/ui/start_test.py`. On a console: 1.0.2, then still called KeyGlyph and `keyglyph.elf`, ran on 2026-12-30, sent by `start.py`; the second program started and its lines came back to the PC. 1.0.3 ran the same day in the same way. Loading it with a payload manager worked too (1.0.3, 2026-12-30). `start.py` has not run on Windows; only the missing `MSG_DONTWAIT` is simulated.
