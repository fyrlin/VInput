# From ps5-gta6-rawaim

Unmodified files from a copy of [soldsawn/ps5-gta6-rawaim](https://github.com/soldsawn/ps5-gta6-rawaim) that the owner downloaded on 2026-12-26. The copy holds only `PS5-KBM-Bridge/src/` and does not say which commit it is. Licence: GPL-3.0-or-later (`LICENSE` here, and the header of each file).

They are kept to compare with, and are **not built**.

| Part of `kbm_gta6_rawaim.c` | What became of it |
|---|---|
| Machine code, places, search for free room | `src/gta6/camera_hook.cpp`, the machine code byte for byte |
| Finding the game, page tables, physical memory | `platform/console/game/game_process.cpp` |
| Shared data, vehicles, lockpicking | `src/gta6/adapter.cpp`, already before |
| Sensitivity and settings | Not used, ours has its own |
