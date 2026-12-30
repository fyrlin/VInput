# Why a stick can keep turning after a mouse stops

**A fast flick can lose angle and still keep turning.** At 30 Hz a simulated 90° flick produced about 44° of rotation with the 7.1.2 defaults. About 20° of that arrived after the last mouse packet. Changing the response curve alone cannot remove the stick’s speed limit or the wait for the next game frame.

These are host simulations of the [01.002.001 stick model](MOUSE-TO-STICK.md). The owner reported little difference between Standard and Linear, with a possible slight preference for Linear. The measurements below describe the model. The actual game’s curve selection, input timing and display delay remain unmeasured.

## A quick turn

The default horizontal limit is about 210°/s, or 7° per frame at 30 Hz. A 180° turn at full speed takes at least 857 ms. At 0.022° per count, about 9,545 counts/s already asks for full speed. Increasing General by 20% reaches the limit at about 7,955 counts/s. The other modeled limits are 134°/s vertically and 214°/s horizontal, 137°/s vertical in ADS.

The test sent 4,091 horizontal counts in 152 ms. That asks for 90.002° at about 592°/s. The table keeps smoothing at 33.4 ms and varies only stick carry. The last column gives the range over 120 game frame offsets.

| Carry | Mean turn | Mean shortfall | Mean turn sampled after stop | Last nonzero read after stop |
|---:|---:|---:|---:|---:|
| 0 ms | 30.91° | 59.09° | 6.86° | 6.9–39.9 ms |
| 50 ms | 37.83° | 52.18° | 13.77° | 54.7–87.7 ms |
| **100 ms** | **44.37°** | **45.63°** | **20.32°** | **86.9–119.9 ms** |
| 200 ms | 57.52° | 32.49° | 33.46° | 150.8–183.8 ms |

At 100 ms carry the 30 Hz totals ranged from 39.41° to 46.00°. At 60 Hz with the same settings, the mean was 43.21°, with 20.68° after stop. In this example the pad itself returned to neutral 120 ms after stop at default carry and 40 ms after stop at zero carry.

[LookStick::update](../src/mnk/look_stick.cpp) keeps part of the movement it could not deliver, scales the excess down when it exceeds the carry budget and feeds the remainder back into the averaging window. Carry limits that backlog. Averaging, ramp compensation and sampling still cause motion after release. Reversing direction during an over-limit turn clears the backlog. A gap longer than 100 ms resets the stick history.

**What to try.** Lower carry to reduce the tail if stopping matters more than distance. For a larger angle, sweep more slowly. Match the speed settings to full-stick measurements in the game. Raising those numbers in the editor cannot make the game turn faster.

## Timing and slow motion

- **Averaging.** The window is the larger of the configured time and the controller interval capped at 20 ms. The ideal center of a 33.4 ms rectangular average trails by 16.7 ms. For 16.7 ms it trails by 8.35 ms. The first report can respond immediately. These figures describe the distribution of movement over time.
- **Two clocks.** Input can wait 0–8 ms for the pad and a new report can wait 0–33.33 ms at 30 Hz or 0–16.67 ms at 60 Hz for a game read. With independent uniform offsets the mean combined wait to the first possible read is 20.67 or 12.33 ms. The averaging delay overlaps this process. Display, transport and rendering are outside this calculation.
- **Speed ramp.** The forward model increases the on-foot response by at most 8.4 per second to 0.75. That is about 89 ms continuously, or three 30 Hz updates from rest at full deflection. The stick setting compensates for this ramp. A zero value disables the compensation. Use the game’s maximum acceleration for this model.
- **Dead zone and rounding.** The model uses a radial dead zone of 0.01 at slider 0 and about 0.206 at slider 4. Each axis has 256 codes. At (128, 128) the decoded magnitude is 0.00557, inside the smaller dead zone. At (129, 128) it is 0.01245. At steady horizontal codes 149 and 150 the model gives 1.010 and 1.167°/s, a difference of 0.00524° per 30 Hz read. Weighted rounding between adjacent codes improves the long-run mean. It cannot provide a fractional code on a single read. Match the dead zone to the game, starting with slider 0.

A single count at 8 ms asks for 0.022°. Some offsets miss it entirely with a short window.

| Game rate | Window | Mean turn | Range | Zero turns out of 120 |
|---:|---:|---:|---:|---:|
| 30 Hz | 33.4 ms | 0.02163° | 0.00320–0.02463° | 0 |
| 30 Hz | 16.7 ms | 0.02264° | 0–0.04466° | 33 |
| 30 Hz | 8 ms | 0.02806° | 0–0.09146° | 62 |
| 60 Hz | 16.7 ms | 0.02245° | 0.00218–0.02451° | 0 |

**What to try.** Start with the [frame preset](UI.md#mouse-as-camera-stick) that matches the actual game read rate. The presets use 33.4, 25 and 16.7 ms at 30, 40 and 60 Hz. A shorter window can feel quicker while making individual small movements less consistent.

## Aiming down sights and response curves

[Input](../src/input.cpp) multiplies degrees per count by General, the current game scale, Vehicle when applicable and ADS when aiming. Vertical adds its own scale. Inversion changes the sign. At the default ADS multiplier of 1 there is no automatic halving.

| Motion over one second at 30 Hz | Requested | Mean ordinary look | Mean ADS |
|---|---:|---:|---:|
| 125 counts, one per pad report | 2.75° | 2.756° | 2.749° |
| 4,000 counts | 88° | 88.366° | 87.923° |
| 4,000 counts, ADS multiplier 0.5 | 44° in ADS | unchanged | 43.968° |

The on-foot model uses the measured table with a bend at 0.90. If the game instead uses the 0.95 table, equal steady stick magnitudes below 0.90 give a response ratio of `(0.90 / 0.95)² = 0.8975`. A 100°/s request would produce about 89.75°/s under that assumption. At full stick both tables give the same maximum. This could explain a small difference on moderate sweeps and almost none on fast turns. The mapping of those tables to Standard and Linear is unknown. This calculation gives no ADS comparison between the menu choices.

**What to try.** Hold DPI, frame rate, distance and duration constant. Compare moderate sweeps between landmarks on the same baseline profile, separately on foot and in ADS. Then adjust General or ADS. Keep the stick defaults until there is a measured reason to change them.

## Reproducing the simulation

Use revision `db7f953`, a fresh `LookStick` for each row and the unmodified forward model `Game{true}` and `read_at` in [tests/stress/stick.cpp](../tests/stress/stick.cpp). The inputs are horizontal, with game scale 1, no target assist and default settings except where indicated. Run these steps for each count total `N` and duration `D` in milliseconds.

1. Prime the stick with zero movement at time zero. Every 8 ms through `D`, send `floor(N*t/D) - floor(N*(t-8)/D)` counts. Multiply by 0.022° and the stated scale, convert to radians and call `LookStick::update`. Append one second of zero input. Keep this single trace for all offsets so the rounding sequence is identical.
2. For each phase `p` from 0 to 119 start a fresh game. For frame `f` from zero, read at `floor((120*f + p)*1000000/(120*fps))` microseconds until the trace ends. Use the latest report at or before that time. A simultaneous pad write is seen first.
3. Sum `Game::step(report, ads, 1.0/fps).x` in degrees. Count reads strictly after `D` for the tail. Report the mean and extremes across phases. The range describes clock alignment for these inputs, with one deterministic rounding sequence.

[Native simulation](NATIVE-AIM.md) uses angles directly. With both native filters off it avoids these stick limits during uninterrupted camera input. No current game adapter provides that route.
