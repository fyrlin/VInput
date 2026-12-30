# UI contract, schema 2

The UI reads one value, `kbm::UiState` (`include/kbm/ui.hpp`), once per drawn frame. It never sends state back except through the calls under [What the UI may call](#what-the-ui-may-call).

```cpp
kbm::UiState ui = input.ui_state(now);   // thread-safe, consumes nothing
std::string line = kbm::to_json(ui);     // same data, for prototypes
```

To get real data into a browser prototype, export a recording as JSON lines, one object per frame:

```bash
kbm_probe --fps 60 --ui < fixtures/session.replay > session.jsonl
```

## Fields

| JSON | C++ | Meaning |
|---|---|---|
| `schema` | `ui_schema_version` | `2`. Raised on any breaking change. See [From schema 1](#from-schema-1). |
| `revision` | `revision` | Grows on every event or read. Do not use it to detect visual changes. |
| `config_revision` | `config_revision` | Changes when bindings or settings change. |
| `time_us` | `time` | Core time in microseconds. |
| `device` | `device` | `keyboard_mouse` or `controller`. Selects the glyph set. |
| `context` | `context` | `gameplay`, `vehicle` (car), `motorcycle`, `boat`, `helicopter`, `plane`, `bicycle`, `passenger`, `parachute`, `phone`, `menu`, `map` or `minigame`. Treat an unknown value like `gameplay`. |
| `focused` | `focused` | `false`: input is suspended. |
| `ads` | `ads` | Aim-down-sights sensitivity is active. |
| `layers` | `layers` | Ids of the open layers, back to front, such as `["radio"]`. |
| `pressure` | `pressure` | How far the triggers go. See below. |
| `move`, `steer` | `move`, `steer` | Walking (`x`, `y`, length at most 1) and steering (-1 to 1), partial values included. |
| `cursor` | `cursor` | See below. |
| `radial` | `radial` | Weapon wheel and similar menus. See below. |
| `capture` | `capture` | "Press a key to bind". See [Rebinding](#rebinding). |
| `bindings[]` | `bindings` | Every action of the current context, then of each open layer. |
| `prompts[]` | `prompts` | Interactions on offer, oldest first, at most 8. |

**`cursor`**: `x`, `y` in viewport pixels from the top left; `viewport_width`, `viewport_height`; `visible`. The position is the pointer's hot spot. It stays within `[0, size - 1]` and recentres when a menu or map opens from gameplay. Draw it only when `visible`.

**`radial`** (new in 0.3.0): `open`; `slots`; `x`, `y` for the pushed direction, x right and **y up**, length at most 1; `selected`, the highlighted slot, or -1; `confirmed`, a running total. Slot 0 is at the top and slots run clockwise. The direction stays where the mouse left it. When `confirmed` increases, `confirmed_slot` (new in 0.3.1; -1 before the first choice) is the player's choice. It survives reopening the menu, unlike `selected`. If it is absent, use `selected`.

**`pressure`**: `open` (the mouse sets it now), `split` (left and right apart), `left`, `right` from 0 to 1. Show it while `open`, or while a value is below 1.

**`bindings[]`**: `scope` (the context or layer), `action` (stable id), `label` (English), `keys[]`, `held`, `toggled` (on until pressed again), `usable`. When a layer in front has taken every key of an action, `usable` is false: dim it.

**`keys[]`**: `name` (config name, e.g. `LShift`), `glyph` (file stem, e.g. `shift` -> `shift.svg`), `on` (the trigger) and `with` (another key that must be down first, `name` and `glyph`, or null), in order of preference. An empty list means unbound.

**`prompts[]`**: `action`, `label`, plus:

| Field | Meaning |
|---|---|
| `path` | **What to show**: the steps that perform the action now, in order. Each has the fields of `keys[]` plus `keep`: hold it down during the following steps. Empty: no key can do it, show only the label |
| `key` | Short for a path of one key that needs only a press. Otherwise `null`: look at `path` |
| `visible` | Draw it. `false` while the controller is active or input is suspended. |
| `state` | `idle`, `holding`, `completed` or `disabled` |
| `hold_ms` | `0`: a tap completes it. Otherwise the required hold. |
| `progress` | `0..1`. Drive the hold ring from this; do not animate it separately. |
| `completions` | Running total for this action. An increase means "just completed". |

The core works out the path from the bindings, the open layers and the keys already down, and a test plays every path back to prove it works. In a car, changing the radio category is Q, then RMB kept down, then the wheel. With the radio already open the Q is gone. Do not work out keys from `bindings[]` yourself.

A step with `on: "hold"` acts only after `gestures.hold_ms`. Until then nothing is `held` and no ring runs; the ring is only for the hold the *game* asks for.

## Prompt states

```
           press                 held for hold_ms
  idle ------------> holding ----------------------> completed
   ^                   |  release: progress = 0          |
   +-------------------+---------------- release --------+
  disabled: shown but not usable (dim it); presses are ignored
```

- Trigger completion effects from an increase in `completions`, not from `state`. A tap can start and finish between two frames, so `completed` may never be seen.
- A finished hold stays finished until release, even if its time is changed. A change before that counts from the same press.
- Counters never go back within one session. A smaller number, or a smaller `time_us`, means a new session: take it as the new starting point and show no effect.
- A key held before the prompt appeared does not count. It must be pressed again.
- Every prompt is cleared when the context changes. The game side offers them again.
- Switching to the controller cancels a hold. The core does not track controller holds.

## What the UI may call

| Call | Use |
|---|---|
| `input.config()` | Copy of the settings, to edit |
| `find_conflicts(config)` | Keys driving several actions in one context |
| `validate(config)` | All errors and warnings for a draft |
| `input.set_config(config, now)` | Apply. Refused, with the issues returned, if there is any error |
| `save_config_file(config, path)` | Persist |
| `action_available(action, scope)` | Which actions to list on a remapping page |
| `set_viewport(width, height, now)` | When the drawing surface changes |

Conflicts are warnings: show them, and let the user decide. These are errors: leaving Pause, Select, Back or Leave without a key, more than 4 keys per action, and out-of-range values.

## Rebinding

```cpp
input.start_capture(now);            // capture.waiting becomes true
// each frame: when capture.captured increases, capture.key is the new key
RebindResult r = rebind(input.config(), context, action, slot, key);
if (r.ok()) input.set_config(r.config, now);   // then show r.conflicts as a warning
```

- `slot` is the position in `keys[]`. Use `keys.size()` to add a key, and `std::nullopt` as the key to remove one.
- `captured` is a running total. If `waiting` ends without it changing, the player cancelled: Esc, `cancel_capture()`, the controller or lost focus.
- While waiting, no action is active, and the mouse and wheel move nothing except a visible cursor. The captured key does nothing until it is pressed again.
- Esc always cancels, so it cannot be captured. It can still be bound in the file.
- Mouse buttons and wheel notches are captured too, so ignore clicks on your own buttons while waiting.
- Each vehicle and each layer has its own profile. Offer them as separate pages.
- Give `rebind` a `Binding{key, trigger, with}` for anything but a plain press.
- `reset_bindings(config, scope, action)` brings the default keys back.

## From schema 1

- `prompts[].keys` is gone: use `path`, or `key` where only one key can be shown.
- `bindings[]` has `scope`, and the same `action` can appear twice while a layer is open.
- `aircraft` is now `helicopter` and `plane`.
- Older recordings still say `"schema": 1`. A viewer may keep reading them with its old rules.

## Glyphs

`glyph` is the core's own id. `ui/keyglyph-map.json` translates it to an asset id in the KeyGlyph pack, whose `manifest.json` has the file paths:

```
"mouse4" --map--> "mouse_side_1" --manifest--> idle/svg/mouse_side_1.svg
                                               pressed/svg/mouse_side_1.svg
                                               hold/<size>.svg
```

- Prefix the manifest's `svg` and `png` paths with `idle/` or `pressed/`. Its `hold` paths start at the pack root.
- Use `pressed` while a binding is `held`, or a prompt is `holding` or `completed`.
- For the hold ring, set `stroke-dashoffset` to `100 - 100 * progress`.
- Left and right Shift, Ctrl and Alt share one glyph each.
- Glyphs listed under `unmapped` have no asset. Draw the key's `name` as text; do the same for any id you do not know. No default binding uses one.

The test `glyphs_resolve_for_every_default_binding` checks the map, both states in both formats, and every default binding. It runs once the UI branch is merged, because that has the artwork for the number pad.
