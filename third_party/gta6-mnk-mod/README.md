# From gta6-mnk-mod

Unmodified files from [PhialsBasement/gta6-mnk-mod](https://github.com/PhialsBasement/gta6-mnk-mod), commit `018011c2d891cac5d5e6fb39e901326e1de8e8db`, copied on 2026-12-25. Licence: GPL-3.0 (`LICENSE` here). The project does not say "or later", so we treat it as GPL-3.0-only.

They are kept to compare with, and are **not built**. The mouse-to-stick calculation was rewritten in C++ in `include/kbm/mnk/` and `src/mnk/`; the files there list what changed. Nothing that reads or changes the game was copied.

| File | What it is |
|---|---|
| `mouse-pad/look_model.py` | How GTA VI turns the right stick into camera movement, and the inverse |
| `mouse-pad/look_sender.py` | Averages the mouse over a frame of the game, and rounds to the stick's steps |
| `mouse-pad/test_*.py` | Their tests |
| `notes/input_pipeline.md` | Their measurements, on game version 01.002.001 |
