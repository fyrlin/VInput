# VInput

Keyboard and mouse for GTA VI on a jailbroken PS5.

- **The mouse turns the camera 1:1**, without going through a controller stick.
- **The game shows your keys** instead of PlayStation buttons.
- **The keys follow what you do:** walking, driving, flying, menus, map, phone and shops each have their own.
- **Change keys and sensitivity** in the game's Settings, or on a web page on your PC.

![The web page with the keys on foot](page.png)

## What you need

- GTA VI **01.002.001**.
- A jailbroken PS5 on firmware **14.40**, with an ELF loader on port 9021.
- A USB keyboard and a USB mouse, plugged into the PS5.
- For the web page: a PC in the same network with [Python](https://www.python.org/downloads/) 3.10 or newer.

**Only tested on firmware 14.40 with GTA VI 01.002.001**, on one PS5 Slim. Other firmware and game versions are currently not guaranteed to work.

Play offline, in single player only.

## Start

1. Start GTA VI and load your save.
2. If you use other mods, load them first and VInput last.
3. Load VInput in **one** of these two ways:

**Without a PC:** load the file `vinput-….elf` with your payload manager, as you load any other ELF. The number in its name is the version.

**With the web page:** open a terminal in this folder on your PC and run

```
python start.py
```

It asks for the address of your PS5 (on the PS5: Settings > Network > View Connection Status), loads the mod and opens the page. On some systems the command is `python3` or `py`.

A message on the TV says **VInput is on**. If the PS5 asks who is using the controller, choose your user and press **Enter**.

**F10 turns it off.** Turn it off before rest mode. It also goes off by itself about ten seconds after you close the game. Load it again each time you start the game.

## Keys

You can change all of these except F1 to F6 and F10.

### On foot

| Key | |
|---|---|
| W A S D, mouse | Walk, look |
| Left Shift, Space, Left Ctrl | Sprint, jump, crouch |
| Right and left mouse button | Aim, shoot |
| R, Q | Reload, take cover |
| E, F | Interact, get into a vehicle |
| Tab | Tap: pick up a gun or put it away. Hold: weapon wheel |
| X, V while aiming | Other shoulder, look down the sights |
| Mouse wheel while aiming | Zoom a scope or binoculars |
| Caps Lock | Focus |
| C or middle mouse button | Look behind |
| N, M, Esc | Phone, map, pause |
| Hold Left arrow, mouse wheel | Radio |

### Weapon wheel, with Tab held

![The weapon wheel with keyboard keys](weapon-wheel.jpg)

| Key | |
|---|---|
| Mouse | Choose |
| Mouse wheel | Other guns in the same slot |
| Space | Equip or use |
| R, F | Healing items |
| Q, Left Ctrl | Weapons or items, drop |

### Car and motorcycle

| Key | |
|---|---|
| W, S, A, D | Accelerate, brake, steer |
| Space | Handbrake |
| F | Get out |
| Tap Tab, then left mouse button | Draw a gun, shoot |
| R | Hit with the door, or kick |
| Q | Tap: eat or drink. Hold and turn the mouse wheel: radio |
| G, H | Horn, headlights |
| X | Duck, in a car |
| Left Shift, Left Ctrl | Lean forward and back, on a motorcycle |

Boats have the keys of a car.

### Bicycle

| Key | |
|---|---|
| W, S, A, D | Pedal, brake, steer |
| Left Shift, Space | Sprint, hop |
| G, R | Bell, kick |

### Plane and helicopter

| Key | |
|---|---|
| Left Shift, Left Ctrl | Throttle up, down |
| W, S | Nose down, up |
| A, D | Roll |
| Q, E | Turn left, right |
| G | Landing gear |
| R | Radio |

### Parachute

| Key | |
|---|---|
| Space | Open |
| W A S D | Steer |
| Q, E | Brake left, right |
| F | Detach |

### Menus and shops

| Key | |
|---|---|
| W A S D or arrows | Move |
| Enter, Space or left mouse button | Select |
| Esc or right mouse button | Back |
| Q, E | Tabs |
| R, Y | Square, Triangle |
| Page Up, Page Down | L2, R2 |

### Map

| Key | |
|---|---|
| Mouse or W A S D | Move |
| Mouse wheel | Zoom |
| Left mouse button | Destination |
| Middle mouse button | Marker |
| C, V | Back to you, flat or 3D |

## When the keys do not fit

VInput notices by itself what you are doing. If it is ever wrong, choose the keys yourself:

1. Press **F6**.
2. **F1** menu, **F2** on foot, **F3** driving, **F4** hotwiring.
3. Press **F6** again to go back to automatic.

## Change keys and sensitivity

**In the game:** Settings > **VInput**. Choose a section and an action, then press Enter on a key to replace it or Backspace to remove it. An action can have up to four keys.

![The VInput tab in the game's Settings](tab.jpg)

**On the web page:** click a key on the keyboard, or find an action in the list. The two sliders at the top set the mouse, one for normal and one for aiming.

Changes work at once and stay on the PS5. The page only works while `start.py` is running. If you close it, the mod goes on, and you see the page again after F10 and a new start.

The page is only reachable from your own PC. It shows the keys you press, so do not type passwords while the mod is on.

## Other mods

VInput always comes last. For example:

1. Leonida Enhanced Edition
2. The game, and load your save
3. Vexx Mod Menu or OpenLeonidaMenu, one of the two
4. VInput

- **These menus** do not start after VInput. Press F10, load the menu, then load VInput again.
- **Another mouse mod** cannot run at the same time.

## If something is wrong

| What you see | What to do |
|---|---|
| "GTA VI is not running" | Start the game, load your save, load VInput again |
| "VInput is already on" | Press F10, wait a few seconds, load it again |
| "This GTA VI cannot be used" | You need version 01.002.001, without another mouse mod |
| PlayStation buttons instead of your keys, or no tab in Settings | Press F10. Restart the game, load the other mods first, then VInput |
| `start.py` says the PS5 does not answer | Check the address, and that the ELF loader is running |
| The keyboard or mouse does nothing | Unplug it and plug it in again |
| Nothing helps | Restart the PS5 |

Save your game before you try a new mix of mods.

When you report a problem, say where you were and which key you pressed, and add the newest file from the `logs` folder. It has the buttons that were sent, not the text you type.

## What it changes

VInput changes the running game in memory only. No file of the game is touched. When you turn it off, it puts the game back. Your keys and sensitivity are kept in `/data/kbm-workbench/settings.cfg` on the PS5.

## Known limits

- The mouse does not point in menus. Use the keys.
- Swimming has no keys of its own yet.
- Bicycles, boats, planes, motorcycles and parachutes are less tested than walking, cars and helicopters.
- In a few activities the menu keys may come on by mistake. Press F6, then F2.

## Licence

VInput is free software under the GNU General Public License, version 3. It comes without any warranty. See `LICENSE` and `CREDITS.md`. The source code belongs to every copy: it is in the archive that ends in `-source.zip`.

VInput is not made or supported by Rockstar Games, Take-Two or Sony.
