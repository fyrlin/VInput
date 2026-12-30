# Automatic contexts

**Accurate automatic switching is a mandatory goal of the project** (owner, 2026-12-26). Since 2026-12-29 the mod starts that way, and F1 to F5 do nothing until the player presses F6 ([PLAY.md](PLAY.md#keys-of-its-own)).

**State: complete on our side and tested with a simulated game: rules, a reader for 01.002.001, manual override and the way back (F5). Nothing has read a fact from the real game.** Missing is the access to the game's data on the console. It is left out until the owner has decided how it may work.

## Parts

```
GameProcess: access to the game         only simulated so far
   |
gta6::Adapter, for 01.002.001           core, no console code
FactSource: what was read, now   ->     context_of(): facts -> context, or why there is none
                                        AutomaticContext: settling, losing at once
player: F1 to F4                 ->     AssumableSource(UntilCleared): override until ended
                                        GameLink: keys, buttons, prompts
```

`include/kbm/context_rules.hpp`, `include/kbm/gta6/`. The play program accepts a `FactSource`, but on the console only `kbm_native.elf` sets one. Automatic contexts do not depend on native aiming. To watch it: `kbm_pad_simulated auto 20`.

## Rules

1. **Only facts from the game count.** Never what was pressed before: F next to a car does not prove that anyone got in.
2. **Empty means unknown.** A needed fact that is missing gives no context and a neutral controller, even if the rest looks clear.
3. **What lies in front wins:** map, pause menu, death, no control, minigame, parachute, seat, phone.
4. **Losing a context takes effect at once. Gaining one takes 50 ms** without contradiction. Two answers that alternate never settle. The time of the reading counts, so a frozen value cannot settle.
5. **Facts older than 250 ms are no facts.**
6. **After an interruption of the automatic detection** walking and steering go on if the key is still down. Pedals, throttles, shots and everything else need a new press.
7. **A key whose meaning changes needs a new press.** W held while walking does not accelerate after getting in, even if the game itself reports the car: a wrong or early answer would drive off. It costs one press. Only an action that stays the same goes on, for example shooting, or accelerating from car to motorcycle.
8. **The player's choice wins over the game's answer** until the player ends it. After changing the mode by hand every key needs a new press. Choosing the same mode again changes nothing.

## With only part of the facts

The known sources do not cover every rule. `ContextRules::Partial` still gives a context if at least "on foot or in a vehicle" or a minigame is known:

| Known | Result | Assumed |
|---|---|---|
| On foot | `gameplay` | No menu, map, phone or parachute; alive |
| In a vehicle | `vehicle` | Driver, and a car |
| Lockpicking or hotwiring | `minigame` | No menu |
| The gameplay camera stands still | `menu` | That it is not loading or a cutscene |
| Any fact that forbids a context, such as death | none | Nothing |

What is assumed is reported (`context_assumed`), so the page can show it. **So the player still needs F1 for menus. Boats, aircraft and motorcycles get the keys of a car, whether chosen by F3 or automatically.** After F6, F1 to F4 win until F5 or F6. After that every held key needs a new press, as after F1 to F4.

**A wrong fact that lasts cannot be told from a real change.** If the game were said to be in a car for more than 50 ms while the player walks, a new press of W would send R2, which shoots. Keys already held never carry over. That is why step 3 below compares with the player's choices first.

## What each state needs

| State | Facts | Result |
|---|---|---|
| On foot | seat none | `gameplay` |
| Car, motorcycle, bicycle, boat, helicopter, plane | driver's seat and kind of vehicle | the context of that name (`vehicle` is the car) |
| Passenger | passenger's seat | `passenger` |
| Getting in or out, also when interrupted | seat changing | none, until the seat is certain |
| Parachute | parachuting | `parachute` |
| Pause menu, map | paused, map open | `menu`, `map`; also over a cutscene or after death |
| Phone | phone open | `phone` on foot and as a passenger. A driver keeps the driving keys |
| Weapon wheel, radio wheel, weapon in hand | `Facts` | a layer over the context, not a context: [LAYERS-AND-GESTURES.md](LAYERS-AND-GESTURES.md) |
| Minigame | its name | `minigame` |
| Cutscene, loading, change of character | no control | none |
| Death, arrest, until standing again | not alive | none |

**Always needed together:** paused and map open for every answer, also for the map. Below those: alive and in control. For any state of play: minigame, seat, parachuting and phone, all four. So the name of a minigame alone gives no context.

## Known sources

| Fact | Known |
|---|---|
| On foot or in a vehicle | **Reader built.** One flag in the game's data, reported for 01.002.001 by soldsawn and used by mkb-global. Untested by us. It does not tell the kind of vehicle, the seat or the change |
| Kind of vehicle | **Reader built, not yet run** (`src/gta6/more_facts.cpp`). The director of the camera has the vehicle at `0x298` (Control Hub v0.27). In it the byte at `0x30` is 2, and the byte at `0xFA` is the kind, 0 to 14: car, plane, motorcycle, drawn by a horse, other, helicopter, airship, quad, bicycle, three kinds of boats, three more on the ground (our own look at the code). Boats get the keys of a car and helicopters those of a plane, as the game has one page of controls for each pair |
| Parachute, swimming | **Parachute: built, a guess until it ran.** The game listens to INPUT_PARACHUTE_TURN_LR and not to INPUT_JUMP. Swimming: not known. The log lines `pad_facts` name which of 24 controls the game listens to, to find out |
| Slim jim or hotwiring | **Reader built.** RawAim v1.2.4 reads it from the game's table of controls for 01.002.001. Its author confirms both on a console |
| Everything else, also menu, map and phone | **Nothing** that can be read without changing the game. With the facts above alone these rules give no context, on purpose |

## Steps

| | Step | Condition |
|---|---|---|
| 1 | Rules, override with F5, partial facts, reader for 01.002.001, simulated tests | **Done** |
| 2 | Decide how the game's data may be read on 14.40. The SDK has a debug interface for it, which needs raised rights. Reading alone changes nothing: a wrong address gives a wrong or missing fact | The owner's decision |
| 3 | A reader that only logs, next to F1 to F4. The player's choices are the comparison | Review 2 |
| 4 | On foot, car and pause menu automatic. The rest by hand | Step 3 agrees with what the owner saw, through deaths, interrupted entries and loading |
| 5 | Kinds of vehicles, passenger, phone, map | Each fact checked as in 4 |
| 6 | Parachute, minigames, wheels | As above |
| 7 | 01.003.001 | Every address again. The rules stay |

Before step 4 the owner decides whether the partial rules above are good enough for play.

## Open

- With automatic detection, cutscenes will give a neutral controller, so skipping them will need F1. A context for them would need to know which button skips.
- Whether driving goes on with the phone open, as assumed.
- 50 ms is a guess.
