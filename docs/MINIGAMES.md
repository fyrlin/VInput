# Minigames: what is prepared

Stage F, the part that needs no console. We change **inputs only**. No minigame's gameplay, graphics, scoring or rules are rebuilt.

An adapter reports the context `minigame` and a name. For a known name, `minigame_motions()` in `src/game.cpp` says what mouse and wheel do; everything else about it is a row of buttons in `PadLayout`, which is **mostly empty until someone has seen the PS5 game**. For hotwiring the owner has: the left stick needs both axes, and the right one must be held in place. An unknown name gets the general row, and mouse and wheel then do nothing by themselves.

| Name to report | Mouse | Wheel | Triggers |
|---|---|---|---|
| `lockpicking`, `hotwire` | Right stick, stays where you leave it | - | - |
| `fishing` | - | Turns the right stick, 30 degrees per notch. Down reels in | - |
| `fishing_fight` | - | 90 degrees per notch, once a fish is hooked | - |
| `gym` | Meter | - | One level. At the bottom of each repetition the triggers are let go for 120 ms, because the game counts from a new press |
| `safe_drill` | Meter: up and down left, sideways right | - | Apart, starting at 0% |
| `cable`, `pool` | Right stick by speed, returns to the centre | - | - |

Keys are the shared `minigame` set: WASD and arrows for directions, LMB and RMB for the triggers, Space confirms, R and E are extras, LCtrl or Backspace leaves, X gives up. LAlt opens the pressure meter: tap it and move the mouse, or hold it.

## Assumptions

All of this describes the **PC version as TrueKeys found it**. For the PS5 nobody has checked, apart from the two sticks of hotwiring:

1. which minigame is active can be read, and `fishing` can be told from `fishing_fight`;
2. the buttons, and that these sticks are the right ones, with this sign for up and down;
3. a virtual controller may send partial triggers;
4. hotwiring is reported as a minigame, not as driving. W held on leaving it does not drive off: accelerating always needs a new press;
5. the game's own dead zone is below 0.25 of the stick. `StickSpeed::least` is that guess.

## Left out on purpose

- **Meditation, dancing, cash machines, barbecue, arcade games:** we know too little about their inputs.
- **Separate key sets per minigame:** the shared set covers every minigame above, because the row of buttons can differ. Add them when one needs a key that another uses differently.
- **Pool nudges by 0.01 and stepping through radio stations by timing:** tuned to the PC version by trial. They need the same on the PS5.
