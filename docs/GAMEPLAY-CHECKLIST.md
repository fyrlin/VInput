# Gameplay retest · 7.1.2

For the owner **after approval**, offline on PS5 Slim 14.40, PPSA38500 **01.002.001**. Allow about five minutes. The ten-minute limit includes selection and pauses. Use a fresh sheet for another build. Leave untried items blank. See [controls and first-session results](PLAY.md).

**F10 stops the session.** Use it if anything keeps moving, an unexpected action starts, the monitor goes stale or the connection fails. Holding Esc for two seconds sends Circle or Options first. Keep F10 available even if the PC has a stop button.

**If a controller report fails, release all inputs and press F10.** Under **Not confirmed**, the last accepted mode, time and trigger values can predate your release or mode change. The console may still hold R2. Record the failure even if a fresh frame appears immediately afterwards.

**Before reconnecting a device**, release every key and mouse button. Gameplay keys and buttons held in its first report do nothing until you let go of them, so the first press after reconnecting may not count. Wait for a fresh controller frame with R2 at **0** before continuing. Use F10 if the trigger stays active.

## Before starting the timer

- [ ] Record the date, build, frame rate, mouse DPI and response setting. Back up the save and use a copy that loads on this version. Save manually.
- [ ] Use default controls, **Free Aim**, right stick deadzone **0**, and **maximum camera sensitivity and acceleration** in each view. Start with **Standard** on the baseline profile. Measurements for 01.002.001 identify curve set 1. The menu order alone cannot tell us which option that is. Leave other input tools off.
- [ ] With the DualSense, load a quiet area away from missions, people and traffic. Start on foot, weapon holstered, near a parked car. Check the camera and movement first. Pause, go to Home and switch the DualSense off. Keep it nearby. There is no automatic handoff.

When ready, start the monitor from the approved 7.1.2 kit folder. Replace `CONSOLE` with the console address.

```sh
python3 -B tools/diag_view.py --web --connect CONSOLE:9021 --send kbm_play.elf --log play-712-baseline.jsonl
```

This runs the **baseline**. Use it for both response settings. If a separate run is needed, keep the same program and choose a fresh log name. Leave smoothing fixed during the comparison. The default is 33.4 ms. Play raises shorter values to the report interval, normally 8 ms. This minimum is capped at 20 ms. The program includes the profile. Keep the private link open. The log leaves out the live key frames. Keep it private.

## One short run

**Release all keys and mouse buttons and stop moving the mouse before changing modes.** Choose the mode yourself when the screen changes. Check the selected mode against the TV. Wait for the matching **Frame** label under **Virtual controller** before testing a control. The selection appears first. The monitor samples roughly every 50 ms, so it may miss the first controller report or a short pulse. Check **Pad buttons** and stick positions separately from the keys and actions. Changing modes releases held input and requires fresh presses. F3 with W on foot can fire a weapon.

- [ ] **F1 · Menu.** If prompted, use the virtual controller alone to select the same user who loaded the save. Check the selection before Enter. Stop if uncertain. Return to the paused game. Test arrows in a harmless menu before resuming.
- [ ] **F2 · On foot.** Once standing, check WASD and a full stop. Try the arrows individually in clear space. In F1, F2 and F3, hold each arrow briefly so the monitor can sample its D-pad button, then check release. Record the TV effect separately. Stop the sequence if a screen opens.
- [ ] **Camera on baseline.** With Standard, face a landmark and make a moderate horizontal sweep. Repeat while aiming at a clear backdrop. Try Linear, returning to the same landmark for each sweep. Keep DPI, frame rate, distance and duration fixed. Record the end point, lag and overshoot separately for ordinary and aimed look. Slow down if the monitor says **Full**.
- [ ] **Entering a car.** Tap F once at the driver door in F2. Choose **F4** only if a hotwiring prompt appears. Otherwise skip to F3. Try WASD and arrows separately on the left stick. Move the mouse, stop, and check that the right stick stays put while the left moves. At the rim, reverse slightly and check for an immediate response. Hold middle-click to center the right stick at **0.000 / 0.000**. Release middle-click and check that fresh motion works immediately. A tap of left Alt should leave the mouse in control of the stick. Record what worked in the game.
- [ ] **F3 · Car.** Wait until seated and out of the minigame. Choose F3. Check both sticks center, triggers release and the held marker disappears. Try arrows at a standstill. A neutral controller does not brake the car.
- [ ] **Acceleration.** After getting in, release W and press it again to accelerate. Do the same after reconnecting the keyboard or applying settings while driving. Keep the car stopped and the controls released while reconnecting or saving. The simulated automatic switch also requires a fresh press. In this build, choose F3 yourself.
- [ ] **Finish before timeout.** At a safe stop, release everything and press F10. A PC stop request can still be pending. Check **Virtual controller removed**, both device returns and **Pad end**. If removal failed or is unconfirmed, [restart the console](INTEGRATION-ASSESSMENT.md#interrupted) before using it again. Test keyboard, mouse and DualSense separately. Record any user prompt.
- [ ] **Optional sensitivity run.** After comparing both curves on baseline, keep the preferred curve. If you want more movement, repeat the camera test with `kbm_play-plus20.elf` and a new log. Only General changes, from 1 to 1.2. It also scales aiming and vehicle look. The game's maximum turn speed stays the same.

## Optional live settings

Never tried on the console: the loader may not pass anything on to the program.

The [baseline](../profiles/baseline.cfg) uses the standard defaults. [General +20%](../profiles/general-plus20.cfg) changes only General from 1 to 1.2. Both inherit the current standard keys. To keep both originals and your own settings intact, run this once from the source folder on Linux.

```sh
make -j5 build/kbm_probe build/kbm_live
trial=$(mktemp -d)
cp profiles/baseline.cfg profiles/general-plus20.cfg "$trial/"
printf '%s\n' "$trial"
```

Replace `TRIAL` below with the printed folder. To compare the two profiles side by side, run each command in its own terminal from the source folder. Open both private links and select **Settings → Mouse**. Keep the baseline tab as a reference.

```sh
./build/kbm_live --config TRIAL/baseline.cfg --port 0
./build/kbm_live --config TRIAL/general-plus20.cfg --port 0
```

```sh
python3 -B tools/diag_view.py --web --connect CONSOLE:9021 --send KIT/kbm_play.elf --profile TRIAL/general-plus20.cfg --log play-712-plus.jsonl
```

The monitor watches **one file**. To start a separate baseline run, use `--profile TRIAL/baseline.cfg` and a new log name. In a car, stop and release W before saving. **Save** in the editor sends the checked file. **Apply** alone leaves the file unchanged. Wait for **Profile #… applied** before attributing a result to that profile. A rejected file leaves the last settings in place. If there is no reply within two seconds, skip live edits and record the profile as unconfirmed. See [profile options](PLAY.md) for a later run.
