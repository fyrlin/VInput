# TODO

Short lists of what is open, kept up to date by Claude. Plans and background: [ROADMAP.md](ROADMAP.md).

## Claude

- [ ] **Slow release of L2 and R2 in minigames: an option in our tab in the game's Settings.** The 1.5 s feel right to the owner (2026-12-28) and stay the default. Today they are fixed in the code (`PadDriver::trigger_falls`).
- [ ] **Swimming: keys of its own.** Nobody knows yet how the game shows that the player swims. Since `play-native-39` the log has lines `pad_facts` with what the game listens to (38 sent them, but the program on the PC dropped them); a run with swimming in it should tell. Until then the keys are those of on foot (Space surfaces, Q dives, Left Shift swims faster).
- [ ] Parachute and kinds of vehicles in the log: **car and helicopter were recognised** (log of `play-native-40`, 2026-12-28, 30 minutes). Plane too (VInput 1.0.3, 2026-12-30, seven minutes). Motorcycle, bicycle, boat and parachute have not been in a log yet, and no swimming that could be told apart.
- [ ] **Other mods:** memory of our own for the code in the game. Then the order would not matter any more. (The room does not matter since 1.0.2, and the tab stays without the icons.)
- [ ] "Back to default" for all keys at once, and undo, in the tab in the game. The web page has both.
- [ ] **Release**, asked for by the owner on 2026-12-29, after the web page: name and version, README for players, credits and licences, source archive, a look through all files for private data. Publishing itself is up to the owner. **Built by `tools/build_release.sh`, texts in `release/`.**
- [ ] The menu pointer as an experimental option in our tab.

## The owner, to test on the console

- [ ] **New web page and F keys** (`play-native-47`): the mod starts in Automatic by itself. Does Enter still answer the PS5's question about the user? Does F6 unlock F1 to F5, and lock them again? Do sensitivity, a changed key and Undo work on the page?
- [ ] **Wardrobe, barber, food counter or snack machine, and the repair shop** (`play-native-47`): do W A S D, Enter, Esc and Q/E work there, and is walking normal again right after?
- [ ] **Alarm:** go to sleep, choose the alarm. The pictures should show up and down, not left and right (in the kits since `play-native-35`).

- [ ] **Vehicles:** car, helicopter and plane are done. Still open: a motorcycle, a bicycle, a boat, a parachute, a short swim. Does G move the landing gear? (It was not pressed in the air in the log of 2026-12-28.)
- [ ] **With Leonida Enhanced and OpenLeonidaMenu** (1.0.2): key pictures, and our tab beside the two of Leonida.
- [x] **Control Scheme page, the tabs above it** (1.0.1): Q on the left and E on the right. Right in the log of 1.0.2, 2026-12-30.
- [x] **Item wheel** (1.0.1): up and down for the style of a hat. Right in the log of 1.0.2, 2026-12-30.
- [ ] **Control Scheme page** (`play-native-38`): the picture of the key beside each text, in all previews.

## Done

- [x] Together with OpenLeonidaMenu: `play-native-40` ran for 30 minutes on 2026-12-28, 1210 icons handled, none failed, all put back at F10. An earlier run that day also started again after F10.
- [x] Control Scheme page: our keys in all eight previews. `play-native-37` ran on 2026-12-28 (log 55), every preview was opened.
