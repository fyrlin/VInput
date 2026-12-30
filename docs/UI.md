# Replay studio

Open [ui/web/index.html](../ui/web/index.html) directly in a browser. Keep the repository layout intact so the browser can load the KeyGlyph pack. No server, install, build or network connection is needed for playback. The page uses a synthetic recording and an original static backdrop. It opens paused partway through a hold.

## Try a simulated scene

Open the **Preview** list to try on-foot, armed, aiming, vehicle, parachute, inventory, weapon wheel, radio, map, menu and phone scenes. Each uses a synthetic UI frame. Move the pointer across the map, inventory, phone or menu to position the cursor. In the weapon wheel, move toward a slot to select it or back to the center to clear the selection.

Choose **Observed** to preview a known action. Try changing its key, gesture or **Hold first** modifier. **Assumed** and **Unknown** retain a generic controller icon. An unbound action such as plane landing gear keeps that icon even under Observed. The radio scene offers station and power controls and dims conflicting driving actions, including fire and handbrake. Actual console prompts and button assignments still need verification.

Changes in the scene controls stay in memory. **Reset preview** clears the scene key changes. Switching example profiles or receiving new draft bindings in the replay editor also refreshes the scenes. Return to **Recording** to resume at the same frame. The recording retains the core’s exact prompt paths. The live monitor stays separate.

## Standalone USB diagnostics

Open [USB diagnostics](../ui/web/diagnostic.html) and choose **Open JSONL** for a saved [diagnostic v1](DIAGNOSTIC.md) log. The file stays in the browser. The page starts at the first input event or the last event of a listing. Use **Play**, the slider or the step buttons. A new `hello` starts a fresh run. For files with several runs the page keeps the last one. Playback caps long pauses at five seconds. The viewer accepts up to 16 MiB per file, 100,000 events per run and 64 device IDs. It ignores malformed records, unknown event types, stale input and lines over 64 KiB.

For a live demonstration, build the host simulator and run the following from the project root. The viewer uses the Python 3 standard library. The simulator supplies a keyboard and a mouse without opening physical devices.

```sh
./build/kbm_diag_simulated list | python3 -B tools/diag_view.py
./build/kbm_diag_simulated watch 30 | python3 -B tools/diag_view.py --web --log build/watch.jsonl
```

Open the private link printed by the viewer. **Return to live** restores the stream after opening a recording. The page keeps the final state until you stop the viewer with Ctrl+C. Without `--web` the terminal exits at the end of input. The viewer can also read a stream with `--connect HOST:PORT`. Adding `--send ELF` sends the specified file first and reads the response on the same connection. Only the owner runs console tests. The host checks use simulated data and loopback sockets.

**Avoid typing passwords.** Keys and buttons are visible. Only `--log FILE` creates a recording. Choose a new path each time. The private file contains the exact input bytes, including any terminal control characters. Read it with the viewer, for example `python3 -B tools/diag_view.py < build/watch.jsonl`. Keep the link and logs private.

- Each device shows its hexadecimal vendor and product IDs, interface formats, longest report and maximum packet sizes in bytes. **Driver at listing** records the initial state. **Unknown** means the system did not report driver ownership. Input and counters remain visible. **Refused interfaces** counts interfaces left unread even if another interface works.
- X, Y and wheel are totals since the device was taken. Positive Y moves toward you and positive wheel moves away. The rate and longest gap describe the last reporting interval. Reports and losses are cumulative. A dash means no value was reported.
- An unplug or read failure clears held input. A reconnected device has its own ID. **Restart accepted** means the system accepted the request. The page separately shows whether the previous drivers were observed again. Check actual device operation separately.
- An empty connection leaves USB status unknown. Check whether the standalone program started and sent `hello`. A stream that stops before `end` is incomplete. The live view releases all keys and buttons when the connection closes.

The read-only server listens on `127.0.0.1`. Use `--port` to select a port or omit it for an available one. A busy port leaves the terminal and log running. It follows the [live settings access rules](LIVE-SETTINGS.md) with its own `diag-token` in `$XDG_RUNTIME_DIR/kbm-workbench` or an in-memory secret. It accepts up to four authenticated streams, 8 KiB of request headers and no request bodies. A reader that falls more than 1 MiB behind is dropped. A new reader receives the latest state and up to eight recent errors.

