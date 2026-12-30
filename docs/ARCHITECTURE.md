# Architecture

```
 device adapter          portable core (this repository)              consumers
 --------------   ------------------------------------------   ---------------------
 key / mouse  --> physical state --> layers, bindings --> actions --> Snapshot --> FrameReader (game adapter)
 wheel / pad  --> device arbitration        aim, cursor             \--> UiState     (UI, JSON)
 game adapter --> context, ADS, prompts, viewport
```

The core has no platform code, reads no clock and starts no threads.

## Rules

1. **Physical and logical state are separate.** A context change never forgets which keys are down.
2. **Keys held across a change go stale.** After a change of context, device, focus or bindings, a held key must be pressed again before it triggers an action. There are three exceptions:
   - Actions marked "resumes" (walking, sprinting, steering) continue at once. Pedals and throttles do not: W held while walking must not accelerate.
   - The same key driving the same action carries on with no release or press, such as firing while entering a car.
   - RMB held while the radio opens starts working there.

   None of them applies when the player chose the context by hand (`Origin::Assumed`): then every key held at that moment does nothing until it is pressed again. A key that is down in the first report of a device plugged in later does nothing either.
3. **Totals, not deltas.** Presses, motion, wheel and completions are running totals. Each consumer owns a `FrameReader` and takes its own differences, so consumers cannot steal events from each other and a slow one loses nothing.
4. **Coherent snapshots.** One mutex covers all state. A snapshot shows all of an event or none of it.
5. **Timestamps come from the caller,** in microseconds on one monotonic clock. Holds, short presses and pulses are computed from them, at their own time, before the next event is handled. So nothing depends on how often someone looks.

## Units and signs

| Value | Unit | Positive |
|---|---|---|
| `MouseCounts` | raw device counts | x right, y towards the user |
| `Angles` | radians | yaw right, pitch up |
| cursor | viewport pixels | x right, y down |
| wheel | notches | away from the user |

`yaw = counts x degrees_per_count x pi/180 x sensitivity x (ads_sensitivity while aiming) x aim_scale`. Pitch also uses `vertical_scale`. Scaling happens when motion arrives, so starting to aim never rescales earlier motion.

A game adapter must convert to its game's own sign convention.

## Device switching

- Keys, mouse buttons, whole wheel notches and pad buttons switch at once.
- Mouse motion needs a net 12 counts within 100 ms, for each mouse by itself. Jitter around one spot never adds up. The motion that passes the threshold is delivered, not dropped.
- A stick claims at 35% and must fall to 20% or less before it can claim again, so a drifting stick cannot fight the mouse.
- For 250 ms after a switch, motion and sticks cannot switch back.

All four numbers are configurable. They are reasoned defaults, not measured ones.

## Consumers that sample button levels

A virtual pad or a game that polls once per frame can miss a short tap. Feed each `Frame` to `PulsedButtons`: every press becomes at least one down frame, with an up frame between presses. At most 3 presses wait per action, so mashing cannot build up a long delay.

## Layers and keys

`Scope` is a context or a layer; both have bindings. A key that goes down belongs to the frontmost open scope that uses it, and keeps that job until release, whatever opens meanwhile. When its layer closes, the job ends. [LAYERS-AND-GESTURES.md](LAYERS-AND-GESTURES.md) has the rules and exceptions.

Every binding set is turned into a table by key once, when settings are applied. On the development PC an event then costs 0.1 to 0.5 microseconds, a snapshot 0.2, and a complete output frame with four prompts behind layers 8. A PS5 has not been measured.

## Where mouse movement goes

To exactly one place, checked in this order: phone steps, dragging the map, a radial menu, the pressure meter while open, the camera, the pointer, and otherwise the minigame (`game_motion`). `motion` counts everything and is for measuring.

## Interruptions

Every event says which device it came from. Whatever it starts (toggle, short press, held combination, pressure meter, unread press, waiting movement) remembers that device, and for a combination also the one holding the first key. If either is unplugged, it ends and fires nothing. What other devices did still counts, exactly once.

Totals never go back. `Snapshot` also lists the last 64 presses by number, and movement by device. An interruption marks single presses, or everything up to a number, as cancelled (`Snapshot::cancelled`). `FrameReader`, `PulsedButtons`, prompts and aim leave those out, even if they were already waiting to be sent.

Two limits:

- With more than 64 presses between two frames, the older ones cannot be told apart. If the unplugged device may have made one, they are all dropped. An action still held is never dropped.
- Two mice moving one stick, fishing reel or radial menu blend while anything of both is left in it. If either is unplugged then, it returns to the centre.

`PadDriver` has one more rule, because a controller button means different things in different layers. A press made in a layer reaches the game only while the game sees that layer open: until then it waits, and once the layer has closed it is sent only if its button does nothing else now.

## Vehicle profiles

Car, motorcycle, boat, helicopter, plane, bicycle and passenger are separate contexts with separate bindings. `vehicle` is the car, so files and recordings from 0.2.0 stay valid. Aircraft have throttle, yaw, roll and pitch instead of steering.

## Radial menus

The game adapter opens one with a number of slots. Until it closes, mouse motion pushes a direction inside a circle instead of moving the camera. Unlike a stick it stays put, and it reacts to a reversal at once however far the mouse went. Minigames keep their own mechanics; the core only maps inputs for them.

## Devices

`DeviceHub` merges several keyboards and mice. A key is down while any device holds it, and unplugging a device releases only the keys nobody else holds.

On Linux, `platform/linux` reads evdev on one thread and finds new devices on another. This matters: the kernel buffers only a few dozen events, and opening and closing devices can take tens of milliseconds. The reader thread must never do file access or statistics.

## Connecting a game

An adapter implements three small interfaces; tests use fakes. The core holds no game addresses.

| Interface | Direction | Rule |
|---|---|---|
| `FactSource` via `AutomaticContext` | Game to core, later | Facts, not contexts: the rules are in the core. [CONTEXT-DETECTION.md](CONTEXT-DETECTION.md) |
| `GameStateSource` | Game to core | An empty field means unknown. A state older than 250 ms, or from the future, is not trusted. Without a known context nothing is sent |
| `PadSink` via `PadDriver` | Core to virtual controller | Neutral whenever keyboard and mouse may not drive, for one frame after a change of context, and before resuming after a failed send. After an interruption walking resumes; pedals and firing need a new press. An action of a layer is sent only while the button that opens the layer is really in the frames |
| `AimSink` via `AimDriver` | Core to camera | Totals within an epoch. A new epoch never moves the camera |

`PromptResolver` picks the key for each prompt in the game. It shows a key only if the action is known, the layout confirms the button and the key is bound. Otherwise the game's controller icon stays, with a reason for diagnostics.

`PadLayout` says which button the game expects for each action, with separate rows for minigames. One action may press several buttons, and a trigger may go part of the way (`PadState::l2`, `r2`). For [minigames](MINIGAMES.md) it also says what mouse and wheel do. **The real values are not known yet**, so there is no default layout; the tests use made-up ones.

## Threads

Call `Input` from any thread. `FrameReader` and `PulsedButtons` belong to one consumer each. The mutex suits threads in one process. It cannot be shared with another process; an adapter that needs that should publish the totals from `Snapshot` through its own channel.
