# DroneCam

by **Zelef** · https://github.com/ZelefRU/nfs-mw-2012-drone-cam

A dynamic chase camera for **Need for Speed: Most Wanted (2012)**, PC: the game's chase camera becomes a drone that
flies after the car on its own, swings out in drifts, pulls back under acceleration and nitro, follows jumps and
burnouts, and turns to the cop who spotted you when a pursuit starts.

[Русская версия](README.ru.md) · [Changelog](CHANGELOG.md)

> Version **1.1.1-dev.12** (a development build): a crash photo replay, billboard jump, race finish and near-miss scenes,
> the game's idle screen kept away. Goes with [NewLook](https://github.com/ZelefRU/nfs-mw-2012-new-look) 2.2.0-dev.541
> (released together) for the menu and the effects. The last stable: 1.1.0.

## A mod of its own, built as an add-on to NewLook

DroneCam is a separate mod and works without anything else: the camera, the poses, the presets and the keys below
need only DroneCam. In practice it is made as an add-on to
[NewLook](https://github.com/ZelefRU/nfs-mw-2012-new-look) (the lighting overhaul by the same author) and is set up the
NewLook way:
- **Its settings live in NewLook's menu.** With NewLook 2.2.0-dev.514 or newer installed, press **P**: the **DRONE CAM** group
  holds every DroneCam setting, changed live (I / O select, K / L change, J default), with the presets Classic, Dynamic
  and RealDrone. Changes are written to `DroneCam.ini` at once.
- **Its visual effects are drawn by NewLook:** the nitro look (the picture turns cold blue, loses colour, gains
  contrast and dark edges), a white flash on hard hits, tail-light trails on nitro, tyre smoke and the nitro plate, and the photo mode's depth of field, motion blur and panel.
  Without NewLook these simply do not show.
- Without NewLook, DroneCam is set up in `DroneCam.ini` (F8 reloads it in game) and with the pose editor keys.

## Features
- **The drone:** the camera flies after its spot behind the car as a damped spring with inertia: it lags a little,
  overshoots a little, banks with sideways acceleration, floats over bumps, wobbles slowly in the air.
- **Presets:** Classic (calm), Dynamic (the default) and RealDrone (a pilot flies it: free in the world, swings round
  the car late on turns, catches up with a drone's inertia, turns the camera by hand).
- **Drifts:** separate poses for drifting right and left (orbit, height, distance, roll, FOV, framing), blended in by
  the slip angle; the handbrake makes the drift detection quicker.
- **Speed and acceleration:** the camera pulls back and the FOV widens with acceleration and speed, moves in when
  braking hard; stronger on nitro (nitro is read from the game itself, its instant kind too).
- **Nitro dolly zoom:** on nitro the drone comes closer while the FOV widens, so the car keeps its size and the world
  stretches out around it.
- **Shakes:** wind tremble at high speed, a fast buzz on nitro, a hit on hard crashes.
- **Jumps and burnouts:** their own poses (free fall detected; gas + brake while standing). Over jumps the drone has
  room: it lags a take-off, drops after a landing faster than it rose, with a landing jolt, a slightly wider view in the
  air and a light tremble over bumps.
- **The cop scene:** when a pursuit starts, time slows down for a moment and the camera turns to the cop who saw you,
  then everything goes back.
- **Idle camera:** after ~30 s without input and the car standing, the drone films the car in slow shots instead of
  the game's own idle scene; any input ends it.
- **Looking back** works as in the game (the drone lets the game's look-back camera through untouched).
- **Free camera and photo mode** (the ' key): see below.
- **Traffic off / on** (F3), for filming.

## Photo mode (new in 1.1.0)
The free camera (the **'** key) is a photo camera. Time stops as soon as it comes on (press **G** to let it run, and set
the game's speed in the menu); the world keeps loading around the camera wherever you fly, so far streets are complete.
- **Move:** E / D / S / F forward, back, left, right; R or Space up, A down; Shift faster; the mouse wheel sets the
  speed (kept); the mouse or the arrows turn (slower when zoomed in).
- **Lens:** Ctrl+E / Ctrl+D zoom in / out, Ctrl+S / Ctrl+F roll (Shift: faster).
- **Follow the car:** the camera can be carried with the car, so a shot in motion keeps its framing.
- **With NewLook 2.2.0-dev.514 or newer** (the PHOTO group under DRONE CAM in its menu): depth of field from a real
  lens (aperture, focus on the car or by hand), the motion blur of a camera tracking the car (the car sharp, the road
  and walls streaked by its speed, shutter time and the longest streak), the HUD hidden, a panel with zoom, focal
  length, roll, time, aperture, focus and shutter (it can be hidden).
- The camera can glide (smooth starts and stops) or move plainly; its speed, glide time and the stopped game's speed
  are in the menu.
- Turning the camera is even at any frame rate with FPS Unlock (no judder above 60 fps).

**Crash photo replay (new in 1.1.1-dev.12, off by default).** `CrashMode=2` in `DroneCam.ini` (or F4 in game): the
game's crash runs as before and a short slow-motion replay plays over it (three shots with a flash at each cut, a wide
one, time back); the game's crash frame is hidden meanwhile. `CrashMode=1` (experimental) replaces the game's crash
camera with the drone.

**Scenes (new in 1.1.1-dev.12):** a billboard smashed in a jump, the race finish and a near miss each get a short scene
(slow motion, a camera move); while you stand still the game's own idle scene no longer takes the camera. All
settings in NewLook's menu (DRONE CAM).

## Requirements
- Need for Speed: Most Wanted (2012), PC (tested: the Steam version, `NFS13.exe` 1.5.0.0).
- DroneCam is a `version.dll` proxy: no ASI loader needed. It cannot share the game folder with another mod that is
  also a `version.dll` (for example the old "Realistic Plugin"): keep one of them.
- Recommended: [NewLook](https://github.com/ZelefRU/nfs-mw-2012-new-look) 2.2.0-dev.514 or newer (the settings menu,
  the visual effects and the photo mode's effects, see above). An older NewLook shows no PHOTO settings.
- Works with MW2012 FPS Unlock (the camera runs on the game's fixed 60 Hz step: `FixedStep=60`) and with NFS13Fix
  (its faster simulation, 240 Hz for example, is found and used by itself).
- A gamepad or the keyboard (gas / brake / handbrake / nitro keys and pad buttons are set in `DroneCam.ini`).

## Install
1. Copy `version.dll` into the game folder, next to `NFS13.exe`.
2. Start the game. DroneCam writes `DroneCam.ini` (all settings with comments) and `DroneCam.log` next to it.
3. F7 switches the camera on / off to compare with the game's.

Updating: copy the new `version.dll` over the old one. Your `DroneCam.ini` is kept: on a new settings version the old
file is saved as `DroneCam.ini.v<N>.bak`, the new one written, and every value you changed carried over.

Uninstall: delete `version.dll`, `DroneCam.ini`, `DroneCam.log` (and any `DroneCam_*` files) from the game folder.

## Keys
| Key | |
|---|---|
| F7 | DroneCam on / off |
| F8 | reload `DroneCam.ini` |
| F10 / F5 | edit the right / left drift pose (press again to save) |
| F11 / F6 | edit the burnout / jump pose |
| Numpad (while editing) | 4/6 orbit, 8/2 height, 9/3 distance, 7/1 look up / down, + / - FOV, / and * roll, Home / End move the car in the picture, 5 reset, hold 0 for fine steps |
| ' | free camera / photo mode (inside: E D S F move, R / Space up, A down, Ctrl+E / D zoom, Ctrl+S / F roll, G time, wheel speed) |
| F3 | traffic off / on |
| F9 | record telemetry (a CSV, for tuning) |
| F4 / F2 | crash mode 0 / 1 / 2 (game / drone / photo replay), play the crash scene now |

All keys can be changed in `DroneCam.ini`.

## Files (in the game folder)
- `version.dll`: the mod (it loads the system's real `version.dll` for the game).
- `DroneCam.ini`: the settings, every one explained in place.
- Written by the mod: `DroneCam.log` (send it with a bug report), `DroneCam_telemetry_*.csv` (F9).

## Building from source
- Visual Studio 2022 Build Tools (x86, C++). `src\build.bat` builds `build\version.dll`.
- `src\dronecam.cpp` is the camera; `proxy.cpp` forwards the real `version.dll`'s functions; `heading.cpp` and
  `probe.cpp` are research helpers (off by default).
- NewLook talks to DroneCam through exported functions (`DroneCam_GetParam` / `DroneCam_SetParam`,
  `DroneCam_GetState`, `DroneCam_GetTrail`, `DroneCam_GetSmoke`, `DroneCam_GetNitro` ...: the `DroneCam_*` exports).

## How it works (short)
DroneCam hooks the game's camera update (found by a byte pattern in `NFS13.exe`), reads the game's camera and the
player's car, and writes its own camera back each simulation step. The game's own crash check, its pursuit state,
nitro state and game speed are read (and, for the cop scene's slow motion, written) at addresses found by reverse
engineering the game.

## Credits
- Thanks to Racer_S's "Realistic Plugin" (2013), whose log showed where the game's camera code lives.
- **AI disclosure:** the code was written by Claude Code (Anthropic, Claude Opus 5.5) working with the author (Zelef),
  who set the goals, tested every version in game and judged the results.

## License
MIT (see [LICENSE](LICENSE)). No game files are included; Need for Speed is a trademark of Electronic Arts.
