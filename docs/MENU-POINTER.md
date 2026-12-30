# A mouse pointer in the game's menus

**Put aside by the owner on 2026-12-27.** The code stays and is tested, but `PadTestOptions::menu_pointer` is off, so no build shows a pointer, follows clicks or uses the wheel in menus. Later an experimental option in our settings. Kit `menu-click-1` was packed and never run.

Goal: point at a row in GTA VI's own menus with the mouse and click it. Four steps, each tested by the owner on the console: look only, a pointer that moves, clicking, then sliders, map and phone.

## Step 1: look only

To know what is under the pointer, the mod has to know where each row is and which one is selected.

**What is known.** The notes of [TrueKeys](https://github.com/FiveNine/truekeys) (`docs/research/native-input-notes.md`) describe this for the PC version: a list of open screens, a tree of rows for each, and in the tree the number of the selected row. Facts only, no code is used. The addresses are for the PC and mean nothing on the PS5. A search for the same pattern in the owner's copy of the PS5 code (2026-12-27) gave hundreds of places and no clear one, so nothing is taken from it.

**`kbm_snapshot.elf`** (`tools/build_icon_finder.sh`, `tools/menu_snapshot.py HOST:PORT kbm_snapshot.elf NEW_FOLDER`) copies the memory behind the open menus to the owner's PC. It starts at the list of menus we already read, follows pointers, nearest first, and stops at 32 MB. It reads only; the build refuses calls that could write. The tool asks for one small move at a time, such as one row down, and copies after each. What differs between two copies, and stays the same when nothing moved, belongs to the selection. The comparing happens on the PC, so a new idea needs no new run.

The copies are the owner's and private. They are never part of this project; the tool refuses a folder inside a repository.

### What the copies show

- **A selected row is marked by an object `rockstar.display::Highlight`** (by its name; it has a width and a height), in the phone `HighlightPhone`. The class names are in the copies. TrueKeys reports the same for the PC: each row that can be selected has a highlight inside. The program for the prompts has already met such an object in play, in menu file 777088.
- **The game's menus name what we need:** `focusable.Focused`, `navigable.FocusLinearIndex` for a list, and `focusable.Hovered`. So the menu system knows pointing at a row. Whether the PS5 version does anything with it is not known.
- **The list of open screens as on the PC was not found** in the shape the notes describe (none in 12 copies). It may be shaped otherwise, or not be reached from where the search began.
- **False traces, not to be followed again:** a number that counts 0, 1, 2 at `0x1051a668cc` does not fit the moves; positions around `0x7ef...` belong to lists for drawing the world. Each copy stopped at its limit for the menus, 16 MB, and much of that is not about menus.
- The game's stored function pointer was not the usual one during the copies, so the program for the prompts was still in place. That would have made the first tool refuse every copy, and most likely explains its empty folder.

**So the next look** does not search memory: the program for the prompts asks the menus themselves (step 2).

The first try (kit `menu-look-1`, 2026-12-27) left no copies; why is not known, as it kept no log. One step asked for L1 or R1 in the pause menu, which has no tabs. It would also have refused every copy while our own icons were on, which is one possible cause. Both are corrected in `menu-look-2`, which keeps a log. **All 12 copies came on 2026-12-27** (kit `menu-look-2`).

## Step 2: a pointer that moves, and where the rows are

The owner asked on 2026-12-27 for what the cursor needs. Kit `menu-pointer-1` had both parts and ran on 2026-12-27; its results are at the end of this step.

**The pointer.** The mod says where it is (`"op":"pointer"`, [PLAY.md](PLAY.md) for the keys), and the program for the prompts draws an arrow in one of the open menus and moves it by setting `x` and `y`. [gta6-phone-menu](https://github.com/gabeparra/gta6-phone-menu) places its own objects like that on a PS5. The function inside the game is unchanged. The arrow is taken away like the icons when the program ends.

- It comes with the mouse, goes with the arrow keys or the D-pad, and never shows on the map, where the mouse moves the map.
- **F7** draws it in the next open menu, in case one covers it (it was F6 until that key got another use on 2026-12-29). Which menu lies on top is not known. F7 does nothing here if the player uses that key.
- While it is on the screen the mouse does not push the right stick in menus, as it did before; with the **middle button held** it does, and the arrow stays where it is.
- A left click did nothing in this step while it was on the screen, because it would have confirmed the row the game has chosen, not the one under the arrow. Since step 3 it is for the row under the arrow. Enter and Space confirm the chosen row.
- When the arrow cannot be drawn, menus work as in kit `play-native-23`.

**Never asked for: sizes.** The game most likely ended because of `getBounds` ([INGAME-PROMPTS.md](INGAME-PROMPTS.md)), and `width` and `height` may lead to the same place. The first five looks ask one more question each, and each is told beforehand (`step`), so the log says which one did harm.

### First run (log 34) and what changed

- **The arrow was seen**, at once, in the menu with the most prompts on the screen. Nothing was refused, and the game went on.
- **It could not reach the whole screen.** The game's menus are 3840 by 2160 (found in the copies of step 1: width and height are at `0xA0` in each menu), and the arrow was placed as if they were 1920 by 1080. Now the size is read from the menu, and the arrow grows with it.
- **It was laggy:** at most 18 movements a second, each waiting for a picture of the game, between other work. Now the function in the game sets the place with every picture (`PointerList`), and the program outside only hands on two numbers, also in the middle of its other work. Not yet run on a console.
- **No object with "Highlight" in its name** was visible in any menu. That way to the chosen row is closed.
- **The rows are reachable all the same.** In the copies the Settings page is a menu of its own, from the same file as the prompts, with groups of 7, 11 and 16 objects. They are plain `Sprite`s. What marks the chosen one is not known.

**So the log now gets the places of everything** in the open menus, apart from the HUD and the radar: `places` with number, parent, kind, x, y, scale and opacity of each visible object, then only what changes, and `places_gone`. Moving the choice up and down should show what marks it.

### Second run (kit `menu-pointer-2`, logs 35 to 37, 2026-12-27)

- **The owner: "a lot better".** The arrow reached the edges of the screen (0 to 3838 and 0 to 2158 of 3840 by 2160), nothing was refused, and the game went on.
- **What marks the chosen row is still open.** The log has no press of Up or Down in a menu, so it cannot say. The pause menu shows six objects, one under the other at equal distances; nothing inside them was in the log.
- **The first copies cannot say it either:** they went only two levels deep into each menu before they were full, and the rows lie deeper.

**So `kbm_snapshot.elf` now follows the menus from the top down** (kit `menu-look-3`): `movie + 0x918` leads to an object with the stage at `+0x108`; each object has its menu at `+0x20`, the list of those inside at `+0xD8` and their number at `+0xE0`. All of them come first, then what they lead to. The HUD, the radar and the search for the PC's list of screens are left out, and there are ten steps, only in the pause menu and Settings.

### Third run (kit `menu-look-3`, 2026-12-27): the rows and the chosen one

All ten copies came. `movie + 0x918` was the wrong way (14 to 16 objects), but the memory next to it had what was looked for. Offsets are ours, found by comparing the ten copies:

| What | Where |
| --- | --- |
| Screen, one for each open menu | an entry of the list of menus we already read, plus `0x18`; its first pointer is image + `0x0A3CEFA0`, its menu at `+0x1330` |
| Any object of a screen | itself at `+0xE0`, what it is in at `+0x70`, number of children at `+0x168`, their list at `+0x170` |
| Its place | size at `+0x118`, position at `+0x120`, both two floats in points of the final 3840 by 2160 screen |
| Its name (a number) | `+0x134`; objects are used again for other rows, then this differs |
| Its parts | `+0x78` leads to a list (`+0`), their number (`+8`, 16 bits) and back to the object (`+0x10`) |
| The part "can be chosen" | first pointer image + `0x0A3BDCF8`; `+0x30` leads back to the list of parts, **the byte at `+0x3E` is 1 while the row is chosen**, `+0x40` is when that last changed, in ms |

- In Settings the mark went with the choice in every step that moved it, and all 144 objects whose parent was in the copy are listed by that parent.
- Seen from a row, a list that is longer than its window has the window as its parent. So what is behind the window is known.
- **Not known: whether the rows of the pause menu have the same mark.** Each has ten parts, and nine of them were not in the copies.
- That the entry of the list is the screen follows from the size and the offsets, which fit, and not from a copy. `kbm_prompt_keys.elf` checks it each time by the first pointer.

## Step 3: clicking

Built (kit `menu-click-1`), tested by Mako in simulation and reviewed by Vito (the part of the mod). **Not yet run on a console.**

- **The program for the prompts** (`src/gfx/menu_rows.cpp`) goes through the open screens ten times a second at most while the arrow shows, some ms at a time, and only reads. The large screens of the HUD are left out unless nothing is chosen in the others.
- **The mod** (`PadTest::tend_click`) sends where the player clicked. The answer is the button that leads from the chosen row to the one under the arrow. The mod presses it for 40 ms, asks again, and so on. **Cross follows only on the answer that the row is chosen now.** It is held as long as the mouse button is.
- Left and Right change settings in many rows. So they are used only between places side by side in the same list.
- It ends without Cross when a key is used, when a frame for the controller does not get through (nothing is pressed again later), when nothing is under the arrow, when the choice does not move twice, when it keeps going past the row, after 60 presses, or without an answer for two seconds.
- **The wheel** moves the choice a row for each step, also without the arrow.
- The log of places is gone. It asked the game ten times a second and is no longer needed.

In the log: `rows` (how many screens, rows and chosen ones, how long one look took), `click` (the place, the way, the chosen and the wanted row, and why not; with `there`, what parts the things under the arrow have when none can be chosen) and `pad_click` (how it ended, presses, time).

## Later steps

Lana's proposal for how the pointer behaves is the basis: it shows when the mouse moves in a menu and hides with keys or the controller; right click goes back; the wheel scrolls; one movement never moves both the pointer and the stick. Step 4 is sliders, the map and the phone. Tabs at the top of a page and buttons at the bottom are not rows, so Q, E and the keys shown there stay the way to use them for now.
