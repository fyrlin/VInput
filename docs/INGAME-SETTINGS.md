# Our settings inside the game: a tab in Settings

Status: 2026-12-27. **2026-12-28: the first tab works on the owner's console (14.40).** The two sliders for sensitivity are built, not yet run there.

The owner's goal: change keys and sensitivity in the game's own Settings menu, in a tab of our own.

## Is the way we draw the prompts right for that?

They are two separate jobs.

- **Key pictures on prompts:** the present way (drawing through the game's menu system) works on the console and stays.
- **A settings tab:** should be made of the game's own rows, not drawn by us. The game then does the look, the scrolling and the input. The prompts code does not help with it, and does not stand in its way.

## What others have shown

Read for facts, nothing copied. All for PPSA38500 `01.002.001`.

| Project | What it does | Tested by its authors on |
|---|---|---|
| [ML6](https://github.com/ClumsyPandal1/ML6) `e876ce5` (MIT, some loader files GPL-3.0) | Tabs with switches, sliders and buttons after Audio. Lists the addresses in `include/gta6/memory_map.h` | 11.60 |
| [FGNG](https://github.com/Swordpdf/ps5-fgng) `d0417f5` (GPL-3.0, code not authorised by the owner) | Its own tab; the method comes from VI-Patch | 11.60 is named |
| [Amalgam](https://github.com/amithm3/amalgam) (GPL-3.0) | A tab with sliders and switches. Row sort numbers below 983 crash the page | not stated |
| [Leonida Enhanced Edition](https://github.com/lowbit/leonida-enhanced-edition) (licence not found) | A tab, also for `01.003.001` | 13.00; users report 14.23 and 14.42, 14.40 itself not tested |

ML6 changes three places in the game's code for this: where the list of tabs is made, where a page gets its rows, and where the game looks up a text. **None of the projects read has a row for choosing a key.** We would have to make that ourselves: a button row such as "Jump: Space" that, once chosen, waits for the next key.

### Read in the source by Claude, 2026-12-27

Projects: ML6 `e876ce5`, FGNG `d0417f5`, Leonida Enhanced Edition `33b309f`, Amalgam `661870f`, VI-Patch `64766a7`.

- **Two methods.** VI-Patch, and after it FGNG, Leonida and Amalgam, register their rows with the game, which then makes the rows itself. ML6 instead makes finished rows and adds them when the page is filled.
- **Row types seen:** switch, whole number, decimal number, and a list with names. ML6 makes a button out of a switch that jumps back. FGNG and Leonida show names by borrowing a list of the game that no page uses.
- **Limit:** rows come from a store of 80, headers perhaps included, and FGNG found that the game stops when it is full. ML6 avoids the store. We have 80 actions of our own, at most 26 in one situation, so one page a situation would fit and one long list would not.
- **A value changed from outside does not show in an open page** with the first method (FGNG, seen on the console); it shows after changing tabs. ML6 calls a function of the game that announces a changed value and uses it for its buttons and sliders. Whether that also renews a row's *text* is not shown anywhere. "Jump: Space" depends on it.
- **From firmware 14.00 on the game lies at another address at each start** (Leonida, `tab_base.h`). Tables with pointers have to be adjusted. Our own code already works from the address it finds.
- **Crashes they report:** a row sort number below 983 (Amalgam); code overwritten by another mod in the same free place (Amalgam: from `0x8f69380`, which is where our own code goes too).
- **No key row** in any of these five. PC Native Controls, for the PC launchers, has its own window for keys, opened with F2; its page does not describe it further.

### Choosing a key in the game's own Settings: shown to work, on the PC

[Extras Menu](https://github.com/Vausito/extras-menu) `5f7dc4e` (MIT, game 1.0.2.1 on a PC, found by Lana; source and screenshots read by Claude):

- The key is a **list row** of the game: "On foot: key  < L >". Left and right step through the names. The game asks a function for the word of each number, and the mod answers for its own numbers.
- Confirm on the row opens the **game's own message screen**: "Press the key you want". It also keeps the menu behind from seeing the key. Esc or ten seconds cancel. The key counts once it is let go.
- The row then shows the new key at once: the mod sets a mark in the Settings screen that makes the rows read their values again, as the game does after each change.
- The game's Restore Default works on such rows, and a key that is there twice is asked about.

The addresses are for the PC version and mean nothing on the PS5. There, none of the projects read uses the message screen or that mark. Lists with names are used there (FGNG, by borrowing).

### From the other agents, 2026-12-27

- Mako: nobody shows a settings tab that saves keyboard keys on 01.002.001 with 14.40. A user got Leonida's tab back on 14.00 after its author allowed for the changing address (issue 18). FGNG and Leonida cannot run together, as they change the same places (issue 27). The failures on 14.40 and 14.42 whose text was read are with 01.003.001; one for GrandTheftMenu does not name the game version. [GrandTheftMenu](https://github.com/APOTHEKKER/GrandTheftMenu) lets the player choose its own controller shortcut on a PS5, with cancel and default, in a menu of its own. VI-Patch has a report of a slider that went back.
- Vito: prefers Amalgam's method as the model, written anew; keep "Jump" fixed and show the key as the row's value. LPZ Framegen redraws a menu of its own while it is open. No licence found for VI-Patch.
- Lana: prefers the game's own rows if the row can show the new key reliably, else a page of our own. 110 of the 170 entries of our web page are candidates, in groups by situation, at most 27 in one. Cancel after ten seconds, ask about a key already in use, say so when the mod does not answer. Search, the keyboard picture and unknown rows stay on the web page.

### Running together with other mods

Required by the owner on 2026-12-27, above all with mods that have a tab of their own. Read in the source, nothing tried on a console:

| | Text lookup | List of tabs | Rows | If the places are already changed |
|---|---|---|---|---|
| VI-Patch | `0x1f6b340` | `0x51d207e` | `0x52bf070` | not read |
| Leonida | `0x1f6b340` | `0x51d207e` | `0x52bf070` | leaves the part out and says so; looks again each second for its code in the free end of the code |
| ML6 | `0x1f6b340` | `0x51d2470` | `0x52bf070` | does not start |
| Amalgam | `0x1f6b348` | `0x51d2085` | `0x52bf075` | leaves its tab out; made to go together with VI-Patch |
| FGNG | `0x1f6b340` | one of its three places | one of its three places | leaves its tab out |

- All need the same three things from the game, and mostly take the same places. The first one there wins. That explains why FGNG and Leonida do not go together.
- **Replaced on 2026-12-27 by other places of our own (see "The first tab").** Before: ours has to come last and pass on. If a place already leads to another mod, ours keeps that way and calls it after its own part. If it cannot tell what is there, it changes nothing and says so. If ours came first, the others would leave their tabs out.
- The rows of separate tabs do not add up: the store of 80 has to hold the largest page, not all (FGNG).
- Room for code: `0x08F69300..0x08F6C000` is used by nearly all. FGNG lists four mods that write there without looking. Our prompts search for empty room and leave everything else alone, but a mod that comes later may still write over ours. Better is memory of our own, if the console allows code in it (not known).
- An earlier note here said the prompts and Amalgam cannot run together. That was too strong: with Amalgam first, ours looks for room that is left. Not tried.
- At the end ours may take back only what still is ours. If another mod has built on it since, it must stay until the game closes.
- Vito, from what the authors write: none describes repairing or checking its tab after another mod came later. VI-Patch, Leonida, Amalgam, FGNG and ViceTuner install before or at the start of the game, ML6 in play. Leonida's author says to use it alone. LPZ (an overlay of its own) reports that it works with VI-Patch. Vito's order: the others first, ours last, after the save has loaded and with Settings closed. No order is a guarantee.
- Lana: append the tab after the others, never replace one; the short name is still open. If it cannot be added, say so in the game and on the web page, where keys can still be changed.

### Proposal

1. A tab of the game's own rows: two sliders for sensitivity, and the keys as list rows, one group for each situation.
2. Confirm on a key row waits for a key, with the game's message screen if it can be used on the PS5.
3. If the message screen or the renewing of rows cannot be made to work there: a page of our own for the keys, drawn as the prompts are. That way of drawing already works on the owner's console.
4. Our program reads the keyboard itself and drives the virtual controller, so it can keep the pressed key from the game while it waits.

Not known yet: the places on the PS5 for the message screen, the renewing of rows and the words of a list; whether the tab works on 14.40 at all.

## What is missing on our side

1. **Settings live on the PC.** The page keeps them and sends them at every start, and the PC passes the situation on to the prompts. For a tab in the game, the console has to keep the settings, and the two programs there have to talk to each other.
2. **The mod ends after ten minutes** and is started from the PC each time.

## The first tab

`src/gfx/tab_agent.cpp` runs in the game, `src/gfx/settings_tab.cpp` puts it there, the program for the prompts brings it along (`apps/console/sensitivity_tab.hpp`). The programs for the three tests are in the history up to `8d60b72`. Rows are made as ML6 makes them, finished and in our own memory, so the store of 80 is not used.

**It does not take the places the others take.** Right behind them are three others that do as well, and none of the five projects read uses them:

| | Others | Ours | The instructions there |
|---|---|---|---|
| Text lookup | `0x1f6b340`, `0x1f6b348` | `0x1f6b351` | keeping two arguments |
| List of tabs | `0x51d207e`, `0x51d2085`, `0x51d2470` | `0x51d2513`, behind the last tab | the address of a function |
| Rows | `0x52bf070`, `0x52bf075` | `0x52bf088`, before the sorting | counting to the end of the groups |

So nothing has to be passed on, the order of starting should not matter, and our tab comes last. Each jump lies within 8 aligned bytes and is written in one step. **That it works together with another mod's tab is not tried yet.**

- Code: `0x0860FEA0..0x08610C80`, which the game ran once at its start; ours has about 1000 bytes. Its checksum has to be the expected one. ML6 lists the place as free and does not use it.
- Data: `0x0E0E4000..0x0E0E7570`, the end of a buffer for crash reports, behind what ML6 uses. It has to be empty.
- If any place is not as expected, nothing is changed.
- At the end the tab is taken out. The two other jumps, the code and the data stay until the game closes, as Settings may be open at that moment. Without the tab they do nothing.

Checked on a PC: a pretend game that runs the real machine code at its real place (`tests/settings_tab_test.cpp`); and, privately, the owner's own copy of the game: all places are as expected, and the game's own text lookup finds our words. The sorting of the rows and the drawing were not run on a PC.

## Sensitivity in the tab

Two sliders, normal and aiming, 0.10 to 5.00 in steps of 0.05. The program for the prompts puts the tab into the game once the prompts work, as it is the one that can reach the game's memory (`apps/console/sensitivity_tab.hpp`). The mod keeps and uses the values:

- The mod says twice a second what it uses. The tab shows that when it is opened.
- When the player moves a slider, the other program asks the mod for that one value, until the mod answers that it uses it. It never sends the other value along, so it cannot bring back an old one. The mod saves it as it does for the web page, which also shows it.
- If the mod does not take it within five seconds, the tab goes back to what is used.
- A change on the web page shows the next time the page in the game is opened.
- "Reset mouse sensitivity" also writes the values into the two sliders of the game and shows the page anew, as the game reads them only then.

Without room for the prompts (frame generation loaded) there is no tab either.

## Keys in the tab

179 rows on 20 pages, and one page for the keys of the action the player chose (`apps/console/tab_keys.hpp`, `keys_tab.hpp`, `tab_reset.hpp`, `key_editor.hpp`). The menu's own keys are left out, as nobody could take back a mistake there.

| Page | Rows |
|---|---|
| The tab | Normal, Aiming, Reset mouse sensitivity; On foot, Driving, Wheels |
| On foot | Movement, Combat, Interaction and menus, Tap a controller button, Hold a controller button, D-pad, Sticks, Reset all On foot keys, Back |
| Driving | Vehicle controls, Combat, Items and menus, and the rest as on foot |
| Wheels | Weapon wheel, Radio menu, and the rest as on foot; on the page D-pad only the holds. What is chosen in these counts in both wheels |
| A page of actions | each action with its keys ("Interact: E (also F)"), Reset this page, Back |
| An action | each of its keys, keys of other actions that press the same button, Add a key (up to four), Reset to default (if they were changed), Back |

**Works on the console** (2026-12-28, `play-native-30`, with 69 actions and without the resets). The owner then asked for what is new here: keys that also work but were not shown, the buttons of the controller themselves, and resets for a page, a section and the sensitivity. **Built, not yet run there.**

- **Keys that work as well.** In a car Left Ctrl closes the phone, which is Circle, and without the phone Circle held down ducks. "Duck" showed only X. A row now names such keys behind its own ("Duck: X (also Left Ctrl / H)"), and the page of the action has them in rows of their own ("Left Ctrl (from Close phone)"), to be changed there. Only keys that press the button in the way the action needs: a tap does not duck.
- **Buttons of the controller** are actions like the others (`TapCross` to `RightStickRight`), without a key by default. A tap lasts 60 ms however long the key is down; a hold at least 550 ms. That these are long enough for the game is an assumption. "Hold D-pad left" is only that button: the wheel changes the station with the key of "Open radio menu".
- **Resets** want Enter twice, the second time within five seconds and without leaving the row. They bring back what is on those pages, not what only the web page can change.
- **Only one page of actions is in the game.** The program outside writes its labels before it opens, as it already did for the keys of an action. The function in the game is the same as in `play-native-30`, so that kit can be replaced without a restart of the game.
- **Enter on a key** replaces it, on "Add a key" adds one: the row says "Press a key, click or scroll (Esc cancels)", and the next key counts, whichever it is. **Backspace or Delete on a key** removes it. Circle or Esc goes one page up. Afterwards the player is on the key that changed. What is not possible is said on that row.
- **No page has more than 17 lines** with its titles, as the game loads no more as a whole. The class refuses a longer one.
- **What the function in the game does alone:** opening On foot, Driving and Wheels, Back and Circle. **What needs the program outside:** a page of actions, and the keys of an action. It hears which row was pressed, asks the mod for the names or keys, writes the labels, which rows are there, and the title, and then sets one number (`TabBox::go`). The game takes all of it over at once with its next picture, before it makes the lines, so nothing half done is ever seen. If the player has gone elsewhere by then, only labels are taken over.
- A changed label lies in a place of its own (88 of them, 47 letters), and the row gets another number, which is announced. The titles of the two pages keep their numbers; their words are exchanged while the page is not shown.
- The mod says the names of one page only, the one the tab asks for.
- **Who decides.** The mod never changes a key by itself. It counts a typed key (the one waited for, or Backspace on the page of an action), keeps it and the keyboard for at most half a second, and says so. The tab sees which page and row are really shown and answers "take it for this key" or "drop it". Two rounds of review by Vito showed that waiting times in the mod alone cannot make this safe.
- The questions are numbered and carry the action, the key and the revision of the settings that were on the screen. If something changed since, or the player was just moving to another row, nothing happens. A question is repeated while the page is shown; without it for 0.6 seconds the mod gives up, and the keyboard is for the game again.
- Backspace goes back in menus. On the page of an action it only ever removes a key, and does nothing on the other rows; Esc goes back.
- The mod no longer presses Cross by itself, no row is a switch any more, and the jump at the lists of texts (`0x1f68733`) is gone. Four places are left.

What came before, on the row itself: `play-native-26` replaced keys, `play-native-27` could add and remove, `play-native-29` stepped through the keys with Left and Right. All worked on the console and were hard to use.

- The rows need more memory than is free in the game's image, so the game's own function gives it once in each run.

**First run on the console (2026-12-28, `play-native-25`): no tab.** Without a restart the earlier version was still in its place (`code_taken`). After a restart, our program went silent while putting the tab in, and the game went on. With smaller pieces the next version, `play-native-26`, put the tab in at once. Most likely cause: the way of writing into the game goes through a pipe nobody reads, and there the system lets a single write of 8192 bytes or more wait for ever ([FreeBSD 11, `pipe_write`](https://github.com/freebsd/freebsd-src/blob/releng/11.0/sys/kern/sys_pipe.c)). The data of the tab is 12264 bytes, and how it is cut depends on how the game's memory lies in that run. Now no piece is above 4096 bytes. A second fault was found on the way and reproduced on a PC: a new message from the mod could replace the name of a key while it was being written. The log now has `tab_begin` before the tab is put in.

## Order

1. Settings kept on the console. **Done, works on the console.**
2. The two programs talk directly, without the PC. **Done, works on the console.**
3. A reading check of the three places. **Done with the owner's copy of the game's code; the program checks again before it changes anything.**
4. A tab with one switch that does nothing else. This is the step with the risk of a crash, so it comes alone. **Works on the console** (2026-12-28: the owner opened Settings four times and the page five times, moved the switch eight times, no refusal; the tab was taken out at the end).
5. Sensitivity. **Works on the console** (2026-12-28, 106 changes, no refusal). Then the list of keys and choosing a key: **works on the console** (2026-12-28, `play-native-26`: the names show, five choices, and Cross switches the row off each time). Several keys for one row: **works** (`play-native-27`), but was hard to use. Stepping through the keys on the row: works (`play-native-29`). Pages instead: **work** (`play-native-30`).
6. The mouse pointer in menus as an experimental option (docs/MENU-POINTER.md).

## Pages below the tab (2026-12-28)

The owner, about changing keys on the row itself: Enter should open a page with the keys of that action in rows, and the rows should not be switches. Three small tests came first, without changing any key.

Read in the owner's own copy of 01.002.001 (Claude), all from the image base:

- **The game already hides and shows rows of an open page.** Each row says whether it is there (function 14 of its table, result at `+0x38`: 0 there, 2 not). The menu does it again with the next picture after `menu + 0x1B5C` is set; the page (`menu + 0xFD0`) then builds its lines anew if its `+0x230` is set. Titles of groups without a row go too. So all rows are on one page, and a page below the list is another set of rows shown.
- **Selected row:** `menu + 0x1B40`, counted among the rows that are there. It is announced like any other value. The menu lies `0xEA0` before its list of tabs.
- **Buttons:** row type `0xB45C2D5A` has a number at `+0x40`, `0x19DC391B` a part with that number at `+0x48`. The game's own pages use both. That Enter sends this number to the menu was a guess, and wrong (below).
- **The menu is asked** by its functions 6 ("is this for you") and 8 ("do it"), with the number at `+0x18` of the event. The open menu gets a copy of its table with these two led to us; everything that is not ours goes on to the game's own. If another mod has put its table there, it stays, and only the old kind of row works.
- Custom Radio for the PC (`675ccb3`, GPL-3.0, found by Mako, facts only) has an editor below its tab the same way: rows built anew, the selected row moved away and back so that the game hears it, Back to the row it came from.
- Checked on the PC with the game's own function for the lines: 30 rows, Enter on row 20 shows only the page below, Back selects row 20 again.

**On the console (first test, `463405f`):** the tab, hiding and showing rows, and changing a label work. Neither kind of button did anything; no number of ours ever reached the menu. The second kind shows a QR code, as it belongs to a special page of the game, and is not used any more. Pages opened and closed only by the old kind of row, a switch. On the way back only half of the long list was there until it was scrolled.

**Why, read in the same copy (Claude):**

- A pressed button sends its number to the open screen (`0x8C20E90`, a pointer to the number, one to the id of the menu's screens, flags), which looks among its own ways out for it: `0x8CFCAA0` (screen, number), 1 if there is one. A number the game does not know ends there without a word. So the menu's functions 6 and 8 only ever hear of the game's own numbers.
- A list of 18 lines or more keeps only 17 around the selected row. We jumped from the top to row 20 in one step.

**Second test:** a fifth jump, at the start of `0x8CFCAA0`. Our numbers end there and do what the button says, if its row is shown and Settings is open (`menu + 0x22` is 2). Below the list the number of Circle leads one page up instead of out of Settings. Which number that is, the test learned: `0x37418674`. Every other number goes on to the game unchanged. Three levels, each at most 15 lines: situations, actions, keys. The menu's function 13 (it closes) tells us that no page is open any more. Function 6 is not needed and is the game's own again.

Checked on the PC with the game's own code for a pressed button, for the lookup and for the lines: all three pages open, Circle and Back return to the row one came from, a hidden or late button does nothing, and unknown numbers go on to the game.

**On the console (second test, `6dde07a`):** buttons, Circle and Back work, and the row one came from is selected again. Left over: while scrolling, the rows behind were unloaded and the ones ahead loaded.

**Why, read in the same copy (Claude):** a page keeps a block of its lines loaded (`page + 0x118` the first, `+ 0x11C` the end, `+ 0x128` how many lines there are). When the game opens a tab it calls `0x8C2CD50` (page, lines), which loads up to 17, but not more than there are. Our list has 5 lines. Showing other rows changed the number of lines but not the block, so a page of 15 lines still had 5 loaded, and scrolling moved those 5 along. The limit of 18 lines above is a second thing: longer lists are never loaded as a whole.

**Third test (works on the console, 2026-12-28, `8d60b72`: always 15 of 15 and 6 of 6 lines loaded, Circle taken the first time):** after a page of ours was opened or left, the game makes its lines with the next picture, and right after that we do what it does for a new tab: `0x8C2CD50`, the selected row, `0x8C2CED0` (go to its line). The place for that is function 20 of the menu, which it calls for each picture. Function 8 is the game's own again, as nothing for us ever comes there. Checked on the PC with the game's own code for the block: 5 of 15 lines without the change, 15 of 15 with it, also after Circle and Back.

For the real pages: at most 17 lines on each, titles included, so the 27 actions on foot need more than one page.

**The real version** is described under "Keys in the tab". Checked on the PC with the game's own code for a pressed button, for the lookup and for the lines: every one of the 69 actions opened and left by Back or Circle, a key added, removed and reset, always all lines loaded.

## The game's own pictures of buttons in our rows (2026-12-28, being tried)

The owner's wish for the pages with the buttons of the controller: the PlayStation symbol instead of "Cross".

- The game's texts can hold a word such as `~INPUT_FRONTEND_ACCEPT~`, and the game puts the picture of that button there. HQ Cash Control, HQ Quick Nav, VI-Patch and Leonida use this in prompts and for the radio. Nobody does so far in a row of Settings, and HQ Cash Control notes that the phone removes such words.
- The table of these names is in the owner's copy of 01.002.001 (hashes at `0x9E2CB28` and on). `INPUT_SCRIPT_RDOWN`, `RRIGHT`, `RLEFT`, `RUP`, `LB`, `RB`, `LT`, `RT`, `LS`, `RS`, `SELECT` and `INPUT_FRONTEND_PAUSE` are there. The owner saw the pictures in the rows on the console (kit `play-native-33`, log 50), and the log has each of the twelve numbers. `INPUT_SCRIPT_PAD_UP`, `DOWN`, `LEFT` and `RIGHT` are in the same table and are used from `play-native-34` on, not yet seen. The rows no longer have the name of the button. The page of the sticks stays in words. While such a page is open, only its own menu keeps the game's pictures; the line at the bottom, which is another menu, has our keys.
- The code that lays out rich text (`0x3995D60`) places icons through the same function as the prompts (`0x3488390`). Whether a row of Settings is drawn by it is decided by a file of the game, so only the console can tell.
- **The trial, `play-native-32`:** only the pages "Tap a controller button" have the words, with the name behind ("Press [picture] (Cross): J"). While such a page is open, our keys are not drawn over any prompt, so the line at the bottom shows the buttons of the controller too. The log has `tab_pictures`, and the `icon` lines say in which menu each picture is.
- **To be solved if it works:** the line at the bottom should keep its keys, although Cross has the same number there.

## The page "Control Scheme": our keys beside the controller (On Foot ran 2026-12-28; all eight previews ran the same day)

The owner's wish: the texts beside the controller should say what is really set. Research by Mako (public footage), Vito (our own code), Lana (words) and Claude (the owner's copy of 01.002.001).

**What it looks like** (Mako; [PS5 footage](https://www.youtube.com/watch?v=marlhKZc-GE) of 9 Dec 2026, build not stated; [Rockstar's description](https://support.rockstargames.com/articles/4jUHNdP22SmaKSF8DWqhXC/how-to-change-grand-theft-auto-vi-settings)): schemes Default, Classic and Left-Handed; a list of eight situations to preview (On Foot, Aiming, Melee, Land / Water Vehicles, Aircraft, Bicycle, Swimming, Parachute); one controller with up to nine texts on each side, one line each, in capitals. A button without a use has no text, and the others move up. A button with several uses shows them in turn. No mod that changes this page was found.

**How it works** (read in the code, from the image base; not tried on the console):

- It is the page `0x1B243ADF`, with a layout of its own (`0x23683A0D`). `0x52BF15C` makes the eight rows, each with the number of its situation.
- `0x52B3AC0` fills the page for the chosen scheme and situation. It calls `0x52B3E10` 18 times, once for each text. The object lies at `menu + 0x1518`: 18 places of 0x3C bytes, each with the count at `+4`, up to five pairs (number of a text, whether it is a hold) from `+8`, the number shown at `+0x30` and its position at `+0x34`. Then the scheme at `+0x438`, the situation at `+0x43C`, and a clock at `+0x450`.
- Every 3000 ms `0x51D1199` moves each place with two or more texts on to the next (`0x52B3980`) and announces it.
- So the texts are numbers that belong to this page alone. With numbers of ours there, our text lookup gives the words. The game's own texts, other pages and other mods are not touched. With two equal pairs and the clock at its end, the game itself shows a new text at once.
- Which of the 18 is which button follows from their numbers (`0x3000` to `0x3013`) and is an assumption until seen.
- The page is a menu apart from the line at the bottom (log 49). Our key pictures there are those of the menu today, so Cross shows the left mouse button. They should be those of the situation.

**What is built** (`play-native-35`, approved by the owner, who wanted no flash of the game's texts):

- A fifth jump, at `0x52B3FF2` in `0x52B3E10`, where the texts of one button are together and not yet copied to their place. Our function (`kbm_tab_scheme`) puts ours in the list there, and the game copies and announces them itself. So its own texts never appear first.
- Only for the scheme and situation we have texts for: scheme 0 and situation 0 (On Foot). A place without a text of ours keeps the game's. That scheme 0 is "Default" is an assumption; the log says which one the game asks for (`scheme_page`).
- The texts lie behind our rows, in the memory the game gave us (`SchemeArea`), in two halves: the one not in use is written, then the number of the half changes. Then the game fills the page again if it is open.
- The memory exists from the first opening of Settings on, and the texts follow within about a tenth of a second. Whoever sees the page sooner would see it change once.
- The fifth jump is not needed for the tab. If another mod has changed that place, the tab works and the page stays the game's own.
- When the program ends the page is the game's own again, at once if it is open. After a restart of the program Settings has to be opened again.
- The pictures on that page are the game's own (`KeyTable::Plain`): they say which button it is, the texts which key.
- Texts (`scheme_keys.hpp`, words by Lana): "JUMP: SPACE", at most 24 characters. Keys that do not fit are counted, never cut. The D-pad's right and down keep the game's texts.

**First run** (log 52, `play-native-35`): our texts appear, but **most stood at the wrong button**, as the order of the places was assumed. The owner saw it: "the icons are not matching the texts", and the game's own text at Look Behind and Look. Only Triangle, Cross, Square and Circle were right.

**The places, now known.** The number of a text is made from its name (Jenkins' one-at-a-time), which can be calculated backwards. For all 18 texts one and the same beginning came out, with these names: 0 MAP, 1 PAUSE, 2 AIM, 3 ATTACK, 4 HOLSTER, 5 COVER, 6 PHONE, 7 HUD, 8 RADIO_TOGGLE, 9 DETONATE, 10 ENTER_INTERACT, 11 JUMP, 12 MELEE, 13 DUCK, 14 MOVE, 15 SPRINT, 16 LOOK, 17 LOOK_BEHIND. So they are touchpad, Options, L2, R2, L1, R1, up, down, left, right, Triangle, Cross, Square, Circle, left stick, L3, right stick, R3, which agrees with the buttons known from playing. Scheme 0 is the owner's "Default", situation 0 On Foot, 7 the last one.

From `play-native-36` the log also has all texts of a button (`there`), so the other previews can be done from their names.

**Second run** (log 54, `play-native-36`): On Foot is right. The owner looked at every preview, and saw that **only the parachute had keyboard pictures**. Our rule for that page asked for Square, which the parachute does not have. It now asks for both sticks and R2, which every preview has and which was seen together nowhere else in the logs.

**All eight previews** (`play-native-37`, ran 2026-12-28, log 55: all 142 texts were taken and every preview was opened). The names behind the texts of the other previews were calculated in the same way, for example AIRCRAFT_YAW_LEFT at Square, SWIM_DIVE at R1, PARACHUTE_LEFT at L2, CYCLE_BUNNYHOP at Circle, SCOPE_ZOOM_IN at up. The situations by number: 0 On Foot, 1 Melee, 2 Swimming, 3 Parachute, 4 Land / Water Vehicles, 5 Aircraft, 6 Bicycle, 7 Aiming.

- What a button is for comes from those names, which key it is from the buttons the mod really sends there: those of on foot also while aiming, fighting, swimming and with a parachute, those of a car in and on everything one drives. So the parachute says "TURN LEFT: RIGHT MOUSE", which is true today although not comfortable.
- While aiming, a key that the layer for aiming uses is not named for anything else (default: X for Holster).
- A use without a key of its own names another key only if that one presses the same button, in the same way, and nothing else. Focus needs two buttons and never gets a substitute.
- The game's text stays where its name is not known (R3 while aiming, L3 in aircraft) and where a button has no use.
- No game restart is needed: the part in the game did not change since `play-native-35`.

**Pictures of the keys** (`play-native-38`, built 2026-12-28, not yet run). The owner: "I want to see AIM: [PC ICON] not AIM: RIGHT MOUSE [PS ICON]".

- The text only says what the button does, the picture beside it is the key. A use without a key says "HOLSTER: NO KEY" beside the game's own picture.
- The mod sends the key with each text (`SchemeText::keys`). A button shows its texts one after the other, so the program outside reads which one is there (`SettingsTab::controller()`) and gives the page the picture for it (`SchemePage::look()`, `PromptPictures::page`, the fourth table). The part in the game did not change. The picture may follow the text a frame later.
- The pictures are ready before the page opens: from the moment Settings is open, for the preview it was left at.
- Where the game's own text stays, the picture is that of the key which presses the button. In the schemes Classic and Left-Handed the page is all the game's own.
- The pictures of Settings and of this page need 62 KB at once, more than the 60 KB there were. Now there is room for 140 KB, enough for any keys. The pictures of the map come last, as no map is there while Settings is open.
- The keys of a preview are those of its situation: `vehicle`, `plane`, `bicycle` and `parachute` have their own now, the others those of on foot.

**Sections for vehicles** (`play-native-38`, titles by Lana): "Vehicles" opens a page with "Cars and boats", "Motorcycles and bicycles" and "Planes and helicopters", each with its own pages and its own reset. The parachute is a page of "On foot". A row that means the same in two situations (`TabKey::also`) changes both, for example the phone on foot and with a parachute.