### Virtual controller diagnostics in the terminal

The same viewer reads controller tests from stdin or a connection. With the PC simulator built, use either example below. Choose a fresh log filename for each run.

```sh
./build/kbm_pad_simulated steps | python3 -B tools/diag_view.py --log build/pad-steps.jsonl
./build/kbm_pad_simulated keys 5 | python3 -B tools/diag_view.py --log build/pad-keys.jsonl
```

In **steps** mode each instruction includes the seconds since the controller test began. In **keys** mode the terminal shows the chosen context (F1 menu, F2 gameplay, F3 vehicle), USB status and controller output. Stick pairs are X and Y in the range 0–255, centered at 128 with Y increasing downward. L2 and R2 range from 0 to 255. The browser remains a USB viewer.

The terminal shows every tenth controller status, any increase in failures, any unconfirmed status and any gap over 50 ms. The failure count is cumulative. In keys and play modes, the terminal also reports a failed write and the first recovery even between regular samples. A line marked **Last confirmed** includes the mode and elapsed time of the last accepted report. The keys log preserves every record. Keep it private. Read it again with `python3 -B tools/diag_view.py < build/pad-keys.jsonl`.

The USB `end` closes the watch. Wait for **Pad end** to confirm that the controller test also finished. If removal failed or the connection closed without confirmed removal, **restart the console before using it**.

### Play page

**Redesigned on 2026-12-29** (tested in Firefox with simulated input, not yet used with the console). The look and the rules for its texts are in [DESIGN.md](../DESIGN.md): Ocean Drive at dusk, and below it the keyboard card that came in the box with a PC game. From top to bottom: the mode, mouse sensitivity, the keys and the closed **Troubleshooting** with everything measured. Warnings that need action stay in view above all of it.

**The keys** have every mode the program can switch to, with each kind of vehicle on its own. Choosing one here does not change the mode in the game. While another mode is being played, a line says which. What the player changed is marked seafoam and gets a **Default** button. A key without a text does nothing in that mode. Actions whose controller button is not known yet are at the end of the list, under **These do nothing yet**. The number pad appears when a key on it is used or a key is being chosen. The search finds an action by name and dims the other keys. **Reset all modes** asks a second time. On a narrow screen the list comes first, and **Show keyboard** opens the drawing.

Nothing is said about keys and sensitivity as long as they are what was loaded. After a change the page shows **Sending**, **In use** once the program confirms it, and **Saved** once it is on the PS5.

In **play** mode, open the private link from the [gameplay checklist](GAMEPLAY-CHECKLIST.md). The heading shows which set of controls applies. Release all inputs before switching and press the keys again afterwards.

**Simulated.** Try a changing scene on the PC with the following command. The word **Simulated** stays at the top even when the script chooses a mode by hand.

```sh
./build/kbm_pad_simulated auto 20 | python3 -B tools/diag_view.py --web
```

In sessions with automatic selection the page shows only **F6 Switch by hand**, since F1–F5 do nothing before it. After F6 it shows them: F1–F4 select a mode, **F5** returns to **Automatic**, and **F6** does too and locks them again. On the keyboard below, F1–F5 look unused while they are locked. That Enter also confirms the PS5’s question at the start is not shown there. Logs from before `play-native-44` have no F6, so there the page shows F1–F5 as it did. The heading gives the active controls, such as **Car** or **On foot**. **This mode is a guess** means the program filled in missing information. The monitor suggests what to check because the stream only indicates whether there were gaps. For example, car controls could be wrong on a motorcycle. If the heading disagrees with the scene, release the controls and choose the mode by hand.

**Waiting for the game** means the program has no current mapping. Read the reason below the mode. The controller should be neutral. If a report failed, **Last confirmed** can still show buttons from the previous mode. Follow the warning even when the heading says **Waiting for the game**.

