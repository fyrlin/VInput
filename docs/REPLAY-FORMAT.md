# Replay format

Plain text, one command per line. Lines starting with `#` are comments. An optional `@MILLISECONDS` prefix sets the time; without it the previous time is reused. Times cannot go backwards.

| Command | Meaning |
|---|---|
| `down KEY`, `up KEY` | Key or mouse button. `Shift`, `Ctrl` and `Alt` mean the left key. |
| `mouse DX DY` | Raw counts, whole numbers |
| `wheel NOTCHES` | Fractions allowed, + is away from the user |
| `context NAME` | `gameplay` (or `game`), `vehicle`, `motorcycle`, `boat`, `helicopter` (or `aircraft`), `plane`, `bicycle`, `passenger`, `parachute`, `phone`, `menu`, `map`, `minigame` |
| `controller` | A pad button was pressed |
| `stick MAGNITUDE` | Pad stick deflection, 0..1 |
| `blur`, `focus [KEY...]` | Input lost; regained with these keys down |
| `ads on\|off\|auto` | Override or follow the Aim action |
| `fact NAME yes\|no\|unknown` | What the game says: `gun_in_hand`, `radio_open`, `wheel_open`, `split_triggers` |
| `prompt ACTION HOLD_MS [disabled]`, `unprompt ACTION` | Offer or withdraw an interaction |
| `radial SLOTS`, `radial confirm`, `radial cancel` | Open or close a radial menu |
| `capture` | Wait for a key to bind |
| `viewport WIDTH HEIGHT` | Drawing surface size |
| `frame` | Print a frame here. Ignored with `--fps`. |

```bash
kbm_probe < fixtures/smoke.txt                  # at each "frame" line
kbm_probe --fps 30 < fixtures/session.replay    # a 30 fps consumer
kbm_probe --fps 60 --ui < fixtures/session.replay   # UI state as JSON lines
```
