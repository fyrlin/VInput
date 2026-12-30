# Keyboard and mouse prompts inside the game: feasibility

Status: 2026-12-23, desk study. Sources were read, not run. **We have not tested anything on a PS5 and have not seen a PS5 game file.**

## Answer

Changing the pictures is probably feasible. Showing the *right* key every time is unproven for every route. Replacing the game's own button pictures is the best first experiment; drawing our own overlay is the fallback, and does not solve that problem by itself. Both need code or data changed inside the running game, so both wait for the separate console review. Nothing found supports game `01.003.001` yet.

## What is shown to work, and where

| Fact | Where | Evidence |
|---|---|---|
| Button prompts are vector shapes in one UI "icon movie" (GFx). Redrawing them changes the prompts, keyboard keys included | **Xbox** build 1.0.2.1 running on a PC | Source and in-game screenshots of [gta-vi-controller-icons-mod](https://github.com/thyaguster/gta-vi-controller-icons-mod) `ffaa8796` |
| The game's UI on PS5 accepts a new image at run time | PS5, `01.002.001` / `01.002.002` | [VI-Patch](https://github.com/ZiZc3/VI-Patch) `64766a7` adds a radio wheel icon. Source read; result is the author's claim. It adds a picture; it does not replace a live prompt |
| Text and pictures can be drawn over GTA VI, and a tab added to its Settings menu | PS5 Pro, firmware 11.60, `01.002.001` | [FGNG, formerly ps5-mvfg](https://github.com/Swordpdf/ps5-fgng) `d0417f5`, tested by its authors |
| The PS5 build has no PC icon set, and its control maps accept only controller inputs | PS5, `01.002.001` | [RawAim notes](https://github.com/soldsawn/ps5-gta6-rawaim) `43b5350` |

This corrects our earlier statement that no in-game route was known.

## Routes

**A. Redraw the game's own icons (recommended first).** Prompts keep the game's position, animation and timing. The mod's authors state these limits: prompts do not follow rebinding or a device change, animated prompts keep their old pictures, and each icon has at most three solid colours.

**B. Draw our own overlay.** Follows our bindings freely, and can show the hold ring and cursor. But the overlay must know which prompt is on screen and where, and hide the original. FGNG draws in every frame through GPU work inside the game, which is far more complex than A. Whether it can run beside FGNG itself is unknown.

**C. Replace files in the game's archives.** Works on the Xbox build with a mod loader ([vicerpf](https://github.com/NicolaiVdS/vicerpf) `3fcd7f9`). That project says the PS5 build is not supported; a search result about a fork says it can be read. Unresolved, so not a plan.

**D. Switch the game to native PC prompts.** Unlikely, given the RawAim notes above.

## The design problem in route A

The game asks for a *controller button*; we need to show a *key*. One button does several things, and our keys differ by action:

- Triangle may mean "enter vehicle" in one place and something else in another, with different keys.
- So one fixed picture per button would sometimes be **wrong**. Even a set per context is not enough: two prompts shown together may use one button for actions on different keys. We need to know **which action each prompt on screen stands for**.
- When that is unknown, or the action has no key, the original controller icon must stay. A wrong key is worse than a controller icon.
- Automatic switching between controller and keyboard needs the pictures changed while the game runs. Whether the game rereads them after loading is unknown.

### Smaller than it looked (2026-12-26)

A picture does not have to name the action. It has to show a key that presses that button. On foot E and F both press Triangle, so "E" at a car door is right even though our action for it is F. `button_keys()` in [game.hpp](../include/kbm/game.hpp) picks such a key for each button, for the current context and open menu, and follows the player's own keys. `kbm_probe --button-keys` prints them.

- **Tested in simulation:** every key it names is pressed, tapped and held, with both keyboard layouts, on foot, in a vehicle, in menus, on the map, in the weapon wheel and in the radio. The game gets exactly that button.
- Keys that only work as a tap, as a hold or with a second key are never shown, nor is the mouse wheel. The game's own picture stays there.
- **Still needed:** changing the pictures when the context changes, so assumption 3 now decides whether route A works at all. One set for everything would be wrong: Triangle is E on foot and F in a car.

### Looking for the pictures (2026-12-26)

The owner allowed reusing the picture code of Controller Icons. The owner's PS5 package shows no readable movies in a sample of 14 GB: its contents are encrypted or compressed, and we do not unpack them. The mod takes the movie from memory while the game runs, where the Xbox build has it uncompressed, about 28 KB. `kbm_icons.elf` looks there on the PS5.

- It only reads. It has no function that writes, and the build stops if one is added. Program code and memory that may belong to a device are left out.
- It reports what a movie contains, never the movie itself. Nothing from the game is stored or committed.
- `tools/build_icon_finder.sh`, then `tools/find_icons.py HOST:PORT kbm_icons.elf LOG`. Tested with made-up movies and page tables.
- **First run on the console, 2026-12-26** (kit `icon-finder-1`, from `9de7a69`): all 9,117,794,304 bytes read, none failed, **no movie found**, of any kind. Five matches were other data: no shapes, sprites or names. Since the game was running with its own menus loaded, it probably drops the files after loading them. That is a guess, and it does not show that the pictures are built differently.
- The second version also looks for what would remain: numbered names such as `icon_30`, names of movie files, and what the UI library says of itself.
- **Second run, 2026-12-26** (kit `icon-finder-2`, from `b452d4b`, pause menu open): 8,505,622,528 bytes read, none failed, again no movie. **The names are there: `platform_ps5.input_icons.Main_Button_N`, with N exactly 4 to 39, 58 and 59.** Those are the 38 numbers Controller Icons knows from the Xbox build, no more and no fewer. File names seen: `input_icons.gfx` and `gamepad_icons.gfx`; the UI library is Scaleform.

What that shows, and what not:

| | |
|---|---|
| Observed | The PS5 build has the same numbered icon set, in a file of its own for the PS5 |
| Likely | Number 30 is Cross, 31 Circle, 32 Square, 33 Triangle, as A, B, X, Y on Xbox. No picture has been seen |
| Unknown | How the loaded shapes are kept, whether they can be changed there, and whether the game would then show the change |

So assumption 1 holds for the names, not yet for the shapes. Two ways to go on:

1. **Change the loaded shapes in memory.** Data only, no code. The next step for it only reads: follow the names to the shapes. The game may have prepared pictures from them already, so a change might show late or never.
2. **Hand the game a changed file while it loads**, as on Xbox. That needs the place in the code of 01.002.001 where it asks for the file, which nobody has published as far as we know, and a change to the running code.

It answers assumption 1. Assumptions 2 and 3 come after it.

## Assumptions to test

1. The PS5 build has the same icon movie, with a structure the parser recognises.
2. It can be found and replaced at run time on PS5, as on Xbox.
3. Replaced icons can be swapped again without reloading the menu or the game.
4. The game's context is readable well enough to choose the right set.
5. Each prompt can be told apart and linked to an action.
6. All of this holds for `01.003.001`. Every address must be found again.

## Next steps that need no console

1. Convert KeyGlyph SVGs into the shapes such a movie uses, without changing the originals, and check them at 64 px. A first look at the SVGs suggests it works: merging the two shades of the key face leaves 79 keyboard icons with three colours and 7 mouse icons with two, close to the original but not identical. The larger risk is size: Space would be only 64 x 34 in a square cell, before the hold ring. Judge wide keys, mouse details and held states at real size.
2. Build a table: context x controller button -> our action -> key -> glyph. It shows exactly where one button needs several pictures; `shared_buttons()` lists those.
3. Test with fakes: two keys on one button at once, rebinding while a prompt is shown, switching to a controller, held and animated prompts, and unknown prompts.
4. Test the conversion with made-up movies. The icon mod's own tests do this, so no game file is needed.

Then, from the owner's own `01.003.001` copy: look for the icon movie and compare its structure. That answers assumption 1 without changing anything.

## Licences

| Project | Licence | Use |
|---|---|---|
| gta-vi-controller-icons-mod, `native/` | GPL-3.0-or-later, partly from larp and Darner | Compatible. Authorised by the owner on 2026-12-26 |
| FGNG | GPL-3.0-or-later | Compatible. **Not yet authorised by the owner** |
| vicerpf | MIT | Compatible |
| VI-Patch | None found | Read for facts only; copy nothing |

## What others have published (searched 2026-12-26)

Read only; nothing was copied into this project and none of it was tried on our console.

- **Nobody found who replaces `input_icons.gfx` on a PS5.** The mods that show keys in the game's prompts (Controller Icons, truekeys, XCL #1604) are for the Xbox build on a PC.
- **[gta6-phone-menu](https://github.com/gabeparra/gta6-phone-menu)** (MIT, combined program GPL-3.0; read at `66f2e92`) draws its own text and shapes in the game's live Scaleform menus and HUD on PPSA38500 01.002.001. `src/gta6_offsets.h` has the addresses for the list of loaded movies and for finding, reading, creating and calling objects in them. Its author reports hardware passes for 0.15 and 0.16; the pages we read do not name the firmware. An earlier version crashed during loading screens because it touched too many movies. It places code in the running game.
- **[truekeys](https://github.com/FiveNine/truekeys)** (GPL-3.0, Xbox build; read at `d7e3326`) builds a keycap library from its own and CC0 art, without the game's file, and names every icon number. Its table agrees with our guess: 30 to 33 are A, B, X, Y; 34 to 37 LB, LT, RB, RT; 38 menu; 39 view.
- **[hq-cash-control](https://github.com/Amirreza-HQ/hq-cash-control)** (MIT, author tested on 12.40) changes prompt *texts* on 01.002.001. Its tokens such as `~INPUT_FRONTEND_Y~` still give controller pictures.
- **[ML6](https://github.com/ClumsyPandal1/ML6)** (tested on 11.60) says it avoids repacking the game's archives.

This adds a third way: **draw key pictures through the game's own menu system**, on or instead of the button pictures. Unknown: whether the prompt icons can be reached and changed from there, and whether the addresses hold on our console. The first check only reads: the list of loaded movies at the published address.

### The menu check

`kbm_menus.elf` (built by `tools/build_icon_finder.sh`) with `tools/list_menus.py HOST:PORT kbm_menus.elf LOG` does that first check. It has no way to write to the game. It

- compares one stored function pointer with the published one, and checks that the five functions for drawing lie in code;
- follows the list of loaded movies for a minute and reports which appear and disappear while the player opens the pause menu, the phone and the weapon wheel.

It does not look for the prompt icons inside a movie: the published notes do not say how those are kept.

**Run on the console, 2026-12-26** (kit `menu-check-1`, from `e797610`): complete, 272 looks in a minute, no pointer broken.

- The stored function pointer is the published one and all five functions lie in code. The addresses fit.
- 12 to 14 menus were loaded at a time, made from 5 different files (sizes 314637, 824569, 12107, 1379793 and 17146). gta6-phone-menu says 824569 is the HUD and 1379793 the phone. The phone's appeared at 47 s and went at 49 s. Which file draws the button prompts is not known.
- The game loads each menu from a path such as `memory:$80600180000,314637,0:str:00049(1063844)`: an address and a length. truekeys hands the Xbox build its icon library through paths of the same form. So that mechanism exists here too, but where the game looks up the icon library on the PS5 is not known.

### The one-key test (approved by the owner and built on 2026-12-26)

One key, one button: Triangle shows "F".

1. A small function of ours runs when the game prepares a menu, through the stored pointer checked above. This puts code into the running game. It is a program of its own, apart from the aiming.
2. Only during play, never on loading screens, it goes through the HUD and the 314637 menus and looks for an icon of the kind `Main_Button_33`.
3. If it finds one, it draws a key with "F" inside that icon, so that it should move and fade with it. If it finds none, it changes nothing and reports what kinds of objects it saw, without which the next step would be a guess.
4. It ends by itself after two minutes, hides what it drew and puts the stored pointer back.

Built as `kbm_onekey.elf` from `2790b60` (`tools/build_one_key.sh`, `tools/one_key.py`, since replaced by the version below). **It changes the memory of the running game.** How it differs from gta6-phone-menu, for safety:

- The part in the game (`src/gfx/menu_agent.cpp`, 440 bytes) decides nothing. It calls the game's own function first, then carries out a list of at most 48 menu calls, only for the menu it was given and only while the game's state says free play.
- Everything else was in `src/gfx/one_key.cpp`, outside the game. It can write to four places only: the stored pointer, the unused end of the code, the unused end of the data, and 1 MB which the game itself reserves on request. Room that is not empty is left alone, and everything put in place is read back before the pointer changes.
- A value the menu system holds is never moved or used twice, which is how an early version of the phone mod crashed. So the 1 MB stays reserved until the game ends.
- When the PC goes away, it ends in the same way. If the program itself is killed, the function stays in the game and does nothing; restart the game then.

Tested with a pretend game which really runs the function, also with the bytes built for the PS5. 

**First run on the console, 2026-12-26** (kit `one-key-1`, from `84f943e`): the icons can be reached, and **the game ended**, so nothing was drawn.

- The function was put in place, the memory given, and 10 menus were searched in 3.5 s without a problem. `toString`, `getChildAt` and `numChildren` answer as assumed.
- Icons 32 and 36 (Square, R1) were found in one of the 314637 menus and 33 (Triangle) in another, 7 and 8 levels deep, with `InputIconV2` and `InputIconHint` objects in the same menus. So 314637 is the file with the prompts; none was in the HUD file.
- The next list of calls began with `getBounds` on the Triangle. The game did not finish it and was gone 2.7 s later. That call is the likely cause, but which of the five calls it was is not recorded.

The second version does not ask for the bounds. The icons are 64 by 64 from their corner in the Xbox build, by truekeys and Controller Icons. It draws with the calls gta6-phone-menu also makes on a PS5, in three steps that are each told before they are done. New to us in it: adding a child to an icon instead of to the root of a menu.

**Second run, 2026-12-26** (kit `one-key-2`, from `bb14d31`): two minutes without a crash, everything put back, **nothing drawn**. Triangle was found 13 times, and each time the program gave up after the first step, creating a Shape. The log does not say what came back. The likely reason is ours: the program trusted the answer of a function that by the Scaleform interface returns nothing. One menu listed 20 buttons with their numbers, probably the controls page, so the state that means free play stays set in some menus too.

The third version goes by what was made and not by the answer, tells the answers and types, tries a Sprite and a MovieClip if a Shape does not work, and counts the children of the icon before and after. It searches only menus from the 314637 file.

**Third run, 2026-12-26** (kit `one-key-3`, from `2790b60`): **it works. The owner saw the F in the game**, about a second late.

- Triangle was found and drawn on 15 times out of 15, in two menus, as prompts came and went. All 15 were hidden at the end, everything was put back, no crash.
- The answer of the create function was indeed chance (4294967107 once per call), so the diagnosis of the second run was right.
- The delay comes from the searching, not the drawing. Drawing took 43 to 104 ms. A round of searching took 2.1 s (median of 56): 1 s of it is a pause this test makes on purpose, most of the rest is waiting for menus that are not being shown.
- The game makes a new icon each time a prompt appears, in the same menu. So the program can watch the few places where icons appear, instead of searching everything again.
- 7136 of about 21000 places for values were used in two minutes. At that rate they last under six minutes, so real play needs a way that does not use one up for each look.

The owner also reported that Triangle and the F can be seen through the player character when the character stands between the camera and the prompt. Prompts are probably drawn on top of the scene by the game itself. Not checked yet: whether Triangle does the same with no mod running.

### All buttons, with the player's keys (2026-12-27)

`kbm_prompt_keys.elf` (`tools/build_prompt_keys.sh`), used with `tools/prompt_keys.py HOST:PORT kbm_prompt_keys.elf LOG`. **It changes the memory of the running game**, in the same four kinds of places as before, with 4 MB instead of 1 MB reserved by the game (less if that does not work). It ends after 20 minutes or with Ctrl+C on the PC.

- **Watching is done in the game** (`src/gfx/menu_agent.cpp`, 2654 bytes), on every second preparation of a 314637 menu during play. It keeps a list of the objects in the menu and asks each only `visible`, `contains` and `numChildren`, whose answers use up no place. New places are used only when something new appears. `contains` has not been called on the console before.
- **Drawing is still decided outside** (`src/gfx/prompt_keys.cpp`). A new icon gets its key in one list of calls. The game's own picture is hidden, as wide keys do not cover it, and shown again at the end. In the pretend game a new prompt has its key in under 100 ms.
- **Keys**: `button_keys()` for on foot, with the keys changed on the web page, which the PC script writes into the program before sending it. The pictures are the outlines of KeyGlyph (`tools/make_key_shapes.py`, `src/gfx/key_shapes.inc`).
- Known limits: keys are for on foot only, so wrong in a car, and in the weapon wheel Triangle shows E where F is right. Left and right Shift, Ctrl and Alt look the same. Eleven keys have no picture; their buttons keep the game's picture. A key changed on the web page counts from the next start.

**First run on the console, 2026-12-27** (kit `key-prompts-1`, from `8ec7b61`), twice, the same both times: **nothing was watched or drawn**, and the game was put back. The function was put in place and answered, but the check of the 4 MB failed after 47 and 62 ms. The one-key test passed the same check with 1 MB. Whether the memory was not given, could not be read or was not empty is not in the log. The next version checks it page by page, tells the reason, and tries 1.75 MB and 1 MB when 4 MB does not work.

**Second run, 2026-12-27** (kit `key-prompts-2`, from `27e388b`), twice, the same both times: the game's `mmap` gave nothing, neither 4 MB nor 1.75 MB nor 1 MB. Nothing was drawn and the game was put back. So the size was not the cause, and falling back to 1 MB could not help. The same request for 1 MB was granted in all three one-key runs an hour earlier. Why it is refused now is not known, as the error was not recorded; a used-up budget of the game is the most likely reason. The third version records the error and what is left of two budgets, and also tries direct memory, `malloc` of the system library, and 512 and 256 KB. The memory type 11 it asks for first is unconfirmed; type 0 is from the OpenOrbis PS4 headers.

**Third run, 2026-12-27** (kit `key-prompts-2` again, after the game was restarted): **it works.** The owner: "it loads them at almost an instant". 1.75 MB were given. 116 icons were found in two minutes and 106 drawn, none failed, 16 different buttons; the other 10 are pictures without a single key (10, 17, 26). From finding a button to showing the key: half of them within 64 ms, nine of ten within 465 ms, at most 632 ms. The function took about 20,000 ticks a pass on average, once 944,650. So the refusals before were most likely the memory of earlier runs, which the game keeps until it is closed: **restart the game before each run**. The log stops after 123 seconds without the lines about putting the game back, so that part is not confirmed for this run. The owner sometimes saw the game's own picture behind the key.

Lana checked the pictures at 64, 48 and 32 px (0 and O are hard to tell apart), Vito the tables and the PC script, Claude the part in the game, Mako the tests.

### Together with the mod (2026-12-27)

`diag_view.py --prompts kbm_prompt_keys.elf` starts the prompts as a second program as soon as the mod works in the game. The mod itself is unchanged.

- **The old picture stays hidden.** Why it showed is not proven. Two causes are covered: when the game turns a hidden picture on again, the function in the game hides it in the same pass (`hidden_again` in the log counts this), and when the game puts another picture in its place, that one is hidden too (`changed` in the log).
- **Keys follow the situation.** The mod already reports on foot, vehicle, menu or map, and the weapon wheel or radio. The PC script passes that on, with keys changed on the web page. While the situation is not certain, and in minigames, the game shows its own pictures.
- **Places are used again**, so memory should last. This rests on the game letting go of a value when something else is written over it. That is tried once at the start, on one value, and the links around it are read before and after (`letting_go` in the log). Without that proof no place is used twice.
- In the pretend game: a picture turned on again is never seen for more than two frames, a replaced one for less than 0.3 s, and 20 minutes with 2990 new prompts need 108 nodes and 41 places. Without using places again, 1.75 MB is enough for 2000 prompts, the most that was tried, and 1 MB for 1130.
- The function in the game is now 3920 bytes. The same tests pass with a normal build and with the exact bytes for the PS5, in Debug and with the address and undefined behaviour checks.

**First run on the console, 2026-12-27** (kit `play-native-9`): both programs ran together, for more than six minutes when the log was read; the session was still going on. 41 times a key was put on a prompt, none failed; new ones took 11 to 68 ms. The keys changed between on foot, car and menu. Letting go of a value works on this console (`letting_go` ok), and places were used again: 505 nodes in the middle and at the end. No picture came back behind a key (`hidden_again` and `changed` both 0). How it ended is not recorded here, so putting the game back is still not confirmed.

**Both `play-native-9` runs to their end, 2026-12-27** (from the logs): the first lasted about eight and a half minutes, the second the full ten. The prompts program reports 140 and 473 keys drawn, hid the ones still shown at the end, and in both runs says the game was put back (`"back":true`). No picture had to be hidden a second time. The second run stopped at the ten-minute limit.

**PlayStation pictures while the right mouse button is held** (the owner, 2026-12-27: talking to a civilian and holding it). Cause: `tools/prompt_keys.py` passed on only the weapon wheel and the radio. Aiming, talking from a vehicle and the minigames counted as unknown, so the game kept its own pictures. In the log of the second run the game got pictures back 14 times: 11 while L2 was held on foot, 3 as a menu opened. The two logs have different clocks; the offset was fitted, and one offset explains all 14. Fixed in the PC script. The program for the console already knew the keys of those states and is unchanged. While aiming R1 shows G (quick throw) in place of Q. Two such states at once still leave the pictures of the game.

**Seen on the console, 2026-12-27** (kit `play-native-11`, five minutes, from the log): L2 was held six times on foot, and each time RMB, R and Space were put on the prompts; none was given back to the game while it was held. The game was put back at the end. Pictures still given back: for a moment as a menu opens, and in menus L3, R3, the touchpad and Options, for which our menus have no key. Pictures that stand for several buttons (10, 17, 26) stay the game's. Talking from a vehicle and G for quick throw were not seen in this run.

The owner saw Square stay on Photo Studio in the pause menu. Cause: in menus our key table had nothing for Square, Triangle, L2 and R2, so there was also no key that pressed them. Now R, Y or Tab, Page Up and Page Down. The log now names each picture that is kept.

### Drawn in the game, in the same pass (2026-12-27)

Play sessions with `play-native-14` showed the controller's picture for a moment before the key: 465 icons in 35 minutes, half of them within 31 ms, nine of ten within 64 ms, at most 348 ms after the function in the game had found them. The function found the icon, but the program outside drew it.

- **The function in the game now draws the key itself, in the pass that finds the icon** (`put_on()` in `src/gfx/menu_agent.cpp`). The program outside prepares: a table of what each button shows, and 30 places that are ready for new icons (20 came within one second in that session).
- **Changed keys** (RMB held near a person): the table is exchanged as a whole, and all icons change in the next pass. The mod now tells of a change on every pass (8 ms) and not every 50 ms.
- **The function in the game looks after these icons alone** (7424 bytes): it follows pictures the game exchanges, remembers which ones it hid itself, tries a failed drawing again, and takes a key off when the program outside asks. If a drawing cannot be made, the game's picture simply stays.
- **Fallback**: with less than 1 MB the program outside draws as before. The console gave 1 MB or 1.75 MB in every session that worked.
- In the pretend game: 340,000 looks at icons in a minute, with bursts of 20 new ones and all keys changing every two seconds, and another minute with 65 new icons a second. The controller's picture was never seen in front of a key, nor both, nor none. Vito's review and Mako's tests had found cases of that in the first version (icons that come back while they are put away, exchanged pictures, failed drawings).

**First run on the console, 2026-12-27** (kit `play-native-15`, from `034b411`, log 19): all 100 new and changed keys were drawn in the game, none failed, and the game ran for at least three and a half minutes. **The owner still sees the controller's picture for a moment**, "like 10 ms". So the picture is shown before the function looks at it. Two causes are possible, neither proven: the function looked only at every second call (the game makes about 370 a second for each menu), or the game makes the prompt after its last call before the picture.

`play-native-16` looks at every call and records which places in the game call the function and which of them finds new icons (`callers` in the log: place, calls, icons found, ticks waited).

**`kbm_code.elf`** (`tools/build_icon_finder.sh`, `tools/copy_code.py HOST:PORT kbm_code.elf NEW_FILE`) copies the code of the running game to its owner's PC, 168 MB, to find there when a menu is shown. It reads only. The copy is private: it stays outside the project and is never uploaded.

## Where the game makes an icon (researched 2026-12-27)

Asked by the owner after our icons still came a frame late, which shows as a short flash, and as Square all the time where the game makes the icon anew about 30 times a second (log 19). Read from the owner's own copy of the code of 01.002.001; nothing of it is in this project. Not tried on the console.

- **One place makes the names.** `platform_ps5.input_icons.Main_Button_%d` is used once in the code, at 0x3488BE5. The function around it goes through a list of icon numbers and makes an object for each with the call at 0x3488C5A (to 0x2413EF0).
- **Two kinds go through that call:** the icon itself by its number, or a holder (`rockstar.input_icons.InputIconV2`, `...Hint`, `...Target`), whose icon may come only after it. That has to be looked at.
- **[truekeys](https://github.com/FiveNine/truekeys)** (`d7e3326`, GPL-3.0, PC) works at the matching place of its build: it changes the number for the time of the call, and answers the game's request for `input_icons.gfx` with a file of its own that has the keys as additional numbers. So the button's picture is never made.
- **Not found yet:** where the PS5 build looks up `input_icons.gfx`, and whether icons exist that are part of a menu's own file and never pass this place. For those the present way has to stay.

| Way | Late? | Keys by situation | Open |
|---|---|---|---|
| Now: look for icons in finished menus | a frame | yes | works on the console |
| Look also when the game closes a menu | perhaps | yes | whether the picture was handed over before |
| **Draw the key when the icon is made** | should not be | yes | the holders; a change to one call in the code |
| **Own icon file and other numbers** (truekeys) | should not be | when it is made; later changes still need our switching | the lookup of the file |
| Changed files on the disk | no | no: one picture for each button everywhere, new keys need a new installation | nobody found who does it on a PS5 |

Proposed: first draw the key when the icon is made, with the drawing that works already, and keep the present way for the rest. Then the own icon file, from the same place.

## Before the picture is handed over (2026-12-27, works on the console)

Reading further showed that the call at 0x3488C5A only puts an order into a list. The icon is made when the game carries the orders out. The update of a menu (0x1C8ABC0) goes in this order:

1. The menu is opened for work. This is where we looked until now, so always before new icons.
2. The orders are carried out (0x1C8EA40), then the menu is moved on (0x4FE6F0, called at 0x1C8D449).
3. Its picture is handed over (0x1192F00, called at 0x1C8D474), about 40 bytes later.

`kbm_menu_advance` in `src/gfx/menu_agent.cpp` now takes the place of the call at 0x1C8D449: it calls the game's function, then looks with the same code as before, and step 3 follows. It does not matter who made an icon, an order or a script of the menu. A drawing reaches the picture with `endFill` (0x118D910), so nothing has to wait for the next step.

- **What changes in the game:** the distance in one call. It lies within 8 aligned bytes and is written in one step, read back, and put back at the end.
- **If the place is not as expected** (both calls are checked), it stays as it is and all works as before. `"before_the_picture"` in the line `installed` says `on`, `other_code`, `too_far` or `write_failed`.
- **What the log shows:** the `callers` in the lines `time`. The row 29938766 (0x1C8D44E) is the new place; icons found by the other rows were still late. `too_busy` counts how often another thread was in the way for 2 ms.
- **Simulated:** with a new icon in each picture, as while someone is carried, all of about 840 pictures had the key.
- **Still late:** the first pictures of a menu that was only just loaded, until the program outside has seen it (it looks every 30 ms).

**Run on the console, 2026-12-27** (kit `play-native-19`, from `553b068`, log 24): `before_the_picture` is `on`. The new place found all 86 icon events, the old ones none; `too_busy`, `refused` and `hidden_again` stayed at 0, no crash in 4 minutes. The owner: icons load at once. What was left were these three.

## Every icon, and no flicker when a menu opens (built 2026-12-27)

| Seen | Reason | Now |
|---|---|---|
| The prompts flicker when Esc opens the menu | At +130 ms the menu's prompts were there with the keys of play, from about +330 ms the game's own pictures while the situation settled, then the keys of the menu | The mod says beforehand what opens (`soon`): after Options or the map button, and while it settles. New icons get those keys, icons on the screen keep theirs until it is certain. When nothing is certain, the last keys stay for a second. What keys **do** is unchanged |
| The same on the page of the map | The mod learns after 250 ms that it is the map | A second table goes along. The code in the game knows the map by its prompts and takes that table before the picture is handed over |
| L1 and R1 at the top of the map | Only menus from the file 314637 were searched. The HUD, which has the map, is another. **Likely, not proven.** On PC, [Kerosene](https://kerosene.gg/research/handbook/own-pages/) changed these two through the shared icon library, so they should have a name like the others | All menus are searched. Those of other files get at most a quarter of the places |
| Sticks and D-pad pairs | There was no picture for more than one key, and in menus the sticks had no key | Keys together (W A S D, A D, arrows) or a mouse with arrows. In menus the mouse moves the right stick, C and V press L3 and R3 |

- **Less work in the game:** a menu that is looked at right before its picture is no longer also looked at each time it is opened for work, which was 92 % of all looks. In menus of other files, a look of over 0.3 ms with nothing to draw is followed by a rest ten times as long.
- **If an icon is still missed:** the lines `kind` list each kind of object with the three it is in, for each file. The icon is in that list under another name, or its menu is not.
- **Without a key, the game's picture stays:** the right stick on the map and on the phone, L2 and R2 on the map (the wheel), Options and the touchpad in menus.

**Run on the console, 2026-12-27** (kit `play-native-20`, from `c71c74d`, logs 25 and 26): **no icons, `no_room`.** Our own fault: the code of 8618 bytes did not fit between the begin of the free room and the mod's camera code at 0x8F6B400, where at most 8416 do. The pretend game did not have that camera code. Since then the code is built smaller (8253 bytes), `tools/build_prompt_keys.sh` refuses more than fits, and the pretend game has those bytes. So `no_room` has two possible reasons: another mod such as FGNG, or this one. The addresses in the line `refused` tell which: `[150385664,150386403]` alone is our camera code.

**Kit `play-native-21`** (`3dd5943`, log 30, 2026-12-27): works. The owner: everything is right except a flicker with Esc. The sticks, L1 and R1 at the top of the map included. The log: opening the menu is clean, no icon changed its key. At two closings, icons of the menu that were still on the screen changed from Esc to LCtrl and from E to Q as soon as play was certain. Now they keep their keys for 2 s after a menu, or until a button such as aiming changes what the keys mean. New prompts have the keys of play from the start. **Confirmed by the owner on the console, 2026-12-27** (kit `play-native-22`, `287e975`): the flicker is gone.

**Log 32** (kit `play-native-22`, 2026-12-27), three findings by the owner:

- *In a shop, after Esc and back, the prompts of the pause menu stay.* They are the shop's own, made anew about 500 ms after Circle, while the situation is still "menu", and then kept for 2 s by the rule above. Now the keys of what was on before the menu are ready from 250 ms after Circle, for at most a second or until another button is pressed. Going back one page inside the pause menu makes its prompts after about 95 ms, so those keep the keys of the menu. The rule above now lasts 1 s.
- *No helmet in a car.* The page of items in the weapon wheel has a prompt for Cross, and we had no key for it there. It is Space, as on foot.
- *The wheel does not scroll on the phone.* The phone shows a prompt for the right stick, up and down, but in play the mouse turns the camera and not that stick. The program for the prompts sees the phone's menu (file 1379793) and tells the mod (`"op":"phone"`); while it is open the wheel pushes the right stick, as softly as the zoom of the map, and the prompt shows a wheel.

Fixed in kit `play-native-23`. **Log 33** (2026-12-27): the wheel moved the stick on the phone and its prompt showed the wheel; in a car the item page showed Space, and Space sent Cross with L1 held. No shop was visited in that log, so the first point is still to be confirmed, and so is whether the helmet went on.

**Log 48** (2026-12-28, kit `play-native-30`): two more places.

- *The wheel does not go through the apps of the phone.* It moved the right stick, which only scrolls pages; the list of apps takes the directional pad. The program for the prompts now also says whether the prompt for the stick is on the screen (icons 21, 22 and 27). Without it each notch is one press of the directional pad, at most three waiting, and dropped when the phone closes.
- *Scope and binoculars say left and right, but up and down zoom.* The game itself shows icon 10, the directional pad sideways, there. In 195 times of aiming in all logs it came up in three, so on foot while aiming we take it for a scope: it shows the keys that zoom, and the wheel zooms.

Built after `play-native-30`, not yet run on the console.

## Focus tip and the repair shop, kit `play-native-34`

Both reported by the owner on 2026-12-28; log 49. Simulated and built, not yet run on the console.

- *The tip for Focus shows L3 and R3 together and had the keys that press each of them alone* (Shift and C, at 2164.5 s). There is now a third set of pictures, for a menu that has L3 and R3 but not Square: both show the key for Focus. Without such a key, nothing changes.
- *In the repair shop the keys were those for driving* (1941 to 2052 s): the camera runs and the player sits in a car, so for the game that is driving. The tabs were Tab and the left mouse button, W and S were the pedals, and E, tried many times, was the horn. The shop is a menu of its own that opens when the car is in, with L1 and R1 or a D-pad pair within nine seconds. In logs 42 to 49 no other menu that opened during a drive had those, except the pause menu. The program for the prompts now says so, and the mod uses the keys of a menu until that menu is gone.
- It cannot begin with a foot on a pedal, nor within 1.5 s after a menu, and it needs a word heard after that. It ends with the menu, at the latest 1.2 s after the last word. F3 still says "car" by hand.
- Only one visit was in the logs. A shop that is already open when the program starts is not recognised.

## Wardrobe, barber and counters on foot, kit `play-native-45`

The owner on 2026-12-29: navigation in the wardrobe is bad, as it was in the car shop, and the same holds for every place like it. Built and simulated, not yet run on the console.

- *The camera goes on there too, so for the game that is walking.* W, A, S and D walked, Tab was L1, Q was R1 and E was Triangle. The rule for the repair shop above asked for a car. In log 63 (366 to 478 s) and log 32 (407 to 428 s) the game opened a menu of its own for these places, with L1 and R1. In all logs from 23 to 63, log 58 aside (another mod's menu was in use), nothing else on foot had such a page, except the map, which is another file.
- Now that counts on foot as well, and gives the keys of a menu until the page is gone. **On foot it needs both L1 and R1.** It does not begin while aiming or shooting, nor within 1.5 s after a menu or after getting out of a car.
- A display that also has Square, Triangle, L2 or R2 is not a shop: that is the usual one, which the game may make anew after loading.
- Its pages have the picture for left and right, which was taken for a scope. In a shop there is none now.
- The log of the prompts has a line `shop` when that changes.

**Plain lists on foot, kit `play-native-47`** (46 was the first try: it missed the list if Triangle was still held when it came)**.** Mako went through guides and their screenshots (2026-12-29): most of these places have no L1 and R1. The barber before a category is chosen, food counters, snack machines, tills, the fridge in a shop, bars, a kitchen cupboard, a lift, the bed and the cash machine show a list with Cross on the row and Circle for back. All open with Triangle, the bed with Square. Built and simulated, not yet run on the console.

- A line of the prompts with Cross and Circle, and besides at most Square, Triangle, R2 (zoom at the cash machine) and the D-pad, is told to the mod (`"op":"list"`, log line `list`). It may be gone for 400 ms, as the game makes the row anew.
- It counts only on foot, if it came within 5 s after Triangle or Square was pressed, or within 2 s after such a list or a shop of the same place. Cross and Circle alone also come up elsewhere, for example with a fish on the hook.
- Not within 10 s after a shot, and after Square, which also reloads, not within 10 s after aiming either. The console does not tell the mod whether a gun is in the hand; if it ever does, that counts as well.
- Shoulder buttons, L2, sticks or L3 and R3 in the same line: no list. So pool, golf, basketball and the gym keep their keys.

Changed for all shops after Mako's simulation:

- Paused inside a shop: its keys are there at once afterwards, also with a key held. Before, it took 1.5 s, and in a car a held W kept it away for good.
- Into a car or out of it: the menu keys end at once.
- A clerk is spoken to with the aim held. 200 ms after that is let go the page counts, without waiting until it is said again.
- Not while L1 or the D-pad to the left or right is held: that is a wheel or the strip for the vehicle.

**Not covered:** a page that is already open when the program starts; lists in a car without a D-pad picture, such as a drive-thru (which pictures it has is not known); a game played after Triangle whose line has only Cross and Circle, or these and R2, but wants the left stick would get the D-pad. Likely are the arcade game Tenebrae Lux and the guests at the club tables (Mako). F6, then F2 chooses walking by hand. Also known: walking or steering when such a line comes up by chance within these times, and menu keys for up to 400 ms after a list is gone.

## The alarm, and minigames for both triggers, kit `play-native-35`

Two wishes of the owner after log 51 (2026-12-28). Built, not yet run on the console.

- *Sleeping, with the time of the alarm to choose: left and right are shown, but it is up and down.* The game itself shows icon 10 there, the directional pad sideways, as in the scope. In the log the owner tried Right first and then used Up and Down. The line has exactly the icons 10, 30 and 31, which no other line in the last 14 logs had. For these `KeyTable::of` gives `Pair`, where 10 has the keys for up and down. That happens in the game, so the wrong keys are never drawn.
- *Minigames where L2 and R2 are held and let go slowly.* In the log (1077 to 1132 s) both triggers went from 255 to 0 at once, as a mouse button is only down or up, and the pressure meter (Left Alt) is for driving only. The program for the prompts now tells the mod when one line shows L2, R2 and Circle and none of Square, Triangle, L1 and R1 (`"op":"triggers"`). While it does, on foot, a trigger rises within 150 ms and after the button is let go it falls within 1500 ms; pressed again, it rises from where it is (`PadDriver::slow_triggers`). Only after the keys for both were held together for 250 ms, and if they are let go within 300 ms of each other, so firing alone always ends with its key, also if the line is seen by mistake (Vito). Not while a wheel is open or after a mouse is unplugged. The times are a guess. The log line `pad_sees` says when it is on, and `pad` has the levels.

**Run on the console, 2026-12-29** (kit `play-native-47`, 3 minutes, next to another mod): the only plain list in the log was none. Triangle at 157.8 s, the weapon wheel from 159.8 to 160.9 s, and at 160.4 s `list` for its page, which has Cross, Circle and Square alone. It was still said to be there in the pause menu. The menu keys did not come on, as L1 was held, but right after it they could have. Now a list that appears while the wheel is held open, or within a second after it, does not count until it is gone (`MapWatch::list_opens`). F6, F1 to F3 and F6 again worked in that log.

## The tabs above the Control Scheme page, and the style of a hat (1.0.1, not yet run on the console)

Two reports of the owner after a session of 41 minutes (log of 2026-12-29).

- *Above the controller Q is shown on the right and Tab on the left, though Q goes left and E right.* The page has L1 and R1 twice in the same menu: above the pages, and on the controller, where they are Tab and Q on foot. All icons of a menu take their keys from one table, by number, so the tabs changed from Q and E to Tab and Q as soon as the controller was there (285,474 to 285,561 ms, and the same in all six openings). There is no room left in the game for telling them apart. So the program outside gives those two numbers of their own, 62 and 63, which no button of the game has; in every table they have the keys of that menu. The first L1 and R1 of a menu are the tabs if nothing of the controller came before them (`PromptKeys::know_tabs`). In the log they were first by at least one round of the program, so they have their numbers before the controller comes. Should both come at once, the tabs are wrong for a picture or two. The same makes Q and E show above the pages of our own tab, where the pictures of the game were.
- *In the weapon wheel the style of a hat changes with up and down, but left and right are shown.* The game itself shows icon 10, as in the scope. In the log (1482 to 1483 s) the owner tried Right, then Left, and then Up, after which the game drew the line anew. While the wheel is open, that icon has the keys for up and down (`zoom` in `prompt_link.hpp`). Icon 10 came up in the wheel only this once in the log, so that no item there needs left and right is what the owner says, not something the log shows.

## Together with other mods

**2026-12-28, log 57:** with OpenLeonidaMenu v0.6.0 loaded first there were no icons, `in_use`. Both use the stored address of the function that opens a menu for drawing (`0x0A2CAFF0`). That mod calls whoever was there before it; ours refused as soon as the address was not the game's own.

Since `play-native-40`. **Ran on the console on 2026-12-28 with OpenLeonidaMenu v0.6.0 loaded first:** the icons show in the game, and in that menu too (seen by the owner). Going to sleep and `in_again` are only simulated so far.

- Code of another mod in that place is called by ours, and is put back when ours ends.
- If a mod came after ours, ours stays when it ends and only passes the call on. The next start finds it and uses it again, after it has seen that it is really called. Otherwise it refuses: to go in twice could make a ring that never ends.
- If a mod ends and puts the game's own function back over ours, ours goes in again (`in_again`), at most 2 s later.

**The order still matters.** OpenLeonidaMenu v0.6.0 accepts other mods in that place only if their code lies outside the image of the game (`isExpectedIn` in its `game.cpp`). Ours lies in the unused end of the game's code. So that menu has to be started first.

**Run on the console, 2026-12-30** (KeyGlyph 1.0.2, `054a724`, six minutes, started with `start.py`): `installed` behind another mod, 1.75 MB of memory, 678 pictures changed and none failed, the tab opened, `Up/Down` for icon 10 in the wheel, Q and E for the tabs above the pages. The owner had Leonida Enhanced and OpenLeonidaMenu loaded before it. L1, R1 and R2 had the game's picture for 40 to 110 ms when R3 and D-pad Left were pressed together (a shortcut of both other mods), as D-pad Left alone opens something where these have no key. The log ends without F10 while the game still runs, so taking it all back was not seen. The owner ended it, and decided that the short change of L1, R1 and R2 needs no fix.

**Run on the console, 2026-12-30** (VInput 1.0.3, `1868e17`, 28 minutes, started with `start.py`): `installed` behind another mod, 1 MB of memory, 1486 pictures changed. The other two were L1 and R1 while D-pad Left was down, which have no key there. The tab opened three times, six pages. Contexts from the game: on foot, car, plane (seven minutes) and hotwiring. All 56 times that L1 and R1 had the game's picture fall on D-pad Left. `full` came on after nine minutes: the limit for screens other than the prompts (`WatchedMenu::most`, a quarter of the places), which 1 MB makes smaller; 805 pictures were changed after that. No controller frame failed and no USB report was lost. The log ends in the pause menu without F10.

**Leonida Enhanced Edition 3.3.0, since 1.0.2.** With it, and OpenLeonidaMenu, the owner had no key pictures and no tab on 2026-12-30. No log of that run, but two from 2026-12-29 say `no_room` with the first byte taken at `0x8F6A400`, where Leonida's Weather Fix lies ([its list](https://github.com/lowbit/leonida-enhanced-edition/blob/main/COMPATIBILITY.md)). Our code needed 8413 bytes in one piece in the unused end of the game's code, and Leonida leaves about 3600 in front of our camera code. The tab only started after the pictures.

- The code now goes into code of the game that ran once at its start: `0x08893330..0x08896980`, or `0x0673A970..0x0673D0B0` if someone has the first one. The tab has been in such a place since 2026-12-27. The unused end is the third choice.
- Places from ML6's map. Checked in the owner's own copy: no call, jump or address in the code leads there (one false hit each, in the middle of other instructions), the only pointer in the saved data is that of the list the game works through at its start, there is no call or branch inside, and no address that changes from start to start. The CRC-32 has to be the expected one before anything is written.
- At the end the game's bytes are put back. After a sleep (see above) they are no longer known; then ours stays there and is used again.
- Neither mod uses these places, nor the places of our tab. Leonida changes the same functions of Settings, at other addresses.
- If the pictures are refused, the tab starts without them (`tab_only` in the log).

**Vexx Mod Menu 1.0.1** (`41f57da`, source read on 2026-12-30, nothing run or copied) is built on OpenLeonidaMenu. For 01.002.001 it shares only the slot `0x0A2CAFF0` with us, checks it with the same `isExpectedIn`, and calls whoever was there before. None of its places lie in ours. The owner ran both together on the console and confirmed on 2026-12-30 that they work; no log here names it.

**Still open:** OpenLeonidaMenu refuses to start after us, as our code lies in the game. Memory of our own would solve that.
