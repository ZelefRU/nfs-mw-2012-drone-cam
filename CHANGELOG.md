# Changelog

Newest first.

- 1.1.1-dev.12 (2026-12-08): development build, with NewLook 2.2.0-dev.541: a crash photo replay over the game's own
  crash (CrashMode 2: slow motion, three shots with flashes, a wide one; the game's crash frame hidden; F2 test);
  a billboard jump scene (every billboard from the game's trigger data); a race finish scene; a near-miss swing
  (the side from NewLook's car list); the game's idle screen kept away (IdleBlockGame, IdleHideHud); stopped time
  0.0001 while the camera moves, 0 when untouched. Their settings in NewLook's menu.
- 1.1.0 (2026-12-07): the photo mode: the free camera stops time at once (G lets it run, the game's speed in the menu),
  E D S F / R / A to move, the wheel for the speed, Ctrl+E / D zoom, Ctrl+S / F roll, it can follow the car and glide;
  with NewLook 2.2.0-dev.514 or newer: depth of field, the motion blur of a tracking camera, the HUD hidden, a panel,
  settings in the PHOTO group. The world loads around the free camera (FreeCamStream) and its mouse turning is even
  under FPS Unlock (FreeCamMouseEven). Jumps: the drone lags a take-off and drops after a landing, with room to move
  (JumpVertRoom), a landing jolt, a wider view in the air, a tremble over bumps. NFS13Fix's faster simulation (240 Hz)
  found and used (the drift camera was too weak with it). NewLook's lamp editor holds the free camera while a name is
  typed. Needs NewLook 2.2.0-dev.514 or newer for the menu and the effects.
- 1.0.0 (2026-11-04): the first public release. The crash scene (CrashMode, CrashCutscenes) is off by default: it still
  has bugs. The diagnostics (camera / pursuit probes, crash telemetry, car-id dumps) are off by default; the research
  dump of the game's code is not in released builds at all. An older `DroneCam.ini` is upgraded (ConfigVersion 42).
- 0.46 .. 0.62 (2026-11-03): tail-light trails on nitro (per-car light layout, a preview in NewLook's menu), tyre smoke
  and the nitro plate data for NewLook; looking back fixed (the drone no longer flies through the car).
- 0.39 .. 0.45 (2026-11-03): shakes (speed, nitro buzz, hits) and a hit flash; the idle camera instead of the game's
  idle scene; input counted only while the game is in front.
- 0.34 .. 0.38 (2026-11-02): the nitro look (drawn by NewLook) and the nitro dolly zoom; nitro read from the game, its
  instant kind too.
- 0.28 .. 0.33 (2026-11-02): the cop scene: slow motion and the camera on the cop who spotted you.
- 0.22 .. 0.27 (2026-11-02): settings in NewLook's menu (DroneCam_GetParam / SetParam); presets Classic / Dynamic /
  RealDrone (a pilot model).
- 0.21 (2026-11-02): the camera on the game's fixed 60 Hz step (smooth with FPS Unlock).
- 0.10 .. 0.20 (2026-10-12): the drone crash scene (experimental), the free camera.
- 0.1 .. 0.9 (2026-10-11 .. 12): the drift camera, poses edited in game, the drone, jumps, burnouts, traffic off / on.