**Seen on the console.** The owner passed all 26 checks with [7.1.2](PLAY.md#results) using manual selection. That run covers the original controls. Automatic switching and F5 still need separate confirmation. The game shows controller icons.

| Mode | Arrows | Mouse |
|---|---|---|
| F1 Menu | D-pad | Check the menu on the TV |
| F2 On foot | D-pad | Camera |
| F3 Car | D-pad | Camera |
| F4 Hotwire | Left stick, as with WASD | Hold the right stick where you leave it |

**The mode in the heading** changes as soon as the program reads a mode key. The controller sends reports separately, normally every 8 ms. **Virtual controller**, under **Troubleshooting**, shows **Waiting for a frame** until the monitor receives a sample. It samples about every 50 ms, so the first frame and short pulses can pass between updates. With 7.1.2, **Frame** shows a report accepted by the virtual controller, including a neutral report sent by the guard. The game can still miss a short press. A key, action or active layer on the left can be present even when opposing directions cancel and no button goes out. Check the game on the TV.

If a live sample drops, the monitor can still receive a controller update. When its mode, buttons, sticks or triggers differ from the displayed frame, the monitor clears the frame immediately. **Waiting for a frame** remains until a fresh sample arrives or the connection goes stale. A delayed sample from before that update cannot restore the old frame.

**Not confirmed** means the program cannot verify the current controller state. A write may have failed or the guard may have intervened. Release all inputs and press F10. The red panel shows the last confirmed buttons, sticks and triggers with their original mode and time since startup, or dashes if unavailable. **The console may still hold R2 or other buttons even if the historical value is zero.** The page hides keys, actions, layers and the held target. A later confirmed write clears the red warning. The next fresh sample restores **Frame**. A notice of the earlier interruption stays visible until removal.

After getting in, reconnecting the keyboard or applying settings while driving, release W and press it again to accelerate. Release every control before reconnecting a device. Check R2 reads **0** on a fresh frame before continuing.

Both circles in the troubleshooting details show the outgoing stick positions. In F4 the right circle also shows a ring for the held target. Its **X / Y** values range from −1 to 1 with positive Y up. Hold the middle mouse button to center it. A centered target reads **0.000 / 0.000**. A dash means there is no current target. Earlier play streams show only F1 to F3.

In camera modes **Full** indicates the limit of horizontal stick travel. Yaw and pitch are requested turns. Measure actual rotation against a landmark in the game. The log omits live input frames.

Refreshing or reconnecting keeps the selected mode and waits for a new sample. An outstanding failure can still show the last accepted controller values as history. The viewer never replays live key samples. A pending **Stop the mod** request stays pending across refreshes. If removal is still unconfirmed after two seconds, use F10 on the console keyboard. Check removal and both device returns in the terminal. **Removal failed** remains a failure even after **Pad end**. Follow the [interruption instructions](INTEGRATION-ASSESSMENT.md#interrupted).

For readers of the diagnostic stream, `time_us` gives the event time. On `pad` and `pad_live`, the mode and controller values belong to `confirmed_time_us`. If no write has succeeded, that time is null and those fields are absent. An unconfirmed live sample omits input details. On both records and `pad_status`, `confirmed` says whether the program can still confirm the latest report. The guard can interrupt a report without increasing the cumulative `failed` count. Older streams without these fields still display their samples but cannot verify individual writes.

### Mouse, measured

The [mouse measurement](RAW-MOUSE.md) adds a panel to the troubleshooting details of the play page. Older streams leave the panel hidden. To try it on a PC with simulated input, run the following command and open the private viewer link.

```sh
./build/kbm_pad_simulated aim 20 | python3 -B tools/diag_view.py --web
```

**Calculated only. The game does not receive this.** This warning appears when there is no native interface. The calculated angles can change even while the camera stands still. In **Auto**, the stick can still turn the camera. The heading shows the selected method, the active route and interface status.

**Session totals** shows net X / Y counts. A movement and its exact reverse cancel. For each axis, raw USB counts equal blocked counts plus other controls, skipped camera counts and counts sent to the calculation. **To game interface** counts only what reached an interface. The motion rate counts reports with movement in the last second. **USB reports lost** includes failed and unreadable reports.

**Last movement** updates about 200 ms after the mouse stops. Compare raw counts and calculated yaw / pitch for slow and fast movements over the same distance. Positive angles mean right and up. **Turn after stop** shows the remaining calculated rotation. **Stick after stop** gives the time the stick stayed away from center. **Stick unused** and **0 ms** are different results.

The page shows the latest `pad_aim` totals and `pad_move` record with their report times since the start of the session. Refreshing restores these measurements. The terminal and log keep one totals sample per second and every completed movement. Live key samples remain excluded from the log.

### Diagnostic checks

The first command tests the terminal, logging and local server. The second runs headless Firefox with a temporary profile. Omit `--simulator` to skip the live C++ integration check. Both commands also exercise the synthetic streams under `tests/stress/diagnostic` when available.

```sh
python3 -B tests/ui/diagnostic_test.py
python3 -B tests/ui/diagnostic_browser_test.py --simulator build/kbm_diag_simulated
```

## Inspect a recording

With a built probe, run these commands from the repository root.

```sh
./build/kbm_probe --fps 60 --ui < fixtures/session.replay > build/session.jsonl
./build/kbm_probe --fps 60 --ui < fixtures/vehicles.replay > build/vehicles.jsonl
```

Choose **Open JSONL**. The page reads the selected file locally, up to 16 MiB per recording to limit memory use. Each nonblank line must contain one [UI frame](UI-CONTRACT.md) from schema 1 or 2 in timestamp order. Invalid data leaves the previous recording in place. **Load demo** restores the sample.

- Play follows recorded timestamps. The slider and step buttons move by frame, so two frames at the same time remain inspectable. Tap the speed button to cycle through 1×, 1.5×, 2×, 0.25× and 0.5×.
- The recording strip jumps to changes of context, open layers, device, focus or the opening of a radial menu. The large preview button hides the bindings panel on wide screens.
- Use Space to play or pause outside buttons. Comma and period step by frame. Tab or directional keys move focus. Activate a focused button with Enter. On the slider, left and right step. In a scrolling list, up and down scroll.
- The preview follows prompt visibility. A controller handoff hides keyboard prompts and changes the device badge. The bindings panel continues to show the keyboard profile for inspection. Held actions highlight their preferred key because the recording does not identify which alternative is down.
- Shared keys produce warnings within a context or layer. Complementary gestures such as short press and hold can share a key. The demo minigame deliberately shares Kp1 to demonstrate a warning and a text fallback. The recording stays read-only when you change settings.

### Layers and pressure

Schema 2 recordings show the active layers in order below the scene. The bindings panel lists the frontmost layer first, dims actions with no usable key and marks toggles that are on. Movement and steering show signed percentages. The pressure meter appears while it is open or when either trigger is below full pressure. A split meter shows L2 and R2 separately.

Follow the prompt from left to right. A plus joins keys used together. Press the first key before the second. **Keep down** means the following steps require the key to remain held. In a car, for example, hold Q for the radio, hold the right mouse button, then scroll to change category. Release Q to close the radio. When the radio is already open, the prompt starts at the right mouse button.

## Screenshots

Compare the [Standard layout](screenshots/standard.png) and the [Compact layout](screenshots/compact.png) on the same helicopter controls. The other captures show the [radio layer](screenshots/radio.png), [split trigger pressure](screenshots/pressure.png) and [a hold with a second key](screenshots/trigger.png). The browser test regenerates them with `--screenshots docs/screenshots` after the probe path.

## Integration

`model.js` projects schemas 1 and 2 without browser APIs. `Replay.prompts(frame)` returns visible actions in order with their labels, state, hold time, progress, completion total and the path selected by the core. In schema 2 the viewer renders `path`, even when `key` is null. An empty path shows just the label. The ring on the final key follows the game’s recorded progress, independent of the local hold threshold. Schema 1 uses `key` if present, displays only the label for an explicit null and otherwise falls back to the first listed key. Each key carries its name, core glyph ID, state, and an optional asset with native dimensions, padding, hold path and state-specific PNG/SVG paths relative to KeyGlyph. A missing asset falls back to the name. `catalog.js` mirrors the map and manifest fields needed for offline use because browsers can restrict JSON reads from local pages. Tests check the mirror against both originals.

`preview.js` builds the KeyGlyph 0.4 hold contour inline and sets its normalized dash offset from the recorded progress. The cursor hot spot is (4, 3) at 32 px. A drop in revision or either type of completion counter clears prior feedback and starts a fresh count for each action. Replay indexing tracks completion counters and uses `confirmed_slot` on radial confirmation, falling back to `selected` in older recordings. A pre-0.3.1 recording can lose the last choice if the wheel reopened between reads. No slot is guessed when the recorded selection is -1.

This is a desktop test surface. PS5 browser support, including local file selection, SVG rendering and controller-to-key translation, is unverified. In-game placement, prompt identification and controller artwork require separate integration. The browser does not load any game files.

### Keypad prompts

The local extension to KeyGlyph 0.4 adds six caps labelled **NUM 4** through **NUM 9** to the original 86. Each uses a 192 × 128 face and the same 96-unit hold contour with 18 px padding on every edge. The prefix distinguishes a keypad key from its number-row counterpart. The original preview and pack readme describe the base set.

## Checks

Node runs the model tests with built-in modules only. The replay and settings suites require an executable probe and their fixtures. For local checks alone, use `--offline` as the only argument.

```sh
node tests/ui/requirements.test.js
node tests/ui/scenarios.test.js
node tests/ui/replay.test.js build/kbm_probe
```

The browser suite uses Python 3 and headless Firefox with its built-in Marionette driver. It starts a temporary local profile, opens the page from disk and connects a test copy to the supplied probe. It checks seeking, file loading, hold glyphs and null keys, both layouts at several screen widths, keyboard repeat, capture, lost replies, recovery, saving and external file changes. A 14-frame probe recording checks custom bindings, layered prompts, the wheel, menu and map cursors and controller handoffs. The test deliberately waits for one real request timeout.

```sh
python3 tests/ui/browser_test.py build/kbm_probe
```

## Settings and rebinding

Select **Settings** to pause playback. **Back to replay** keeps the recording and any draft in memory.

Opening the page from disk gives a read-only preview. Choose an example to see either keyboard layout, an applied sensitivity change, a key conflict or an invalid value. Choose **Standard** or **Compact** to compare the helicopter controls or the page you are viewing. Select a binding to test a local key, mouse button or wheel direction. The result appears in the footer. The examples come from the version 2 service fixtures. The offline preview makes no network requests and stores no settings.

### Connect to a running program

Start `kbm_desktop --live` and open the link it prints. The default port is 8714. Use `--live 0` for a free port or supply a port number. With live mode off the desktop app starts no server. When the two worktrees are separate, configure the desktop build with `-DKBM_LIVE_ROOT=/path/to/ps5-kbm-workbench-ui`. The directory must contain both `ui/` and `assets/`.

Keep the link private. The page moves its token from the URL fragment into tab session storage. Only the local computer can reach this server. Each tab uses one of four connections. An expired link requires the new link printed by the program.

The connection bar shows the active context, input source and focus. Hosts that supply [selection status](LIVE-SETTINGS.md#context-selection) also show **Manual** or **Automatic**, the F5 shortcut, assumptions and reasons for missing context. When the program supplies device information, the bar also shows device names and the measured mouse report rate. **Live monitor** shows current controls, prompts and input in the same scene used for recordings. It hides the previous controls during **No context** or a disconnect. **Settings** returns to the editor.

- **Apply** changes the running program. **Save** also writes the settings file. The editor keeps drafts in memory during a connection loss. Closing or refreshing the browser tab discards unsent edits.
- The page reconnects automatically, starting after half a second and backing off to eight seconds. A restart can reuse the same port and secret when the private runtime directory is available. The editor compares actual settings across restarts.
- If another page or the program applies changes, use **Reload** in the editor. It keeps an edited draft. **Discard edits** accepts the new values. Applying a conflicting draft asks for confirmation.
- Local key capture works in the browser. **Capture on service device** requires the program to have focus and pointer capture. If switching to the page suspends input, the program reports `unfocused`.

**Verified in the workbench** using both layouts in the probe and browser tests. On foot, tap Tab for **Pick up item** or hold it for the weapon wheel. The **Hold after** setting controls the threshold (220 ms by default). E still means **Interact**. In aircraft, pressing Tab opens the wheel immediately.

In a car, on a motorcycle, boat or bicycle, or as a passenger, tap Tab to draw or holster a weapon and hold it to open the weapon wheel. Aim stays active while the weapon is out and the wheel is closed. Drivers can still bind Aim, and passengers keep the right mouse button. Space makes a sharp turn in a boat. Standard and Compact have 436 and 434 default bindings. All use the existing glyph catalog.

The [worksheet](PROMPT-MAP.md) records the owner’s reports. In menus, Q and E send L1 and R1 for tabs. With the weapon wheel open on foot or in a car, left Ctrl sends Circle and Q sends R1. As the driver of a car, left Ctrl sends Circle to close the phone. With the phone closed this can switch the headlights. On a motorcycle left Ctrl still leans back in Compact.

### With a settings service

A host can supply `window.kbmSettingsTransport` before `settings.js` loads. The transport exposes `listen(onReply, onClose)` and `send(request)`. Both directions use decoded JSON objects as described in the core’s version 2 protocol document, `docs/SETTINGS-API.md`. Deliver each reply to `onReply`, including both replies for an accepted capture. Call `onClose` on disconnect. A new connection needs a fresh client and a new read. For live links, `transport.js` uses same-origin HTTP and a streamed JSON reply for each message. See the core’s `docs/LIVE-SETTINGS.md` for the wire format.

`client.js` tracks request IDs, revisions and the applied and saved configurations. The editor reads labels, bounds, layouts, contexts, layers, triggers and keys from the service. Changes stay in a separate draft. The service validates the draft and handles rebinding. Warnings allow changes and errors block them.

- **Keyboard layout** offers **Standard** with a number pad and **Compact** without one. The editor sends the entire draft to `set_layout`. Only inherited bindings change. The service records explicit choices in `own`, even when the keys match a default. Compact warns when the preferred binding still uses the number pad.
- Compact uses I and K for pitch down and up, J and L for roll left and right, U and O for left and right targets, and left Shift and left Ctrl for motorcycle lean forward and back. Landing gear starts unbound in both layouts.
- **Mouse**, **Device switching**, **Gestures** and **Analog controls** use the ranges and labels returned by the service. Finish an empty numeric field before editing a binding.
- **Key bindings** lists contexts. **Layers** lists controls that temporarily take priority. Each layer shows where it works and what opens it. Choose **+** to add a binding or select an existing one to replace or remove it.
- Select a **Trigger** and optionally a key to **Hold first** before choosing the main key. For example, `LCtrl+R:hold` requires left Ctrl followed by holding R. Click and drag require a mouse button in a pointer context. Scroll directions support press and toggle.
- **Custom** marks explicit choices. **Reset** restores one action, **Reset page** one context or layer and **Reset all keys** the entire layout. These edit the draft and preserve numeric settings.
- Press a key locally, click or scroll inside the capture box, or use Tab to reach the picker. Use the picker for Tab and shortcuts reserved by the browser. **Capture on service device** listens for a single input on the machine running the service for up to 15 seconds. Esc or leaving the page cancels capture.
- **Apply** activates the draft. **Save** applies any edits and writes the active settings to the file. If the file is invalid or has changed outside this session, the editor asks before overwriting it. Declining keeps the applied changes active and the file untouched. A further external edit during confirmation requires a fresh decision.
- Requests time out after five seconds. An accepted capture gets the service’s 15-second window plus five seconds for delivery. Late replies are ignored. If a reply is lost, **Reload** refreshes applied and saved values while keeping your draft. Check them before applying or saving again.
- **Discard edits** returns to the applied values. **Restore saved** copies the last saved values into the draft. **Reload** reads the latest state after an external change and asks before discarding a draft.

### Mouse aiming

**Check older profiles before applying them.** On the **Mouse** page, **Native** now requires a game interface. Without one the mouse cannot turn the camera, including in profiles that previously fell back to the stick. Choose **Auto** (default) for automatic stick fallback or **Stick** to always use the controller path. Wheels and minigames use the stick in all three modes.

The status beside **Aiming method** shows the running program's route. Changing a draft leaves the reported status alone. An offline preview has no live status.

**General sensitivity** sets horizontal sensitivity and the base for vertical motion. **Vertical sensitivity** multiplies up and down relative to left and right. **ADS** and **Vehicle** multiply General when their respective conditions apply. Both methods share these settings, degrees per count and both axis inversions. The [paired profiles](GAMEPLAY-CHECKLIST.md#optional-live-settings) compare General at 1 and 1.2.

**Native aiming** has two independent settings for [simulation](NATIVE-AIM.md). At zero for both, each camera count gives a fixed angle regardless of frame rate. There is no response curve. At the default scale, 1,000 horizontal counts request 22°.

- **Native smoothing** sets an exponential time constant from 0 to 100 ms. At 20 ms about 63% of a single turn arrives in the first 20 ms, with the rest delivered over later updates, even after the mouse stops. Setting it to 0 passes new movement through immediately. Any turn already in progress finishes at its previous rate. Interrupting the camera discards the remainder.
- **Native acceleration** adds gain from 0 to 2 per 1,000 counts/s, capped at 4× total. At 0.5 and 2,000 counts/s it doubles the turn. Speed comes from camera counts between game updates divided by the elapsed time. With acceleration on, grouping a burst differently can change the result.

Existing profiles keep their mouse settings. Missing fields take their defaults in memory until you save. Version 7.1.2 reads profiles with these two new sections, warns and ignores them, then drops them if it saves the file. See [settings compatibility](SETTINGS-API.md#aiming-method).

### Mouse as camera stick

The stick's **Smoothing (ms)** averages mouse input. More smoothing adds delay. The frame rate presets below edit this same value. In play, a setting below the report interval uses the interval, normally 8 ms. This minimum rises to at most 20 ms if reports slow down.

A higher sensitivity asks for more rotation over a given mouse distance. It cannot raise the game's maximum turn speed. **Mouse as camera stick** models the game's response to the right stick. The [timing and turn measurements](UI-AIM.md) show how smoothing and carry affect a flick.

The starting values come from [PhialsBasement’s input research](../third_party/gta6-mnk-mod/notes/input_pipeline.md) on 01.002.001. They remain unverified on 01.003.001 and unmeasured on this console. Start with right stick deadzone 0, maximum camera sensitivity and acceleration, and Free Aim. At slider 0 the modeled deadzone is 0.01.

The measured table is set 1. Its name in the game remains unverified. Menu order alone cannot establish that it is Linear.

Compare Standard and Linear on **baseline**. Use the same DPI, frame rate, starting landmark and moderate horizontal sweep, matching distance and duration. Compare ordinary look and aimed look separately. Choose a response setting before trying **General +20%**.

1. Match the rate at which the game reads input. **30 FPS** sets 33.4 ms of smoothing, **40 FPS** sets 25 ms and **60 FPS** sets 16.7 ms. The presets change only the averaging time. You can also enter a custom value.
2. Expand **Calibrate horizontal turn speed**. Face a landmark and hold the right stick fully sideways. Once the turn settles, count complete rotations and time them. A fast continuous mouse sweep can also reach the limit. Three turns in five seconds give 360 × 3 ÷ 5 = 216°/s.
3. Pick **On foot** or **Aiming**, enter turns and seconds, then choose **Use in draft**. Repeat for the other view. Enter vertical speeds separately. **Apply** activates the draft and **Save** persists it. The offline example lets you calculate without changing any settings.

The graph shows steady horizontal speed as a percentage of maximum from center to full stick. It omits timing effects. Turn off **Use the measured response curves** to edit the two exponents. Larger exponents reduce the response near center. Direction compensation counters the game's tendency to bend motion toward an axis. A speed ramp of 0 disables ramp compensation. Carry time limits the backlog from a fast flick. Smoothing can keep the stick moving after that interval.

### Settings checks

Use a probe from the same revision as the editor with API 2 and schema 2 support. The test starts its own process and uses a temporary settings file. It saves and reloads both layouts, then replays every default binding and checks its preferred prompt and completion.

```sh
node tests/ui/settings.test.js build/kbm_probe
```

By default the fixture checks read `fixtures/settings`. To test against a separate core build, pass its probe path followed by its settings fixture directory.

For the live page, use the `kbm_live` binary from the same revision as the settings service. The test starts its own loopback server and a temporary Firefox profile. It exercises reconnects, changes from the program, rebinding, saving and an expired link.

```sh
python3 tests/ui/live_test.py /path/to/kbm_live
```

For manual testing without devices, run the following from the UI worktree. The harness prints its own link and accepts replay lines on standard input. Enter `frame` to print the current UI state or `reload` to apply the file again. End input to stop.

```sh
scratch=$(mktemp -d)
XDG_RUNTIME_DIR="$scratch" /path/to/kbm_live --config "$scratch/settings.cfg" --root "$PWD" --port 0
```
