# Raw mouse input, measured

`kbm_aim.elf` is `kbm_play.elf` ([PLAY.md](PLAY.md)) with a measurement. Same keys, same controller, same limits. **It does not aim natively in the game.** It shows what native aiming would get from your mouse. The program that does aim natively is `kbm_native.elf`: [NATIVE-AIM.md](NATIVE-AIM.md). **Not run on the console yet.**

## The way of a count

| | Stage | What happens to it |
|---|---|---|
| 1 | USB report → `HidDevice` | Full width as the mouse describes it. Counted here as `raw` |
| 2 | `DeviceHub` → `Input` | Unchanged, kept as totals. Angles are totals too: counts × `degrees_per_count` × sensitivity × ADS or vehicle factor |
| 3a | `AimDriver` → `AimSink` | The native way. Only differences of totals: no dead zone, limit, curve or acceleration unless set |
| 3b | `PadDriver` → right stick | **The only place where movement becomes a stick position**, with the game's dead zone and its limit of about 210° per second |

The measurement runs 3a next to 3b, with the same code a game adapter would use.

## Records

`pad_aim`, once a second in the log and ten times a second in the live view. Counts are net totals since the start: the way there and back cancel out.

| Field | Meaning |
|---|---|
| `raw` | What the mouse reported. Always `blocked + other + skipped + sent` |
| `blocked` | Not accepted, for example no focus |
| `other` | Not for the camera: menu, wheel, minigame, trigger pressure |
| `skipped` | For the camera but not handed over: in the first frame after a change of mode, or after a pause of the program |
| `sent` | Handed over on the native way |
| `to_game` | Handed to a game adapter. **0: there is none** |
| `degrees` | What `sent` would have turned, right and up positive |
| `motion_hz` | Reports with movement in the last second |
| `usb_lost` | Reports that failed or were not understood |
| `backend`, `aim_in_use`, `aim_status` | The setting, what turns the camera now, whether an adapter works |
| `consumed` | Whether the game takes the angles: `no_interface`, `unknown`, `no`, `yes` |

`pad_move`, once after each movement, 0.2 s after the mouse stopped: duration in `ms`, `reports`, `raw`, `sent`, `degrees`, `peak` in counts per second, `after_deg` (turned after the mouse had stopped; 0 without smoothing) and `stick_tail_ms` (how long the stick of the ordinary aiming was still out).

## Trying it

No game is needed. The program creates the virtual controller, so close anything it could operate.

1. From the folder of the kit, with the console's address instead of `CONSOLE`:

   ```sh
   python3 -B tools/diag_view.py --web --connect CONSOLE:9021 --send kbm_aim.elf --log raw-mouse-1.jsonl
   ```

   Open the link it prints and press **F2** on the console's keyboard. The values are under "Mouse, measured".
2. Put the mouse against a ruler or a book. Move it 10 cm to the right **slowly**, wait a second. Go back, wait.
3. The same 10 cm **fast**. Repeat both three times.
4. Compare `raw` and `degrees` of the slow and the fast `pad_move`. They should agree within what the hand can repeat. If fast is always clearly lower, counts are lost before our program sees them, or the mouse itself accelerates.
5. Move fast and stop dead: `after_deg` must be 0, `stick_tail_ms` shows the stick's delay.
6. Swipe as fast as you can: `usb_lost` and `skipped` should not grow.
7. **F10** ends it.

In the game the same records appear while the stick aims.

## What this can and cannot show

It can show that real movement arrives complete and turns into a consistent angle. It cannot show how the camera in the game would behave, because with this program **nothing in the game takes these angles**: `consumed` is `no_interface`. `kbm_native.elf` adds that part: [NATIVE-AIM.md](NATIVE-AIM.md).
