# The mouse as the right stick

The first playable version reaches the game through a virtual controller, so the mouse has to move a stick. The way for direct aiming, `AimSink`, stays in the core and wins whenever an adapter offers it.

The model is [PhialsBasement's gta6-mnk-mod](https://github.com/PhialsBasement/gta6-mnk-mod), measured on game version **01.002.001**. That is our target version. Nobody has checked it on 01.003.001, and **all results below are simulated**.

## What the game does with the stick

| Step | On foot | Aiming |
|---|---|---|
| Deadzone, round | 0.01 with the game's slider at 0, 0.206 at its default 4 | same |
| Near-horizontal and near-vertical directions snap to the axis | within 10° and 20° | assumed the same |
| Response curve | about the cube of the stick | about its power of 2.25 |
| Fastest turn at the highest sensitivity | 210° per second, 134° vertically | 214°, 137° |
| The turn speed grows and falls gradually | 8.4 and 9 per second | not measured |
| Reads the stick | once per frame | once per frame |

## What we do

`LookStick` (`include/kbm/mnk/look_stick.hpp`) turns movement into stick positions so that the camera turns as far as the mouse says:

1. **Average** over one frame of the game. Whenever it looks, it gets one frame's movement: nothing doubled, nothing lost.
2. **Undo** deadzone, curve and snapping, by calculation.
3. **Allow for** the growing turn speed, by adding what the start of a movement lost.
4. **Round by chance** between two of the stick's 256 steps, weighted so that the expected turn is right. Slow aiming needs this.
5. **Finish fast flicks** within 0.1 seconds. Turning back drops the rest at once.

## In the game's settings

The numbers only fit with these: right stick deadzone **0**, all camera sensitivities at **maximum**, all camera **accelerations at maximum** too, aiming mode **free aim**. The response curve is **not settled: compare Standard and Linear**, as below. Speed is then set by our mouse sensitivity.

**Which response curve.** Upstream measured the table the game uses for the value 1 of this option on foot, and calls its part for aiming almost linear. Guides list the options as Standard, Linear, Precision, Aggressive, so value 1 may be Linear and Standard the default table. That rests on the order of a menu and proves nothing: upstream leaves the name open. **Compare** with the baseline profile, the same mouse DPI, frame rate and landmark, and the same moderate sweep: once with Standard, once with Linear. Judge looking and aiming separately, and keep the better one. Only then try 20 % more sensitivity.

**What Standard would do then.** The default table on foot has its bend at 0.95 instead of 0.9. By calculation the camera turns **10 % slower than the mouse asks**, up to about 180° per second. The fastest turn is the same. This fits the owner's "slightly too slow". While aiming the two tables differ more, and upstream does not give enough to calculate it.

**Acceleration.** Two sliders set how fast a turn builds up and dies down: 8.4 and 9.0 per second at maximum. By upstream's formula the first is 4.6 at half. Our model assumes the maximum. With less, short movements fall short.

**Sensitivity is not the fastest turn.** Our sensitivity sets how far the camera turns for a movement. How fast it can turn at most, about 210° per second, is the game's limit for a stick. A higher sensitivity reaches that limit earlier and does not raise it.

## Our five settings

| Setting | Works on |
|---|---|
| `mouse.sensitivity` | Everything that turns the camera |
| `mouse.ads_sensitivity` | A factor on top while aiming |
| `mouse.vehicle_sensitivity` | A factor on top in vehicles |
| `mouse.vertical_scale` | A factor on top for up and down |
| `stick_aim.smoothing_ms` | No speed, only smoothness and delay |

So 20 % more general sensitivity is also 20 % more while aiming. To keep aiming as it was, set its factor to 0.83.

## Settings

| Setting `stick_aim.` | Default | Meaning |
|---|---|---|
| `turn_speed`, `vertical_speed` | 210, 134 | Fastest turn in degrees per second |
| `aim_turn_speed`, `aim_vertical_speed` | 214, 137 | The same while aiming |
| `deadzone` | 0.01 | The game's deadzone |
| `game_curve` | true | Measured curves. Off: `curve` 3 and `aim_curve` 2.25 as powers |
| `undo_snapping` | true | |
| `speed_ramp` | 8.4 | Per second; 0 ignores it |
| `smoothing_ms` | 33.4 | One frame of the game: 33.4, 25 or 16.7 at 30, 40 or 60 frames per second. Below the time between two controller frames (8 ms) it has no further effect |
| `carry_ms` | 100 | How long a flick may still finish |

Older profiles get these defaults. The settings page has a calibration: count full turns in a measured time.

## Simulated results

Against a model of the unpatched game, a frame from the virtual controller every 8 ms, smoothing equal to one frame, 20 different moments at which the game looks:

| | Mean error | Worst |
|---|---|---|
| 3 to 150° per second, diagonal, 30, 40 and 60 frames | under 0.9 % | about 2 % |
| A flick of 90° in 0.15 seconds | turns only 43 to 44° | |

**Fast turns are the real limit.** The game cannot turn faster than about 210° per second with a stick, so a quick half turn takes almost a second, whatever the mouse does. Only direct aiming or a changed game removes that.

**Delay.** Averaging adds half a frame on average. The game first reads a stick that has moved about 21, 16 and 12 ms after the movement (median, 30, 40 and 60 frames per second; vito's measurement with a controller frame every 8 ms, model only). Sending every 4 ms would save 2 ms. The time in the console, the game and the screen comes on top and is unknown.

## Open

- The unpatched game at deadzone 0 is **calculated**. The precise measurement ran with a patched game and the deadzone at 4; a rougher one without patches fits, with deviations up to about a tenth
- Whether the numbers hold on 01.003.001, in vehicles, with scopes and in first person. Upstream did not measure the vehicle camera
- Which option the measured curve belongs to: see the comparison above
- When the stick rests after a flick: `carry_ms` limits what is still owed, it does not promise a stop after that time. In the model one jump of 90° moved the stick for 136 ms
- Aim assist: how it reacts to a stick that moves like a mouse
- Whether the game sees every position we send
