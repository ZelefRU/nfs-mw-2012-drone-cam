// DroneCam for NFS Most Wanted 2012 (NFS13.exe, Steam build 1.5.0.0, x86).
//
// Hooks the call that finishes the gameplay camera update (same site Racer_S's
// Realistic Plugin used) and reshapes the chase camera like a drone that
// follows the car: the camera is simulated as a drone with its own inertia,
// drift / burnout / jump poses set in game, pull-back on acceleration and nitro.
//
// Camera object layout (from the Realistic Plugin, version.dll 2013):
//   +0x00 right, +0x10 up, +0x20 forward, +0x30 position  (row-major, Y up, D3D LH)
//   +0x80 FOV in degrees
//   +0x150 look-at target near the car
//   byte [obj - 0x4C] & 8  -> gameplay camera active
#include "dronecam.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <intrin.h>

bool Proxy_Load();
void Probe_Arm(void* flagByte, unsigned long textLo, unsigned long textHi);
void Probe_Drain();
void Probe_ArmDword(void* addr, unsigned long textLo, unsigned long textHi);

static const int kConfigVersion = 42;  // keep in sync with "ConfigVersion=" in kDefaultIni

// ---------------------------------------------------------------- config / log

// A camera pose relative to the car, used for drift and burnout.
// Yaw orbits around the car (0 = straight behind, positive = toward the car's right
// side as seen from behind, mirrored for left-hand drifts); Height is relative to
// the look-at point; Distance is horizontal (0 = keep the game's distance);
// Frame shifts the car to the right of the picture (m, negative = left).
struct Pose { float yaw, height, dist, look, roll, fov, frame; };

struct Config {
    int   enabled, toggleKey, reloadKey, telemetryKey, editDriftKey, editDriftLeftKey, editBurnoutKey;
    int   researchDump, carIdProbe, trafficKey, trafficOffAtStart;
    int   crashMode, crashTestKey, crashModeKey, crashHook, crashTelemetry, crashBlockInput;
    float crashHold, crashBrake, crashApproach, crashReturn, crashTurnRate, crashTurnAccel, crashArc, crashViewDist, crashViewHeight, crashFov;
    float cpSlowIn, cpScale, cpShotMin, cpShotMax, cpLast, cpOut, cpEase, cpFlash, cpLook, cpHoldMax, cpSkip; int cpShots, cpHideHud;
    int finOn, finHideHud; float finSlowIn, finScale, finPass, finWide, finOut, finFlash, finLook;   // 1.1.1-dev.7: the race's finish scene
    int nmOn; float nmFov, nmTime, nmFlash, nmOncoming, nmShift, nmRoll, nmIn, nmHold, nmOut, nmSoft;   // 1.1.1-dev.7: a near miss
    int idleBlock, idleHideHud;   // 1.1.1-dev.7: the game's idle scene kept away with our idle camera off; its screen left out
    int bbOn, bbPhysics; float bbSlowIn, bbScale, bbEase, bbHold, bbOut, bbFovTime, bbFov, bbBack, bbUp, bbRoll, bbShake, bbFlash, bbLook, bbMinSpeed, bbMinDrop, bbCooldown;   // 1.1.1-dev.4: the billboard smash   // 1.1.1-dev.1: the photo replay
    float crashMinDist, crashMaxDist, crashZoomStart, crashZoomInFrac, crashZoomHoldFrac, crashLookDelay, crashAimSmooth, crashBank;
    int   cameraProbe, crashCutscenes, pursuitProbe, copScene, nitroFx, nitroDolly;
    float nitroDollyFov, nitroDollyIn, nitroDollyOut, nitroPunchPower, nitroPunchIn, nitroPunchDelay, nitroCurve;
    float speedShake, speedShakeRot, speedShakeFrom, speedShakeFull, nitroBuzz, nitroBuzzRot;
    float impactShake, impactShakeRot, impactTime, impactFlash, impactMinDrop;
    int   idleCam;
    float idleCamAfter, idleShotTime, idleHeight, idleDist, idleFov, idleLook;
    int tailTrails, trailPerSide; float trailGap, trailTime, trailBright, trailWidth, trailTall, trailAfter, trailBack, trailSide, trailHeight;
    float trailDelay, trailFadeIn, trailFadeOut;   // 0.60
    float nitroFxBlue, nitroFxDesat, nitroFxIn, nitroFxOut, nitroFxContrast, nitroFxVignette;
    float copSlowMo, copSceneTime, copMaxDist, copFov, copIn, copOut, copRise, copBack, copAim, copCooldown;
    float minCarDistance, driftLookahead;
    int   restoreGameMatrix, logLevel, headingSearch;
    float logEvery, telemetrySeconds;
    float minSpeed, minChaseDist;
    float driftMinSpeed, driftFullSpeed, driftSlipStart, driftSlipFull, proxySlipStart, proxySlipFull;
    float driftFollow, driftSideSign;
    float accelRef, accelPull, speedRef, speedPull, fovSpeed, fovAccel, fovMaxExtra;
    float brakeRef, brakePull, brakeMinSpeed, fovBrake;
    int   nitroKeys[4], padNitroButtons;
    float nitroMinAccel, nitroPull, fovNitro, nitroShake, smoothNitroIn, smoothNitroOut;
    int   burnoutEnabled, padTrigger;
    int   gasKeys[4], brakeKeys[4];
    float burnoutDelay, burnoutMaxSpeed, burnoutExitSpeed, smoothBurnoutIn, smoothBurnoutOut;
    float fixedStep, velWindow, accelWindow, smoothDriftIn, smoothDriftOut, smoothAccel, smoothCam, smoothFov, smoothToggle;
    float lookahead, floatAmp, maxExtraOffset;
    int   editJumpKey, handbrakeKeys[4], padHandbrakeButtons;
    float handbrakeBoost, handbrakeMemory, proxyCamLag;
    int   proxyLagComp;
    int   droneEnabled;
    float droneFreq, droneDamping, droneVelMatch, droneMaxLag, droneAimSmooth;
    float droneBank, droneBankMax, droneBankSmooth, droneTurb, droneTurbRot, droneMinHeight;
    float dronePilot, pilotOrbitLag, pilotCatchUp, pilotLeash, pilotMaxAccel, pilotResponse, pilotAimLag, pilotTurnRate, pilotMaxOff;
    float droneVertFreq, droneVertVelMatch, droneVertUp, droneVertDown;
    int   jumpEnabled;
    int   freeCamKey, freeCamMouse, freeCamKeepActive;
    float freeCamSpeed, freeCamMouseSens, freeCamSmooth, freeCamTime;
    int   freeCamGlide, freeCamFollow, freeCamPhoto;
    float freeCamFreeze;
    int   freeCamStream, freeCamMouseEven;   // 1.1.0-dev.8
    float jumpAccel, jumpMinTime, jumpLandKick, jumpLoose, smoothJumpIn, smoothJumpOut;
    float vertAccelUp, vertAccelDown, jumpLandShake, jumpFov, roadShake;   // 1.1.0-dev.5
    float jumpVertRoom;   // 1.1.0-dev.6
    Pose  driftRight, driftLeft, burnout, jump;
};

static Config g_cfg;
static char g_iniPath[MAX_PATH], g_logPath[MAX_PATH], g_csvPath[MAX_PATH], g_posesPath[MAX_PATH];
static CRITICAL_SECTION g_logLock;

void Log(const char* fmt, ...)
{
    EnterCriticalSection(&g_logLock);
    FILE* f = fopen(g_logPath, "a");
    if (f) {
        SYSTEMTIME t; GetLocalTime(&t);
        fprintf(f, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
        va_list a; va_start(a, fmt); vfprintf(f, fmt, a); va_end(a);
        fputc('\n', f);
        fclose(f);
    }
    LeaveCriticalSection(&g_logLock);
}

static const char kDefaultIni[] =
    "; DroneCam for NFS Most Wanted 2012.\n"
    "; In game: F7 toggles the mod, F8 reloads this file, F9 records telemetry,\n"
    ";          F10 edits the right-drift pose, F5 the left-drift pose, F11 burnout, F6 jump (press again to save).\n"
    ";          F3 switches traffic off / on, F2 plays the drone crash scene, F4 switches the crash mode.\n"
    "; Pose editor (numpad): 4/6 orbit, 8/2 height, 9/3 distance, 7/1 look up/down,\n"
    ";          +/- FOV, / and * roll, Home/End move the car right/left in the picture,\n"
    ";          5 reset to the game camera, hold 0 for fine steps.\n"
    "[DroneCam]\n"
    "ConfigVersion=42\n"
    "Enabled=1\n"
    "ToggleKey=0x76          ; F7\n"
    "ReloadKey=0x77          ; F8\n"
    "TelemetryKey=0x78       ; F9\n"
    "TrafficKey=0x72         ; F3, traffic off / on (for testing the camera)\n"
    "TrafficOffAtStart=0     ; 1 = switch traffic off automatically when a drive starts\n"
    "\n"
    "; --- crashes: the game decides when a crash happens (same check as its crash camera)\n"
    "CrashHook=1             ; 0 = do not touch the game's crash code at all (no crash scene, no crash log)\n"
    "CrashTelemetry=0        ; record telemetry automatically during each drone crash scene\n"
    "CameraProbe=0           ; diagnostic: log which game code switches the gameplay camera off (crash cameras...)\n"
    "PursuitProbe=0          ; diagnostic: log the pursuit's start, the closest cop and the sim clock (for the cop scene)\n"
    "; --- the cop scene: when a pursuit starts, time slows down and the camera turns to the cop who spotted you\n"
    "CopScene=1              ; 1 = on\n"
    "CopSlowMo=0.3           ; the game's speed at the slowest (1 = no slow motion)\n"
    "CopSceneTime=2.8        ; s the whole scene lasts (in, hold, back)\n"
    "CopMaxDist=60           ; m, the cop must be nearer than this (else no scene)\n"
    "CopFov=-8               ; FOV degrees added while it shows the cop (negative = zoom in)\n"
    "CopSlowIn=0.55          ; s to slow down (and turn to the cop)\n"
    "CopSlowOut=0.8          ; s to get back to normal at the end\n"
    "CopRise=1.2             ; m the camera rises while it shows the cop\n"
    "CopBack=1.5             ; m the camera moves back (negative = closer)\n"
    "CopAim=0.8              ; where it looks: 0 = the car, 1 = the cop (between: both in the picture)\n"
    "CopCooldown=30          ; s before the scene can play again\n"
    "CrashBlockInput=1       ; take the car's controls away while the drone shows the crash (like the game's camera)\n"
    "CrashMode=2             ; 0 = the game's crash camera, 1 = the drone crash scene instead of the game's crash (experimental), 2 = a slow-motion photo replay over the game's own crash (its reset in races stays)\n"
    "                        ; 0 = game crash camera as usual (the mod only logs the game's crash decisions)\n"
    "CrashTestKey=0x71       ; F2, play the drone crash scene now (for tuning)\n"
    "CrashModeKey=0x73       ; F4, switch CrashMode 0 / 1 in game (saved here)\n"
    "CrashHold=1.0           ; s the drone keeps the speed it had before the crash (turning to the car)\n"
    "CrashBrake=1.0          ; s it then needs to brake to a stop\n"
    "CrashApproach=2.6       ; s it then flies in to show the car\n"
    "CrashReturn=2.0         ; s it flies home behind the car (controls come back when it starts)\n"
    "CrashCutscenes=0        ; 1 = crash cutscenes without the usual crash check (walls, cop takedowns) get the drone too\n"
    "CrashMinDist=4.0        ; m, the drone flies around the car, never closer than this\n"
    "CrashMaxDist=60         ; m, the farthest it may get from the car\n"
    "CrashTurnRate=130       ; deg/s, the fastest the drone can turn (yaw / pitch)\n"
    "CrashTurnAccel=300      ; deg/s^2, how fast it spins the turn up and down (lower = softer start/stop)\n"
    "CrashArc=0.7            ; 0..1, how much its flight path curves with the turn (0 = turns on the spot)\n"
    "CrashViewDist=6.0       ; m from the car while showing it\n"
    "CrashViewHeight=1.4     ; m above the look-at point while showing it\n"
    "CrashFov=-14            ; FOV degrees added while showing the car (negative = zoom in)\n"
    "CrashZoomStart=0.3      ; s after the crash the zoom-in starts\n"
    "CrashZoomInFrac=0.6     ; 0..1 of the whole scene spent zooming in\n"
    "CrashZoomHoldFrac=0.25  ; 0..1 of the scene the zoom then holds; the rest is the zoom-out\n"
    "CrashLookDelay=0.4      ; s the drone keeps looking where it flies before it turns to the car\n"
    "CrashAimSmooth=0.18     ; s, after the first turn the aim follows the car with this lag (drone feel)\n"
    "CrashBank=0.25          ; deg of banking per m/s^2 of the drone's sideways acceleration\n"
    "EditDriftKey=0x79       ; F10, pose for drifting to the right\n"
    "EditDriftLeftKey=0x74   ; F5, pose for drifting to the left\n"
    "EditBurnoutKey=0x7A     ; F11\n"
    "EditJumpKey=0x75        ; F6\n"
    "TelemetrySeconds=20\n"
    "RestoreGameMatrix=1     ; give the game its own camera back before each update\n"
    "LogLevel=1              ; 0 off, 1 periodic stats\n"
    "LogEvery=2.0            ; seconds between stat lines\n"
#ifdef DC_RESEARCH
    "ResearchDump=0          ; once: save the decrypted game code to _DroneCam\\research (local only, for modding research)\n"
#endif
    "CarIdProbe=0            ; diagnostic: log (and dump to DroneCam_car*.bin) the player's car object at each car change\n"
    "\n"
    "; --- when it applies\n"
    "MinSpeed=4.0            ; m/s, below this no travel-direction effects\n"
    "MinChaseDist=2.5        ; m, cameras closer than this to the car (hood/bumper) are left alone\n"
    "MinCarDistance=4.0      ; m, effects never bring the camera closer to the car than this (poses may)\n"
    "\n"
    "; --- drift detection\n"
    "HeadingSearch=0         ; experimental: search memory for the car's heading (costs CPU, never found it so far)\n"
    "DriftMinSpeed=9         ; m/s (~32 km/h), no drift pose below this\n"
    "DriftFullSpeed=13       ; m/s (~47 km/h), full drift pose allowed from this speed\n"
    "DriftSlipStart=8        ; deg between nose and travel where drift starts (real car heading)\n"
    "DriftSlipFull=25        ; deg for the full drift pose (real car heading)\n"
    "ProxySlipStart=3        ; same, while the car heading is not found yet (game camera based)\n"
    "ProxySlipFull=12\n"
    "ProxyLagComp=1          ; learn how much the game camera lags in turns and subtract it (1) or not (0)\n"
    "ProxyCamLag=0.20        ; s, starting guess for that lag\n"
    "HandbrakeKeys=0x20      ; Space (keyboard handbrake, up to 4 keys)\n"
    "PadHandbrakeButtons=0x4000 ; gamepad X\n"
    "HandbrakeBoost=0.5      ; slip thresholds are multiplied by this right after the handbrake\n"
    "HandbrakeMemory=0.6     ; seconds the handbrake keeps the drift detection sensitive\n"
    "DriftSideSign=1         ; -1 if left and right drift poses are swapped\n"
    "DriftFollow=0.2         ; 0..1 extra swing toward the travel direction on top of the pose\n"
    "DriftLookahead=0.12     ; s of travel added to the aim in a drift (look where the car is going)\n"
    "\n"
    "; --- burnout: standing still, gas + brake held\n"
    "BurnoutEnabled=1\n"
    "BurnoutDelay=1.2        ; seconds of gas+brake before the camera moves\n"
    "BurnoutMaxSpeed=1.5     ; m/s, counts as standing still\n"
    "BurnoutExitSpeed=3.0    ; m/s, camera returns once the car moves faster\n"
    "SmoothBurnoutIn=0.9\n"
    "SmoothBurnoutOut=0.5\n"
    "GasKeys=0x41            ; A (up to 4 keys, comma separated)\n"
    "BrakeKeys=0x5A          ; Z\n"
    "PadTrigger=60           ; 0..255, gamepad RT (gas) and LT (brake) threshold\n"
    "\n"
    "; --- acceleration and speed: camera pulls back\n"
    "AccelRef=8.0            ; m/s^2 counted as full acceleration\n"
    "AccelPull=0.06          ; distance increase at full acceleration\n"
    "SpeedRef=70.0           ; m/s counted as top speed (~250 km/h)\n"
    "SpeedPull=0.03          ; distance increase at top speed\n"
    "FovSpeed=2.2            ; degrees added to the game's FOV at top speed\n"
    "FovAccel=2.4            ; degrees added at full acceleration\n"
    "FovMaxExtra=20.0\n"
    "\n"
    "; --- braking at speed: camera moves in closer\n"
    "BrakeRef=12.0           ; m/s^2 of deceleration counted as full braking\n"
    "BrakePull=0.06          ; distance reduction at full braking\n"
    "BrakeMinSpeed=8.0       ; m/s, no brake effect below this\n"
    "FovBrake=1.5            ; degrees removed at full braking\n"
    "\n"
    "; --- nitro: on top of the acceleration effect\n"
    "NitroKeys=0xA0          ; Left Shift (up to 4 keys)\n"
    "PadNitroButtons=0x1000  ; gamepad button mask: A=0x1000 B=0x2000 X=0x4000 Y=0x8000 LB=0x0100 RB=0x0200\n"
    "NitroMinAccel=0.8       ; m/s^2, nitro counts only while the car really accelerates (empty bar = no effect)\n"
    "NitroPull=0.08          ; extra distance at full nitro\n"
    "FovNitro=5.0            ; extra FOV degrees at full nitro\n"
    "NitroShake=0.008        ; m of fast camera vibration at full nitro\n"
    "SmoothNitroIn=0.25\n"
    "SmoothNitroOut=0.70\n"
    "; --- the nitro look (drawn by NewLook's colour grading, when it is installed): while nitro is held the picture\n"
    ";     slowly turns blue and loses its colour\n"
    "NitroFx=1               ; 1 = on\n"
    "NitroFxBlue=0.5         ; how blue at full (0..1)\n"
    "NitroFxDesat=0.6        ; how much colour goes at full (0..1, 1 = grey)\n"
    "NitroFxContrast=0.25    ; extra contrast at full (0..1)\n"
    "NitroFxVignette=0.4     ; darker edges at full (0..1)\n"
    "NitroFxIn=1.5           ; s to build up to full\n"
    "NitroFxOut=0.8          ; s to go back after nitro\n"
    "; --- the nitro dolly zoom: while nitro is held the drone comes closer and the FOV widens together, so the car keeps\n"
    ";     its size in the picture while the world around it stretches out\n"
    "NitroDolly=1             ; 1 = on\n"
    "NitroDollyFov=18         ; FOV degrees added at full (the distance shrinks to match)\n"
    "NitroDollyIn=1.2         ; s to build up to full\n"
    "NitroDollyOut=0.8        ; s to go back after nitro\n"
    "; --- nitro is read from the game itself (burning or not, and its kind); the keys above are only a fallback.\n"
    ";     The instant kind (the game's nitrous punch / overdrive): the effects stronger and quicker\n"
    "NitroPunchPower=1.35     ; the look, the zoom and the camera's nitro effects x this for the instant kind\n"
    "NitroPunchIn=0.3         ; s they build up in for the instant kind\n"
    "NitroPunchDelay=0.4      ; s after the instant kind starts before its effects begin (the game's own wind-up)\n"
    "NitroCurve=1.4           ; how the look and the zoom grow: 1 = evenly, more = slow at first, strong towards the end\n"
    "; --- shakes: the wind at high speed, the nitro's fast buzz, the hit of a crash (and a flash with NewLook)\n"
    "SpeedShakeCm=1.2         ; cm the camera trembles at full speed (0 = off)\n"
    "SpeedShakeRot=0.25       ; degrees its aim trembles at full speed\n"
    "SpeedShakeFrom=150       ; km/h it starts at\n"
    "SpeedShakeFull=300       ; km/h it is full at\n"
    "NitroBuzzCm=1            ; cm of the nitro's small, fast shake (0 = off)\n"
    "NitroBuzzRot=0.3         ; degrees of it on the aim\n"
    "ImpactShakeCm=25         ; cm the camera is thrown on a hard hit (0 = off)\n"
    "ImpactShakeRot=3         ; degrees on the aim\n"
    "ImpactTime=0.5           ; s it settles in\n"
    "ImpactFlash=0.5          ; the white flash on a hit (with NewLook; 0 = none)\n"
    "ImpactMinDrop=5          ; m/s of speed lost at the game's damage hit that counts as a hit (braking alone never does)\n"
    "; --- the idle camera: instead of the game's own idle scene (after ~60 s without input), the drone films the car\n"
    ";     from several slow shots; any key, the mouse, the pad or the car moving ends it\n"
    "IdleCam=1                ; 1 = on (also keeps the game's idle scene away)\n"
    "IdleCamAfter=30          ; s without input (and the car standing) before it starts\n"
    "IdleShotTime=7           ; s each shot lasts\n"
    "IdleHeight=1             ; x the shots' height (less = lower)\n"
    "IdleDistance=1           ; x their distance from the car\n"
    "IdleFov=0                ; degrees added to their field of view\n"
    "IdleLookHeight=0         ; m their aim above (+) or below (-) the car's middle\n"
    "; --- tail-light trails: on nitro (and a little after) the red tail lights leave long streaks of light behind (drawn by NewLook)\n"
    "TailTrails=1             ; 1 = on\n"
    "TrailLength=6            ; m a streak reaches behind its light (fades along it; the chase camera is ~6 m back)\n"
    "TrailBright=4            ; how bright\n"
    "TrailLightWidth=0.3      ; m a tail light's width: the streak's (flat, the light's shape)\n"
    "TrailLightTall=0.07      ; m its height (as its width: a round light)\n"
    "TrailLightsPerSide=1     ; tail lights on each side: 1, or 2 (a pair, e.g. four round ones)\n"
    "TrailLightPairGap=0.24   ; m between the two of a pair (their middles)\n"
    "TrailAfter=0.6           ; s they keep coming after the nitro ends\n"
    "TrailDelay=0             ; s of nitro before they start\n"
    "TrailFadeIn=0.15         ; s to full strength\n"
    "TrailFadeOut=0.3         ; s for the whole streak to go out (after TrailAfter)\n"
    "TrailLightRear=2.3       ; m the tail lights sit behind the car's middle\n"
    "TrailLightApart=0.68     ; m each sits to the side\n"
    "TrailLightUp=0.68        ; m they sit above the road\n"
    "\n"
    "; --- filtering, seconds (bigger = smoother / floatier)\n"
    "FixedStep=60            ; Hz, the game's fixed simulation step (FPS Unlock: 60 Hz at any frame rate); 0 = the PC's clock\n"
    "VelWindow=0.12\n"
    "AccelWindow=0.25\n"
    "SmoothAccel=0.35\n"
    "SmoothDriftIn=0.15\n"
    "SmoothDriftOut=0.25\n"
    "SmoothCam=0.45\n"
    "SmoothFov=0.45\n"
    "SmoothToggle=0.50\n"
    "\n"
    "; --- drone feel\n"
    "Lookahead=0.06          ; seconds of travel added to the look-at point\n"
    "Float=0.02              ; m of gentle hover bob\n"
    "MaxExtraOffset=2.5      ; m, limit for the speed/acceleration effects (poses are not limited)\n"
    "\n"
    "; --- drone: the camera flies on its own and chases the spot where it should be\n"
    "DroneEnabled=1\n"
    "DroneFreq=0.8           ; Hz, how fast the drone catches up (lower = looser, floatier)\n"
    "DroneDamping=0.65       ; 1 = no overshoot, lower = more swing\n"
    "DroneVelMatch=0.97      ; 0..1, how well it keeps up with the car's speed (lower = falls behind at speed)\n"
    "DroneMaxLag=4.0         ; m, the drone never drifts further than this from its spot (sideways / back)\n"
    "DroneVertFreq=0.5       ; Hz, vertical catch-up (softer than sideways, so it floats over bumps)\n"
    "DroneVertVelMatch=0.80  ; 0..1, how well it follows the car up and down hills\n"
    "DroneVertUp=1.0         ; m it may float above its spot\n"
    "DroneVertDown=0.3       ; m it may sink below its spot\n"
    "DroneAimSmooth=0.12     ; s, the aim follows the car with this delay (car moves in the frame)\n"
    "DroneBank=0.25          ; deg of banking per m/s^2 of sideways acceleration (negative flips)\n"
    "DroneBankMax=6\n"
    "DroneBankSmooth=0.40    ; s\n"
    "DroneTurbulence=0.04    ; m of slow air wobble\n"
    "DroneTurbulenceRot=0.2  ; deg of slow rotational wobble\n"
    "DroneMinHeight=-0.45    ; m relative to the look-at point; effects never go lower (poses may)\n"
    "; --- drone presets (NewLook's menu): 1 Classic (calm), 2 Dynamic, 3 RealDrone (a pilot flies it); 0 = custom.\n"
    ";     Choosing one there writes its values over the drone settings above and below\n"
    "DronePreset=2\n"
    "; --- the pilot (RealDrone, 0.25): a person flies the drone freely in the world after the car (not tied to it):\n"
    ";     swings round the car late, catches up with a drone's inertia, turns the camera by hand\n"
    "DronePilot=0            ; 0..1, how much the pilot flies it (0 = the plain drone)\n"
    "PilotOrbitLag=0.7       ; s the pilot is late swinging round the car on a turn (bigger = the car turns away first)\n"
    "PilotCatchUp=0.5        ; s to close the gap to the spot behind the car (bigger = falls further behind)\n"
    "PilotLeash=3.0          ; m from its spot before the pilot pushes harder to catch up (the further, the harder)\n"
    "PilotMaxAccel=25        ; m/s^2 the most the drone can speed up / brake / swerve (its inertia; more when far)\n"
    "PilotResponse=0.30      ; s the drone needs to take a new speed the pilot asks for\n"
    "PilotAimLag=0.25        ; s the pilot's camera turn lags the car (smooth, by hand)\n"
    "PilotTurnRate=150       ; deg/s the fastest the pilot turns the camera\n"
    "PilotMaxOff=10          ; deg the car drifts off the aim before the pilot turns harder (soft)\n"
    "\n"
    "; --- jumps: detected from free fall, the camera switches to the jump pose\n"
    "JumpEnabled=1\n"
    "JumpAccel=-8.0          ; m/s^2, vertical acceleration below this counts as flying (game gravity is about -14)\n"
    "JumpMinTime=0.25        ; s of free fall before the jump camera starts\n"
    "JumpLoose=0.75          ; drone stiffness multiplier in the air (lower = trails more)\n"
    "JumpLandKick=0.12       ; how hard the drone dips on landing (fraction of landing speed)\n"
    "JumpLandShake=0.6       ; the landing's jolt (x ImpactShakeCm at a hard landing; 0 = off)\n"
    "JumpFov=4               ; deg the view widens in the air\n"
    "VertAccelUp=10          ; m/s^2 the most the camera speeds up upwards: it lags a take-off (0 = no limit)\n"
    "VertAccelDown=20        ; m/s^2 downwards: it drops after a landing faster than it rose\n"
    "RoadShakeCm=0.5         ; cm the camera trembles over bumps (the car's quick ups and downs; 0 = off)\n"
    "JumpVertRoom=2.5        ; m the drone may fall behind / drop below its place over jumps and hard bumps\n"
    "SmoothJumpIn=0.30\n"
    "SmoothJumpOut=0.80\n"
    "\n"
    "; Poses: Yaw deg (0 = behind the car, + = toward its right side), Height m relative to the\n"
    "; look-at point (normal chase is about +0.6), Distance m (0 = game distance),\n"
    "; LookHeight m added to the aim point, Roll deg, Fov deg added, Frame m the car is shifted to the\n"
    "; right of the picture. Set them in game with F10 / F11 / F6.\n"
    "[DriftPoseRight]\n"
    "Yaw=0\n"
    "Height=-0.3\n"
    "Distance=0\n"
    "LookHeight=0\n"
    "Roll=2.5\n"
    "Fov=2\n"
    "Frame=-0.6\n"
    "\n"
    "[DriftPoseLeft]\n"
    "Yaw=0\n"
    "Height=-0.3\n"
    "Distance=0\n"
    "LookHeight=0\n"
    "Roll=-2.5\n"
    "Fov=2\n"
    "Frame=0.6\n"
    "\n"
    "[JumpPose]\n"
    "Yaw=-15\n"
    "Height=0.5\n"
    "Distance=5.2\n"
    "LookHeight=0.5\n"
    "Roll=0\n"
    "Fov=6\n"
    "Frame=0.9\n"
    "\n"
    "[BurnoutPose]\n"
    "Yaw=145\n"
    "Height=-0.35\n"
    "Distance=4.3\n"
    "LookHeight=-0.25\n"
    "Roll=0\n"
    "Fov=6\n"
    "Frame=0\n";

// 0.55: the tail lights' place and shape per car: the player's car's id (a dword of its object, +0x10: the same for
// the same car in two sessions, other for another), its own section [Car_<id>] over the general ones
static volatile DWORD g_carId;
static const char* kCarKeys[] = { "TrailLightWidth", "TrailLightTall", "TrailLightsPerSide", "TrailLightPairGap", "TrailLightRear", "TrailLightApart", "TrailLightUp" };
static bool IsCarKey(const char* key) { for (const char* k : kCarKeys) if (!_stricmp(key, k)) return true; return false; }
static void CarSection(char* sec, size_t n) { _snprintf(sec, n - 1, "Car_%08X", (unsigned)g_carId); sec[n - 1] = 0; }
// 0.59: for NewLook's menu: the car now (its id, the name given it in its section, if any); 1: it has its own lights
extern "C" __declspec(dllexport) int __cdecl DroneCam_GetCar(unsigned* id, char* name, int nameLen)
{
    *id = g_carId;
    if (name && nameLen > 0) name[0] = 0;
    if (!g_carId) return 0;
    char cs[24]; CarSection(cs, sizeof(cs));
    if (name && nameLen > 0) GetPrivateProfileStringA(cs, "Name", "", name, nameLen, g_iniPath);
    char b[16];
    for (const char* k : kCarKeys) { GetPrivateProfileStringA(cs, k, "", b, sizeof(b), g_iniPath); if (b[0]) return 1; }
    return 0;
}

static float IniF(const char* sec, const char* key, float def)
{
    char buf[64];
    GetPrivateProfileStringA(sec, key, "", buf, sizeof(buf), g_iniPath);
    if (!buf[0]) return def;
    char* end; double v = strtod(buf, &end);
    return end == buf ? def : (float)v;
}

static int IniI(const char* sec, const char* key, int def)
{
    char buf[64];
    GetPrivateProfileStringA(sec, key, "", buf, sizeof(buf), g_iniPath);
    if (!buf[0]) return def;
    char* end; long v = strtol(buf, &end, 0);
    return end == buf ? def : (int)v;
}

static void IniKeys(const char* key, const char* def, int* out)
{
    char buf[128];
    GetPrivateProfileStringA("DroneCam", key, def, buf, sizeof(buf), g_iniPath);
    char* sc = strchr(buf, ';');
    if (sc) *sc = 0;
    int n = 0;
    for (char* p = buf; *p && n < 4;) {
        char* end; long v = strtol(p, &end, 0);
        if (end == p) { ++p; continue; }
        out[n++] = (int)v;
        p = end;
    }
    while (n < 4) out[n++] = 0;
}

static Pose IniPose(const char* sec, Pose d);

static Pose Mirror(Pose p) { p.yaw = -p.yaw; p.roll = -p.roll; p.frame = -p.frame; return p; }

static Pose IniPose(const char* sec, Pose d)
{
    Pose p;
    p.yaw = IniF(sec, "Yaw", d.yaw);
    p.height = IniF(sec, "Height", d.height);
    p.dist = IniF(sec, "Distance", d.dist);
    p.look = IniF(sec, "LookHeight", d.look);
    p.roll = IniF(sec, "Roll", d.roll);
    p.fov = IniF(sec, "Fov", d.fov);
    p.frame = IniF(sec, "Frame", d.frame);
    return p;
}

static void SavePose(const char* sec, const Pose& p)
{
    char v[32];
    _snprintf(v, sizeof(v), "%.1f", p.yaw);    WritePrivateProfileStringA(sec, "Yaw", v, g_iniPath);
    _snprintf(v, sizeof(v), "%.2f", p.height); WritePrivateProfileStringA(sec, "Height", v, g_iniPath);
    _snprintf(v, sizeof(v), "%.2f", p.dist);   WritePrivateProfileStringA(sec, "Distance", v, g_iniPath);
    _snprintf(v, sizeof(v), "%.2f", p.look);   WritePrivateProfileStringA(sec, "LookHeight", v, g_iniPath);
    _snprintf(v, sizeof(v), "%.1f", p.roll);   WritePrivateProfileStringA(sec, "Roll", v, g_iniPath);
    _snprintf(v, sizeof(v), "%.1f", p.fov);    WritePrivateProfileStringA(sec, "Fov", v, g_iniPath);
    _snprintf(v, sizeof(v), "%.2f", p.frame);  WritePrivateProfileStringA(sec, "Frame", v, g_iniPath);
}

static void WriteDefaultIni()
{
    FILE* f = fopen(g_iniPath, "w");
    if (f) { fputs(kDefaultIni, f); fclose(f); }
}

// Defaults that changed between versions: an old file holding exactly the old
// default gets the new one instead (the user never touched it).
static bool IsOldDefault(const char* sec, const char* key, const char* val)
{
    static const struct { const char* sec; const char* key; double old; } kChanged[] = {
        { "DroneCam", "FovMaxExtra", 15.0 }, { "DroneCam", "DriftMinSpeed", 11.0 },
        { "DroneCam", "DriftFullSpeed", 16.0 }, { "DroneCam", "ProxySlipStart", 4.0 },
        { "DroneCam", "ProxySlipFull", 18.0 }, { "DroneCam", "SmoothDriftIn", 0.30 },
        // v6
        { "DroneCam", "DroneFreq", 0.6 }, { "DroneCam", "DroneDamping", 0.75 },
        { "DroneCam", "DroneVelMatch", 0.92 }, { "DroneCam", "DroneMaxLag", 5.0 },
        { "DroneCam", "DroneBank", 0.5 }, { "DroneCam", "DroneBankMax", 10.0 },
        { "DroneCam", "DroneTurbulence", 0.06 }, { "DroneCam", "DroneTurbulenceRot", 0.3 },
        { "DroneCam", "JumpAccel", -6.0 }, { "DroneCam", "JumpMinTime", 0.20 },
        { "DroneCam", "JumpLoose", 0.45 },
        { "JumpPose", "Yaw", 70.0 }, { "JumpPose", "Height", -0.6 }, { "JumpPose", "Distance", 7.0 },
        { "JumpPose", "LookHeight", 0.3 }, { "JumpPose", "Roll", -6.0 }, { "JumpPose", "Fov", 10.0 },
        // v7: calmer everywhere
        { "DroneCam", "DriftFollow", 0.3 }, { "DroneCam", "AccelPull", 0.12 }, { "DroneCam", "FovSpeed", 4.0 },
        { "DroneCam", "BrakePull", 0.12 }, { "DroneCam", "FovBrake", 2.0 }, { "DroneCam", "NitroPull", 0.18 },
        { "DroneCam", "FovNitro", 8.0 }, { "DroneCam", "NitroShake", 0.015 }, { "DroneCam", "SmoothCam", 0.35 },
        { "DroneCam", "Float", 0.03 }, { "DroneCam", "DroneFreq", 0.9 }, { "DroneCam", "DroneDamping", 0.8 },
        { "DroneCam", "DroneMaxLag", 3.0 }, { "DroneCam", "DroneVertDown", 0.25 }, { "DroneCam", "DroneAimSmooth", 0.12 },
        { "DroneCam", "DroneBank", 0.2 }, { "DroneCam", "DroneBankMax", 4.0 }, { "DroneCam", "DroneTurbulence", 0.04 },
        { "DroneCam", "DroneTurbulenceRot", 0.2 }, { "DroneCam", "DroneMinHeight", -0.9 }, { "DroneCam", "JumpLandKick", 0.25 },
        // v8
        // v25: the pilot closer
        { "DroneCam", "PilotCatchUp", 0.8 }, { "DroneCam", "PilotMaxAccel", 12.0 },
        // v22: the drone livelier
        { "DroneCam", "DroneFreq", 1.0 }, { "DroneCam", "DroneDamping", 0.9 }, { "DroneCam", "DroneVelMatch", 0.985 }, { "DroneCam", "DroneMaxLag", 2.5 }, { "DroneCam", "DroneVertFreq", 0.55 }, { "DroneCam", "DroneVertUp", 0.6 }, { "DroneCam", "DroneVertDown", 0.15 }, { "DroneCam", "DroneAimSmooth", 0.08 }, { "DroneCam", "DroneBank", 0.12 }, { "DroneCam", "DroneBankMax", 3 }, { "DroneCam", "DroneTurbulence", 0.025 }, { "DroneCam", "DroneTurbulenceRot", 0.12 },
        { "DroneCam", "SmoothDriftOut", 0.60 }, { "DroneCam", "SmoothDriftOut", 0.45 }, { "DroneCam", "HandbrakeMemory", 1.2 }, { "DroneCam", "FovAccel", 3.0 }, { "DroneCam", "FovNitro", 6.0 },
        // v9: less pull-back at speed
        { "DroneCam", "AccelPull", 0.09 }, { "DroneCam", "SpeedPull", 0.05 }, { "DroneCam", "FovSpeed", 3.0 },
        { "DroneCam", "NitroPull", 0.12 }, { "DroneCam", "DroneVelMatch", 0.97 },
        // v11
        { "DroneCam", "HeadingSearch", 1.0 },
        // v13
        { "DroneCam", "CrashDrag", 0.30 },
        // v14
        { "DroneCam", "CrashMode", 0.0 }, { "DroneCam", "CrashDrag", 0.45 },
        // v15
        { "DroneCam", "CrashTurn", 0.12 },
        // v16: twice as long, stronger zoom
        { "DroneCam", "CrashHold", 0.5 }, { "DroneCam", "CrashBrake", 0.5 }, { "DroneCam", "CrashApproach", 1.3 },
        { "DroneCam", "CrashReturn", 1.0 }, { "DroneCam", "CrashFov", -6.0 },
        // v19
        { "DroneCam", "CrashZoomInFrac", 0.8 },
        // v42 (1.0.0, the first public release): the crash scene off by default (it still has bugs), diagnostics off
        { "DroneCam", "CrashMode", 1.0 }, { "DroneCam", "CrashCutscenes", 1.0 }, { "DroneCam", "CrashTelemetry", 1.0 },
        { "DroneCam", "CameraProbe", 1.0 }, { "DroneCam", "PursuitProbe", 1.0 }, { "DroneCam", "ResearchDump", 1.0 },
    };
    for (int i = 0; i < (int)(sizeof(kChanged) / sizeof(kChanged[0])); ++i)
        if (!_stricmp(sec, kChanged[i].sec) && !strcmp(key, kChanged[i].key) &&
            fabs(atof(val) - kChanged[i].old) < 1e-6) return true;
    return false;
}

// Copies every key the new defaults define from the old ini (user values survive upgrades).
static void CarryOver(const char* oldPath)
{
    const char* p = kDefaultIni;
    char sec[64] = "";
    int copied = 0;
    while (*p) {
        const char* e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        char line[256];
        if (n >= sizeof(line)) n = sizeof(line) - 1;
        memcpy(line, p, n);
        line[n] = 0;
        p += n + (e ? 1 : 0);
        if (line[0] == '[') {
            char* r = strchr(line, ']');
            if (r) { *r = 0; strncpy(sec, line + 1, sizeof(sec) - 1); sec[sizeof(sec) - 1] = 0; }
            continue;
        }
        char* eq = strchr(line, '=');
        if (!eq || line[0] == ';') continue;
        *eq = 0;
        if (!strcmp(line, "ConfigVersion")) continue;
        char val[160];
        GetPrivateProfileStringA(sec, line, "\x01", val, sizeof(val), oldPath);
        if (val[0] == '\x01') continue;
        if (IsOldDefault(sec, line, val)) continue;
        WritePrivateProfileStringA(sec, line, val, g_iniPath);
        ++copied;
    }
    Log("config upgrade: %d values kept from the old file", copied);
}

static void LoadConfig()
{
    const char* S = "DroneCam";
    if (GetFileAttributesA(g_iniPath) == INVALID_FILE_ATTRIBUTES) {
        WriteDefaultIni();
    } else if (IniI(S, "ConfigVersion", 1) < kConfigVersion) {
        char bak[MAX_PATH];
        _snprintf(bak, MAX_PATH, "%s.v%d.bak", g_iniPath, IniI(S, "ConfigVersion", 1));
        CopyFileA(g_iniPath, bak, FALSE);
        WriteDefaultIni();
        CarryOver(bak);
        // v7 split the single drift pose into right and left ones.
        char probe[16];
        if (GetPrivateProfileStringA("DriftPose", "Yaw", "", probe, sizeof(probe), bak)) {
            char saved[MAX_PATH];
            strcpy(saved, g_iniPath);
            strcpy(g_iniPath, bak);
            Pose zero = { 0, -0.3f, 0, 0, 0, 0, 0 };
            Pose old = IniPose("DriftPose", zero);
            strcpy(g_iniPath, saved);
            SavePose("DriftPoseRight", old);
            SavePose("DriftPoseLeft", Mirror(old));
            Log("config upgrade: drift pose copied to DriftPoseRight and mirrored to DriftPoseLeft");
        }
        Log("old config saved as %s, new defaults written", bak);
    }
    Config& c = g_cfg;
    c.enabled = IniI(S, "Enabled", 1);
    c.toggleKey = IniI(S, "ToggleKey", VK_F7);
    c.reloadKey = IniI(S, "ReloadKey", VK_F8);
    c.telemetryKey = IniI(S, "TelemetryKey", VK_F9);
    c.editDriftKey = IniI(S, "EditDriftKey", VK_F10);
    c.editDriftLeftKey = IniI(S, "EditDriftLeftKey", VK_F5);
    c.researchDump = IniI(S, "ResearchDump", 0);
    c.carIdProbe = IniI(S, "CarIdProbe", 0);
    c.trafficKey = IniI(S, "TrafficKey", VK_F3);
    c.trafficOffAtStart = IniI(S, "TrafficOffAtStart", 0);
    c.crashMode = IniI(S, "CrashMode", 0);
    // 1.1.1-dev.1: CrashMode 2, the photo replay over the game's own crash (its reset in races stays)
    c.cpSlowIn = Clamp(IniF(S, "CrashPhotoSlowIn", 0.3f), 0.0f, 2.0f);      // s, time slows down to CrashPhotoScale
    c.cpScale = Clamp(IniF(S, "CrashPhotoScale", 0.1f), 0.01f, 1.0f);
    c.cpShots = (int)Clamp((float)IniI(S, "CrashPhotoShots", 3), 0.0f, 8.0f);
    c.cpShotMin = Clamp(IniF(S, "CrashPhotoShotMin", 0.31f), 0.05f, 3.0f);  // s each shot (random between)
    c.cpShotMax = Clamp(IniF(S, "CrashPhotoShotMax", 0.35f), 0.05f, 3.0f);
    c.cpLast = Clamp(IniF(S, "CrashPhotoLast", 0.5f), 0.0f, 5.0f);          // s, the last, longer shot
    c.cpOut = Clamp(IniF(S, "CrashPhotoOut", 0.7f), 0.0f, 5.0f);            // s, time speeds up back to 1 (ease-in)
    c.cpEase = Clamp(IniF(S, "CrashPhotoEase", 2.0f), 1.0f, 5.0f);          // the ease-in's power (1 straight, 2 quadratic, 3 cubic)
    c.cpFlash = Clamp(IniF(S, "CrashPhotoFlash", 0.8f), 0.0f, 1.0f);        // the white flash at each shot (with NewLook)
    c.cpLook = Clamp(IniF(S, "CrashPhotoLook", 0.6f), 0.0f, 1.0f);          // the photo look: colour gone, contrast, dark edges (with NewLook)
    c.cpSkip = Clamp(IniF(S, "CrashPhotoSkip", 1.0f), 0.0f, 10.0f);         // after the replay: the rest of the game's crash at this speed under the last shot (<= 1: the game's crash camera for the rest; 1.1.1-dev.3: 1, x6 threw the game's camera 65-71 m off the car)
    c.cpHideHud = IniI(S, "CrashPhotoHideHud", 1);
    // 1.1.1-dev.4: a billboard smashed in the air (seen as a sudden loss of speed in flight): time slows (ease-in), the
    // camera eases back and up a little still on the car, the view widens, then all back quickly
    c.bbOn = IniI(S, "BillboardScene", 1);
    // 1.1.1-dev.7: the finish: time down, a shot from the line as the car goes by, then a wide one pulled back and up
    // while the time comes back; then the game's own finish (its results)
    c.finOn = IniI(S, "FinishScene", 1);
    c.finHideHud = IniI(S, "FinishHideHud", 1);   // the game's finish screen left out while ours runs (NewLook)
    c.finSlowIn = Clamp(IniF(S, "FinishSlowIn", 0.3f), 0.05f, 2.0f);
    c.finScale = Clamp(IniF(S, "FinishScale", 0.3f), 0.05f, 1.0f);
    c.finPass = Clamp(IniF(S, "FinishPass", 1.2f), 0.2f, 5.0f);   // s (real) the shot from the line
    c.finWide = Clamp(IniF(S, "FinishWide", 0.8f), 0.2f, 5.0f);   // s the wide shot before the time comes back
    c.finOut = Clamp(IniF(S, "FinishOut", 0.9f), 0.05f, 3.0f);    // s the time back (on the wide shot, still pulling away)
    c.finFlash = Clamp(IniF(S, "FinishFlash", 0.5f), 0.0f, 1.0f);
    c.finLook = Clamp(IniF(S, "FinishLook", 0.35f), 0.0f, 1.0f);
    // 1.1.1-dev.7: a near miss (the game's count of them: the nitrous block +0x9C, oncoming +0xB4): a quick punch in
    // (the view narrower) and a flash at the frame's edges
    c.nmOn = IniI(S, "NearMiss", 1);
    c.nmFov = Clamp(IniF(S, "NearMissFov", -4.0f), -20.0f, 20.0f);
    c.nmTime = Clamp(IniF(S, "NearMissTime", 0.3f), 0.08f, 1.5f);   // (1.1.1-dev.9: s to the push's peak; it settles in ~5x that)
    c.nmFlash = Clamp(IniF(S, "NearMissFlash", 0.0f), 0.0f, 1.0f);   // (1.1.1-dev.8: off: the user: it distracts)
    c.nmIn = Clamp(IniF(S, "NearMissIn", 0.35f), 0.05f, 2.0f);     // 1.1.1-dev.10: s the swing out (eased: no start jolt)
    c.nmHold = Clamp(IniF(S, "NearMissHold", 0.1f), 0.0f, 2.0f);   // s held
    c.nmOut = Clamp(IniF(S, "NearMissOut", 0.8f), 0.05f, 3.0f);    // s back (eased)
    c.nmSoft = Clamp(IniF(S, "NearMissSoft", 0.08f), 0.0f, 0.5f);  // s extra smoothing of the sum
    c.nmShift = Clamp(IniF(S, "NearMissShift", 0.4f), 0.0f, 3.0f);   // m the camera dodges away from the passed car
    c.nmRoll = Clamp(IniF(S, "NearMissRoll", 3.0f), -15.0f, 15.0f);  // deg it leans (minus: the other way)
    c.nmOncoming = Clamp(IniF(S, "NearMissOncoming", 1.5f), 0.0f, 3.0f);
    c.idleBlock = IniI(S, "IdleBlockGame", 1);
    c.idleHideHud = IniI(S, "IdleHideHud", 1);
    c.bbPhysics = IniI(S, "BillboardPhysics", 0);   // 1.1.1-dev.5: also the guess by the speed lost in flight (off: it missed real smashes, ~2 m/s at 36 m/s)
    c.bbSlowIn = Clamp(IniF(S, "BillboardSlowIn", 0.4f), 0.05f, 2.0f);     // s, time down to BillboardScale (slower toward the end)
    c.bbScale = Clamp(IniF(S, "BillboardScale", 0.4f), 0.05f, 1.0f);
    c.bbEase = Clamp(IniF(S, "BillboardEase", 2.0f), 1.0f, 5.0f);          // the slow-down's curve (1 even, 2+ stronger at the end)
    c.bbHold = Clamp(IniF(S, "BillboardHold", 0.2f), 0.0f, 3.0f);          // s held slow after it
    c.bbOut = Clamp(IniF(S, "BillboardOut", 0.2f), 0.05f, 2.0f);           // s back to normal (smooth)
    c.bbFovTime = Clamp(IniF(S, "BillboardFovTime", 0.6f), 0.05f, 3.0f);   // s the view widens and the camera eases off
    c.bbFov = Clamp(IniF(S, "BillboardFov", 8.0f), -20.0f, 30.0f);         // deg wider
    c.bbBack = Clamp(IniF(S, "BillboardBack", 1.0f), -3.0f, 6.0f);         // m back
    c.bbUp = Clamp(IniF(S, "BillboardUp", 0.5f), -2.0f, 4.0f);             // m up
    c.bbRoll = Clamp(IniF(S, "BillboardRoll", 2.5f), 0.0f, 15.0f);         // deg tilt (sides alternate)
    c.bbShake = Clamp(IniF(S, "BillboardShake", 0.4f), 0.0f, 2.0f);        // the hit's jolt (as a landing's)
    c.bbFlash = Clamp(IniF(S, "BillboardFlash", 0.25f), 0.0f, 1.0f);       // a short white flash at the hit (with NewLook)
    c.bbLook = Clamp(IniF(S, "BillboardLook", 0.25f), 0.0f, 1.0f);         // the photo look while slow (with NewLook)
    c.bbMinSpeed = Clamp(IniF(S, "BillboardMinSpeed", 15.0f), 3.0f, 80.0f);   // m/s at least
    c.bbMinDrop = Clamp(IniF(S, "BillboardMinDrop", 2.5f), 0.5f, 20.0f);      // m/s lost in flight at least (and 7 % of the speed)
    c.bbCooldown = Clamp(IniF(S, "BillboardCooldown", 3.0f), 0.0f, 60.0f);                           // 1.1.1-dev.3: NewLook leaves out the game's crash frame ("CRASH" text, bars) while the crash lasts (DroneCam_GetCrashPhoto)
    c.cpHoldMax = Clamp(IniF(S, "CrashPhotoHoldMax", 3.0f), 0.0f, 30.0f);   // s, the most the rest is hurried (then the game's camera)
    c.crashMinDist = Clamp(IniF(S, "CrashMinDist", 4.0f), 1.5f, 15.0f);
    c.crashTestKey = IniI(S, "CrashTestKey", VK_F2);
    c.crashModeKey = IniI(S, "CrashModeKey", VK_F4);
    c.crashHook = IniI(S, "CrashHook", 1);
    c.crashTelemetry = IniI(S, "CrashTelemetry", 0);
    c.crashBlockInput = IniI(S, "CrashBlockInput", 1);
    c.crashCutscenes = IniI(S, "CrashCutscenes", 0);
    c.crashHold = Clamp(IniF(S, "CrashHold", 1.0f), 0.0f, 5.0f);
    c.crashBrake = Clamp(IniF(S, "CrashBrake", 1.0f), 0.05f, 5.0f);
    c.crashMaxDist = Clamp(IniF(S, "CrashMaxDist", 60.0f), 10.0f, 200.0f);
    c.cameraProbe = IniI(S, "CameraProbe", 0);
    c.pursuitProbe = IniI(S, "PursuitProbe", 0);
    c.copScene = IniI(S, "CopScene", 1);
    c.copSlowMo = Clamp(IniF(S, "CopSlowMo", 0.3f), 0.05f, 1.0f);
    c.copSceneTime = Clamp(IniF(S, "CopSceneTime", 2.8f), 1.5f, 8.0f);
    c.copMaxDist = Clamp(IniF(S, "CopMaxDist", 60.0f), 5.0f, 300.0f);
    c.copFov = Clamp(IniF(S, "CopFov", -8.0f), -40.0f, 20.0f);
    c.copIn = Clamp(IniF(S, "CopSlowIn", 0.55f), 0.1f, 3.0f);
    c.copOut = Clamp(IniF(S, "CopSlowOut", 0.8f), 0.1f, 3.0f);
    c.copRise = Clamp(IniF(S, "CopRise", 1.2f), 0.0f, 6.0f);
    c.copBack = Clamp(IniF(S, "CopBack", 1.5f), -3.0f, 8.0f);
    c.copAim = Clamp(IniF(S, "CopAim", 0.8f), 0.0f, 1.0f);
    c.copCooldown = Clamp(IniF(S, "CopCooldown", 30.0f), 0.0f, 300.0f);
    c.crashZoomStart = IniF(S, "CrashZoomStart", 0.3f);
    c.crashZoomInFrac = Clamp(IniF(S, "CrashZoomInFrac", 0.6f), 0.1f, 0.98f);
    c.crashZoomHoldFrac = Clamp(IniF(S, "CrashZoomHoldFrac", 0.25f), 0.0f, 0.98f - c.crashZoomInFrac);
    c.crashLookDelay = Clamp(IniF(S, "CrashLookDelay", 0.4f), 0.0f, 3.0f);
    c.crashAimSmooth = Clamp(IniF(S, "CrashAimSmooth", 0.18f), 0.01f, 2.0f);
    c.crashBank = IniF(S, "CrashBank", 0.25f);
    c.crashApproach = Clamp(IniF(S, "CrashApproach", 2.6f), 0.1f, 5.0f);
    c.crashReturn = Clamp(IniF(S, "CrashReturn", 2.0f), 0.1f, 5.0f);
    c.crashTurnRate = Clamp(IniF(S, "CrashTurnRate", 130.0f), 20.0f, 1000.0f) * kDeg;
    c.crashTurnAccel = Clamp(IniF(S, "CrashTurnAccel", 300.0f), 20.0f, 5000.0f) * kDeg;
    c.crashArc = Clamp(IniF(S, "CrashArc", 0.7f), 0.0f, 1.0f);
    c.crashViewDist = Clamp(IniF(S, "CrashViewDist", 6.0f), 2.0f, 30.0f);
    c.crashViewHeight = IniF(S, "CrashViewHeight", 1.4f);
    c.crashFov = IniF(S, "CrashFov", -14.0f);
    c.minCarDistance = IniF(S, "MinCarDistance", 4.0f);
    c.driftLookahead = IniF(S, "DriftLookahead", 0.12f);
    c.editBurnoutKey = IniI(S, "EditBurnoutKey", VK_F11);
    c.telemetrySeconds = Clamp(IniF(S, "TelemetrySeconds", 20.0f), 1.0f, 120.0f);
    c.restoreGameMatrix = IniI(S, "RestoreGameMatrix", 1);
    c.logLevel = IniI(S, "LogLevel", 1);
    c.logEvery = IniF(S, "LogEvery", 2.0f);
    c.minSpeed = IniF(S, "MinSpeed", 4.0f);
    c.minChaseDist = IniF(S, "MinChaseDist", 2.5f);
    c.headingSearch = IniI(S, "HeadingSearch", 0);
    c.driftMinSpeed = IniF(S, "DriftMinSpeed", 9.0f);
    c.driftFullSpeed = IniF(S, "DriftFullSpeed", 13.0f);
    c.driftSlipStart = IniF(S, "DriftSlipStart", 8.0f);
    c.driftSlipFull = IniF(S, "DriftSlipFull", 25.0f);
    c.proxySlipStart = IniF(S, "ProxySlipStart", 3.0f);
    c.proxySlipFull = IniF(S, "ProxySlipFull", 12.0f);
    c.driftSideSign = IniF(S, "DriftSideSign", 1.0f) < 0 ? -1.0f : 1.0f;
    c.driftFollow = IniF(S, "DriftFollow", 0.2f);
    c.burnoutEnabled = IniI(S, "BurnoutEnabled", 1);
    c.burnoutDelay = IniF(S, "BurnoutDelay", 1.2f);
    c.burnoutMaxSpeed = IniF(S, "BurnoutMaxSpeed", 1.5f);
    c.burnoutExitSpeed = IniF(S, "BurnoutExitSpeed", 3.0f);
    c.smoothBurnoutIn = IniF(S, "SmoothBurnoutIn", 0.9f);
    c.smoothBurnoutOut = IniF(S, "SmoothBurnoutOut", 0.5f);
    IniKeys("GasKeys", "0x41", c.gasKeys);
    IniKeys("BrakeKeys", "0x5A", c.brakeKeys);
    c.padTrigger = IniI(S, "PadTrigger", 60);
    c.accelRef = IniF(S, "AccelRef", 8.0f);
    c.accelPull = IniF(S, "AccelPull", 0.06f);
    c.speedRef = IniF(S, "SpeedRef", 70.0f);
    c.speedPull = IniF(S, "SpeedPull", 0.03f);
    c.fovSpeed = IniF(S, "FovSpeed", 2.2f);
    c.fovAccel = IniF(S, "FovAccel", 2.4f);
    c.fovMaxExtra = IniF(S, "FovMaxExtra", 20.0f);
    c.brakeRef = IniF(S, "BrakeRef", 12.0f);
    c.brakePull = IniF(S, "BrakePull", 0.06f);
    c.brakeMinSpeed = IniF(S, "BrakeMinSpeed", 8.0f);
    c.fovBrake = IniF(S, "FovBrake", 1.5f);
    IniKeys("NitroKeys", "0xA0", c.nitroKeys);
    c.padNitroButtons = IniI(S, "PadNitroButtons", 0x1000);
    c.nitroMinAccel = IniF(S, "NitroMinAccel", 0.8f);
    c.nitroPull = IniF(S, "NitroPull", 0.08f);
    c.fovNitro = IniF(S, "FovNitro", 5.0f);
    c.nitroShake = IniF(S, "NitroShake", 0.008f);
    c.smoothNitroIn = IniF(S, "SmoothNitroIn", 0.25f);
    c.smoothNitroOut = IniF(S, "SmoothNitroOut", 0.70f);
    c.nitroFx = IniI(S, "NitroFx", 1);
    c.nitroFxBlue = Clamp(IniF(S, "NitroFxBlue", 0.5f), 0.0f, 1.0f);
    c.nitroFxDesat = Clamp(IniF(S, "NitroFxDesat", 0.6f), 0.0f, 1.0f);
    c.nitroFxContrast = Clamp(IniF(S, "NitroFxContrast", 0.25f), 0.0f, 1.0f);
    c.nitroFxVignette = Clamp(IniF(S, "NitroFxVignette", 0.4f), 0.0f, 1.0f);
    c.nitroFxIn = Clamp(IniF(S, "NitroFxIn", 1.5f), 0.05f, 10.0f);
    c.nitroFxOut = Clamp(IniF(S, "NitroFxOut", 0.8f), 0.05f, 10.0f);
    c.nitroDolly = IniI(S, "NitroDolly", 1);
    c.nitroDollyFov = Clamp(IniF(S, "NitroDollyFov", 18.0f), 0.0f, 60.0f);
    c.nitroDollyIn = Clamp(IniF(S, "NitroDollyIn", 1.2f), 0.05f, 10.0f);
    c.nitroDollyOut = Clamp(IniF(S, "NitroDollyOut", 0.8f), 0.05f, 10.0f);
    c.nitroPunchPower = Clamp(IniF(S, "NitroPunchPower", 1.35f), 0.5f, 2.0f);
    c.nitroPunchIn = Clamp(IniF(S, "NitroPunchIn", 0.3f), 0.05f, 3.0f);
    c.nitroPunchDelay = Clamp(IniF(S, "NitroPunchDelay", 0.4f), 0.0f, 2.0f);
    c.nitroCurve = Clamp(IniF(S, "NitroCurve", 1.4f), 1.0f, 4.0f);
    c.speedShake = Clamp(IniF(S, "SpeedShakeCm", 1.2f), 0.0f, 20.0f) * 0.01f;   // (0.41: in cm)
    c.speedShakeRot = Clamp(IniF(S, "SpeedShakeRot", 0.25f), 0.0f, 5.0f);
    c.speedShakeFrom = Clamp(IniF(S, "SpeedShakeFrom", 150.0f), 0.0f, 500.0f);
    c.speedShakeFull = Clamp(IniF(S, "SpeedShakeFull", 300.0f), c.speedShakeFrom + 10.0f, 600.0f);
    c.nitroBuzz = Clamp(IniF(S, "NitroBuzzCm", 1.0f), 0.0f, 20.0f) * 0.01f;
    c.nitroBuzzRot = Clamp(IniF(S, "NitroBuzzRot", 0.3f), 0.0f, 5.0f);
    c.impactShake = Clamp(IniF(S, "ImpactShakeCm", 25.0f), 0.0f, 200.0f) * 0.01f;
    c.impactShakeRot = Clamp(IniF(S, "ImpactShakeRot", 3.0f), 0.0f, 20.0f);
    c.impactTime = Clamp(IniF(S, "ImpactTime", 0.5f), 0.1f, 3.0f);
    c.impactFlash = Clamp(IniF(S, "ImpactFlash", 0.5f), 0.0f, 1.0f);
    c.impactMinDrop = Clamp(IniF(S, "ImpactMinDrop", 5.0f), 1.0f, 40.0f);
    c.idleCam = IniI(S, "IdleCam", 1);
    c.idleCamAfter = Clamp(IniF(S, "IdleCamAfter", 30.0f), 5.0f, 600.0f);
    c.idleShotTime = Clamp(IniF(S, "IdleShotTime", 7.0f), 2.0f, 30.0f);
    c.idleHeight = Clamp(IniF(S, "IdleHeight", 1.0f), 0.1f, 3.0f);
    c.idleDist = Clamp(IniF(S, "IdleDistance", 1.0f), 0.3f, 3.0f);
    c.idleFov = Clamp(IniF(S, "IdleFov", 0.0f), -40.0f, 40.0f);
    c.idleLook = Clamp(IniF(S, "IdleLookHeight", 0.0f), -1.5f, 2.0f);
    c.tailTrails = IniI(S, "TailTrails", 1);
    c.trailTime = Clamp(IniF(S, "TrailLength", 6.0f), 0.5f, 80.0f);   // (0.49: a length in m, not a time: anything beyond
    // the camera's own distance is behind it, so a time in s changed nothing seen)
    c.trailBright = Clamp(IniF(S, "TrailBright", 4.0f), 0.0f, 30.0f);
    c.trailWidth = Clamp(IniF(S, "TrailLightWidth", 0.3f), 0.02f, 1.5f);
    c.trailTall = Clamp(IniF(S, "TrailLightTall", 0.07f), 0.01f, 1.0f);
    c.trailPerSide = IniI(S, "TrailLightsPerSide", 1) >= 2 ? 2 : 1;
    c.trailGap = Clamp(IniF(S, "TrailLightPairGap", 0.24f), 0.0f, 1.0f);
    c.trailAfter = Clamp(IniF(S, "TrailAfter", 0.6f), 0.0f, 5.0f);
    c.trailDelay = Clamp(IniF(S, "TrailDelay", 0.0f), 0.0f, 5.0f);
    c.trailFadeIn = Clamp(IniF(S, "TrailFadeIn", 0.15f), 0.0f, 5.0f);
    c.trailFadeOut = Clamp(IniF(S, "TrailFadeOut", 0.3f), 0.0f, 5.0f);
    c.trailBack = Clamp(IniF(S, "TrailLightRear", 2.3f), -1.0f, 5.0f);
    c.trailSide = Clamp(IniF(S, "TrailLightApart", 0.68f), 0.0f, 1.5f);
    c.trailHeight = Clamp(IniF(S, "TrailLightUp", 0.68f), -1.0f, 3.0f);
    if (g_carId) {   // (0.55: this car's own, where set)
        char cs[24]; CarSection(cs, sizeof(cs));
        c.trailWidth = Clamp(IniF(cs, "TrailLightWidth", c.trailWidth), 0.02f, 1.5f);
        c.trailTall = Clamp(IniF(cs, "TrailLightTall", c.trailTall), 0.01f, 1.0f);
        c.trailPerSide = IniF(cs, "TrailLightsPerSide", (float)c.trailPerSide) >= 1.5f ? 2 : 1;
        c.trailGap = Clamp(IniF(cs, "TrailLightPairGap", c.trailGap), 0.0f, 1.0f);
        c.trailBack = Clamp(IniF(cs, "TrailLightRear", c.trailBack), -1.0f, 5.0f);
        c.trailSide = Clamp(IniF(cs, "TrailLightApart", c.trailSide), 0.0f, 1.5f);
        c.trailHeight = Clamp(IniF(cs, "TrailLightUp", c.trailHeight), -1.0f, 3.0f);
    }
    if (c.brakeRef < 0.1f) c.brakeRef = 0.1f;
    c.fixedStep = IniF(S, "FixedStep", 60.0f);
    if (c.fixedStep > 0.0f) c.fixedStep = Clamp(c.fixedStep, 20.0f, 240.0f);
    c.velWindow = Clamp(IniF(S, "VelWindow", 0.12f), 0.02f, 0.5f);
    c.accelWindow = Clamp(IniF(S, "AccelWindow", 0.25f), 0.05f, 0.5f);
    c.smoothAccel = IniF(S, "SmoothAccel", 0.35f);
    c.smoothDriftIn = IniF(S, "SmoothDriftIn", 0.15f);
    c.smoothDriftOut = IniF(S, "SmoothDriftOut", 0.25f);
    c.smoothCam = IniF(S, "SmoothCam", 0.45f);
    c.smoothFov = IniF(S, "SmoothFov", 0.45f);
    c.smoothToggle = IniF(S, "SmoothToggle", 0.50f);
    c.lookahead = IniF(S, "Lookahead", 0.06f);
    c.floatAmp = IniF(S, "Float", 0.02f);
    c.maxExtraOffset = IniF(S, "MaxExtraOffset", 2.5f);
    c.editJumpKey = IniI(S, "EditJumpKey", VK_F6);
    c.freeCamKey = IniI(S, "FreeCamKey", VK_OEM_7);       // the ' key
    c.freeCamMouse = IniI(S, "FreeCamMouse", 1);
    c.freeCamKeepActive = IniI(S, "FreeCamKeepActive", 1);
    c.freeCamSpeed = IniF(S, "FreeCamSpeed", 12.0f);
    c.freeCamMouseSens = IniF(S, "FreeCamMouseSens", 0.05f);
    c.freeCamSmooth = Clamp(IniF(S, "FreeCamSmooth", 0.25f), 0.0f, 3.0f);   // (1.1.0: the photo camera glides, s)
    c.freeCamGlide = IniI(S, "FreeCamGlide", 0);          // (1.1.0: 0 plain, as before; 1 it glides)
    c.freeCamFollow = IniI(S, "FreeCamFollow", 0);        // (carried with the car)
    c.freeCamTime = Clamp(IniF(S, "FreeCamTime", 1.0f), 0.02f, 1.0f);   // (the game's speed when not stopped)
    c.freeCamFreeze = Clamp(IniF(S, "FreeCamFreeze", 0.0005f), 0.0f, 0.1f);   // (1.1.0 dev.3: the game's speed when stopped: at 0 the game draws no new picture)
    c.freeCamPhoto = IniI(S, "FreeCamPhoto", 1);          // (the photo mode: time stopped at once; NewLook's panel, effects)
    c.freeCamStream = IniI(S, "FreeCamStream", 1);        // (1.1.0-dev.8: the world streams around the free camera, not the car)
    c.freeCamMouseEven = IniI(S, "FreeCamMouseEven", 1);  // (1.1.0-dev.8: the mouse spread evenly over the 60 Hz steps: no judder above 60 fps)
    IniKeys("HandbrakeKeys", "0x20", c.handbrakeKeys);
    c.padHandbrakeButtons = IniI(S, "PadHandbrakeButtons", 0x4000);
    c.handbrakeBoost = Clamp(IniF(S, "HandbrakeBoost", 0.5f), 0.1f, 1.0f);
    c.handbrakeMemory = IniF(S, "HandbrakeMemory", 0.6f);
    c.proxyLagComp = IniI(S, "ProxyLagComp", 1);
    c.proxyCamLag = Clamp(IniF(S, "ProxyCamLag", 0.20f), 0.0f, 0.6f);
    c.droneEnabled = IniI(S, "DroneEnabled", 1);
    c.droneFreq = Clamp(IniF(S, "DroneFreq", 0.8f), 0.05f, 10.0f);
    c.droneDamping = Clamp(IniF(S, "DroneDamping", 0.65f), 0.1f, 3.0f);
    c.droneVelMatch = Clamp(IniF(S, "DroneVelMatch", 0.97f), 0.0f, 1.0f);
    c.droneMaxLag = Clamp(IniF(S, "DroneMaxLag", 4.0f), 0.1f, 30.0f);
    c.droneVertFreq = Clamp(IniF(S, "DroneVertFreq", 0.5f), 0.05f, 10.0f);
    c.droneVertVelMatch = Clamp(IniF(S, "DroneVertVelMatch", 0.80f), 0.0f, 1.0f);
    c.droneVertUp = Clamp(IniF(S, "DroneVertUp", 1.0f), 0.0f, 5.0f);
    c.droneVertDown = Clamp(IniF(S, "DroneVertDown", 0.3f), 0.0f, 5.0f);
    c.droneAimSmooth = IniF(S, "DroneAimSmooth", 0.12f);
    c.droneBank = IniF(S, "DroneBank", 0.25f);
    c.droneBankMax = IniF(S, "DroneBankMax", 6.0f);
    c.droneBankSmooth = IniF(S, "DroneBankSmooth", 0.40f);
    c.droneTurb = IniF(S, "DroneTurbulence", 0.04f);
    c.droneTurbRot = IniF(S, "DroneTurbulenceRot", 0.2f);
    c.droneMinHeight = IniF(S, "DroneMinHeight", -0.45f);
    c.dronePilot = Clamp(IniF(S, "DronePilot", 0.0f), 0.0f, 1.0f);
    c.pilotOrbitLag = Clamp(IniF(S, "PilotOrbitLag", 0.7f), 0.05f, 3.0f);
    c.pilotCatchUp = Clamp(IniF(S, "PilotCatchUp", 0.5f), 0.1f, 3.0f);
    c.pilotLeash = Clamp(IniF(S, "PilotLeash", 3.0f), 0.5f, 30.0f);
    c.pilotMaxAccel = Clamp(IniF(S, "PilotMaxAccel", 25.0f), 2.0f, 80.0f);
    c.pilotResponse = Clamp(IniF(S, "PilotResponse", 0.30f), 0.02f, 1.5f);
    c.pilotAimLag = Clamp(IniF(S, "PilotAimLag", 0.25f), 0.02f, 1.5f);
    c.pilotTurnRate = Clamp(IniF(S, "PilotTurnRate", 150.0f), 20.0f, 720.0f);
    c.pilotMaxOff = Clamp(IniF(S, "PilotMaxOff", 10.0f), 2.0f, 40.0f);
    c.jumpEnabled = IniI(S, "JumpEnabled", 1);
    c.jumpAccel = IniF(S, "JumpAccel", -8.0f);
    c.jumpMinTime = IniF(S, "JumpMinTime", 0.25f);
    c.jumpLoose = Clamp(IniF(S, "JumpLoose", 0.75f), 0.05f, 1.0f);
    c.jumpLandKick = IniF(S, "JumpLandKick", 0.12f);
    c.jumpLandShake = Clamp(IniF(S, "JumpLandShake", 0.6f), 0.0f, 3.0f);   // 1.1.0-dev.5
    c.jumpFov = Clamp(IniF(S, "JumpFov", 4.0f), -20.0f, 30.0f);
    c.vertAccelUp = Clamp(IniF(S, "VertAccelUp", 10.0f), 0.0f, 200.0f);
    c.vertAccelDown = Clamp(IniF(S, "VertAccelDown", 20.0f), 0.0f, 200.0f);
    c.roadShake = Clamp(IniF(S, "RoadShakeCm", 0.5f), 0.0f, 10.0f) * 0.01f;
    c.jumpVertRoom = Clamp(IniF(S, "JumpVertRoom", 2.5f), 0.0f, 8.0f);   // 1.1.0-dev.6
    c.smoothJumpIn = IniF(S, "SmoothJumpIn", 0.30f);
    c.smoothJumpOut = IniF(S, "SmoothJumpOut", 0.80f);
    Pose jd = { -15.0f, 0.5f, 5.2f, 0.5f, 0.0f, 6.0f, 0.9f };
    c.jump = IniPose("JumpPose", jd);
    Pose dr = { 0.0f, -0.3f, 0.0f, 0.0f, 2.5f, 2.0f, -0.6f };
    Pose bd = { 145.0f, -0.35f, 4.3f, -0.25f, 0.0f, 6.0f, 0.0f };
    c.driftRight = IniPose("DriftPoseRight", dr);
    c.driftLeft = IniPose("DriftPoseLeft", Mirror(dr));
    c.burnout = IniPose("BurnoutPose", bd);
    if (c.driftSlipFull <= c.driftSlipStart) c.driftSlipFull = c.driftSlipStart + 1.0f;
    if (c.proxySlipFull <= c.proxySlipStart) c.proxySlipFull = c.proxySlipStart + 1.0f;
    if (c.driftFullSpeed <= c.driftMinSpeed) c.driftFullSpeed = c.driftMinSpeed + 1.0f;
    if (c.accelRef < 0.1f) c.accelRef = 0.1f;
    if (c.speedRef < 1.0f) c.speedRef = 1.0f;
}

// ---------------------------------------------------------------- filters

static float Smooth(float cur, float target, float dt, float tau)
{
    if (tau <= 1e-4f) return target;
    return cur + (target - cur) * (1.0f - expf(-dt / tau));
}

static float SmoothStep(float e0, float e1, float x)
{
    float t = Clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// Critically damped spring (Game Programming Gems 4, "Critically Damped Ease-In/Ease-Out").
struct Spring {
    float x, v;
    void Reset(float to) { x = to; v = 0.0f; }
    float Step(float to, float smoothTime, float dt)
    {
        if (smoothTime < 1e-3f) { x = to; v = 0.0f; return x; }
        float omega = 2.0f / smoothTime;
        float k = omega * dt;
        float e = 1.0f / (1.0f + k + 0.48f * k * k + 0.235f * k * k * k);
        float change = x - to;
        float temp = (v + omega * change) * dt;
        v = (v - omega * temp) * e;
        x = to + (change + temp) * e;
        return x;
    }
};

// Time-stamped history, used to differentiate over a fixed window instead of one frame.
struct History {
    enum { N = 256 };
    double t[N];
    V3 p[N];
    float s[N], yaw[N], vy[N];
    int head, count;
    void Clear() { head = 0; count = 0; }
    void Push(double time, V3 pos, float speed, float velYaw, float vertSpeed)
    {
        head = (head + 1) % N;
        t[head] = time; p[head] = pos; s[head] = speed; yaw[head] = velYaw; vy[head] = vertSpeed;
        if (count < N) ++count;
    }
    // Newest sample at least `window` seconds older than the newest one; -1 if none.
    int Older(double window) const
    {
        for (int i = 1; i < count; ++i) {
            int j = (head - i + N) % N;
            if (t[head] - t[j] >= window) return j;
        }
        return -1;
    }
};

// ---------------------------------------------------------------- input

typedef struct { WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } PadGamepad;
typedef struct { DWORD packet; PadGamepad pad; } PadState;
typedef DWORD (WINAPI* XInputGetStateFn)(DWORD, PadState*);
static XInputGetStateFn g_xinput;

static void LoadXInput()
{
    const char* dlls[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
    for (int i = 0; i < 3 && !g_xinput; ++i) {
        HMODULE h = LoadLibraryA(dlls[i]);
        if (h) g_xinput = (XInputGetStateFn)GetProcAddress(h, "XInputGetState");
    }
}

static bool AnyKeyDown(const int* keys)
{
    for (int i = 0; i < 4; ++i)
        if (keys[i] && (GetAsyncKeyState(keys[i]) & 0x8000)) return true;
    return false;
}

static bool KeyDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

static bool KeyPressed(int vk, bool& wasDown)
{
    bool down = KeyDown(vk);
    bool pressed = down && !wasDown;
    wasDown = down;
    return pressed;
}

static bool GameIsForeground()
{
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

static PadGamepad g_pad;   // first connected gamepad, zero if none

static void ReadPad()
{
    static bool tried;
    if (!tried) { tried = true; LoadXInput(); Log("xinput: %s", g_xinput ? "loaded" : "not available"); }
    memset(&g_pad, 0, sizeof(g_pad));
    if (!g_xinput) return;
    for (DWORD i = 0; i < 4; ++i) {
        PadState st;
        if (g_xinput(i, &st) == ERROR_SUCCESS) { g_pad = st.pad; return; }
    }
}

// Gas and brake held together (keyboard or gamepad).
static bool BurnoutInput()
{
    const Config& c = g_cfg;
    if (AnyKeyDown(c.gasKeys) && AnyKeyDown(c.brakeKeys)) return true;
    return g_pad.rt > c.padTrigger && g_pad.lt > c.padTrigger;
}

static bool HandbrakeInput()
{
    const Config& c = g_cfg;
    return AnyKeyDown(c.handbrakeKeys) || (c.padHandbrakeButtons && (g_pad.buttons & c.padHandbrakeButtons));
}

// 0.37: the game's own nitrous: [[0x10EDAD0] + 8] (the world) + 0x264E0, per player 0xC8: +0x20 the amount (0..100),
// +0x7C its state: 0 not burning, 1 burning, 2 the nitrous punch ("InOverdrive", the instant kind). From the HUD's
// NitrousViewModel (filled at 0x6634F0). -1: not found
static int NitroGameState(float* amount)
{
    DWORD g = 0, w = 0;
    int st = -1;
    float a = 0;
    if (!SafeRead((void*)0x10EDAD0, &g, 4) || !g || !SafeRead((void*)(g + 8), &w, 4) || !w) return -1;
    if (!SafeRead((void*)(w + 0x264E0 + 0x7C), &st, 4) || st < 0 || st > 8) return -1;
    SafeRead((void*)(w + 0x264E0 + 0x20), &a, 4);
    if (amount) *amount = a;
    return st;
}
static bool NitroInput()
{
    const Config& c = g_cfg;
    return AnyKeyDown(c.nitroKeys) || (c.padNitroButtons && (g_pad.buttons & c.padNitroButtons));
}

// ---------------------------------------------------------------- telemetry

struct TelemetryRow {
    float t, dt, tx, ty, tz, px, py, pz, ex, ey, ez;
    float speed, accel, velYaw, camYaw, carYaw, slip, drift, side, burn, brake, nitro, ay, jump, droneDev, bank;
    float dyaw, dh, dd, origFov, fov, master;
    int heading, edit;
};

static TelemetryRow* g_tel;
static int g_telCap, g_telCount;
static bool g_telActive;
static double g_telStart;

static void TelemetryStart(double now)
{
    int cap = (int)(g_cfg.telemetrySeconds * 400.0f);
    if (!g_tel || cap > g_telCap) {
        free(g_tel);
        g_tel = (TelemetryRow*)malloc(sizeof(TelemetryRow) * cap);
        g_telCap = g_tel ? cap : 0;
    }
    g_telCount = 0;
    g_telActive = g_tel != NULL;
    g_telStart = now;
    Log("telemetry: recording %.0f s", g_cfg.telemetrySeconds);
}

static void TelemetryFlush()
{
    g_telActive = false;
    char path[MAX_PATH];
    SYSTEMTIME st; GetLocalTime(&st);
    _snprintf(path, MAX_PATH, "%s_%02d%02d%02d.csv", g_csvPath, st.wHour, st.wMinute, st.wSecond);
    FILE* f = fopen(path, "w");
    if (!f) { Log("telemetry: cannot write %s", path); return; }
    fputs("t,dt,tx,ty,tz,px,py,pz,ex,ey,ez,speed,accel,vel_yaw,cam_yaw,car_yaw,slip_deg,drift,side,burn,brake,nitro,ay,jump,drone_dev,bank_deg,"
          "dyaw_deg,dh,dd,orig_fov,fov,master,heading_found,edit\n", f);
    for (int i = 0; i < g_telCount; ++i) {
        const TelemetryRow& r = g_tel[i];
        fprintf(f, "%.4f,%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.3f,%.3f,%.2f,"
                   "%.2f,%.3f,%.3f,%.2f,%.2f,%.2f,%d,%d\n",
            r.t, r.dt, r.tx, r.ty, r.tz, r.px, r.py, r.pz, r.ex, r.ey, r.ez, r.speed, r.accel,
            r.velYaw, r.camYaw, r.carYaw, r.slip, r.drift, r.side, r.burn, r.brake, r.nitro, r.ay, r.jump, r.droneDev, r.bank,
            r.dyaw, r.dh, r.dd, r.origFov, r.fov, r.master, r.heading, r.edit);
    }
    fclose(f);
    Log("telemetry: %d frames written to %s", g_telCount, path);
}

// ---------------------------------------------------------------- traffic

// The game's script functions StopTraffic / StartTraffic (registered by name, found in the
// decrypted code) are thin wrappers:
//   mov eax,[esp+4]; push eax; call <check>; mov ecx,[Global]; add esp,4; add ecx,Offset; call Method
// and each Method only posts a message to the game's message queue (it never uses `this`):
//   sub esp,8; mov ecx,[Queue]; lea eax,[esp]; push eax; add ecx,10h; mov [esp+4],<type>; ... call Post
// We read every address from those bytes, so a different build fails the check instead of
// calling the wrong thing.
struct TrafficApi {
    unsigned long* global;
    unsigned long offset;
    unsigned long* queue;
    void* stop;
    void* start;
    bool ready, off;
};

// Checks a Method's bytes and returns the queue global it posts to.
static bool ParseTrafficMethod(void* method, unsigned char type, unsigned long** queue)
{
    unsigned char b[24];
    if (!SafeRead(method, b, sizeof(b))) return false;
    static const unsigned char head[] = { 0x83, 0xEC, 0x08, 0x8B, 0x0D };
    static const unsigned char mid[] = { 0x8D, 0x04, 0x24, 0x50, 0x83, 0xC1, 0x10, 0xC7, 0x44, 0x24, 0x04 };
    if (memcmp(b, head, sizeof(head)) != 0 || memcmp(b + 9, mid, sizeof(mid)) != 0 || b[20] != type) return false;
    *queue = *(unsigned long**)(b + 5);
    return true;
}
static TrafficApi g_traffic;

static bool ParseTrafficWrapper(unsigned char* w, unsigned long** global, unsigned long* offset, void** method)
{
    unsigned char b[30];
    if (!SafeRead(w, b, sizeof(b))) return false;
    static const unsigned char head[] = { 0x8B, 0x44, 0x24, 0x04, 0x50, 0xE8 };
    if (memcmp(b, head, sizeof(head)) != 0) return false;
    if (b[10] != 0x8B || b[11] != 0x0D || b[16] != 0x83 || b[17] != 0xC4 || b[18] != 0x04 ||
        b[19] != 0x81 || b[20] != 0xC1 || b[25] != 0xE8) return false;
    *global = *(unsigned long**)(b + 12);
    *offset = *(unsigned long*)(b + 21);
    *method = w + 30 + *(long*)(b + 26);
    return true;
}

static void Traffic_Init(unsigned char* base)
{
    unsigned long *g1, *g2, o1, o2;
    void *stop, *start;
    // RVAs of the StopTraffic / StartTraffic script wrappers in NFS13.exe 1.5.0.0 (Steam)
    if (!ParseTrafficWrapper(base + 0x278240, &g1, &o1, &stop) ||
        !ParseTrafficWrapper(base + 0x2782A0, &g2, &o2, &start) || g1 != g2 || o1 != o2) {
        Log("traffic: script wrappers not recognised, traffic key disabled");
        return;
    }
    unsigned long *q1, *q2;
    if (!ParseTrafficMethod(stop, 0x06, &q1) || !ParseTrafficMethod(start, 0x0A, &q2) || q1 != q2) {
        Log("traffic: stop/start methods not recognised, traffic key disabled");
        return;
    }
    g_traffic.global = g1; g_traffic.offset = o1; g_traffic.queue = q1;
    g_traffic.stop = stop; g_traffic.start = start;
    g_traffic.ready = true;
    Log("traffic: queue [%p], stop %p, start %p", q1, stop, start);
}

typedef void (__thiscall* TrafficMethod)(void* self);

// Must run on the game thread (it does: called from the camera update).
static bool Traffic_Set(bool off)
{
    if (!g_traffic.ready) return false;
    unsigned long queue = 0, mgr = 0;
    if (!SafeRead(g_traffic.queue, &queue, 4) || !queue) { Log("traffic: message queue not created yet"); return false; }
    SafeRead(g_traffic.global, &mgr, 4);
    void* self = (void*)(mgr + g_traffic.offset);  // passed like the game does; the method ignores it
    __try {
        ((TrafficMethod)(off ? g_traffic.stop : g_traffic.start))(self);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_traffic.ready = false;
        Log("traffic: exception 0x%08X, traffic key disabled", GetExceptionCode());
        return false;
    }
    g_traffic.off = off;
    Log("traffic: %s", off ? "OFF" : "ON");
    return true;
}

// ---------------------------------------------------------------- crash decision

// NFS13 1.5.0.0 at RVA 0x5A9FD0: the game's "is this impact a crash?" check, the one the
// crash camera hangs on (the Realistic Plugin disabled the crash camera inside it).
// thiscall(this, table, a2, float a3, float a4, float a5, out*): compares the impact values to
// the thresholds in `table` and returns 1 with a crash-camera id in *out. this+0x1777 vetoes it.
typedef char (__fastcall* CrashDecideFn)(void* self, void* edx, void* table, unsigned a2, float a3, float a4,
                                         float a5, unsigned* out);
static CrashDecideFn g_crashDecideOrig;
static volatile LONG g_crashPending;
static volatile LONG g_crashDecisions;
static unsigned char* g_exeBase;

// Recent "crash" answers, to see which one the game's crash camera follows. The detour runs
// on the game's physics side and may fire every frame while a car tumbles, so it only
// writes here; the camera update logs from it (see Crash_DrainLog).
struct CrashDecision { DWORD tick; void* self; void* caller; unsigned id; float a3, a4, a5; bool replaced; };
static CrashDecision g_dec[64];
static volatile LONG g_decHead, g_decRead;
static DWORD g_crashSceneUntil;   // replaced crashes are ignored until this tick (scene running)
static DWORD g_crashSilenceUntil; // car-B answers are silenced until this tick (same crash)

// Objects whose crashes start the game's crash camera (the player's car). Learned in game:
// a decision right before the crash camera appears. The car-vs-car handler asks about car A
// at RVA 0x55A089 and car B at 0x55A114; in testing the crash camera followed car A 3 of 3
// times, so a car-A answer is trusted at once, anything else needs two matches.
static void* volatile g_playerCrash[8];
static void* volatile g_notPlayer[8];      // objects whose "crash" did not stop the player's car
static volatile float g_playerSpeed;       // m/s, written by the camera update
static volatile DWORD g_gameIdleTick;      // 0.42: when the game asked for its idle scene (camera message 21, data 0x15)
static volatile float g_speedDrop;         // m/s the car lost against its top speed of the last 0.5 s
static volatile float g_speedPeak;
static volatile DWORD g_playerCrashTick;   // last CRASH answer about the player's car (any call site)
static volatile LONG g_sceneRunning;      // the drone crash scene is playing (camera update)
static volatile DWORD g_cutSkipUntil;      // cutscene messages are skipped until this tick (drone scene)
static void* volatile g_pendingSelf;
static volatile LONG g_pendingVerified;

static bool IsNotPlayer(void* self)
{
    for (int i = 0; i < 8; ++i) if (g_notPlayer[i] == self) return true;
    return false;
}
static void* volatile g_crashCallers[8];   // call sites whose answers start the crash camera
static struct { void* self; int count; } g_crashCand[16];

static bool IsCrashCaller(void* caller)
{
    for (int i = 0; i < 8; ++i) if (g_crashCallers[i] == caller) return true;
    return false;
}

static void LearnCrashCaller(void* caller)
{
    if (IsCrashCaller(caller)) return;
    for (int i = 0; i < 8; ++i) if (!g_crashCallers[i]) { g_crashCallers[i] = caller; Log("crash: learned crash-camera call site %p", caller); return; }
}

static bool IsPlayerCrashObject(void* self)
{
    for (int i = 0; i < 8; ++i) if (g_playerCrash[i] == self) return true;
    return false;
}

static void LearnPlayerCrashObject(void* self, void* caller)
{
    if (!self || IsPlayerCrashObject(self)) return;
    for (int i = 0; i < 8; ++i) {
        if (!g_playerCrash[i]) {
            g_playerCrash[i] = self;
            Log("crash: learned the player's crash object %p (from caller %p)", self, caller);
            return;
        }
    }
    for (int i = 0; i < 7; ++i) g_playerCrash[i] = g_playerCrash[i + 1];
    g_playerCrash[7] = self;
    Log("crash: learned the player's crash object %p (from caller %p, oldest forgotten)", self, caller);
}

// Damage-stage check (RVA 0x5B2530): the collision handlers call it on car+0x1110 and treat a
// "yes" like a crash answer. Wall crashes start the crash cutscene through it alone.
typedef char (__fastcall* DamageCheckFn)(void* self, void* edx, void* impact, unsigned a2, unsigned a3);
static DamageCheckFn g_damageCheckOrig;
struct DamageHit { DWORD tick; void* car; void* caller; bool replaced; };
static DamageHit g_dmg[32];
static volatile LONG g_dmgHead;
static volatile DWORD g_dmgPendingTick;   // a player damage "yes" we stopped; the camera checks the car stopped hard
static void* volatile g_dmgPendingCar;
static volatile DWORD g_hitTick;   // 0.41: the last damage "yes" (any car: with our own speed gone at once, it was us): the impact shake needs one

static int g_crashCamFound;
// Called when the gameplay camera disappears: was it the crash camera, and for whom?
static void CrashCameraStarted()
{
    DWORD now = GetTickCount();
    int found = 0;
    {
        // damage-check "yes" answers right before it: the car they were about is the player's
        void* only = 0;
        int cars = 0;
        for (int i = 0; i < 32; ++i) {
            DamageHit h = g_dmg[i];
            if (!h.car || now - h.tick > 200) continue;
            Log("crash: game crash camera started %lu ms after a damage check for object %p (caller %p)%s", now - h.tick,
                h.car, h.caller, IsPlayerCrashObject(h.car) ? " [player]" : "");
            if (h.car != only) { only = h.car; ++cars; }
        }
        if (cars == 1 && g_speedDrop > 4.0f) LearnPlayerCrashObject(only, 0);
    }
    for (int i = 0; i < 64; ++i) {
        CrashDecision d = g_dec[i];
        if (!d.self || now - d.tick > 200) continue;
        ++found;
        Log("crash: game crash camera started %lu ms after CRASH for object %p (caller %p)", now - d.tick, d.self, d.caller);
        LearnCrashCaller(d.caller);
        if ((unsigned char*)d.caller == g_exeBase + 0x55A089) { LearnPlayerCrashObject(d.self, d.caller); continue; }
        int slot = -1;
        for (int j = 0; j < 16; ++j) if (g_crashCand[j].self == d.self) { slot = j; break; }
        if (slot < 0) {
            for (int j = 0; j < 16; ++j) if (!g_crashCand[j].self) { slot = j; break; }
            if (slot < 0) slot = (int)(now % 16);
            g_crashCand[slot].self = d.self; g_crashCand[slot].count = 0;
        }
        if (++g_crashCand[slot].count >= 2) LearnPlayerCrashObject(d.self, d.caller);
    }
    g_crashCamFound = found;   // (1.1.1-dev.1: the photo replay's evidence: crash answers right before the camera went off)
    if (found) {  // each answer counts once
        for (int i = 0; i < 64; ++i) if (now - g_dec[i].tick <= 200) g_dec[i].self = 0;
    }
}

// Writes the crash answers to the log from the camera thread; repeats are summed up.
static void Crash_DrainLog()
{
    static void* lastSelf;
    static void* lastCaller;
    static DWORD lastTick;
    static int repeats;
    LONG head = g_decHead;
    if (head - g_decRead > 64) g_decRead = head - 64;
    while (g_decRead < head) {
        CrashDecision d = g_dec[(g_decRead + 1) & 63];
        ++g_decRead;
        if (!d.self) continue;
        bool same = d.self == lastSelf && d.caller == lastCaller && d.tick - lastTick < 1500;
        bool pairPartner = d.tick - lastTick < 50 && repeats == 0;
        if (same || (!pairPartner && d.tick - lastTick < 100)) { ++repeats; lastTick = d.tick; continue; }
        if (repeats) Log("crash:   +%d more CRASH answers (contacts)", repeats);
        repeats = 0;
        Log("crash: game says CRASH for object %p%s (caller %p, camera %08X, impact %.2f %.2f %.2f)%s", d.self,
            IsPlayerCrashObject(d.self) ? " [player]" : "", d.caller, d.id, d.a3, d.a4, d.a5,
            d.replaced ? " -> drone crash scene" : "");
        lastSelf = d.self; lastCaller = d.caller; lastTick = d.tick;
    }
    if (repeats && GetTickCount() - lastTick > 1500) { Log("crash:   +%d more CRASH answers (contacts)", repeats); repeats = 0; }
}

static char __fastcall CrashDecideDetour(void* self, void* edx, void* table, unsigned a2, float a3, float a4,
                                         float a5, unsigned* out)
{
    char r = g_crashDecideOrig(self, edx, table, a2, a3, a4, a5, out);
    if (r) {
        void* caller = _ReturnAddress();
        unsigned id = out ? *out : 0;
        InterlockedIncrement(&g_crashDecisions);
        DWORD now = GetTickCount();
        // The crash camera follows a car-A answer (site 0x55A089) for the player's object; the
        // car-B answer (0x55A114) of the same frame is silenced with it. Other answers (contacts,
        // bumps that never show the crash camera) are left alone.
        unsigned char* siteA = g_exeBase + 0x55A089;
        unsigned char* siteB = g_exeBase + 0x55A114;
        unsigned char* siteA2 = g_exeBase + 0x558D5F;
        unsigned char* siteB2 = g_exeBase + 0x558DF5;
        bool replace = false;
        if (IsPlayerCrashObject(self) || IsCrashCaller(caller)) g_playerCrashTick = now;
        if (g_cfg.crashMode == 1) {
            bool known = IsPlayerCrashObject(self);
            // An unknown object is tried too (first crash after start / new car) while the player
            // drives; the camera update then checks the car really lost speed, else cancels.
            if ((unsigned char*)caller == siteA && (known || (!IsNotPlayer(self) && g_playerSpeed > 8.0f))) {
                replace = true;
                g_pendingSelf = self;
                g_pendingVerified = known ? 1 : 0;
                g_crashSilenceUntil = now + 100;
                if ((LONG)(now - g_crashSceneUntil) >= 0) {  // not while a scene is already running
                    g_crashSceneUntil = now + 2500;
                    InterlockedExchange(&g_crashPending, 1);
                }
            } else if ((unsigned char*)caller == siteA2 && known) {
                replace = true;
                g_pendingSelf = self;
                g_pendingVerified = 1;
                g_crashSilenceUntil = now + 100;
                if ((LONG)(now - g_crashSceneUntil) >= 0 && !g_sceneRunning) {
                    g_crashSceneUntil = now + 2500;
                    InterlockedExchange(&g_crashPending, 1);
                }
            } else if ((caller == siteB || caller == siteB2) && (LONG)(g_crashSilenceUntil - now) > 0) {
                replace = true;
            } else if (known && g_sceneRunning) {
                replace = true;  // a second crash while the drone shows the first: no game cutscene
            }
        }
        if (replace) { *out = 0; r = 0; }
        LONG slot = InterlockedIncrement(&g_decHead) & 63;
        CrashDecision& d = g_dec[slot];
        d.self = 0;  // written last below, so a half-written entry is skipped
        d.tick = now; d.caller = caller; d.id = id; d.a3 = a3; d.a4 = a4; d.a5 = a5; d.replaced = replace;
        d.self = self;
    }
    return r;
}

static char __fastcall DamageCheckDetour(void* self, void* edx, void* impact, unsigned a2, unsigned a3)
{
    char r = g_damageCheckOrig(self, edx, impact, a2, a3);
    if (r && self) {
        DWORD now = GetTickCount();
        void* car = (unsigned char*)self - 0x1110;
        bool replace = false;
        g_hitTick = now ? now : 1;
        if (g_cfg.crashMode == 1 && g_cfg.crashCutscenes && IsPlayerCrashObject(car)) {
            // the player's car: no game crash cutscene; the camera starts the drone if the car
            // really stopped hard (a scrape that only dents it does nothing)
            replace = true;
            if (!g_sceneRunning && (LONG)(now - g_crashSceneUntil) >= 0 && !g_dmgPendingTick) {
                g_dmgPendingCar = car;
                g_dmgPendingTick = now ? now : 1;
            }
        }
        LONG slot = InterlockedIncrement(&g_dmgHead) & 31;
        DamageHit& h = g_dmg[slot];
        h.car = 0;
        h.tick = now; h.caller = _ReturnAddress(); h.replaced = replace;
        h.car = car;
        if (replace) r = 0;
    }
    return r;
}

static void DamageCheck_Init(unsigned char* base)
{
    unsigned char* fn = base + 0x5B2530;
    static const unsigned char expect[] = { 0x51, 0x8B, 0x41, 0x68, 0x8B, 0x51, 0x6C, 0x8B, 0x40, 0x28 };
    unsigned char b[sizeof(expect)];
    if (!SafeRead(fn, b, sizeof(b)) || memcmp(b, expect, sizeof(expect)) != 0) {
        Log("crash: damage check not recognised, wall crashes keep the game's cutscene");
        return;
    }
    unsigned char* tr = (unsigned char*)VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) return;
    memcpy(tr, fn, 7);  // push ecx; mov eax,[ecx+68h]; mov edx,[ecx+6Ch]
    tr[7] = 0xE9;
    *(long*)(tr + 8) = (long)((fn + 7) - (tr + 12));
    g_damageCheckOrig = (DamageCheckFn)tr;
    DWORD old;
    if (!VirtualProtect(fn, 7, PAGE_EXECUTE_READWRITE, &old)) return;
    fn[0] = 0xE9;
    *(long*)(fn + 1) = (long)((unsigned char*)DamageCheckDetour - (fn + 5));
    fn[5] = 0x90; fn[6] = 0x90;
    VirtualProtect(fn, 7, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 7);
    Log("crash: hooked the game's damage check at %p (wall crashes)", fn);
}

static void Crash_Init(unsigned char* base)
{
    g_exeBase = base;
    unsigned char* fn = base + 0x5A9FD0;
    static const unsigned char expect[] = {
        0x8B, 0x54, 0x24, 0x18, 0x32, 0xC0, 0xC7, 0x02, 0x00, 0x00, 0x00, 0x00, 0x38, 0x81, 0x77, 0x17, 0x00, 0x00,
    };
    unsigned char b[sizeof(expect)];
    if (!SafeRead(fn, b, sizeof(b)) || memcmp(b, expect, sizeof(expect)) != 0) {
        Log("crash: decision function not recognised, crash hook disabled");
        return;
    }
    // trampoline: the first 6 bytes (mov edx,[esp+18h]; xor al,al) then jump back
    unsigned char* tr = (unsigned char*)VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) { Log("crash: VirtualAlloc failed"); return; }
    memcpy(tr, fn, 6);
    tr[6] = 0xE9;
    *(long*)(tr + 7) = (long)((fn + 6) - (tr + 11));
    g_crashDecideOrig = (CrashDecideFn)tr;
    DWORD old;
    if (!VirtualProtect(fn, 6, PAGE_EXECUTE_READWRITE, &old)) { Log("crash: VirtualProtect failed"); return; }
    fn[0] = 0xE9;
    *(long*)(fn + 1) = (long)((unsigned char*)CrashDecideDetour - (fn + 5));
    fn[5] = 0x90;
    VirtualProtect(fn, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 6);
    Log("crash: hooked the game's crash decision at %p (mode %d: %s)", fn, g_cfg.crashMode,
        g_cfg.crashMode == 1 ? "drone crash scene" : "log only");
    DamageCheck_Init(base);
}

// ---------------------------------------------------------------- camera director: cutscene message

// The camera director (RVA 0x1D4650) dispatches messages through a jump table at RVA 0x1D5DB4;
// type 21 switches to camera mode 14, the ICE (cutscene) camera. Crashes into walls and water
// come this way without the crash check above. For now we only log what the message carries
// (entry 21 of the table is pointed at a stub that logs and continues into the game's code).
struct IceTake { unsigned long id; const char* name; };
static const IceTake kTakes[] = {
    { 0x000F81C6u, "EMP_Zoom_Hit" },
    { 0x00154746u, "SweepDown_ICE_1394502" },
    { 0x0015474Cu, "E3_Press_RaceEvent_Outro_IC" },
    { 0x00167B67u, "Default_No_Race_Event_Outro" },
    { 0x00167BB3u, "Busted" },
    { 0x00167D65u, "Car" },
    { 0x00167D66u, "Car" },
    { 0x00167D94u, "Fast" },
    { 0x00169D40u, "ColdStorage_Circuit_1_Outro" },
    { 0x00169D46u, "ColdStorage_Circuit_2_Outro" },
    { 0x0019C5F0u, "Game" },
    { 0x0019C61Eu, "Fast_Track_Event_Outro_ICE" },
    { 0x0019C73Fu, "Most" },
    { 0x0019C744u, "Most" },
    { 0x0019C748u, "Industrial" },
    { 0x0019C74Bu, "Pumping" },
    { 0x0019C74Cu, "Burning" },
    { 0x0019C753u, "Finale" },
    { 0x0019C831u, "West" },
    { 0x0019C832u, "Freeloader" },
    { 0x0019C87Eu, "Doyles" },
    { 0x0019C87Fu, "South" },
    { 0x0019C8A5u, "Trail" },
    { 0x0019C8ADu, "SpeedRun_Event_Outro_ICE" },
    { 0x0019C8AEu, "Ambush_Event_Outro_ICE" },
    { 0x0019C8B0u, "Sprint_Race_Event_Outro_ICE" },
    { 0x0019C8B2u, "Circuit_Race_Event_Outro_IC" },
    { 0x0019C8DEu, "To" },
    { 0x0019C8DFu, "Get" },
    { 0x0019C956u, "Intro" },
    { 0x0019C97Eu, "Sport" },
    { 0x0019C97Fu, "MW" },
    { 0x0019E739u, "FinalCam_ICE_1697593" },
    { 0x001CB7AEu, "CS_Circuit4_FinalCam_ICE_18" },
    { 0x001CB98Cu, "CS_Sprint_1_FinalCam_ICE_18" },
    { 0x001CB98Eu, "CS_Circuit_1_FinalCam_ICE_1" },
    { 0x001E98AAu, "Intro" },
    { 0x001E98F0u, "Shutdown" },
    { 0x001F53E7u, "Airfield_Speedrun_3_ICE_205" },
    { 0x00207D6Au, "Freeway_Circuit_1_FinalCam_" },
    { 0x00207D70u, "DLC_Transition_Style04_ICE_" },
    { 0x00207D74u, "DLC_Transition_Style01_ICE_" },
    { 0x00207D75u, "DLC_Transition_Style02_ICE_" },
    { 0x00207D76u, "DLC_Transition_Style03_ICE_" },
    { 0x0021E525u, "DLC_Transition_Style05_ICE_" },
};

static const char* TakeName(unsigned long lo)
{
    for (int i = 0; i < (int)(sizeof(kTakes) / sizeof(kTakes[0])); ++i) if (kTakes[i].id == lo) return kTakes[i].name;
    return 0;
}

extern "C" unsigned long g_msg21Orig = 0, g_msg21Skip = 0, g_msg21Flag = 0;

// Crash cutscenes (walls, cop takedowns, a second crash during the drone scene) all start with the
// same take; the first one we replace teaches it, so later ones need less evidence.
static unsigned long g_crashTake;

static float CrashSceneLength()
{
    return g_cfg.crashHold + g_cfg.crashBrake + g_cfg.crashApproach + g_cfg.crashReturn;
}

extern "C" int __cdecl OnCameraMsg21(unsigned long* msg)
{
    unsigned long m[8] = { 0 };
    SafeRead(msg, m, sizeof(m));
    const char* name = 0;
    for (int i = 1; i < 8 && !name; ++i) name = TakeName(m[i]);
    DWORD now = GetTickCount();
    int skip = 0;
    const char* why = "";
    if (false) {
        if ((LONG)(g_cutSkipUntil - now) > 0) {
            skip = 1; why = " (rest of a replaced crash cutscene)";
        } else {
            float drop = g_speedDrop, peak = g_speedPeak;
            bool decision = now - g_playerCrashTick < 400;
            bool hardStop = peak > 8.0f && drop > 6.0f && drop > 0.2f * peak;
            bool knownTake = g_crashTake && m[3] == g_crashTake && peak > 8.0f && drop > 2.5f;
            if (decision || hardStop || knownTake) {
                skip = 1;
                why = decision ? " -> drone (crash answer for our car)" : hardStop ? " -> drone (car stopped hard)" : " -> drone (crash take)";
                if (!g_crashTake) g_crashTake = m[3];
                g_cutSkipUntil = now + (DWORD)(CrashSceneLength() * 1000.0f) + 500;
                if (!g_sceneRunning) {
                    g_pendingSelf = 0;
                    g_crashSceneUntil = now + 2500;
                    InterlockedExchange(&g_crashPending, 1);
                }
            }
            Log("cammsg: speed %.1f m/s, lost %.1f, crash answer %lu ms ago", peak, drop, now - g_playerCrashTick);
        }
    }
    // 0.42: the game's idle scene (~60 s without input it sends data 0x15 with the car standing): dropped, our idle
    // camera films instead (seen in the log: 00000015 00000000 00000000 19C2A838 every time the idle scene began)
    if ((g_cfg.idleCam || g_cfg.idleBlock) && m[0] == 0x15 && g_playerSpeed < 1.0f) {
        skip = 1; why = g_cfg.idleCam ? " -> dropped (the game's idle scene; DroneCam's idle camera instead)" : " -> dropped (the game's idle scene: IdleBlockGame)";
        g_gameIdleTick = now ? now : 1;
    }
    Log("cammsg: speed %.1f m/s, lost %.1f m/s, crash answer %lu ms ago", g_speedPeak, g_speedDrop, now - g_playerCrashTick);
    Log("cammsg: cutscene camera message, data %08lX %08lX %08lX %08lX %08lX %08lX %08lX %08lX%s%s%s", m[0], m[1], m[2], m[3],
        m[4], m[5], m[6], m[7], name ? " take " : "", name ? name : "", skip ? (why[0] ? why : " skipped") : "");
    return skip;
}

__declspec(naked) static void Msg21Stub()
{
    __asm {
        pushad
        pushfd
        push esi
        call OnCameraMsg21
        add esp, 4
        mov g_msg21Flag, eax
        popfd
        popad
        cmp g_msg21Flag, 0
        jne skip
        jmp dword ptr [g_msg21Orig]
    skip:
        jmp dword ptr [g_msg21Skip]
    }
}

static void CameraMsg_Init(unsigned char* base)
{
    unsigned long* entry = (unsigned long*)(base + 0x1D5DB4 + 21 * 4);
    unsigned char* target = base + 0x1D5D5E;
    unsigned long cur = 0;
    unsigned char code[5];
    static const unsigned char expect[5] = { 0x6A, 0x0E, 0x8B, 0xCF, 0xE8 };  // push 0Eh; mov ecx,edi; call
    if (!SafeRead(entry, &cur, 4) || cur != (unsigned long)target || !SafeRead(target, code, 5) ||
        memcmp(code, expect, 5) != 0) {
        Log("cammsg: camera director table not recognised, cutscene logging off");
        return;
    }
    g_msg21Orig = (unsigned long)target;
    g_msg21Skip = (unsigned long)(base + 0x1D5CBC);
    DWORD old;
    if (!VirtualProtect(entry, 4, PAGE_EXECUTE_READWRITE, &old)) return;
    *(unsigned long volatile*)entry = (unsigned long)Msg21Stub;
    VirtualProtect(entry, 4, old, &old);
    Log("cammsg: logging cutscene camera messages (director table entry %p)", entry);
}

// ---------------------------------------------------------------- car control

// The game's script function HACKSuspendCarControlForIntro (RVA 0x276C60) takes the controls
// away by writing 3.0f into a dword of the game manager that, while it matches the player's id,
// routes input to the player's car:
//   mov eax,[Manager]; movss xmm0,[Value]; mov edx,[...]; movss [eax+Offset],xmm0; ...
// We read Manager / Value / Offset from those bytes, do the same write, and on release put back
// exactly the value that was there (only if nobody changed it meanwhile).
struct CarControl {
    unsigned long* manager;
    unsigned long offset;
    unsigned long suspendValue;
    unsigned long saved;
    bool ready, suspended;
};
static CarControl g_control;

static void Control_Init(unsigned char* base)
{
    unsigned char b[27];
    unsigned char* fn = base + 0x276C60;
    if (!SafeRead(fn, b, sizeof(b)) || b[0] != 0xA1 || b[5] != 0xF3 || b[6] != 0x0F || b[7] != 0x10 || b[8] != 0x05 ||
        b[13] != 0x8B || b[14] != 0x15 || b[19] != 0xF3 || b[20] != 0x0F || b[21] != 0x11 || b[22] != 0x80) {
        Log("control: suspend function not recognised, crash scene will not block input");
        return;
    }
    g_control.manager = *(unsigned long**)(b + 1);
    unsigned long* valuePtr = *(unsigned long**)(b + 9);
    g_control.offset = *(unsigned long*)(b + 23);
    if (!SafeRead(valuePtr, &g_control.suspendValue, 4)) { Log("control: cannot read the suspend value"); return; }
    g_control.ready = true;
    Log("control: manager [%p]+%#lx, suspend value %08lX", g_control.manager, g_control.offset, g_control.suspendValue);
}

static unsigned long* Control_Slot()
{
    unsigned long mgr = 0;
    if (!g_control.ready || !SafeRead(g_control.manager, &mgr, 4) || !mgr) return 0;
    return (unsigned long*)(mgr + g_control.offset);
}

static void Control_Suspend()
{
    if (g_control.suspended) return;
    unsigned long* slot = Control_Slot();
    unsigned long cur;
    if (!slot || !SafeRead(slot, &cur, 4)) return;
    if (cur == g_control.suspendValue) return;  // already suspended by the game itself
    g_control.saved = cur;
    *slot = g_control.suspendValue;
    g_control.suspended = true;
    Log("control: car controls taken for the crash scene");
}

static void Control_Resume()
{
    if (!g_control.suspended) return;
    g_control.suspended = false;
    unsigned long* slot = Control_Slot();
    unsigned long cur;
    if (!slot || !SafeRead(slot, &cur, 4)) return;
    if (cur == g_control.suspendValue) *slot = g_control.saved;
    Log("control: car controls given back");
}

// Drone crash scene: keeps flying on its own momentum while turning to the car, slows down,
// then flies in to show the car, then hands back to the normal camera.
// Moves angle a (with speed v) toward target like a drone's yaw: limited turn rate, limited spin-up
// and spin-down, eases in and out, never overshoots. lag = s of follow lag for small errors.
static void AimStep(float& a, float& v, float target, float maxRate, float maxAcc, float lag, float dt)
{
    float err = WrapPi(target - a);
    float e = fabsf(err);
    float want = sqrtf(2.0f * maxAcc * e * 0.9f);
    if (want > maxRate) want = maxRate;
    if (want > e / lag) want = e / lag;
    if (err < 0.0f) want = -want;
    float dv = want - v, lim = maxAcc * dt;
    v += Clamp(dv, -lim, lim);
    a = WrapPi(a + v * dt);
}

// 0.46: tail-light trails: where the player's two tail lights were (world), and how strongly they drew then (the
// acceleration); NewLook reads them (DroneCam_GetTrail) and draws the streaks, faded by their age
struct TrailPt { float l[3], r[3], rv[3], uv[3], k; double t; };   // (0.48: + half the light across, half up)
static const int kTrailN = 256;
static TrailPt g_trail[kTrailN];
static int g_trailHead = -1, g_trailCount;
static double g_trailNow, g_trailQ;   // (0.49: g_trailQ: the newest point's time, performance counter, s)
static float g_trailVel[3];
static volatile float g_trailEnv;
// 0.61: tyre smoke for NewLook: how much the rear wheels smoke now (a burnout, a drift), the car's velocity
static volatile float g_smkEmit;
static float g_smkVel[3];
static bool PlayerCarFrame(V3& pos, V3& right, V3& up, V3& fwd);
// 0.62: the nitro for NewLook's plate: out: what is left (0..100; -1 unknown), its state (0 off, 1 burning, 2 the punch),
// the key held (1/0), the car's place, right, up, forward, velocity (3 each); 0: no car
extern "C" __declspec(dllexport) int __cdecl DroneCam_GetNitro(float* o)
{
    V3 cp, cr, cu, cf;
    if (!PlayerCarFrame(cp, cr, cu, cf)) return 0;
    float a = 0;
    int st = NitroGameState(&a);
    o[0] = st >= 0 ? a : -1.0f; o[1] = st > 0 ? (float)st : 0.0f; o[2] = NitroInput() ? 1.0f : 0.0f;
    o[3] = cp.x; o[4] = cp.y; o[5] = cp.z; o[6] = cr.x; o[7] = cr.y; o[8] = cr.z;
    o[9] = cu.x; o[10] = cu.y; o[11] = cu.z; o[12] = cf.x; o[13] = cf.y; o[14] = cf.z;
    o[15] = g_smkVel[0]; o[16] = g_smkVel[1]; o[17] = g_smkVel[2];
    return 1;
}
// out: the rear left wheel's contact (x, y, z, smoke 0..1), the right one's, the car's velocity (x, y, z), its speed; 0: no car
extern "C" __declspec(dllexport) int __cdecl DroneCam_GetSmoke(float* o)
{
    V3 cp, cr, cu, cf;
    if (!PlayerCarFrame(cp, cr, cu, cf)) return 0;
    V3 axle = cp - cf * 1.35f + cu * 0.05f, wl = axle - cr * 0.78f, wr = axle + cr * 0.78f;
    float e = g_smkEmit;
    o[0] = wl.x; o[1] = wl.y; o[2] = wl.z; o[3] = e;
    o[4] = wr.x; o[5] = wr.y; o[6] = wr.z; o[7] = e;
    o[8] = g_smkVel[0]; o[9] = g_smkVel[1]; o[10] = g_smkVel[2];
    o[11] = sqrtf(o[8] * o[8] + o[9] * o[9] + o[10] * o[10]);
    return 1;
}   // (0.60: the whole streak's strength now: TrailFadeIn / TrailFadeOut)
// 0.56: a still preview while NewLook's menu is on a trail setting: a straight streak back from the lights, as long as
// TrailLength, at full strength (the lights' place and shape as set: to fit them to the car without nitro)
static volatile DWORD g_trailPreviewTick;
static float g_pvL[3], g_pvR[3], g_pvRa[3], g_pvUa[3], g_pvBack[3];
static bool g_pvHave;
extern "C" __declspec(dllexport) void __cdecl DroneCam_TrailPreview(int on) { if (on) g_trailPreviewTick = GetTickCount(); }
// 0.59: the lights' place on the car (m: back, apart, up): NewLook puts the streaks' start on the car as drawn
extern "C" __declspec(dllexport) void __cdecl DroneCam_GetTrailLayout(float* o3) { o3[0] = g_cfg.trailBack; o3[1] = g_cfg.trailSide; o3[2] = g_cfg.trailHeight; }
static bool PlayerCarFrame(V3& pos, V3& right, V3& up, V3& fwd);
static bool TrailPreviewOn() { DWORD t = g_trailPreviewTick; return t && GetTickCount() - t < 400; }
static CRITICAL_SECTION g_trailLock;
static volatile LONG g_trailLockInit;
static void TrailLock() { if (!InterlockedCompareExchange(&g_trailLockInit, 2, 0)) { InitializeCriticalSection(&g_trailLock); g_trailLockInit = 1; } while (g_trailLockInit != 1) Sleep(0); EnterCriticalSection(&g_trailLock); }
static void TrailUnlock() { LeaveCriticalSection(&g_trailLock); }
// out: [0] = (points, -, brightness, -), then per point (newest first) 16 floats at out[4 + 16 i]: the left light
// (x, y, z, strength), the right, half the light's width across (x, y, z, 0), half its height up; returns the points
extern "C" int __cdecl DroneCam_GetTrail(float* out, int maxPts)
{
    if (!out || maxPts < 2) return 0;
    if (maxPts > kTrailN) maxPts = kTrailN;
    int n = 0;
    float dist = 0.0f;
    if (g_cfg.tailTrails && TrailPreviewOn()) {   // (0.56)
        {   // (0.57: from the car's own matrix and the settings now, every draw: it stayed where it was first put while
            // the camera update did not reach the trails (the idle camera) and the settings' changes were not seen)
            V3 cp, cr, cu, cf;
            if (PlayerCarFrame(cp, cr, cu, cf)) {
                const Config& c = g_cfg;
                V3 mid = cp - cf * c.trailBack + cu * c.trailHeight, pl = mid - cr * c.trailSide, pr = mid + cr * c.trailSide;
                V3 ra = cr * (0.5f * c.trailWidth), ua = cu * (0.5f * c.trailTall), bk = cf * -1.0f;
                TrailLock();
                g_pvL[0] = pl.x; g_pvL[1] = pl.y; g_pvL[2] = pl.z; g_pvR[0] = pr.x; g_pvR[1] = pr.y; g_pvR[2] = pr.z;
                g_pvRa[0] = ra.x; g_pvRa[1] = ra.y; g_pvRa[2] = ra.z; g_pvUa[0] = ua.x; g_pvUa[1] = ua.y; g_pvUa[2] = ua.z;
                g_pvBack[0] = bk.x; g_pvBack[1] = bk.y; g_pvBack[2] = bk.z;
                g_pvHave = true;
                TrailUnlock();
            }
        }
    }
    if (g_cfg.tailTrails && g_pvHave && TrailPreviewOn()) {
        TrailLock();
        int m = maxPts < 48 ? maxPts : 48;
        for (int j = 0; j < m; ++j) {
            float d = g_cfg.trailTime * j / (m - 1), f = 1.0f - d / g_cfg.trailTime;
            float a = f * sqrtf(f) * (d < 0.3f ? d / 0.3f : 1.0f);
            float* q = out + 4 + 16 * j;
            for (int c3 = 0; c3 < 3; ++c3) {
                q[c3] = g_pvL[c3] + g_pvBack[c3] * d; q[4 + c3] = g_pvR[c3] + g_pvBack[c3] * d;
                q[8 + c3] = g_pvRa[c3]; q[12 + c3] = g_pvUa[c3];
            }
            q[3] = a; q[7] = a; q[11] = 0; q[15] = 0;
        }
        TrailUnlock();
        out[0] = (float)m; out[1] = (float)g_cfg.trailPerSide; out[2] = g_cfg.trailBright; out[3] = g_cfg.trailGap;
        return m;
    }
    // (0.58: the streaks' start: the lights where the car is now (its own matrix, read at the draw); the newest point
    // moved on by the speed (0.49) ran up to 0.05 s ahead: at speed metres, into the car (seen through its glass))
    V3 lcp, lcr, lcu, lcf, livL, livR;
    bool live = PlayerCarFrame(lcp, lcr, lcu, lcf);
    if (live) {
        V3 lv = { g_trailVel[0], g_trailVel[1], g_trailVel[2] };
        if (Len(lv) > 5.0f && Dot(lcf, lv) < 0.0f) { lcf = lcf * -1.0f; lcr = lcr * -1.0f; }   // (as recorded: moving = forward)
        V3 mid = lcp - lcf * g_cfg.trailBack + lcu * g_cfg.trailHeight;
        livL = mid - lcr * g_cfg.trailSide; livR = mid + lcr * g_cfg.trailSide;
    }
    TrailLock();
    for (int i = 0; i < g_trailCount && n < maxPts; ++i) {
        const TrailPt& p = g_trail[(g_trailHead - i + kTrailN) % kTrailN];
        float age = (float)(g_trailNow - p.t);
        if (age > 4.0) break;
        // (0.49: faded along its length from the light; the newest 0.3 m faded in, so the light and the streak's start
        // do not show the camera update's and the drawn car's small mismatch)
        if (n > 0) {
            const float* o = out + 4 + 16 * (n - 1);
            float dx = p.l[0] - o[0], dy = p.l[1] - o[1], dz = p.l[2] - o[2];
            dist += sqrtf(dx * dx + dy * dy + dz * dz);
        }
        if (dist > g_cfg.trailTime) break;
        float f = 1.0f - dist / g_cfg.trailTime;
        float a = p.k * g_trailEnv * f * sqrtf(f) * (dist < 0.3f ? dist / 0.3f : 1.0f);
        float* q = out + 4 + 16 * n;
        q[0] = p.l[0]; q[1] = p.l[1]; q[2] = p.l[2]; q[3] = a;
        q[4] = p.r[0]; q[5] = p.r[1]; q[6] = p.r[2]; q[7] = a;
        q[8] = p.rv[0]; q[9] = p.rv[1]; q[10] = p.rv[2]; q[11] = 0;
        q[12] = p.uv[0]; q[13] = p.uv[1]; q[14] = p.uv[2]; q[15] = 0;
        if (n == 0 && live) {
            q[0] = livL.x; q[1] = livL.y; q[2] = livL.z; q[4] = livR.x; q[5] = livR.y; q[6] = livR.z;
        } else if (n == 0) {
            // (0.49: the newest point moved on to now (the drawing comes up to a frame after the camera update): the
            // streak's start kept on the light instead of jerking behind it)
            LARGE_INTEGER qc, fq; QueryPerformanceCounter(&qc); QueryPerformanceFrequency(&fq);
            float ex = (float)((double)qc.QuadPart / fq.QuadPart - g_trailQ);
            ex = ex < 0.0f ? 0.0f : ex > 0.05f ? 0.05f : ex;
            for (int c3 = 0; c3 < 3; ++c3) { q[c3] += g_trailVel[c3] * ex; q[4 + c3] += g_trailVel[c3] * ex; }
        }
        ++n;
    }
    TrailUnlock();
    out[0] = (float)n; out[1] = (float)g_cfg.trailPerSide; out[2] = g_cfg.tailTrails ? g_cfg.trailBright : 0.0f; out[3] = g_cfg.trailGap;   // (0.51: lights a side, a pair's gap)
    return g_cfg.tailTrails ? n : 0;
}

struct CrashScene {
    bool active, verifying;
    float t, preSpeed, minSpeed;
    void* self;
    V3 pos, vel, look, lastT, side, prevVel;
    float bank, aimYaw, aimPitch, yawVel, pitchVel;
    bool acquired;  // has turned to the car once; from then on it only tracks it
};
static CrashScene g_crash;

// ---------------------------------------------------------------- camera logic

enum EditMode { EDIT_NONE, EDIT_DRIFT, EDIT_BURNOUT, EDIT_JUMP, EDIT_DRIFT_LEFT };

struct State {
    unsigned char* obj;
    bool haveOrig, haveMotion;
    float origMat[16], origFov;
    History hist;
    V3 vel;
    float speed, accel, yawRate, drift, side, master, burn, burnTimer, brake, nitro, nitroFx, dolly, pFx, pDolly, punchT, impact;
    float land, ayLow, rough;
    float vroom, vdMin, vdMax; bool vdLog;   // 1.1.0-dev.6: the jump's vertical room (0..1), its travel (for the log)   // 1.1.0-dev.5: the landing's jolt (its own: no flash), the car's slow vertical acceleration, the road's bumps
    bool impactLatched;
    double idleLast, idleStart; PadGamepad idlePad; float idleW; bool idleOn, idleKept, idleGameOff, idlePrevRaw;
    V3 idleTOff, idleCarLast; bool idleHaveOff, idleHaveCar;   // (1.1.1-dev.8: the car's own place while idle)
    WORD lastPadButtons;
    double nextPadLog;
    float ay, airTime, jump, jumpVy, jumpTime, handbrakeTimer;
    bool jumpActive;
    bool droneInit;
    V3 dpos, dlook, dacc;            // world space, derived each frame
    V3 drel, du, dlookRel;           // drone state relative to the car
    V3 carAcc, prevVel;
    // 0.25: the pilot (RealDrone): the drone flown in the world (its place and speed), the angle round the car it
    // swings to (and that angle's speed), the camera's yaw / pitch turned by hand (and their speeds)
    V3 pPos, pVel;
    float pAng, pAngV, pYaw, pPitch, pYawV, pPitchV;
    bool pInit, pAimInit;
    V3 lastEye, lastLook, lastEyeVel;  // last frame's final camera, to start the crash scene from
    bool lookBack, lookCut, haveYawD; float prevYawD; V3 prevT;
    float trailK, trailHold, trailNitroT, trailEnv; bool trailFrame, nitroOnRaw, trailOnSaid; V3 trailLast;   // 0.46   // 0.44: the game's look-back (a hard cut to the car's front)
    bool haveLastEye, lastActive, keyCrashTest, keyCrashMode, probeArmed;
    int fpsFrames;
    double fpsStart;
    float fpsWorst;
    float bank, droneDev;
    float lagNum, lagDen, camLag;
    bool lagInit;
    bool burnActive;
    Spring yaw, height, dist, look, roll, fov, frame;
    double lastTime, time, nextLog;
    int edit;
    Pose editPose;
    float editSide;
    bool keyTraffic, trafficAutoDone;
    bool keyToggle, keyReload, keyTelemetry, keyEditDrift, keyEditDriftLeft, keyEditBurnout, keyEditJump, keyReset, faulted;
};

static State g_st;
static LARGE_INTEGER g_freq;

static double Now()
{
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)g_freq.QuadPart;
}

static void ResetMotion() { g_st.haveMotion = false; g_st.droneInit = false; g_st.pInit = false; }
// a critically damped spring step of x (speed v) toward target: w = 1 / time (rad/s). 0.25b: implicit (stable at any
// w * dt: 0.25's explicit step blew up at a big error, its angle went huge and hung the game)
static void Crit(float& x, float& v, float err, float w, float dt)
{
    v = (v + w * w * err * dt) / (1.0f + 2.0f * w * dt + w * w * dt * dt);
    if (!(v == v)) v = 0.0f;
    x += v * dt;
}

extern "C" void __cdecl Cam_Pre(unsigned char* obj)
{
    if (g_st.faulted || !g_cfg.restoreGameMatrix) return;
    if (!g_st.haveOrig || obj != g_st.obj) return;
    __try {
        memcpy(obj, g_st.origMat, sizeof(g_st.origMat));
        *(float*)(obj + 0x80) = g_st.origFov;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_st.faulted = true;
        Log("Cam_Pre: exception, mod disabled");
    }
}

static const char* EditName(int e)
{
    return e == EDIT_DRIFT ? "right drift" : e == EDIT_DRIFT_LEFT ? "left drift" : e == EDIT_JUMP ? "jump" : "burnout";
}
static const char* EditSection(int e)
{
    return e == EDIT_DRIFT ? "DriftPoseRight" : e == EDIT_DRIFT_LEFT ? "DriftPoseLeft" : e == EDIT_JUMP ? "JumpPose" : "BurnoutPose";
}
static Pose& EditTarget(int e)
{
    return e == EDIT_DRIFT ? g_cfg.driftRight : e == EDIT_DRIFT_LEFT ? g_cfg.driftLeft : e == EDIT_JUMP ? g_cfg.jump : g_cfg.burnout;
}

static void EditBegin(int mode, float hd, float side)
{
    State& s = g_st;
    const Pose& saved = EditTarget(mode);
    s.edit = mode;
    s.editSide = side;
    s.editPose = saved;
    s.editPose.yaw *= side;   // edit in what you see; stored for a right-hand drift
    s.editPose.roll *= side;
    s.editPose.frame *= side;
    if (s.editPose.dist <= 0.0f) s.editPose.dist = hd;
    MessageBeep(MB_OK);
    Log("edit %s pose: start (side %+.0f)", EditName(mode), side);
}

static void EditSave(float speed, float slipDeg, float hd, float gameHeight, bool headingFound)
{
    State& s = g_st;
    Pose p = s.editPose;
    p.yaw *= s.editSide;
    p.roll *= s.editSide;
    p.frame *= s.editSide;
    const char* sec = EditSection(s.edit);
    SavePose(sec, p);
    EditTarget(s.edit) = p;

    FILE* f = fopen(g_posesPath, "a");
    if (f) {
        SYSTEMTIME t; GetLocalTime(&t);
        fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d [%s] Yaw=%.1f Height=%.2f Distance=%.2f LookHeight=%.2f Roll=%.1f Fov=%.1f Frame=%.2f"
                   " | speed %.1f m/s slip %.1f side %+.0f game dist %.2f game height %.2f heading %s\n",
            t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, sec,
            p.yaw, p.height, p.dist, p.look, p.roll, p.fov, p.frame, speed, slipDeg, s.editSide, hd, gameHeight,
            headingFound ? Heading_Describe() : "game camera");
        fclose(f);
    }
    Log("edit %s pose: saved Yaw=%.1f Height=%.2f Distance=%.2f LookHeight=%.2f Roll=%.1f Fov=%.1f Frame=%.2f",
        EditName(s.edit), p.yaw, p.height, p.dist, p.look, p.roll, p.fov, p.frame);
    MessageBeep(MB_ICONASTERISK);
    s.edit = EDIT_NONE;
}

static void EditControls(float dt, float hd, float gameHeight)
{
    State& s = g_st;
    Pose& p = s.editPose;
    float k = KeyDown(VK_NUMPAD0) ? 0.25f * dt : dt;
    if (KeyDown(VK_NUMPAD4)) p.yaw -= 60.0f * k;
    if (KeyDown(VK_NUMPAD6)) p.yaw += 60.0f * k;
    if (KeyDown(VK_NUMPAD8)) p.height += 0.8f * k;
    if (KeyDown(VK_NUMPAD2)) p.height -= 0.8f * k;
    if (KeyDown(VK_NUMPAD9)) p.dist += 2.0f * k;
    if (KeyDown(VK_NUMPAD3)) p.dist -= 2.0f * k;
    if (KeyDown(VK_NUMPAD7)) p.look += 0.6f * k;
    if (KeyDown(VK_NUMPAD1)) p.look -= 0.6f * k;
    if (KeyDown(VK_ADD)) p.fov += 10.0f * k;
    if (KeyDown(VK_SUBTRACT)) p.fov -= 10.0f * k;
    if (KeyDown(VK_DIVIDE)) p.roll -= 10.0f * k;
    if (KeyDown(VK_MULTIPLY)) p.roll += 10.0f * k;
    if (KeyDown(VK_HOME)) p.frame += 0.8f * k;
    if (KeyDown(VK_END)) p.frame -= 0.8f * k;
    if (KeyPressed(VK_NUMPAD5, s.keyReset)) {
        p.yaw = 0; p.height = gameHeight; p.dist = hd; p.look = 0; p.roll = 0; p.fov = 0; p.frame = 0;
    }
    if (p.yaw > 180.0f) p.yaw -= 360.0f;
    if (p.yaw < -180.0f) p.yaw += 360.0f;
    p.dist = Clamp(p.dist, 1.0f, 20.0f);
    p.height = Clamp(p.height, -3.0f, 8.0f);
    p.fov = Clamp(p.fov, -40.0f, 40.0f);
    p.roll = Clamp(p.roll, -45.0f, 45.0f);
    p.frame = Clamp(p.frame, -4.0f, 4.0f);
}

// Pulls the layered offsets toward a pose with weight w.
static void ApplyPose(const Pose& p, float w, float side, float baseYawErr, float hd, float gameHeight,
                      float& dyaw, float& dh, float& dd, float& dlook, float& droll, float& dfov, float& dframe)
{
    if (w <= 0.0f) return;
    dyaw += w * WrapPi(baseYawErr - p.yaw * side * kDeg);  // + yaw = toward the car's right side
    dh += w * (p.height - gameHeight);
    dd += w * ((p.dist > 0.0f ? p.dist : hd) - hd);
    dlook += w * p.look;
    droll += w * p.roll * side * kDeg;
    dfov += w * p.fov;
    dframe += w * p.frame * side;
}

// ---------------------------------------------------------------- free camera
// ' toggles it: E D forward / back, S F sideways, R / Space up, W down, the mouse or arrows turn, arrows or the mouse turn, Shift fast, Ctrl slow.
// The car's controls are taken while it flies (same switch as the crash scene) and given back after.
// 1.1.0: the photo mode (the free camera is it): zoom Z / X, roll Q / T, Backspace both back; C follows the car; G
// freezes time, , and . slower / faster; the camera glides (FreeCamSmooth). NewLook reads it (DroneCam_GetPhoto): its
// panel, depth of field and the motion blur (the car sharp, the world streaked by the car's speed)
struct FreeCam { bool active, key, looking; V3 pos; float yaw, pitch; POINT anchor;
                 float roll, fov, fovGame; bool follow, frozen, haveT; float timeScale; V3 lastT, carVel;
                 bool sInit; V3 sPos; float sYaw, sPitch, sRoll, sFov;
                 bool kFollow, kFreeze, kSlower, kFaster, kReset; };
static volatile LONG g_wheel;   // the mouse wheel's turns while the free camera is on (its speed)
static HHOOK g_wheelHook;
static FreeCam g_free;
struct DcPhoto { unsigned long tick; int active, frozen, follow; float fov, fovGame, roll, timeScale;
                 float carVel[3], carPos[3], camPos[3]; float smooth, camSpeed; };
static DcPhoto g_photo;
extern "C" __declspec(dllexport) const DcPhoto* __stdcall DroneCam_GetPhoto() { return &g_photo; }
static volatile DWORD g_camTick;      // (GetTickCount of the last camera update: the freeze's watch)
static volatile float g_scaleWrote = -1.0f;   // the game's speed we wrote last (-1: none, the game's own)
static void Photo_RestoreScale();
static volatile float g_freezeMin;    // the speed a freeze writes (0; 1e-4 when 0 stops the camera's updates)

// 0.22: NewLook's menu (P, its DRONE CAM group) reads and changes our [DroneCam] settings by their ini keys: a change
// is written to the ini and the config read again at the next camera update (the game's thread)
static volatile LONG g_cfgReload, g_cfgReloadEnabled;
extern "C" __declspec(dllexport) int __cdecl DroneCam_GetParam(const char* key, float* v)
{
    char b[64];
    b[0] = '\x01';
    if (g_carId && IsCarKey(key)) { char cs[24]; CarSection(cs, sizeof(cs)); GetPrivateProfileStringA(cs, key, "\x01", b, sizeof(b), g_iniPath); }   // (0.55)
    if (b[0] == '\x01') GetPrivateProfileStringA("DroneCam", key, "\x01", b, sizeof(b), g_iniPath);
    if (b[0] == '\x01') return 0;
    *v = (float)atof(b);
    return 1;
}
// 0.24: the drone presets (Classic: up to 0.22; Dynamic: 0.23; RealDrone: a pilot flies it); one of these keys changed
// by hand: the preset becomes custom (0)
static const char* kPresetKeys[] = { "DroneFreq", "DroneDamping", "DroneVelMatch", "DroneMaxLag", "DroneVertFreq",
    "DroneVertUp", "DroneVertDown", "DroneAimSmooth", "DroneBank", "DroneBankMax", "DroneTurbulence", "DroneTurbulenceRot",
    "DronePilot", "PilotOrbitLag", "PilotCatchUp", "PilotLeash", "PilotMaxAccel", "PilotResponse", "PilotAimLag", "PilotTurnRate", "PilotMaxOff" };
static const float kPresets[3][21] = {
    { 1.0f, 0.9f, 0.985f, 2.5f, 0.55f, 0.6f, 0.15f, 0.08f, 0.12f, 3.0f, 0.025f, 0.12f, 0.0f, 0.7f, 0.5f, 3.0f, 25.0f, 0.30f, 0.25f, 150.0f, 10.0f },
    { 0.8f, 0.65f, 0.97f, 4.0f, 0.5f, 1.0f, 0.3f, 0.12f, 0.25f, 6.0f, 0.04f, 0.2f, 0.0f, 0.7f, 0.5f, 3.0f, 25.0f, 0.30f, 0.25f, 150.0f, 10.0f },
    { 0.6f, 0.55f, 0.95f, 7.0f, 0.4f, 1.8f, 0.5f, 0.15f, 0.35f, 10.0f, 0.06f, 0.3f, 1.0f, 0.7f, 0.5f, 3.0f, 25.0f, 0.30f, 0.25f, 150.0f, 10.0f },
};
extern "C" __declspec(dllexport) void __cdecl DroneCam_SetParam(const char* key, float v)
{
    char b[32];
    _snprintf(b, sizeof(b) - 1, "%g", v); b[sizeof(b) - 1] = 0;
    char cs[24] = "DroneCam";
    if (g_carId && IsCarKey(key)) CarSection(cs, sizeof(cs));   // (0.55: the tail lights: for this car)
    WritePrivateProfileStringA(cs, key, b, g_iniPath);
    int pr = (int)(v + 0.5f);
    if (!_stricmp(key, "DronePreset") && pr >= 1 && pr <= 3) {
        for (int i = 0; i < 21; ++i) {
            _snprintf(b, sizeof(b) - 1, "%g", kPresets[pr - 1][i]); b[sizeof(b) - 1] = 0;
            WritePrivateProfileStringA("DroneCam", kPresetKeys[i], b, g_iniPath);
        }
        Log("drone preset %d written", pr);
    } else for (int i = 0; i < 21; ++i) if (!_stricmp(key, kPresetKeys[i])) { WritePrivateProfileStringA("DroneCam", "DronePreset", "0", g_iniPath); break; }
    if (!_stricmp(key, "Enabled")) InterlockedExchange(&g_cfgReloadEnabled, 1);
    InterlockedExchange(&g_cfgReload, 1);
}

// NewLook's benchmark drives the free camera to stored viewpoints: put it at a pose (queued, done at the next camera
// update on the game's thread), read where it is, and hold it (keys and mouse ignored while measuring).
static volatile LONG g_poseReq, g_freeHold;
static float g_poseIn[5];
extern "C" __declspec(dllexport) int __cdecl DroneCam_GetFreeCam(float* out5)   // x y z yaw pitch (rad); 1 = the free camera is on
{
    out5[0] = g_free.pos.x; out5[1] = g_free.pos.y; out5[2] = g_free.pos.z; out5[3] = g_free.yaw; out5[4] = g_free.pitch;
    return g_free.active ? 1 : 0;
}
extern "C" __declspec(dllexport) void __cdecl DroneCam_SetFreeCam(const float* in5)   // the free camera on at this pose
{
    memcpy(g_poseIn, in5, sizeof(g_poseIn));
    InterlockedExchange(&g_poseReq, 1);
}
extern "C" __declspec(dllexport) void __cdecl DroneCam_HoldFreeCam(int hold) { InterlockedExchange(&g_freeHold, hold ? 1 : 0); }

// 1.1.0: the mouse wheel sets the free camera's speed: a hook on the game window's thread's messages (taken away from
// the game while the free camera is on)
static LRESULT CALLBACK WheelHook(int code, WPARAM wp, LPARAM lp)
{
    if (code >= 0 && wp == PM_REMOVE && lp) {
        MSG* m = (MSG*)lp;
        if (m->message == WM_MOUSEWHEEL && g_free.active) {
            InterlockedExchangeAdd(&g_wheel, (short)HIWORD(m->wParam));
            m->message = WM_NULL;
        }
    }
    return CallNextHookEx(g_wheelHook, code, wp, lp);
}
static void WheelHookOn()
{
    if (g_wheelHook) return;
    HWND w = GetForegroundWindow();
    DWORD pid = 0, tid = w ? GetWindowThreadProcessId(w, &pid) : 0;
    if (!tid || pid != GetCurrentProcessId()) return;
    g_wheelHook = SetWindowsHookExA(WH_GETMESSAGE, WheelHook, 0, tid);
    Log("free camera: the mouse wheel %s (thread %lu)", g_wheelHook ? "hooked" : "not hooked", tid);
}

// the mouse is held at the centre of the game window (NewLook's editor uses the same point)
static void FreeCam_Anchor()
{
    HWND w = GetForegroundWindow();
    RECT rc;
    if (w && GetClientRect(w, &rc)) {
        POINT c = { rc.right / 2, rc.bottom / 2 };
        ClientToScreen(w, &c);
        g_free.anchor = c;
        SetCursorPos(c.x, c.y);
    } else GetCursorPos(&g_free.anchor);
}

static void FreeCam_Step(float* M, V3 R, V3 U, V3 F, V3 P, V3 T, float* fov, float dt)
{
    const Config& c = g_cfg;
    FreeCam& f = g_free;
    bool fg = GameIsForeground() && !g_freeHold;   // (held by NewLook's benchmark: no input)
    float hs = Dot(Cross(R, U), F) < 0.0f ? 1.0f : -1.0f;   // which way a growing yaw turns on screen
    if (!(f.fovGame > 1.0f && f.fovGame < 170.0f)) f.fovGame = (*fov > 1.0f && *fov < 170.0f) ? *fov : 60.0f;
    if (!(f.fov > 1.0f)) f.fov = f.fovGame;
    // the car: followed (the camera carried with it), its speed (per game second: for the blur, kept while frozen)
    V3 carStep = { 0, 0, 0 };
    if (Finite(T)) {
        if (f.haveT && Len(T - f.lastT) < 25.0f) {
            carStep = T - f.lastT;
            float gs = f.frozen ? 0.0f : f.timeScale;
            if (gs > 0.02f && dt > 0.0f) {
                V3 v = carStep * (1.0f / (dt * gs));
                float a = 1.0f - expf(-dt / 0.15f);
                f.carVel = f.carVel + (v - f.carVel) * a;
            }
        }
        f.lastT = T; f.haveT = true;
    }
    f.follow = c.freeCamFollow != 0;
    if (f.follow) { f.pos = f.pos + carStep; if (f.sInit) f.sPos = f.sPos + carStep; }
    bool ctl = fg && KeyDown(VK_CONTROL);
    if (ctl) {   // Ctrl+E / D zoom in / out, Ctrl+S / F roll (Shift: faster)
        float k = KeyDown(VK_SHIFT) ? 3.0f : 1.0f;
        if (KeyDown('E')) f.fov *= expf(-0.7f * dt * k);
        if (KeyDown('D')) f.fov *= expf(0.7f * dt * k);
        f.fov = Clamp(f.fov, 3.0f, 130.0f);
        if (KeyDown('S')) f.roll -= 30.0f * dt * k;
        if (KeyDown('F')) f.roll += 30.0f * dt * k;
        if (f.roll > 180.0f) f.roll -= 360.0f; else if (f.roll < -180.0f) f.roll += 360.0f;
    }
    {   // the wheel: the speed x1.2 a notch, kept in the ini
        LONG wh = InterlockedExchange(&g_wheel, 0);
        if (wh) {
            g_cfg.freeCamSpeed = Clamp(c.freeCamSpeed * powf(1.2f, wh / 120.0f), 0.5f, 200.0f);
            char b[32]; _snprintf(b, sizeof(b) - 1, "%.2f", g_cfg.freeCamSpeed); b[sizeof(b) - 1] = 0;
            WritePrivateProfileStringA("DroneCam", "FreeCamSpeed", b, g_iniPath);
        }
    }
    if (fg) {
        float zs = Clamp(f.fov / f.fovGame, 0.1f, 1.5f);   // (zoomed in: the mouse and the arrows turn slower)
        float turn = 40.0f * kDeg * dt * (KeyDown(VK_CONTROL) ? 0.3f : 1.0f) * zs;
        if (KeyDown(VK_LEFT)) f.yaw -= turn * hs;
        if (KeyDown(VK_RIGHT)) f.yaw += turn * hs;
        if (KeyDown(VK_UP)) f.pitch += turn;
        if (KeyDown(VK_DOWN)) f.pitch -= turn;
        // the mouse turns the camera, except while NewLook's lamp editor drags with it
        static int(__cdecl * captured)() = 0;
        static bool looked;
        if (!looked) {   // NewLook (was NFSLight before its 1.64)
            looked = true;
            HMODULE nl = GetModuleHandleA("NewLook.asi");
            if (nl) captured = (int(__cdecl*)())GetProcAddress(nl, "NewLook_MouseCaptured");
            else if ((nl = GetModuleHandleA("NFSLight.asi")) != 0) captured = (int(__cdecl*)())GetProcAddress(nl, "NFSLight_MouseCaptured");
        }
        bool look = c.freeCamMouse && !(captured && captured());
        if (look && !f.looking) FreeCam_Anchor();
        f.looking = look;
        // 1.1.0-dev.8: with FPS Unlock this runs once per 60 Hz step, but the steps fall on rendered frames: the real time
        // between two reads wobbles 10..23 ms at 100-200 fps, so the mouse counts read per step did too (+-35 %), while
        // every step is shown 1/60 s long (FPS Unlock blends the view): turning judderd. The counts are now kept and
        // given out at the steps' pace: a step longer than 1/60 s hands the rest to the next (nothing is lost)
        static double mouseT;
        static float pendX, pendY;
        double mnow = Now();
        float mdt = (float)(mnow - mouseT);
        mouseT = mnow;
        if (look) {
            POINT cp;
            if (GetCursorPos(&cp)) {
                pendX += (float)(cp.x - f.anchor.x);
                pendY += (float)(cp.y - f.anchor.y);
                SetCursorPos(f.anchor.x, f.anchor.y);
            }
            float frac = 1.0f;
            if (c.freeCamMouseEven && dt > 0.0f && mdt > dt && mdt < 0.25f) frac = dt / mdt;
            float ux = pendX * frac, uy = pendY * frac;
            pendX -= ux; pendY -= uy;
            f.yaw += ux * c.freeCamMouseSens * kDeg * hs * zs;
            f.pitch -= uy * c.freeCamMouseSens * kDeg * zs;
        } else { pendX = pendY = 0.0f; }
        f.pitch = Clamp(f.pitch, -89.0f * kDeg, 89.0f * kDeg);
    }
    V3 fwd = { sinf(f.yaw) * cosf(f.pitch), sinf(f.pitch), cosf(f.yaw) * cosf(f.pitch) };
    V3 up0 = { 0, 1, 0 };
    V3 right = Norm(Cross(up0, fwd));
    if (Dot(Cross(R, U), F) < 0.0f) right = right * -1.0f;  // match the game's handedness
    if (fg && !ctl) {   // (1.1.0: A down, W left to the game; Ctrl: zoom and roll instead; the wheel: the speed)
        float k = KeyDown(VK_SHIFT) ? 4.0f : 1.0f;
        float v = c.freeCamSpeed * k * dt;
        if (KeyDown('E')) f.pos = f.pos + fwd * v;
        if (KeyDown('D')) f.pos = f.pos - fwd * v;
        if (KeyDown('S')) f.pos = f.pos + right * v;
        if (KeyDown('F')) f.pos = f.pos - right * v;
        if (KeyDown('R') || KeyDown(VK_SPACE) || KeyDown(VK_PRIOR)) f.pos = f.pos + up0 * v;
        if (KeyDown('A') || KeyDown(VK_NEXT)) f.pos = f.pos - up0 * v;
    }
    // 1.1.0: what is shown glides after where the keys and the mouse put it (FreeCamSmooth: its time, s; 0 none)
    if (!f.sInit || !Finite(f.sPos)) { f.sInit = true; f.sPos = f.pos; f.sYaw = f.yaw; f.sPitch = f.pitch; f.sRoll = f.roll; f.sFov = f.fov; }
    float a = c.freeCamGlide && c.freeCamSmooth > 0.001f && !g_freeHold ? 1.0f - expf(-dt / c.freeCamSmooth) : 1.0f;   // (1.1.0: plain by default)
    float dy = f.yaw - f.sYaw;
    while (dy > 3.14159265f) { dy -= 6.2831853f; f.sYaw += 6.2831853f; }
    while (dy < -3.14159265f) { dy += 6.2831853f; f.sYaw -= 6.2831853f; }
    f.sPos = f.sPos + (f.pos - f.sPos) * a;
    f.sYaw += dy * a; f.sPitch += (f.pitch - f.sPitch) * a; f.sRoll += (f.roll - f.sRoll) * a;
    f.sFov *= powf(f.fov / f.sFov, a);
    V3 sf = { sinf(f.sYaw) * cosf(f.sPitch), sinf(f.sPitch), cosf(f.sYaw) * cosf(f.sPitch) };
    V3 sr = Norm(Cross(up0, sf));
    V3 su = Cross(sf, sr);
    if (Dot(Cross(R, U), F) < 0.0f) sr = sr * -1.0f;
    float rc = cosf(f.sRoll * kDeg), rs = sinf(f.sRoll * kDeg) * -hs;   // (the roll: Q to the left, T to the right on screen)
    V3 r2 = sr * rc + su * rs, u2 = su * rc - sr * rs;
    if (Finite(f.sPos) && Finite(sf) && Finite(r2) && Finite(u2)) { Store(M, r2); Store(M + 4, u2); Store(M + 8, sf); Store(M + 12, f.sPos); }
    if (f.sFov > 1.0f && f.sFov < 170.0f) *fov = f.sFov;
    Control_Suspend();
}

// 1.1.0-dev.8: the world's streaming follows the free camera. From the decrypted image: the world streamer is
// [[0x10EDADC] + 4] (state +0xEF858, 0xC = the world loaded). Its focus mode +0xEF868: 1 = a position the game posts
// (message 4: the focus +0xEF810, its direction +0xEF820), 2 = the render view's camera (message 5: view block
// [[0x10EDAF4] + 4] +0x140 the position, +0x130 the forward axis), 3 = locked at a position (message 0x17; messages 4 and
// 5 leave it alone, 0x18 unlocks to 0), 4 / 5 loading moves. Each frame 0x558740 (from 0x55AE50) hands the focus to
// 0x5586E0, which picks the sections to load. In the free camera the focus stayed where the game posted it (at the car):
// no sections, lights or LODs loaded around the camera. It is now locked (3) at the camera while the free camera is
// on, and given back after
struct StreamLock { bool on; DWORD w; int oldMode; float oldPos[4], oldDir[4]; DWORD nextLog; };
static StreamLock g_stream;
static DWORD Stream_World()
{
    DWORD p = 0, w = 0;
    if (!SafeRead((void*)0x10EDADC, &p, 4) || !p || !SafeRead((void*)(p + 4), &w, 4) || w < 0x10000) return 0;
    int st = -1;
    if (!SafeRead((void*)(w + 0xEF858), &st, 4) || st != 0xC) return 0;   // (the world not loaded: leave it alone)
    return w;
}
static void Stream_Release(const char* why)
{
    if (!g_stream.on) return;
    g_stream.on = false;
    DWORD w = Stream_World();
    if (!w || w != g_stream.w) { Log("free camera: streaming focus dropped (%s, the world changed)", why); return; }
    __try {
        int* mode = (int*)(w + 0xEF868);
        if (*mode == 3) {   // (still ours: what it was before, and the game posts its own focus again)
            memcpy((void*)(w + 0xEF810), g_stream.oldPos, 16);
            memcpy((void*)(w + 0xEF820), g_stream.oldDir, 16);
            *mode = g_stream.oldMode;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    Log("free camera: streaming focus given back to the game (mode %d, %s)", g_stream.oldMode, why);
}
static void Stream_Follow(V3 pos, V3 fwd)
{
    if (!g_cfg.freeCamStream || !Finite(pos) || !Finite(fwd)) { Stream_Release("off"); return; }
    DWORD w = Stream_World();
    if (!w) { if (g_stream.on && g_stream.w) { g_stream.on = false; Log("free camera: streaming focus dropped (no world)"); } return; }
    if (g_stream.on && w != g_stream.w) g_stream.on = false;   // (another world: take it again)
    __try {
        int* mode = (int*)(w + 0xEF868);
        if (!g_stream.on) {
            int m = *mode;
            if (m == 4 || m == 5 || m < 0 || m > 5) return;   // (the game is moving the world itself: wait)
            g_stream.on = true; g_stream.w = w; g_stream.oldMode = m;
            memcpy(g_stream.oldPos, (void*)(w + 0xEF810), 16);
            memcpy(g_stream.oldDir, (void*)(w + 0xEF820), 16);
            Log("free camera: streaming focus taken (game mode %d at %.1f %.1f %.1f; camera at %.1f %.1f %.1f)",
                m, g_stream.oldPos[0], g_stream.oldPos[1], g_stream.oldPos[2], pos.x, pos.y, pos.z);
        }
        int m = *mode;
        if (m == 4 || m == 5) return;   // (a loading move started meanwhile: the game's)
        float* fp = (float*)(w + 0xEF810);
        float* fd = (float*)(w + 0xEF820);
        fp[0] = pos.x; fp[1] = pos.y; fp[2] = pos.z; fp[3] = 1.0f;
        fd[0] = fwd.x; fd[1] = fwd.y; fd[2] = fwd.z; fd[3] = 0.0f;
        *mode = 3;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_stream.on = false; return; }
    if (g_cfg.logLevel >= 1 && GetTickCount() - g_stream.nextLog < 0x80000000u) {
        g_stream.nextLog = GetTickCount() + 5000;
        Log("free camera: streaming around %.1f %.1f %.1f", pos.x, pos.y, pos.z);
    }
}

static void FreeCam_Toggle(V3 F, V3 P)
{
    FreeCam& f = g_free;
    f.active = !f.active;
    if (f.active) {
        f.roll = 0.0f; f.fov = 0.0f; f.fovGame = 0.0f; f.follow = false; f.frozen = g_cfg.freeCamPhoto != 0; f.timeScale = 1.0f;   // (the photo mode: time stopped at once)
        WheelHookOn();
        f.haveT = false; f.sInit = false;
        f.carVel = Finite(g_st.vel) ? g_st.vel : V3{ 0, 0, 0 };   // (1.1.0-dev.4: the car's speed before entering: time is stopped at once, so it can't be measured here)
        Log("photo: car speed at entry %.1f km/h", Len(f.carVel) * 3.6f);
        f.pos = P;
        f.yaw = atan2f(F.x, F.z);
        f.pitch = asinf(Clamp(F.y, -1.0f, 1.0f));
        FreeCam_Anchor();
        f.looking = true;
        Log("free camera: on at %.1f %.1f %.1f", P.x, P.y, P.z);
    } else {
        Control_Resume();
        ResetMotion();
        Photo_RestoreScale();
        Stream_Release("free camera off");
        g_photo.active = 0; ++g_photo.tick;
        Log("free camera: off");
    }
}

// 0.28: the pursuit probe (research for the cop scene: the chase starts, the camera shows the cop who saw you). From
// the decrypted image: the world = [0x1177868]; its DrivingFactsManager at +0x24F70 (its update 0x643650, called from
// 0x6ABDF2 with world + 0x24F70): +0x694 the closest cop's race-car index (ClosestCopRaceCarIndex), +0x698 the one
// behind, +0x6A0 the bearing to it, +0x6A4 the distance to the closest cop behind, +0x6A8 to the closest chasing,
// +0x6AC to the closest not chasing; +0x6C0 the race cars (+0xA5D0: 24 vehicle pointers). A vehicle's place:
// 0x6B9EA0 (thiscall, out vec4). The player's pursuit: [world + 0x2F410] + i * 0x8B0: +0x89C "HasChaseStarted"
// (getter 0x6DB740), +0x88C the next getter's. The sim clock: [[0x10EDACC] + 4] + 0x38: its step = f[+0x10] *
// f[+0x14] (GetSimTimeStep 0x677D00), +0x1C running
static double g_ppNext;
static int g_ppLastChase = -1;
// a vehicle's place without calling the game (0x6B9EA0 -> 0x83BE30 -> 0x573420: movaps into the caller's buffer):
// its handle [veh + 0xA0] + the word [[0x10EDAE4] + 4] + 0x293C -> the object [0x10EDB68 + i * 4] -> its place at +0x110
static bool VehiclePos(DWORD veh, V3& out)
{
    DWORD h = 0, m = 0, m4 = 0, o = 0;
    short base = 0;
    float f[3];
    if (!veh || !SafeRead((void*)(veh + 0xA0), &h, 4)) return false;
    if (!SafeRead((void*)0x10EDAE4, &m, 4) || !m || !SafeRead((void*)(m + 4), &m4, 4) || !m4) return false;
    if (!SafeRead((void*)(m4 + 0x293C), &base, 2)) return false;
    int i = (short)(base + (short)h);
    if (i < 0 || i > 65535 || !SafeRead((void*)(0x10EDB68 + i * 4), &o, 4) || !o) return false;
    if (!SafeRead((void*)(o + 0x110), f, 12) || !(f[0] == f[0]) || fabsf(f[0]) > 1e6f) return false;
    out = V3{ f[0], f[1], f[2] };
    return true;
}
// 0.47: the player's car: its place and axes (the object's matrix before its place: rows right, up, forward, origin
// on the road), from the race's car list (as the pursuit probe finds the cops); checked: unit axes, up pointing up
// 0.52 (diagnostic, to tell the cars apart: per-car tail lights): the text a vehicle points to. Each dword of the
// vehicle (and of the object) that points at readable text (4+ printable characters) is logged with its offset,
// once per vehicle: two cars' logs side by side show which field names the car
static void CarIdProbe(DWORD car, DWORD obj, bool force)
{
    static DWORD lastCar, lastObj;
    if (!g_cfg.carIdProbe) return;   // (1.0.0: off unless asked for)
    if (car == lastCar && obj == lastObj && !force) return;
    lastCar = car; lastObj = obj;
    Log("car id probe: vehicle %08X object %08X", car, obj);
    {   // (0.53: the raw bytes too, a file per car: two cars' files compared show the id)
        static int k;
        char fn[MAX_PATH];
        _snprintf(fn, sizeof(fn) - 1, "%.*sDroneCam_car%d.bin", (int)(strrchr(g_iniPath, 92) ? strrchr(g_iniPath, 92) - g_iniPath + 1 : 0), g_iniPath, ++k);
        fn[sizeof(fn) - 1] = 0;
        static unsigned char buf[0x2000];
        memset(buf, 0, sizeof(buf));
        SafeRead((void*)car, buf, 0x1000);
        SafeRead((void*)obj, buf + 0x1000, 0x1000);
        if (FILE* f = fopen(fn, "wb")) { fwrite(buf, 1, sizeof(buf), f); fclose(f); Log("car id probe: bytes in %s", fn); }
    }
    DWORD bases[2] = { car, obj };
    for (int b = 0; b < 2; ++b) {
        if (!bases[b]) continue;
        DWORD block[0x200];
        if (!SafeRead((void*)bases[b], block, sizeof(block))) continue;
        int said = 0;
        for (int i = 0; i < 0x200 && said < 40; ++i) {
            DWORD p = block[i];
            if (p < 0x10000 || p > 0x7FFF0000) continue;
            char t[48] = {};
            if (!SafeRead((void*)p, t, 47)) continue;
            int k = 0;
            while (k < 47 && t[k] >= 0x20 && t[k] < 0x7F) ++k;
            if (k >= 4 && (t[k] == 0 || k == 47)) { t[k] = 0; Log("car id probe: %s +0x%03X -> \"%s\"", b ? "object" : "vehicle", i * 4, t); ++said; }
            else {
                // one level deeper: a pointer to a struct whose first dword points at text (a name object)
                DWORD p2 = 0;
                if (SafeRead((void*)p, &p2, 4) && p2 > 0x10000 && p2 < 0x7FFF0000 && SafeRead((void*)p2, t, 47)) {
                    k = 0;
                    while (k < 47 && t[k] >= 0x20 && t[k] < 0x7F) ++k;
                    if (k >= 6 && t[k] == 0) { Log("car id probe: %s +0x%03X -> [0] -> \"%s\"", b ? "object" : "vehicle", i * 4, t); ++said; }
                }
            }
        }
        // also the dwords right at the start that look like small ids (hash / index)
        Log("car id probe: %s first dwords %08X %08X %08X %08X %08X %08X %08X %08X", b ? "object" : "vehicle",
            block[0], block[1], block[2], block[3], block[4], block[5], block[6], block[7]);
    }
}

static bool PlayerCarFrame(V3& pos, V3& right, V3& up, V3& fwd)
{
    DWORD w = 0, rc = 0, car = 0, h = 0, m = 0, m4 = 0, o = 0;
    int pidx = -1;
    short base = 0;
    if (!SafeRead((void*)0x1177868, &w, 4) || !w || !SafeRead((void*)(w + 0x24F70 + 0x6C0), &rc, 4) || !rc) return false;
    if (!SafeRead((void*)(rc + 0xA6B4), &pidx, 4) || pidx < 0 || pidx >= 24) return false;
    if (!SafeRead((void*)(rc + 0xA5D0 + pidx * 4), &car, 4) || !car) return false;
    if (!SafeRead((void*)(car + 0xA0), &h, 4)) return false;
    if (!SafeRead((void*)0x10EDAE4, &m, 4) || !m || !SafeRead((void*)(m + 4), &m4, 4) || !m4) return false;
    if (!SafeRead((void*)(m4 + 0x293C), &base, 2)) return false;
    int i = (short)(base + (short)h);
    if (i < 0 || i > 65535 || !SafeRead((void*)(0x10EDB68 + i * 4), &o, 4) || !o) return false;
    {   // (0.55: the car's id; a new one: its tail lights read)
        DWORD id = 0;
        if (SafeRead((void*)(o + 0x10), &id, 4) && id && id != g_carId) {
            g_carId = id;
            Log("car: id %08X (its tail lights: [Car_%08X] in the ini, where set)", id, id);
            InterlockedExchange(&g_cfgReload, 1);
        }
    }
    float f[16];
    if (!SafeRead((void*)(o + 0xE0), f, 64)) return false;
    {   // (0.54: a car change keeps the same vehicle: a jump of the car (to the new one's place) probes again, 2 s on)
        static float lp[3]; static DWORD due; static bool had;
        float dx = f[12] - lp[0], dy = f[13] - lp[1], dz = f[14] - lp[2];
        if (had && dx * dx + dy * dy + dz * dz > 25.0f * 25.0f) due = GetTickCount() + 2000;
        had = true; lp[0] = f[12]; lp[1] = f[13]; lp[2] = f[14];
        bool force = due && (int)(GetTickCount() - due) >= 0;
        if (force) due = 0;
        CarIdProbe(car, o, force);
    }
    for (int k = 0; k < 16; ++k) if (!(f[k] == f[k]) || fabsf(f[k]) > 1e6f) return false;
    right = V3{ f[0], f[1], f[2] }; up = V3{ f[4], f[5], f[6] }; fwd = V3{ f[8], f[9], f[10] }; pos = V3{ f[12], f[13], f[14] };
    if (fabsf(Len(right) - 1) > 0.05f || fabsf(Len(up) - 1) > 0.05f || fabsf(Len(fwd) - 1) > 0.05f || up.y < 0.3f) return false;
    return true;
}

// 0.29: the cop scene's state: the pursuit just started (the cop's vehicle), running (its time), the clock's scale
// we write (restored when it ends or is cut off)
struct CopScene { bool pending, active, touched; DWORD car; float t, origScale; DWORD scaleAt; V3 pos; double nextOk;
                  float aimYaw, aimPitch; };
static CopScene g_cop;
// 1.1.1-dev.4: the billboard scene
struct BbScene { bool active, touched; float t, origScale, w0; DWORD scaleAt; double nextOk, climbAt, saidAt; int side; float flash, w, cur; };
static BbScene g_bb;
struct BbFx { float flash, desat, con, vig; };
static BbFx g_bbFx;
// 1.1.1-dev.5: the game's own count of billboards smashed. CollectablesManager = [[0x1177868] + 0x14E40] (found via the
// is-it-hit check 0x6FD0A0's callers); per collectable type a bit set of the ones hit at +0x420 + type * 0x94 (0x90
// bytes; 0x718C30 counts them, the stat TotalBillboardsHitAllPacks 0x719C10 sums types 3, 7, 10, 16, 19: the game and
// its packs). A new billboard: the count one up. (Smashing one found before does not count: the game's own rule.)
static int BbCount()
{
    DWORD g = 0, m = 0, n = 0;
    if (!SafeRead((void*)0x1177868, &g, 4) || !g || !SafeRead((void*)(g + 0x14E40), &m, 4) || !m) return -1;
    if (!SafeRead((void*)(m + 0x10D8), &n, 4) || n > 64) return -1;
    static const int kT[] = { 3, 7, 10, 16, 19 };
    int total = 0;
    for (int k = 0; k < 5; ++k) {
        if ((DWORD)kT[k] >= n) continue;
        DWORD bits[36];
        if (!SafeRead((void*)(m + 0x420 + kT[k] * 0x94), bits, sizeof(bits))) return -1;
        for (int i = 0; i < 36; ++i) { DWORD v = bits[i]; while (v) { v &= v - 1; ++total; } }
    }
    return total;
}
// 1.1.1-dev.6: every billboard, smashed before or not: the car's path crosses one's board. Its boxes from the game's
// TriggerData (HAWAII/TRIGGERS.BNDL, type 50, all 10.5 x 5.5 x 2 m), written by _DroneCam/tools/billboards_gen.py
#include "billboards.inc"
static int BbCrossed(V3 a, V3 b)   // the billboard whose board the move a -> b went through (-1: none)
{
    const int n = (int)(sizeof(kBillboards) / sizeof(kBillboards[0]));
    for (int i = 0; i < n; ++i) {
        const BbBox& q = kBillboards[i];
        V3 c = { q.x, q.y, q.z }, X = { q.ax, 0.0f, q.az }, Z = { -q.az, 0.0f, q.ax };
        V3 da = a - c, db = b - c;
        if (fabsf(da.x) > 60.0f || fabsf(da.z) > 60.0f) continue;
        float za = Dot(da, Z), zb = Dot(db, Z);
        if ((za > 0.0f) == (zb > 0.0f) || za == zb) continue;
        float u = za / (za - zb);
        V3 p = da + (db - da) * u;
        if (fabsf(Dot(p, X)) < q.sx * 0.5f + 1.5f && fabsf(p.y) < q.sy * 0.5f + 1.5f) return i;
    }
    return -1;
}
static int BbNearest(V3 a, float* dist)
{
    const int n = (int)(sizeof(kBillboards) / sizeof(kBillboards[0]));
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < n; ++i) { V3 c = { kBillboards[i].x, kBillboards[i].y, kBillboards[i].z }; float d = Len(c - a); if (d < bd) { bd = d; best = i; } }
    *dist = bd;
    return best;
}
static void BbRestore(const char* why)
{
    if (g_bb.scaleAt) {
        float one = g_bb.origScale;
        __try { *(float*)g_bb.scaleAt = one; } __except (EXCEPTION_EXECUTE_HANDLER) {}
        g_bb.scaleAt = 0;
    }
    if (g_bb.active) Log("billboard: %s", why);
    g_bb.active = false;
    g_bbFx.flash = g_bbFx.desat = g_bbFx.con = g_bbFx.vig = 0.0f;
}
static DWORD ClockScaleAddr()
{
    // 0.32: the game's own speed: [[0x10EDAD0] + 8] + 0x1531C (1.0, set once at 0x6AB032). Every frame 0x476647 copies
    // it (via 0x69FF30) into the sim clock's requested scale ([[0x10EDACC] + 4] + 0x50) and 0xAC8540 that into the
    // scale in use (+0x4C): 0.29 / 0.31 wrote those two, both replaced before the next step
    DWORD g = 0, w = 0;
    if (!SafeRead((void*)0x10EDAD0, &g, 4) || !g || !SafeRead((void*)(g + 8), &w, 4) || !w) return 0;
    return w + 0x1531C;
}
static void CopRestore(const char* why)
{
    if (g_cop.scaleAt) {
        float one = g_cop.origScale;
        __try { *(float*)g_cop.scaleAt = one; } __except (EXCEPTION_EXECUTE_HANDLER) {}
        g_cop.scaleAt = 0;
    }
    if (g_cop.active) Log("cop scene: %s", why);
    g_cop.active = false;
}
// 1.1.0: the photo mode's time: G freezes (the game's speed 0), , and . slower / faster (1, 1/2, 1/4, 1/10, 1/20, 1/50).
// Written every camera update while the free camera is on; the game's own (1) back when it ends or the camera stops
static const float kPhotoSpeeds[] = { 1.0f, 0.5f, 0.25f, 0.1f, 0.05f, 0.02f };
static void Photo_WriteScale(float s)
{
    DWORD sa = ClockScaleAddr();
    if (!sa) return;
    __try { *(float*)sa = s; } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    g_scaleWrote = s;
}
static void Photo_RestoreScale()
{
    if (g_scaleWrote >= 0.0f) { Photo_WriteScale(1.0f); g_scaleWrote = -1.0f; }
}
// 1.1.1-dev.12: stopped time at 0 (FreeCamFreeze 0): the game at exactly 0 updates the camera in jerks (it draws no
// new picture); so 0.0001 while the camera is moved, 0 once nothing is touched for 0.7 s (NewLook's photo average
// settles cleanest at 0). Watched from Photo_Watch (at 0 the camera's own update may not come): keys, mouse, pad
static volatile bool g_idleZero;
static DWORD g_moveTick;
static bool AnyInput()
{
    for (int vk = 1; vk < 255; ++vk) {
        if (vk == VK_CAPITAL || vk == VK_NUMLOCK || vk == VK_SCROLL) continue;
        if (GetAsyncKeyState(vk) & 0x8000) return true;
    }
    static POINT last; POINT cp;
    if (GetCursorPos(&cp)) {
        bool moved = cp.x != last.x || cp.y != last.y;
        last = cp;
        if (moved) return true;
    }
    if (g_xinput) {
        for (DWORD i = 0; i < 4; ++i) {
            PadState st;
            if (g_xinput(i, &st) != ERROR_SUCCESS) continue;
            const PadGamepad& p = st.pad;
            if (p.buttons || p.lt > 30 || p.rt > 30 || abs(p.lx) > 8000 || abs(p.ly) > 8000 || abs(p.rx) > 8000 || abs(p.ry) > 8000) return true;
        }
    }
    return false;
}
static DWORD WINAPI Photo_Watch(void*)
{
    // the camera's updates stop (a menu, a load; or the game's speed 0 stops them): the game's speed back to normal
    // so nothing stays frozen; if a freeze itself stopped them, freezes write a speed just above 0 from then on
    int n = 0;
    for (;;) {
        Sleep(20);   // (1.1.1-dev.12: 100 ms; quicker for the input; the old checks below every 100 ms still)
        DWORD now = GetTickCount();
        bool autoZero = g_free.active && g_free.frozen && g_cfg.freeCamFreeze <= 0.0f && g_scaleWrote >= 0.0f;
        if (autoZero) {
            if (GameIsForeground() && AnyInput()) g_moveTick = now;
            bool zero = now - g_moveTick > 700;
            if (zero != g_idleZero) {
                // (a menu while at 0.0001: the camera stops, the old check below puts the speed back as before)
                if (zero && now - g_camTick > 400) zero = false;
                if (zero != g_idleZero) { g_idleZero = zero; Photo_WriteScale(zero ? 0.0f : 1e-4f); }
            }
            if (g_idleZero) continue;   // (at 0 the camera's stop is ours, not a menu's)
        } else g_idleZero = false;
        if (++n % 5) continue;
        if (g_scaleWrote < 0.0f || GetTickCount() - g_camTick < 400) continue;
        if (g_scaleWrote == 0.0f && g_freezeMin == 0.0f && g_cfg.freeCamFreeze > 0.0f) {
            g_freezeMin = 1e-4f;
            Photo_WriteScale(g_freezeMin);
            Log("photo: the game's speed 0 stopped the camera: freezing at %g instead", g_freezeMin);
        } else {
            Photo_WriteScale(1.0f); g_scaleWrote = -1.0f;
            Log("photo: the camera stopped (a menu?): the game's speed back to normal");
        }
    }
}
static void Photo_Time(bool fg)
{
    FreeCam& f = g_free;
    static bool started;
    if (!started) { started = true; HANDLE h = CreateThread(0, 0, Photo_Watch, 0, 0, 0); if (h) CloseHandle(h); }
    if (fg) {
        if (KeyPressed('G', f.kFreeze)) { f.frozen = !f.frozen; Log("photo: time %s", f.frozen ? "frozen" : "runs"); }
    }
    f.timeScale = g_cfg.freeCamTime;
    float want = f.frozen ? (g_freezeMin > 0.0f ? g_freezeMin : g_cfg.freeCamFreeze) : f.timeScale;
    if (f.frozen && g_cfg.freeCamFreeze <= 0.0f) want = g_idleZero ? 0.0f : 1e-4f;   // (1.1.1-dev.12: 0 when idle, Photo_Watch)
    if (want != 1.0f || g_scaleWrote >= 0.0f) {
        if (want == 1.0f) Photo_RestoreScale();
        else Photo_WriteScale(want);   // (every update: the game may set its own again)
    }
}

static void PursuitProbe(double now)
{
    DWORD w = 0, rc = 0, ps = 0, ck = 0, ck1 = 0;
    if (!SafeRead((void*)0x1177868, &w, 4) || !w) return;
    DWORD dfm = w + 0x24F70;
    int i694 = -1, i698 = -1;
    float f6[4] = {};
    SafeRead((void*)(dfm + 0x694), &i694, 4);
    SafeRead((void*)(dfm + 0x698), &i698, 4);
    SafeRead((void*)(dfm + 0x6A0), f6, 16);
    SafeRead((void*)(dfm + 0x6C0), &rc, 4);
    SafeRead((void*)(w + 0x2F410), &ps, 4);
    int chase[2] = { -1, -1 }, n88c[2] = { -1, -1 };
    for (int i = 0; i < 2 && ps; ++i) {
        SafeRead((void*)(ps + i * 0x8B0 + 0x89C), &chase[i], 4);
        SafeRead((void*)(ps + i * 0x8B0 + 0x88C), &n88c[i], 4);
    }
    float clk[2] = {}; BYTE run = 0;
    if (SafeRead((void*)0x10EDACC, &ck, 4) && ck && SafeRead((void*)(ck + 4), &ck1, 4) && ck1) {
        SafeRead((void*)(ck1 + 0x38 + 0x10), clk, 8);
        SafeRead((void*)(ck1 + 0x38 + 0x1C), &run, 1);
    }
    int pidx = -1;
    if (rc) SafeRead((void*)(rc + 0xA6B4), &pidx, 4);
    bool changed = (chase[0] != 0) != (g_ppLastChase > 0) && g_ppLastChase >= 0;
    if (!changed && (now < g_ppNext || !g_cfg.pursuitProbe)) { if (g_ppLastChase < 0 || !changed) g_ppLastChase = chase[0] != 0 ? 1 : 0; return; }
    g_ppNext = now + ((chase[0] || (f6[1] > 0 && f6[1] < 120)) ? 0.5 : 3.0);
    g_ppLastChase = chase[0] != 0 ? 1 : 0;
    float cp[4] = {}; DWORD car = 0;
    int ci = i694 >= 0 && i694 < 24 ? i694 : i698;
    if (rc && ci >= 0 && ci < 24 && SafeRead((void*)(rc + 0xA5D0 + ci * 4), &car, 4) && car) {
        V3 v;
        if (VehiclePos(car, v)) { cp[0] = v.x; cp[1] = v.y; cp[2] = v.z; }
    }
    // 0.29: the pursuit started (0 -> chase): the cop scene, with the closest cop (the one who saw us)
    if (changed && chase[0] != 0 && car && g_cfg.copScene && now >= g_cop.nextOk && !g_cop.active) {
        g_cop.pending = true; g_cop.car = car;
    }
    if (g_cfg.pursuitProbe || changed) Log("pursuit%s: chase %d/%d (+88c %d/%d) | cop idx %d behind %d car %08X at %.1f %.1f %.1f | bearing %.2f dist behind %.1f chasing %.1f not %.1f | clock %.5f x %.4f run %d | player idx %d",
        changed ? " CHANGED" : "", chase[0], chase[1], n88c[0], n88c[1], i694, i698, car, cp[0], cp[1], cp[2], f6[0], f6[1], f6[2], f6[3],
        clk[0], clk[1], run, pidx);
}

static volatile LONG g_fxTick;   // (0.34: counts the updates that set the nitro look: NewLook fades it out when it stops)
// 1.1.0-dev.7: NFS13Fix (GAMEFIX) runs the game's simulation at its FrameRate (0 = the monitor's refresh rate, e.g. 240 Hz),
// not 60: with FixedStep=60 every step was taken as 1/60 s: speed, acceleration and drift 4x too small (no drift camera).
// FixedStep left at 60 with NFS13Fix: its rate, worked out as it does (its ini by the game, else the monitor's rate).
static float SimRate(float iniStep)
{
    static float rate = -1.0f;
    if (rate >= 0.0f) return rate;
    rate = iniStep;
    if (iniStep == 60.0f && GetModuleHandleA("NFS13Fix.asi")) {
        char ini[MAX_PATH];
        strncpy(ini, g_iniPath, MAX_PATH - 1); ini[MAX_PATH - 1] = 0;
        char* sl = strrchr(ini, 92);
        if (sl) { strcpy(sl + 1, "NFS13Fix.ini"); }
        int r = GetPrivateProfileIntA("Fix", "FrameRate", 0, ini);
        if (r <= 0) {
            DEVMODEA dm = {}; dm.dmSize = sizeof(dm);
            r = EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1 ? (int)dm.dmDisplayFrequency : 60;
        }
        if (r < 30) r = 30; if (r > 500) r = 500;
        rate = (float)r;
        Log("NFS13Fix (GAMEFIX) in the game: its simulation at %d Hz, our step 1/%d s (FixedStep=60 in the ini taken as 'the game's')", r, r);
    }
    return rate;
}

// ---------------------------------------------------------------- 1.1.1-dev.1: the crash photo replay (CrashMode 2)
// The game's crash goes on as it is (its crash camera, its reset: in a race the car is put back near the others); only
// what is shown is ours. When the gameplay camera goes off right after a crash of our car, the camera's active bit is
// kept on (as the free camera does against the idle scene), so the game draws our camera over its crash camera:
// time slows down (CrashPhotoSlowIn s, smooth) to CrashPhotoScale, CrashPhotoShots photo shots of the car from other
// sides (CrashPhotoShotMin..Max s each, a white flash at each cut), one longer last shot (CrashPhotoLast), then time
// speeds up back to 1 over CrashPhotoOut s, ease-in (slow at first, faster to the end). Times are real seconds.
// After it, our camera stays on until the game's crash is over (CrashPhotoKeepDrone): the car is followed from where
// the game puts it.
struct CrashPhoto {
    bool on, hold, gotCar, verify, haveLast; float t, holdT; int shot, nShots, last; float shotEnd[10]; int pausedFor;
    V3 cam, camVel, car, carFwd, aim, lastCar; float fov, roll, flash; float scale, peak, minSpd;
    unsigned seed; int prevSide; bool prevActive;
    int kind;   // (1.1.1-dev.7: 0 the crash replay, 1 the finish scene)
    float slowIn, scaleLo, out, ease, flashK, lookK, carSpeed; bool follow; V3 off, offVel;   // (the scene's own timing; the wide shot rides with the car)
};
static CrashPhoto g_cp;
static bool g_cpTail;   // (1.1.1-dev.3: our replay over, the game's crash camera still on)
static bool g_idleShown, g_idleBlocked;   // (1.1.1-dev.7: our idle shots on / the game's idle scene kept away)
static float g_nmEdge;   // (1.1.1-dev.7: a near miss's flash at the edges, for NewLook)
// 1.1.1-dev.3: NewLook: 1 = the game's crash overlay (its frame, the "CRASH" text) to be left out now
extern "C" __declspec(dllexport) int __stdcall DroneCam_GetCrashPhoto()
{
    if (GetTickCount() - g_camTick >= 300) return 0;
    if (g_cp.on && g_cp.kind == 1) return g_cfg.finHideHud ? 1 : 0;   // (1.1.1-dev.7: the finish scene)
    if (g_cfg.idleHideHud && (g_idleShown || g_idleBlocked)) return 1;   // (1.1.1-dev.7: the idle camera / the game's idle scene kept away)
    return g_cfg.cpHideHud && g_cfg.crashMode == 2 && (g_cp.on || g_cp.hold || g_cpTail) ? 1 : 0;
}
struct CpFx { float flash, desat, con, vig; };
static CpFx g_cpFx;
static float CpRand() { g_cp.seed = g_cp.seed * 1664525u + 1013904223u; return (float)((g_cp.seed >> 8) & 0xFFFF) / 65535.0f; }
static float Smooth01(float x) { x = Clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// the car now: its place and its flat heading (a tumbling car: still a sensible frame)
static bool Cp_Car(V3 T, V3 camF, V3& pos, V3& fwd)
{
    V3 r, u, f, p;
    if (PlayerCarFrame(p, r, u, f)) { pos = p + V3{ 0.0f, 0.5f, 0.0f }; fwd = f; }
    else if (Finite(T)) { pos = T; fwd = camF; }
    else return false;
    fwd.y = 0.0f;
    if (Len(fwd) < 0.1f) fwd = V3{ 0.0f, 0.0f, 1.0f };
    fwd = Norm(fwd);
    return true;
}
// a new shot: a side of the car (yaw from its nose), distance, height above it, field of view
// (1.1.1-dev.2: the user: too close, wider: distances x1.5..2, fov 48..68)
static void Cp_NewShot(bool last)
{
    static const float kShots[][4] = {   // yaw deg (0 = in front), m away, m up, fov deg
        { 35.0f, 6.5f, 0.4f, 58.0f }, { 95.0f, 7.5f, 1.2f, 52.0f }, { 150.0f, 8.0f, 3.0f, 58.0f }, { 25.0f, 4.5f, 6.5f, 65.0f },
        { 160.0f, 6.5f, 0.35f, 60.0f }, { 60.0f, 5.5f, 0.8f, 68.0f }, { 120.0f, 9.0f, 1.8f, 50.0f }, { 0.0f, 8.0f, 0.9f, 54.0f },
    };
    const int n = (int)(sizeof(kShots) / sizeof(kShots[0]));
    int k;
    if (last) k = -1;
    else { do { k = (int)(CpRand() * n) % n; } while (k == g_cp.last); g_cp.last = k; }
    float yaw, dist, up, fov;
    if (k < 0) { yaw = 70.0f; dist = 9.0f; up = 0.7f; fov = 50.0f; }   // the last: wide and low
    else { yaw = kShots[k][0]; dist = kShots[k][1]; up = kShots[k][2]; fov = kShots[k][3]; }
    int side = g_cp.prevSide > 0 ? -1 : 1;   // sides take turns
    if (CpRand() < 0.25f) side = -side;
    g_cp.prevSide = side;
    yaw *= (float)side;
    yaw += (CpRand() - 0.5f) * 20.0f;
    dist *= 0.9f + CpRand() * 0.2f;
    float a = yaw * kDeg;
    V3 f = g_cp.carFwd, rgt = Norm(Cross(V3{ 0.0f, 1.0f, 0.0f }, f));
    V3 dir = f * cosf(a) + rgt * sinf(a);
    g_cp.cam = g_cp.car + dir * dist + V3{ 0.0f, up, 0.0f };
    V3 toCar = g_cp.car - g_cp.cam;
    g_cp.camVel = Norm(toCar) * (dist * 0.04f);   // (a slow push in, m per real s; the field of view stays)
    g_cp.fov = fov;
    g_cp.roll = (CpRand() - 0.5f) * (last ? 4.0f : 8.0f);
    g_cp.aim = g_cp.car;
    g_cp.flash = 1.0f;
}
static void Cp_Start(V3 T, V3 F, const char* why, bool verify)
{
    const Config& c = g_cfg;
    unsigned seed = g_cp.seed; int prevSide = g_cp.prevSide; bool prevActive = g_cp.prevActive;
    memset(&g_cp, 0, sizeof(g_cp));
    g_cp.seed = seed; g_cp.prevSide = prevSide; g_cp.prevActive = prevActive;
    g_cp.on = true;
    g_cp.verify = verify; g_cp.peak = g_speedPeak; g_cp.minSpd = 1e9f;
    g_cp.seed ^= GetTickCount() * 2654435761u;
    g_cp.nShots = c.cpShots;
    float e = c.cpSlowIn;
    for (int i = 0; i < g_cp.nShots; ++i) { e += c.cpShotMin + (c.cpShotMax - c.cpShotMin) * CpRand(); g_cp.shotEnd[i] = e; }
    g_cp.shotEnd[g_cp.nShots] = e + c.cpLast;
    g_cp.shot = -1;   // (-1: the slow-down, seen from where our camera was)
    g_cp.last = -1;
    g_cp.scale = 1.0f;
    g_cp.gotCar = Cp_Car(T, F, g_cp.car, g_cp.carFwd);
    g_cp.cam = g_st.haveLastEye ? g_st.lastEye : g_cp.car - g_cp.carFwd * 6.0f + V3{ 0.0f, 1.5f, 0.0f };
    g_cp.camVel = g_st.haveLastEye && Finite(g_st.lastEyeVel) ? g_st.lastEyeVel : V3{ 0, 0, 0 };
    g_cp.aim = g_st.haveLastEye ? g_st.lastLook : g_cp.car;
    g_cp.fov = g_st.origFov > 1.0f && g_st.origFov < 170.0f ? g_st.origFov : 60.0f;
    g_cp.slowIn = c.cpSlowIn; g_cp.scaleLo = c.cpScale; g_cp.out = c.cpOut; g_cp.ease = c.cpEase; g_cp.flashK = c.cpFlash; g_cp.lookK = c.cpLook;
    Log("crash photo: start (%s), %d shots, %.2f s to the last, %.2f s in all", why, g_cp.nShots, g_cp.shotEnd[g_cp.nShots],
        g_cp.shotEnd[g_cp.nShots] + c.cpOut);
}
static void Cp_End(const char* why)
{
    if (!g_cp.on && !g_cp.hold) return;
    bool was = g_cp.on;
    g_cp.on = false; g_cp.hold = false;
    Photo_RestoreScale();
    g_cpFx.flash = g_cpFx.desat = g_cpFx.con = g_cpFx.vig = 0.0f;
    ResetMotion();
    Log("crash photo: %s %s", was ? "end" : "skip end", why);
}
// 1.1.1-dev.7: the finish scene's shots: 0 from beside the road ahead, the car going by; 1 (the last) wide, behind and
// above, riding with the car and pulling away while the time comes back
static void Fin_NewShot(int k)
{
    CrashPhoto& p = g_cp;
    V3 f = p.carFwd, rgt = Norm(Cross(V3{ 0.0f, 1.0f, 0.0f }, f));
    int side = (CpRand() < 0.5f) ? -1 : 1;
    p.follow = false; p.camVel = V3{ 0, 0, 0 };
    if (k == 0) {
        // where the slowed car is half-way through the shot, 3.5 m to its side, low: it comes at us and goes by
        float lead = Clamp(p.carSpeed * g_cfg.finScale * g_cfg.finPass * 0.55f, 4.0f, 45.0f);
        p.cam = p.car + f * lead + rgt * (3.6f * (float)side) + V3{ 0.0f, -0.1f, 0.0f };
        p.fov = 48.0f;
        p.roll = (float)side * 3.0f;
    } else {
        p.follow = true;
        p.off = f * -7.5f + rgt * (2.5f * (float)side) + V3{ 0.0f, 2.2f, 0.0f };
        p.offVel = f * -5.0f + V3{ 0.0f, 3.0f, 0.0f };   // (m per real s: back and up)
        p.cam = p.car + p.off;
        p.fov = 62.0f;
        p.roll = -(float)side * 2.0f;
    }
    p.aim = p.car;
    p.flash = 1.0f;
}
static void Fin_Start(V3 T, V3 F, float speed)
{
    const Config& c = g_cfg;
    unsigned seed = g_cp.seed; int prevSide = g_cp.prevSide; bool prevActive = g_cp.prevActive;
    memset(&g_cp, 0, sizeof(g_cp));
    g_cp.seed = seed ^ (GetTickCount() * 2654435761u); g_cp.prevSide = prevSide; g_cp.prevActive = prevActive;
    g_cp.on = true; g_cp.kind = 1;
    g_cp.nShots = 1;
    g_cp.shotEnd[0] = c.finSlowIn + c.finPass;
    g_cp.shotEnd[1] = g_cp.shotEnd[0] + c.finWide;
    g_cp.shot = -1; g_cp.last = -1; g_cp.scale = 1.0f;
    g_cp.slowIn = c.finSlowIn; g_cp.scaleLo = c.finScale; g_cp.out = c.finOut; g_cp.ease = 2.0f; g_cp.flashK = c.finFlash; g_cp.lookK = c.finLook;
    g_cp.carSpeed = speed;
    g_cp.gotCar = Cp_Car(T, F, g_cp.car, g_cp.carFwd);
    g_cp.cam = g_st.haveLastEye ? g_st.lastEye : g_cp.car - g_cp.carFwd * 6.0f + V3{ 0.0f, 1.5f, 0.0f };
    g_cp.camVel = g_st.haveLastEye && Finite(g_st.lastEyeVel) ? g_st.lastEyeVel : V3{ 0, 0, 0 };
    g_cp.aim = g_st.haveLastEye ? g_st.lastLook : g_cp.car;
    g_cp.fov = g_st.origFov > 1.0f && g_st.origFov < 170.0f ? g_st.origFov : 60.0f;
    Log("finish: scene start at %.1f m/s, %.2f s in all", speed, g_cp.shotEnd[1] + c.finOut);
}
// the player's race car: finished (1), racing / free roam (0), unknown (-1). Player + 0x5C8 / + 0x5CC: the finish time,
// (0, 0x80000000) before it (HasFinishedRace 0x6B8060; set at 0x6D0CE0, cleared at 0x6D3500)
static int PlayerFinished(DWORD* carOut)
{
    DWORD w = 0, rc = 0, car = 0, a = 0, b = 0;
    int pidx = -1;
    if (!SafeRead((void*)0x1177868, &w, 4) || !w || !SafeRead((void*)(w + 0x24F70 + 0x6C0), &rc, 4) || !rc) return -1;
    if (!SafeRead((void*)(rc + 0xA6B4), &pidx, 4) || pidx < 0 || pidx >= 24) return -1;
    if (!SafeRead((void*)(rc + 0xA5D0 + pidx * 4), &car, 4) || !car) return -1;
    if (!SafeRead((void*)(car + 0x5C8), &a, 4) || !SafeRead((void*)(car + 0x5CC), &b, 4)) return -1;
    if (carOut) *carOut = car;
    return (a != 0 || b != 0x80000000u) ? 1 : 0;
}
static bool Cp_Paused()
{
    DWORD ck = 0, ck1 = 0; BYTE run = 1;
    if (SafeRead((void*)0x10EDACC, &ck, 4) && ck && SafeRead((void*)(ck + 4), &ck1, 4) && ck1) SafeRead((void*)(ck1 + 0x38 + 0x1C), &run, 1);
    return run == 0;
}
// the camera of the current shot (dt: real s)
static void Cp_Cam(float* M, float* fov, V3 R, V3 U, V3 F, float dt)
{
    CrashPhoto& p = g_cp;
    if (p.shot < 0) {   // (the slow-down: our camera coasts on in game time, slowed with it, and stops)
        p.camVel = p.camVel * expf(-dt * p.scale / 0.25f);
        p.cam = p.cam + p.camVel * (dt * p.scale);
    } else if (p.follow) { p.off = p.off + p.offVel * dt; p.offVel = p.offVel * expf(-dt / 1.2f); p.cam = p.car + p.off; }
    else if (!p.hold) p.cam = p.cam + p.camVel * dt;
    float al = 1.0f - expf(-dt / (p.kind == 1 ? 0.04f : 0.06f));
    p.aim = p.aim + (p.car - p.aim) * al;
    V3 fw = p.aim - p.cam;
    if (!(Len(fw) > 0.05f)) return;
    fw = Norm(fw);
    V3 up0 = { 0.0f, 1.0f, 0.0f };
    V3 rt = Norm(Cross(up0, fw));
    if (Dot(Cross(R, U), F) < 0.0f) rt = rt * -1.0f;   // (the game's handedness)
    V3 up = Norm(Cross(fw, rt));
    if (up.y < 0.0f) up = up * -1.0f;
    float rc = cosf(p.roll * kDeg), rs = sinf(p.roll * kDeg);
    V3 r2 = rt * rc + up * rs, u2 = up * rc - rt * rs;
    if (Finite(p.cam) && Finite(fw) && Finite(r2) && Finite(u2)) { Store(M, r2); Store(M + 4, u2); Store(M + 8, fw); Store(M + 12, p.cam); }
    if (p.fov > 1.0f && p.fov < 170.0f) *fov = p.fov;
}
// one camera update of the replay (dt: real s); 1 runs, 0 over, -1 called off (not a crash)
static int Cp_Step(float* M, float* fov, V3 R, V3 U, V3 F, V3 T, float dt)
{
    const Config& c = g_cfg;
    CrashPhoto& p = g_cp;
    p.t += dt;
    float tEnd = p.shotEnd[p.nShots], total = tEnd + p.out;
    // the car
    V3 carNow, fwdNow;
    if (Cp_Car(T, F, carNow, fwdNow)) {
        if (p.haveLast && dt > 0.0f && p.scale > 0.02f) {   // (its speed per game second: a wall crash is checked by it)
            float v = Len(carNow - p.lastCar) / (dt * p.scale);
            if (v < p.minSpd) p.minSpd = v;
        }
        p.lastCar = carNow; p.haveLast = true;
        p.car = carNow; p.carFwd = fwdNow; p.gotCar = true;
    }
    if (p.verify && p.t >= 0.25f) {   // (1.1.1-dev.2: the camera went off at speed with no crash answer: a wall, or a race's end?)
        p.verify = false;
        if (!(p.minSpd < 0.6f * p.peak)) {
            Log("crash photo: not a crash (the car kept %.1f of %.1f m/s): the game's camera", p.minSpd, p.peak);
            Cp_End("(not a crash)");
            return -1;
        }
        Log("crash photo: a crash (the car down to %.1f of %.1f m/s)", p.minSpd, p.peak);
    }
    if (p.t >= total) return 0;
    // time: smooth down, held, ease-in back up
    float s;
    if (p.t < p.slowIn) s = 1.0f - (1.0f - p.scaleLo) * Smooth01(p.t / p.slowIn);
    else if (p.t < tEnd) s = p.scaleLo;
    else s = p.scaleLo + (1.0f - p.scaleLo) * (p.kind == 1 ? Smooth01((p.t - tEnd) / (p.out > 0.001f ? p.out : 0.001f))
                                                           : powf(Clamp((p.t - tEnd) / (p.out > 0.001f ? p.out : 0.001f), 0.0f, 1.0f), p.ease));
    p.scale = s;
    Photo_WriteScale(s);
    // the shots
    int want = -1;
    if (p.t >= p.slowIn) { want = 0; while (want < p.nShots && p.t >= p.shotEnd[want]) ++want; }   // (nShots = the last)
    if (want != p.shot) {
        p.shot = want;
        if (p.kind == 1) Fin_NewShot(want); else Cp_NewShot(want >= p.nShots);
        Log("%s: shot %d%s at %.2f s, time x%.2f", p.kind == 1 ? "finish" : "crash photo", want + 1, want >= p.nShots ? " (last)" : "", p.t, s);
    }
    // the look: a flash at each cut, the photo grade while slowed
    p.flash *= expf(-dt / 0.12f);
    float look = p.lookK * (p.t < tEnd ? Smooth01(p.t / 0.15f) : 1.0f - Smooth01((p.t - tEnd) / (p.out > 0.001f ? p.out : 0.001f)));
    g_cpFx.flash = p.shot >= 0 ? p.flash * p.flashK : 0.0f;
    g_cpFx.desat = look * 0.6f; g_cpFx.con = look * 0.5f; g_cpFx.vig = look * 0.8f;
    InterlockedIncrement(&g_fxTick);
    Cp_Cam(M, fov, R, U, F, dt);
    return 1;
}
// from Update, before the camera is taken as off: true = this update is the replay's (the camera written)
static bool CrashPhoto_Update(unsigned char* obj, bool& active, float* M, float* fov, V3 R, V3 U, V3 F, V3 T, float dt)
{
    const Config& c = g_cfg;
    DWORD now = GetTickCount();
    bool wasActive = g_cp.prevActive, raw = active;
    g_cp.prevActive = active;
    // 1.1.1-dev.7: the race's finish (the player's finish time set): our finish scene
    static int finPrev = -1; static DWORD finCar, finTick;
    bool finNow = false;
    {
        DWORD car = 0;
        int fs = c.finOn ? PlayerFinished(&car) : -1;
        if (fs < 0 || car != finCar) { finCar = car; finPrev = fs; }
        else {
            if (fs == 1 && finPrev == 0) { finNow = true; finTick = now; Log("finish: the player's finish time set (speed %.1f m/s)", g_playerSpeed); }
            finPrev = fs;
        }
    }
    bool finRun = g_cp.on && g_cp.kind == 1;
    if (raw || c.crashMode != 2 || g_free.active) g_cpTail = false;
    if (finNow && !g_free.active && !Cp_Paused() && !finRun) {
        if (g_cp.hold || (g_cp.on && g_cp.kind == 0)) Cp_End("(the race's finish)");
        Fin_Start(T, F, g_speedPeak > g_playerSpeed ? g_speedPeak : g_playerSpeed);
        finRun = true;
    }
    if (finRun) {
        if (g_free.active) { Cp_End("(free camera)"); return false; }
        if (Cp_Paused()) { if (++g_cp.pausedFor > 3) { Cp_End("(the game paused)"); return false; } }
        else g_cp.pausedFor = 0;
        if (!active) { obj[-0x4C] |= 8; active = true; }
        int r = Cp_Step(M, fov, R, U, F, T, dt);
        if (r <= 0) { Cp_End("(finish scene over: the game's finish)"); active = raw; return false; }
        return true;
    }
    if (now - finTick < 5000 && finTick) { InterlockedExchange(&g_crashPending, 0); return false; }   // (no crash replay at the finish: its outro turns the camera off)
    if (c.crashMode != 2 || g_free.active) {
        if (g_cp.on || g_cp.hold) Cp_End(g_free.active ? "(free camera)" : "(mode changed)");
        if (c.crashMode == 2) InterlockedExchange(&g_crashPending, 0);   // (the test key does nothing in the free camera)
        return false;
    }
    bool test = InterlockedExchange(&g_crashPending, 0) != 0;
    if (!g_cp.on && !g_cp.hold) {
        if (!active && wasActive && !Cp_Paused()) {
            bool crash = now - g_playerCrashTick < 600 ||
                         (g_crashCamFound > 0 && g_speedDrop > 3.0f && g_speedDrop > 0.12f * g_speedPeak);   // (a takedown of another car: we keep our speed, no replay)
            bool hit = now - g_hitTick < 600 && g_speedPeak > 8.0f && g_speedDrop > 4.0f && g_speedDrop > 0.15f * g_speedPeak;
            // 1.1.1-dev.2: a wall crash comes with no crash answer and no damage "yes" (seen in the log): the camera goes
            // off at speed; started at once, called off in 0.25 s if the car keeps its speed (a race's end, its outro)
            bool fast = g_crashCamFound == 0 && g_speedPeak > 12.0f;
            if (crash || hit || fast) {
                Cp_Start(T, F, crash ? "the game's crash of our car" : hit ? "a hard hit, the game's crash camera" : "the camera went off at speed: a wall?", !crash && !hit);
                Log("crash photo: speed %.1f m/s, lost %.1f; crash answer %lu ms ago, hit %lu ms ago", g_speedPeak, g_speedDrop,
                    now - g_playerCrashTick, g_hitTick ? now - g_hitTick : 0);
            } else return false;
        } else if (test && active) {
            Cp_Start(T, F, "test key", false);
        } else return false;
    }
    if (Cp_Paused()) {   // (the pause menu: never draw over it)
        if (++g_cp.pausedFor > 3) { Cp_End("(the game paused)"); return false; }
    } else g_cp.pausedFor = 0;
    if (g_cp.hold) {
        // 1.1.1-dev.2: the rest of the game's crash (3-4 s, its own camera and reset) runs fast under our last shot
        g_cp.holdT += dt;
        if (raw) { Log("crash photo: the game's crash over after %.2f s more", g_cp.holdT); Cp_End("(the game's crash is over)"); return false; }
        if (g_cp.holdT > c.cpHoldMax) { Cp_End("(held long enough: the game's camera)"); g_cpTail = true; return false; }
        Photo_WriteScale(c.cpSkip);
        obj[-0x4C] |= 8;
        active = true;
        Cp_Cam(M, fov, R, U, F, dt);
        return true;
    }
    if (!active) { obj[-0x4C] |= 8; active = true; }
    int r = Cp_Step(M, fov, R, U, F, T, dt);
    if (r < 0) { active = raw; return false; }
    if (r == 0) {
        if (!raw && c.cpSkip > 1.0f) {   // (the game's crash still on: hurried through under our last shot)
            g_cp.hold = true; g_cp.holdT = 0.0f;
            g_cpFx.flash = g_cpFx.desat = g_cpFx.con = g_cpFx.vig = 0.0f;
            Log("crash photo: the rest of the game's crash at x%.1f under the last shot", c.cpSkip);
            Photo_WriteScale(c.cpSkip);
            Cp_Cam(M, fov, R, U, F, dt);
            return true;
        }
        Cp_End(raw ? "(time back to normal)" : "(time back to normal; the game's crash camera for the rest)");
        g_cpTail = !raw;
        active = raw;
        return false;
    }
    return true;
}

// 1.1.1-dev.8: which side the near-missed car is on: +1 right, -1 left (the car's right axis), 0 not found. The game's
// object table ([0x10EDB68 + i * 4], each with its matrix at +0xE0, as the player's car) searched for the closest other
// car-like object beside us; none: an oncoming car passes on the left
static float NearMissSide(bool oncoming)
{
    // 1.1.1-dev.11: the object-table search never found a car (the log: "not found" every time); NewLook follows the
    // cars it draws (their places and velocities): NewLook_GetCars. The passed car: beside us (1..10 m across), from
    // 30 m behind to 15 m ahead, the closest across first
    typedef int(__cdecl* GetCarsFn)(float*, int);
    static GetCarsFn get; static DWORD tried;
    if (!get && GetTickCount() - tried > 5000) {
        tried = GetTickCount();
        HMODULE m = GetModuleHandleA("NewLook.asi");
        if (m) get = (GetCarsFn)GetProcAddress(m, "NewLook_GetCars");
    }
    V3 cp, cr, cu, cf;
    if (!PlayerCarFrame(cp, cr, cu, cf)) return oncoming ? -1.0f : 0.0f;
    float best = 1e9f, side = 0.0f, bLat = 0, bLon = 0; int n = 0;
    if (get) {
        static float buf[64 * 6];
        __try { n = get(buf, 64); } __except (EXCEPTION_EXECUTE_HANDLER) { get = 0; n = 0; }
        for (int i = 0; i < n; ++i) {
            V3 d = V3{ buf[i * 6], buf[i * 6 + 1], buf[i * 6 + 2] } - cp;
            if (!Finite(d) || fabsf(d.y) > 4.0f) continue;
            float lat = Dot(d, cr), lon = Dot(d, cf);
            if (fabsf(lat) < 1.0f || fabsf(lat) > 10.0f || lon < -30.0f || lon > 15.0f) continue;
            float score = fabsf(lat) + fabsf(lon) * 0.3f;
            if (score < best) { best = score; side = lat > 0.0f ? 1.0f : -1.0f; bLat = lat; bLon = lon; }
        }
    }
    static int said;
    if (said < 60) { ++said; Log("near miss: the car %s (%.1f m across, %.1f along; %d cars from NewLook%s)%s", side > 0 ? "on the right" : side < 0 ? "on the left" : "not found",
                                 bLat, bLon, n, get ? "" : ", NewLook_GetCars missing", side == 0.0f && oncoming ? ": oncoming, taken as left" : ""); }
    if (side == 0.0f && oncoming) side = -1.0f;
    return side;
}
// (1.1.1-dev.11: NewLook follows the cars only while asked: asked each second at speed)
static void NearMissPing(float speed)
{
    typedef int(__cdecl* GetCarsFn)(float*, int);
    static GetCarsFn get; static DWORD tried, last;
    if (speed < 8.0f || GetTickCount() - last < 1000) return;
    last = GetTickCount();
    if (!get && GetTickCount() - tried > 5000) { tried = GetTickCount(); HMODULE m = GetModuleHandleA("NewLook.asi"); if (m) get = (GetCarsFn)GetProcAddress(m, "NewLook_GetCars"); }
    float b[6];
    __try { if (get) get(b, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { get = 0; }
}
static void Update(unsigned char* obj)
{
    State& s = g_st;
    const Config& c = g_cfg;

    double now = Now();
    float dt = (float)(now - s.lastTime);
    s.lastTime = now;
    // frame rate: the game's logic runs per frame, so this is also the game speed
    if (dt > 0.0f && dt < 1.0f) {
        ++s.fpsFrames;
        if (dt > s.fpsWorst) s.fpsWorst = dt;
    }
    if (now - s.fpsStart >= 5.0) {
        if (s.fpsStart > 0.0 && c.logLevel >= 1)
            Log("perf: %.1f camera updates/s over %.1f s, slowest %.1f ms", s.fpsFrames / (now - s.fpsStart), now - s.fpsStart,
                s.fpsWorst * 1000.0f);
        s.fpsStart = now; s.fpsFrames = 0; s.fpsWorst = 0.0f;
    }
    if (!(dt > 0.0f) || dt > 0.25f) { dt = 1.0f / 60.0f; ResetMotion(); }
    // 0.21: the camera update runs once per simulation step (60 Hz), but with FPS Unlock the steps fall on rendered
    // frames: the PC's clock between them wobbles 14..17 ms with a 30 ms + 1 ms pair every ~12 steps, while the car
    // moved exactly 1/60 s each time: the drone's spring and the speed estimate jerked with it ("the car twitches in
    // the frame"). The game's own step instead.
    else if (c.fixedStep > 0.0f) dt = 1.0f / SimRate(c.fixedStep);
    s.time += dt * (g_bb.active && g_bb.scaleAt && g_bb.cur > 0.01f ? g_bb.cur : 1.0f);   // (1.1.1-dev.4: game time in the billboard's slow-down: the car's speed stays true)
    const double st = s.time;   // (the simulation's clock: the car's history is timed by it)

    bool fg = GameIsForeground();
    // 0.29: the cop scene cut off (the camera not drawn by us last update: a menu, a cutscene, off): time back
    if (g_cop.active && !g_cop.touched) CopRestore("cut off, time back to normal");
    if (g_bb.active && !g_bb.touched) BbRestore("cut off, time back to normal");
    g_bb.touched = false;
    {   // 0.30: who writes the clock's scale (the slow motion was written over): a hardware watch, once
        static bool armed;
        DWORD sa;
        if (!armed && c.pursuitProbe && (sa = ClockScaleAddr()) != 0) {
            armed = true;
            Probe_ArmDword((void*)sa, (unsigned long)g_exeBase + 0x1000, (unsigned long)g_exeBase + 0xB81E81);
        }
    }
    g_cop.touched = false;
    if (c.pursuitProbe || c.copScene) PursuitProbe(now);
    ReadPad();
    if (g_pad.buttons != s.lastPadButtons) {
        s.lastPadButtons = g_pad.buttons;
        if (g_pad.buttons && now >= s.nextPadLog) { s.nextPadLog = now + 0.5; Log("pad buttons 0x%04X", g_pad.buttons); }
    }
    if (fg) {
        if (KeyPressed(c.toggleKey, s.keyToggle)) {
            g_cfg.enabled = !g_cfg.enabled;
            Log("toggled: %s", g_cfg.enabled ? "ON" : "OFF");
        }
        if (InterlockedExchange(&g_cfgReload, 0)) {   // (0.22: NewLook's menu changed a setting)
            int en = g_cfg.enabled;
            LoadConfig();
            if (!InterlockedExchange(&g_cfgReloadEnabled, 0)) g_cfg.enabled = en;
        }
        if (KeyPressed(c.reloadKey, s.keyReload)) {
            int en = g_cfg.enabled;
            LoadConfig();
            g_cfg.enabled = en;
            Log("config reloaded");
        }
        if (KeyPressed(c.trafficKey, s.keyTraffic)) Traffic_Set(!g_traffic.off);
        if (KeyPressed(c.crashTestKey, s.keyCrashTest)) { InterlockedExchange(&g_crashPending, 1); Log("crash: test scene"); }
        if (KeyPressed(c.crashModeKey, s.keyCrashMode)) {
            g_cfg.crashMode = (g_cfg.crashMode + 1) % 3;   // (1.1.1-dev.1: 0 game, 1 drone scene, 2 photo replay over the game's crash)
            char mb[4] = { (char)('0' + g_cfg.crashMode), 0 };
            WritePrivateProfileStringA("DroneCam", "CrashMode", mb, g_iniPath);
            MessageBeep(g_cfg.crashMode ? MB_ICONASTERISK : MB_OK);
            Log("crash: mode %d (%s)", g_cfg.crashMode, g_cfg.crashMode == 1 ? "drone crash scene" : g_cfg.crashMode == 2 ? "photo replay over the game's crash" : "game crash camera");
        }
        if (KeyPressed(c.telemetryKey, s.keyTelemetry)) {
            if (g_telActive) TelemetryFlush(); else TelemetryStart(now);
        }
    }
    if (g_telActive && now - g_telStart >= c.telemetrySeconds) TelemetryFlush();
    Crash_DrainLog();
    Probe_Drain();

    float* M = (float*)obj;
    float* fov = (float*)(obj + 0x80);
    V3 T = Load((float*)(obj + 0x150));
    bool active = (obj[-0x4C] & 8) != 0;

    if (obj != s.obj) {
        Log("camera object %p", obj);
        s.trafficAutoDone = false;
        s.obj = obj; s.haveOrig = false;
        ResetMotion();
        Heading_Reset();
    }
    memcpy(s.origMat, M, sizeof(s.origMat));
    s.origFov = *fov;
    s.haveOrig = true;

    if (c.cameraProbe && !s.probeArmed && g_exeBase) {
        s.probeArmed = true;
        Probe_Arm(obj - 0x4C, (unsigned long)g_exeBase + 0x1000, (unsigned long)g_exeBase + 0xB81E81);
    }
    if (active != s.lastActive) {
        s.lastActive = active;
        Log("camera: gameplay camera %s (crash decisions so far %ld)", active ? "back" : "hidden: cutscene / menu",
            g_crashDecisions);
        if (!active) CrashCameraStarted();
    }
    V3 R = Load(M), U = Load(M + 4), F = Load(M + 8), P = Load(M + 12);
    // 0.40: the idle camera. Input: the system's last input (keys, mouse), the pad's state, the car moving; nothing for
    // IdleCamAfter: our idle shots. The game's own idle scene (~60 s: it turns the gameplay camera off) kept away the
    // way the free camera does it (the camera's active bit)
    {
        LASTINPUTINFO li = { sizeof(li) };
        double idleSec = 0.0;
        // (0.41: the pad by dead zones: a stick's noise changed it every frame, so nothing was ever idle)
        const PadGamepad& a = g_pad; const PadGamepad& b = s.idlePad;
        bool padMoved = a.buttons != b.buttons || abs((int)a.lt - b.lt) > 30 || abs((int)a.rt - b.rt) > 30 ||
                        abs((int)a.lx - b.lx) > 6000 || abs((int)a.ly - b.ly) > 6000 || abs((int)a.rx - b.rx) > 6000 || abs((int)a.ry - b.ry) > 6000;
        bool front = GameIsForeground();   // (0.43: keys, the mouse, the pad only while the game is in front)
        if (!front) padMoved = false;
        // 1.1.1-dev.8: the car moving by its own place, not the camera's look-at point: the game's idle scene moves that
        // point away (the user: its AFK screen still came; the log: "idle camera: end" 2 s after it was kept away)
        V3 icp, icr, icu, icf;
        bool icar = PlayerCarFrame(icp, icr, icu, icf);
        float carSpd = s.speed;
        if (icar) { carSpd = s.idleHaveCar && dt > 0.0f ? Len(icp - s.idleCarLast) / dt : 0.0f; s.idleCarLast = icp; s.idleHaveCar = true; }
        else s.idleHaveCar = false;
        bool input = padMoved || carSpd > 1.5f || s.idleLast <= 0.0 || TrailPreviewOn();   // (0.57: fitting the trails in NewLook's menu: not idle)
        if (padMoved || s.idleLast <= 0.0) s.idlePad = g_pad;
        if (front && GetLastInputInfo(&li) && GetTickCount() - li.dwTime < 400) input = true;
        if (input) s.idleLast = now;
        idleSec = now - s.idleLast;
        bool want = c.idleCam && idleSec >= c.idleCamAfter && !g_free.active && !g_sceneRunning && !g_cop.active;
        // (0.41: the game's idle scene comes at ~60 s: the gameplay camera going off with 40 s and more without input
        // is it, kept away even when ours waits longer; a menu or a cutscene comes after input)
        bool block = c.idleCam || c.idleBlock;   // (1.1.1-dev.7: the game's idle scene kept away with our idle shots off too)
        bool keep = block && idleSec >= (c.idleCam && c.idleCamAfter < 40.0f ? c.idleCamAfter : 40.0f) && !g_free.active && !g_sceneRunning && !g_cop.active;
        DWORD gi = g_gameIdleTick;
        if (!c.idleCam && block && gi && GetTickCount() - gi < 500 && !s.idleGameOff) {
            g_gameIdleTick = 0;
            s.idleGameOff = true;
            Log("idle camera: the game asked for its idle scene: kept away (IdleBlockGame; our idle shots off)");
        } else if (c.idleCam && gi && GetTickCount() - gi < 500 && !s.idleGameOff) {
            // (0.42: the game's own word that it is idle, whatever our input watch says: ours starts now)
            g_gameIdleTick = 0;
            s.idleGameOff = true;
            if (idleSec < c.idleCamAfter) { s.idleLast = now - c.idleCamAfter; idleSec = c.idleCamAfter; }
            want = c.idleCam && !g_free.active && !g_sceneRunning && !g_cop.active;
            keep = want;
            Log("idle camera: the game asked for its idle scene: ours instead");
        } else if (input) s.idleGameOff = false;
        else if (keep && !active && s.idlePrevRaw && !s.idleGameOff) { s.idleGameOff = true; Log("idle camera: the game's idle scene after %.0f s without input: kept away", idleSec); }
        s.idlePrevRaw = active;
        if (!block) s.idleGameOff = false;
        if (!active && Finite(P) && Finite(F) && ((s.idleOn && keep) || s.idleGameOff)) {
            obj[-0x4C] |= 8;
            active = true;
            if (!s.idleKept) { s.idleKept = true; Log("idle camera: kept the gameplay camera on (the game's idle scene)"); }
        }
        if (want && !s.idleOn && active) { s.idleOn = true;   // (only from the gameplay camera: a menu left open is not idle)
            s.idleStart = now; Log("idle camera: start (%.0f s without input)", idleSec); }
        else if (!want && s.idleOn) { s.idleOn = false; s.idleKept = false; s.idleW = 0.0f; Log("idle camera: end"); }
        if (!s.idleOn && !s.idleGameOff) s.idleKept = false;
        g_idleShown = s.idleOn; g_idleBlocked = s.idleGameOff && !input;
        // 1.1.1-dev.8: the look-at point while the game's idle scene is kept away: the car's place + its usual offset
        if (icar) {
            if (s.idleKept || s.idleGameOff) { if (s.idleHaveOff) T = icp + s.idleTOff; }
            else if (s.idlePrevRaw && Finite(T) && Len(T - icp) < 4.0f) { s.idleTOff = T - icp; s.idleHaveOff = true; }
        }
    }
    if (g_free.active && !active && c.freeCamKeepActive && Finite(P) && Finite(F)) {
        // the game went to an idle / attract scene because nobody drives: keep its gameplay camera on
        obj[-0x4C] |= 8;
        active = true;
        static DWORD said;
        if (GetTickCount() - said > 5000) { said = GetTickCount(); Log("free camera: kept the gameplay camera on (idle scene)"); }
    }
    if (CrashPhoto_Update(obj, active, M, fov, R, U, F, T, dt)) {   // (1.1.1-dev.1: the photo replay over the game's crash)
        g_camTick = GetTickCount();
        g_crash.active = false; g_sceneRunning = 0;
        return;
    }
    g_camTick = GetTickCount();
    if (!active || !Finite(P) || !Finite(T) || !Finite(F) || !(*fov > 1.0f && *fov < 170.0f)) {
        Photo_RestoreScale();   // (1.1.0: a menu over the photo mode: time runs there)
        ResetMotion();
        g_crash.active = false; g_sceneRunning = 0;
        Control_Resume();
        return;
    }
    if (fg && KeyPressed(c.freeCamKey, g_free.key)) FreeCam_Toggle(g_free.active ? F : Load(M + 8), P);
    if (InterlockedExchange(&g_poseReq, 0)) {   // NewLook's benchmark: to a stored viewpoint
        if (!g_free.active) FreeCam_Toggle(F, P);
        V3 np = { g_poseIn[0], g_poseIn[1], g_poseIn[2] };
        if (Finite(np)) { g_free.pos = np; g_free.yaw = g_poseIn[3]; g_free.pitch = Clamp(g_poseIn[4], -89.0f * kDeg, 89.0f * kDeg); }
        Log("free camera: put at %.1f %.1f %.1f (benchmark viewpoint)", np.x, np.y, np.z);
    }
    if (g_free.active) {
        g_crash.active = false; g_sceneRunning = 0;
        Photo_Time(fg && !g_freeHold);
        FreeCam_Step(M, R, U, F, P, T, fov, dt);
        Stream_Follow(Load(M + 12), Load(M + 8));   // (1.1.0-dev.8: the world loads around the free camera)
        g_photo.active = 1; g_photo.frozen = g_free.frozen; g_photo.follow = g_free.follow;
        g_photo.fov = g_free.fov; g_photo.fovGame = g_free.fovGame; g_photo.roll = g_free.roll;
        g_photo.timeScale = g_free.frozen ? 0.0f : g_free.timeScale; g_photo.smooth = c.freeCamGlide ? c.freeCamSmooth : 0.0f; g_photo.camSpeed = g_cfg.freeCamSpeed;
        g_photo.carVel[0] = g_free.carVel.x; g_photo.carVel[1] = g_free.carVel.y; g_photo.carVel[2] = g_free.carVel.z;
        g_photo.carPos[0] = T.x; g_photo.carPos[1] = T.y; g_photo.carPos[2] = T.z;
        g_photo.camPos[0] = g_free.sPos.x; g_photo.camPos[1] = g_free.sPos.y; g_photo.camPos[2] = g_free.sPos.z;
        ++g_photo.tick;
        return;
    }
    if (g_photo.active) { g_photo.active = 0; ++g_photo.tick; }
    Photo_RestoreScale();

    V3 D = P - T;
    float hd = sqrtf(D.x * D.x + D.z * D.z);
    float yawD = atan2f(D.x, D.z);  // direction from the car to the game camera

    // --- car motion from the look-at target, differentiated over fixed windows
    if (!s.haveMotion || (s.hist.count && Len(T - s.hist.p[s.hist.head]) > 25.0f)) {
        s.hist.Clear();
        V3 z = { 0, 0, 0 };
        s.vel = z; s.speed = s.accel = s.yawRate = s.drift = 0.0f;
        s.yaw.Reset(0); s.height.Reset(0); s.dist.Reset(0); s.look.Reset(0); s.roll.Reset(0); s.fov.Reset(0); s.frame.Reset(0);
        s.haveMotion = true;
    }
    int jv = s.hist.Older(c.velWindow);
    if (jv >= 0) {
        float span = (float)(st - s.hist.t[jv]);
        s.vel = (T - s.hist.p[jv]) * (1.0f / span);
        s.speed = sqrtf(s.vel.x * s.vel.x + s.vel.z * s.vel.z);
    }
    float velYaw = atan2f(s.vel.x, s.vel.z);
    s.hist.Push(st, T, s.speed, velYaw, s.vel.y);
    int jy = s.hist.Older(0.12);
    if (jy >= 0) {
        float span = (float)(st - s.hist.t[jy]);
        s.ay = Smooth(s.ay, (s.vel.y - s.hist.vy[jy]) / span, dt, 0.05f);
    }
    int ja = s.hist.Older(c.accelWindow);
    if (ja >= 0) {
        float span = (float)(st - s.hist.t[ja]);
        s.accel = Smooth(s.accel, (s.speed - s.hist.s[ja]) / span, dt, c.smoothAccel);
        s.yawRate = (s.speed > 3.0f && s.hist.s[ja] > 3.0f) ? WrapPi(velYaw - s.hist.yaw[ja]) / span : 0.0f;
    }

    g_playerSpeed = s.speed;
    {
        // speed this very frame (the windowed one lags a crash), and the top speed just before
        float inst = s.speed;
        int jp = s.hist.Older(0.03);
        if (jp >= 0 && st > s.hist.t[jp]) {
            V3 d = T - s.hist.p[jp];
            inst = sqrtf(d.x * d.x + d.z * d.z) / (float)(st - s.hist.t[jp]);
        }
        float peak = inst;
        for (int i = 0; i < s.hist.count; ++i) {
            int j = (s.hist.head - i + History::N) % History::N;
            if (st - s.hist.t[j] > 0.5) break;
            if (s.hist.s[j] > peak) peak = s.hist.s[j];
        }
        g_speedPeak = peak;
        g_speedDrop = peak - inst;
        // 0.39: a hard hit (much speed gone in an instant): the impact shake (and NewLook's flash), once per hit.
        // 0.41: only with the game's damage "yes" just before (hard braking, reversing then full gas lost speed too)
        DWORD hit = g_hitTick;
        bool hitNow = hit && GetTickCount() - hit < 450;
        if (!s.impactLatched && hitNow && g_speedDrop > c.impactMinDrop && g_speedDrop > 0.12f * peak) {
            s.impactLatched = true;
            float k = Clamp((g_speedDrop - c.impactMinDrop) / 18.0f + 0.35f, 0.35f, 1.0f);
            if (k > s.impact) s.impact = k;
            Log("impact: lost %.1f of %.1f m/s, shake %.2f", g_speedDrop, peak, k);
        } else if (!hitNow && g_speedDrop < c.impactMinDrop * 0.5f) s.impactLatched = false;
        s.impact *= expf(-dt / (c.impactTime / 3.0f));
        if (s.impact < 1e-3f) s.impact = 0.0f;
    }
    if (g_dmgPendingTick) {
        DWORD age = GetTickCount() - g_dmgPendingTick;
        bool hard = g_speedPeak > 8.0f && g_speedDrop > 6.0f && g_speedDrop > 0.2f * g_speedPeak;
        if (g_sceneRunning) {
            g_dmgPendingTick = 0;
        } else if (hard) {
            g_dmgPendingTick = 0;
            g_pendingSelf = 0;
            g_crashSceneUntil = GetTickCount() + 2500;
            InterlockedExchange(&g_crashPending, 1);
            Log("crash: damage hit on our car %p, speed %.1f -> %.1f m/s -> drone crash scene", g_dmgPendingCar,
                g_speedPeak, g_speedPeak - g_speedDrop);
        } else if (age > 350) {
            g_dmgPendingTick = 0;
            Log("crash: damage hit on our car without a hard stop (lost %.1f of %.1f m/s), no scene", g_speedDrop, g_speedPeak);
        }
    }

    // --- traffic: re-apply "off" when a new drive starts (races and loads restart traffic)
    if (!s.trafficAutoDone && s.speed > 3.0f && (c.trafficOffAtStart || g_traffic.off)) {
        s.trafficAutoDone = true;
        Traffic_Set(true);
    }

    // --- heading: the car's nose if found in memory, else the game camera (lags in turns)
    float camYaw = atan2f(F.x, F.z);
    float carYaw = camYaw;
    bool headingFound = c.headingSearch && Heading_Update(obj, T, s.vel, s.speed, s.yawRate, &carYaw);
    // 0.44: looking back. The game cuts its camera to the car's front in one frame (and back on release); the drone's
    // spring then flew through the car at speed, and with the nose unknown the flipped camera looked like a drift.
    // A cut of the direction to the camera (> 100 deg in a frame, the car not teleported) toggles it; while looking
    // back no drone, no poses, no look-ahead; both cuts are hard cuts (as the game's)
    s.lookCut = false;
    if (s.haveYawD && Len(T - s.prevT) < 10.0f && fabsf(WrapPi(yawD - s.prevYawD)) > 100.0f * kDeg) {
        // (0.45: on only while driving forward and the camera now ahead of the car; at a standstill the game also
        // re-places its camera (loads, restarts): that stuck it on, the drone off)
        bool ahead = s.speed > 5.0f && fabsf(WrapPi(yawD - velYaw)) < 80.0f * kDeg &&
                     (!headingFound || fabsf(WrapPi(yawD - carYaw)) < 80.0f * kDeg);
        if (s.lookBack || ahead) {
            s.lookBack = !s.lookBack;
            s.lookCut = true;
            Log("look back: %s (camera turned %.0f deg in a frame, %.0f km/h)", s.lookBack ? "on" : "off",
                fabsf(WrapPi(yawD - s.prevYawD)) / kDeg, s.speed * 3.6f);
        }
    }
    if (s.lookBack && ((headingFound && fabsf(WrapPi(yawD - carYaw)) > 120.0f * kDeg) ||
                       (s.speed > 3.0f && fabsf(WrapPi(yawD - velYaw)) > 120.0f * kDeg) || s.speed < 2.0f)) {
        // (0.45: also behind the motion again, or nearly stopped: never stuck on)
        s.lookBack = false; s.lookCut = true; Log("look back: off (the camera is behind the car again, or it stopped)");
    }
    s.haveYawD = true; s.prevYawD = yawD; s.prevT = T;
    if (s.lookBack && !headingFound) carYaw = WrapPi(camYaw + kPi);   // (the camera looks back: the nose is the other way)
    // 0.46: the tail lights' trail: a point a frame (moved), drawn as strongly as the car accelerates (nitro more)
    {
        // (0.47: only on nitro, and TrailAfter after it; the lights placed on the car itself: its matrix from the
        // game, else - as 0.46 - from the camera's point, which sits ahead of the car: the streaks began in front)
        // (0.50: the nitro itself (the game's state, last frame), not its look's value: that fades out slowly, so
        // TrailAfter was lost in it)
        // (0.60: TrailDelay of nitro first; then the whole streak in over TrailFadeIn and, after TrailAfter, all of it
        // out over TrailFadeOut: what was drawn faded slowly by its age and length before, long after the nitro)
        bool nit = c.tailTrails && s.nitroOnRaw && s.speed > 2.0f;
        s.trailNitroT = nit ? s.trailNitroT + dt : 0.0f;
        bool on = nit && s.trailNitroT >= c.trailDelay;
        if (on) s.trailHold = c.trailAfter; else s.trailHold -= dt;
        if (on != s.trailOnSaid) { s.trailOnSaid = on; Log("trails: nitro %s (points %d, strength %.2f)", on ? "on" : "off", g_trailCount, s.trailK); }
        bool act = on || s.trailHold > 0.0f;
        if (act) s.trailEnv = c.trailFadeIn < 0.001f ? 1.0f : Clamp(s.trailEnv + dt / c.trailFadeIn, 0.0f, 1.0f);
        else s.trailEnv = c.trailFadeOut < 0.001f ? 0.0f : Clamp(s.trailEnv - dt / c.trailFadeOut, 0.0f, 1.0f);
        s.trailK = act ? 1.0f : 0.0f;
        g_trailEnv = s.trailEnv;
        {   // (0.61: tyre smoke: a burnout whole, a drift by its speed)
            float dr = s.drift * Clamp((s.speed - 3.0f) / 10.0f, 0.0f, 1.0f);
            g_smkEmit = s.burn > dr ? s.burn : dr;
            g_smkVel[0] = s.vel.x; g_smkVel[1] = s.vel.y; g_smkVel[2] = s.vel.z;
        }
        if (!act && s.trailEnv <= 0.0f && g_trailCount) { TrailLock(); g_trailCount = 0; TrailUnlock(); }   // (gone out: none left to come back)
        V3 cp, cr, cu, cf, pl, pr, mid, ra, ua;
        bool frame = PlayerCarFrame(cp, cr, cu, cf) && Len(cp - T) < 8.0f;
        if (frame != s.trailFrame) { s.trailFrame = frame; Log("trails: the car's own matrix %s", frame ? "found" : "not found (from the camera's point)"); }
        if (frame) {
            if (s.speed > 5.0f && Dot(cf, s.vel) < 0.0f) { cf = cf * -1.0f; cr = cr * -1.0f; }   // (moving on nitro = forward)
            mid = cp - cf * c.trailBack + cu * c.trailHeight;
            pl = mid - cr * c.trailSide; pr = mid + cr * c.trailSide;
            ra = cr * (0.5f * c.trailWidth); ua = cu * (0.5f * c.trailTall);
        } else {
            float noseYaw = headingFound || s.lookBack ? carYaw : s.speed > 2.0f ? velYaw : carYaw;
            V3 fw = { sinf(noseYaw), 0.0f, cosf(noseYaw) }, rt = { fw.z, 0.0f, -fw.x };
            mid = T - fw * (c.trailBack + 2.2f) + V3{ 0.0f, c.trailHeight - 0.6f, 0.0f };
            pl = mid - rt * c.trailSide; pr = mid + rt * c.trailSide;
            ra = rt * (0.5f * c.trailWidth); ua = V3{ 0.0f, 0.5f * c.trailTall, 0.0f };
        }
        TrailLock();
        g_trailNow = now;
        { LARGE_INTEGER qc, fq; QueryPerformanceCounter(&qc); QueryPerformanceFrequency(&fq); g_trailQ = (double)qc.QuadPart / fq.QuadPart; }
        g_trailVel[0] = s.vel.x; g_trailVel[1] = s.vel.y; g_trailVel[2] = s.vel.z;
        {   // (0.56: the preview's lights and the way back, as now)
            V3 bk = frame ? cf * -1.0f : (mid - T) * (1.0f / (Len(mid - T) + 1e-6f));
            g_pvL[0] = pl.x; g_pvL[1] = pl.y; g_pvL[2] = pl.z; g_pvR[0] = pr.x; g_pvR[1] = pr.y; g_pvR[2] = pr.z;
            g_pvRa[0] = ra.x; g_pvRa[1] = ra.y; g_pvRa[2] = ra.z; g_pvUa[0] = ua.x; g_pvUa[1] = ua.y; g_pvUa[2] = ua.z;
            g_pvBack[0] = bk.x; g_pvBack[1] = bk.y; g_pvBack[2] = bk.z;
            g_pvHave = true;
        }
        if (Len(mid - s.trailLast) > 10.0f) g_trailCount = 0;   // (a teleport: a new start)
        if (Len(mid - s.trailLast) > 0.03f || g_trailCount == 0) {
            g_trailHead = (g_trailHead + 1) % kTrailN;
            TrailPt& p = g_trail[g_trailHead];
            p.l[0] = pl.x; p.l[1] = pl.y; p.l[2] = pl.z; p.r[0] = pr.x; p.r[1] = pr.y; p.r[2] = pr.z;
            p.rv[0] = ra.x; p.rv[1] = ra.y; p.rv[2] = ra.z; p.uv[0] = ua.x; p.uv[1] = ua.y; p.uv[2] = ua.z;
            p.k = s.trailK; p.t = now;
            if (g_trailCount < kTrailN) ++g_trailCount;
            s.trailLast = mid;
        }
        TrailUnlock();
    }
    float slip = WrapPi(velYaw - carYaw);
    if (!headingFound && c.proxyLagComp) {
        // The game camera trails the car in a turn, which looks like slip (about lag * yaw rate).
        // Learn the lag from ordinary cornering and subtract it.
        if (!s.lagInit) { s.camLag = c.proxyCamLag; s.lagNum = s.camLag * 0.05f; s.lagDen = 0.05f; s.lagInit = true; }
        if (s.speed > 10.0f && fabsf(s.yawRate) > 8.0f * kDeg && s.handbrakeTimer <= 0.0f && fabsf(slip) < 20.0f * kDeg) {
            float decay = expf(-dt / 20.0f);
            s.lagNum = s.lagNum * decay + slip * s.yawRate * dt;
            s.lagDen = s.lagDen * decay + s.yawRate * s.yawRate * dt;
            s.camLag = Clamp(s.lagNum / s.lagDen, 0.0f, 0.6f);
        }
        slip = WrapPi(slip - s.camLag * s.yawRate);
    }
    float slipStart = headingFound ? c.driftSlipStart : c.proxySlipStart;
    float slipFull = headingFound ? c.driftSlipFull : c.proxySlipFull;
    // Right after the handbrake a drift is likely: detect it earlier.
    if (fg && HandbrakeInput() && s.speed > c.driftMinSpeed) s.handbrakeTimer = c.handbrakeMemory;
    else s.handbrakeTimer = s.handbrakeTimer > dt ? s.handbrakeTimer - dt : 0.0f;
    if (s.handbrakeTimer > 0.0f) { slipStart *= c.handbrakeBoost; slipFull *= c.handbrakeBoost; }
    float driftTarget = 0.0f;
    if (fabsf(slip) < 120.0f * kDeg)
        driftTarget = SmoothStep(slipStart, slipFull, fabsf(slip) / kDeg) *
                      SmoothStep(c.driftMinSpeed, c.driftFullSpeed, s.speed);
    s.drift = Smooth(s.drift, driftTarget, dt, driftTarget > s.drift ? c.smoothDriftIn : c.smoothDriftOut);
    // +1 for a right-hand drift (nose pointing right of the travel direction)
    if (driftTarget > 0.05f) s.side = Smooth(s.side, (slip < 0 ? 1.0f : -1.0f) * c.driftSideSign, dt, c.smoothDriftIn);

    // --- burnout: standing still with gas + brake held
    bool burnIn = c.burnoutEnabled && fg && BurnoutInput();
    if (s.burnActive) {
        if (!burnIn || s.speed > c.burnoutExitSpeed) { s.burnActive = false; s.burnTimer = 0; Log("burnout: end"); }
    } else if (burnIn && s.speed < c.burnoutMaxSpeed) {
        s.burnTimer += dt;
        if (s.burnTimer >= c.burnoutDelay) { s.burnActive = true; Log("burnout: start"); }
    } else {
        s.burnTimer = 0;
    }
    s.burn = Smooth(s.burn, s.burnActive ? 1.0f : 0.0f, dt, s.burnActive ? c.smoothBurnoutIn : c.smoothBurnoutOut);

    // --- jumps: sustained free fall of the look-at target
    bool falling = c.jumpEnabled && s.speed > 6.0f && s.ay < c.jumpAccel;
    if (s.jumpActive) {
        s.jumpTime += dt;
        if (s.vel.y < s.jumpVy) s.jumpVy = s.vel.y;
        if (s.ay > -2.0f || s.jumpTime > 6.0f) {
            s.jumpActive = false;
            s.airTime = 0.0f;
            float impact = s.jumpVy < 0.0f ? (-s.jumpVy < 8.0f ? -s.jumpVy : 8.0f) : 0.0f;
            s.du.y -= impact * c.jumpLandKick;  // the drone dips with the landing
            // 1.1.0-dev.5: and a jolt (the impact shake's rattle, without the flash), by the landing's speed (2 m/s a
            // touch, 8 a hard one)
            float lk = Clamp((impact - 1.5f) / 6.5f, 0.0f, 1.0f) * c.jumpLandShake;
            if (lk > s.land) s.land = lk;
            Log("jump: landed after %.2f s, vertical speed %.1f m/s (jolt %.2f, dip %.2f m/s)", s.jumpTime, s.jumpVy, lk, impact * c.jumpLandKick);
        }
    } else if (falling) {
        s.airTime += dt;
        if (s.airTime >= c.jumpMinTime) {
            s.jumpActive = true; s.jumpTime = s.airTime; s.jumpVy = s.vel.y;
            Log("jump: airborne (vertical accel %.1f m/s^2, speed %.1f m/s)", s.ay, s.speed);
        }
    } else {
        s.airTime = 0.0f;
    }
    s.jump = Smooth(s.jump, s.jumpActive ? 1.0f : 0.0f, dt, s.jumpActive ? c.smoothJumpIn : c.smoothJumpOut);
    // 1.1.1-dev.4: a billboard: in flight (or just off a ramp: climbing fast) the car loses speed at once while nothing
    // in the air brakes it; not a crash (the car flies on), no brake held
    if (s.vel.y > 3.0f && s.speed > 10.0f) g_bb.climbAt = now;
    bool bbNew = false;
    {   // (1.1.1-dev.5: the game's count of billboards smashed, one up: a new one)
        static int last = -1; static double lastAt;
        int n = BbCount();
        if (n >= 0) {
            if (last < 0) Log("billboard: the game's count %d smashed so far", n);
            else if (n != last) {
                bool fresh = n == last + 1 && now - lastAt < 0.5 && s.speed > 8.0f;
                Log("billboard: the game's count %d -> %d (speed %.1f m/s)%s", last, n, s.speed, fresh ? ": a smash" : ": not a smash (a load?)");
                bbNew = fresh;
            }
            last = n; lastAt = now;
        }
    }
    {   // (1.1.1-dev.6: through a billboard's board)
        static V3 prev; static bool have; static bool wasJump;
        if (have && Len(T - prev) < 8.0f && s.speed > 8.0f) {
            int k = BbCrossed(prev, T);
            if (k >= 0) {
                const BbBox& q = kBillboards[k];
                Log("billboard: through #%d (id %X at %.0f %.0f %.0f), speed %.1f m/s, jump %d", k, q.id, q.x, q.y, q.z, s.speed, s.jumpActive ? 1 : 0);
                bbNew = true;
            }
        }
        if (s.jumpActive && !wasJump) {   // (for the tuning: how far the nearest billboard is when a jump starts)
            float dd; int k = BbNearest(T, &dd);
            if (k >= 0 && dd < 80.0f) Log("billboard: a jump %.0f m from #%d (car %.0f %.0f %.0f)", dd, k, T.x, T.y, T.z);
        }
        wasJump = s.jumpActive;
        prev = T; have = true;
    }
    {
        bool air = s.jumpActive || s.airTime > 0.0f || now - g_bb.climbAt < 0.6;
        float inst = g_speedPeak - g_speedDrop;
        bool drop = g_speedPeak > c.bbMinSpeed && g_speedDrop > c.bbMinDrop && g_speedDrop > 0.07f * g_speedPeak && inst > 0.5f * g_speedPeak;
        if (c.bbPhysics && air && g_speedDrop > 1.5f && now - g_bb.saidAt > 0.3) {   // (what a smash looks like: for the tuning)
            g_bb.saidAt = now;
            Log("billboard probe: in the air (jump %d, falling %.2f s, climbed %.2f s ago), speed %.1f -> %.1f m/s, brake %.2f%s",
                s.jumpActive ? 1 : 0, s.airTime, now - g_bb.climbAt, g_speedPeak, inst, s.brake, drop ? " -> a smash" : "");
        }
        if (c.bbOn && (bbNew || (c.bbPhysics && air && drop)) && !g_bb.active && now >= g_bb.nextOk && (bbNew || s.brake < 0.3f) && !g_sceneRunning && !g_cop.active &&
            !g_cp.on && !g_cp.hold && !s.edit && GetTickCount() - g_playerCrashTick > 1000) {
            DWORD sa = ClockScaleAddr();
            float sc = 0.0f;
            if (sa && SafeRead((void*)sa, &sc, 4) && sc > 0.9f && sc < 1.1f) {
                g_bb.active = true; g_bb.t = 0.0f; g_bb.scaleAt = sa; g_bb.origScale = sc; g_bb.flash = 1.0f; g_bb.w = 0.0f; g_bb.cur = 1.0f;
                g_bb.side = g_bb.side > 0 ? -1 : 1;
                g_bb.nextOk = now + c.bbCooldown;
                float lk = c.bbShake;
                if (lk > s.land) s.land = lk;
                Log("billboard: smash (%s), speed %.1f m/s: the scene", bbNew ? "the game's count" : "speed lost in flight", s.speed);
            }
        }
    }
    // 1.1.0-dev.5: the landing's jolt dies away over ~0.35 s; the road's bumps: the car's quick vertical acceleration
    // (its own minus its slow part over 0.4 s), not in the air, more with speed
    s.land *= expf(-dt / 0.12f);
    if (s.land < 1e-3f) s.land = 0.0f;
    s.ayLow = Smooth(s.ayLow, s.ay, dt, 0.4f);
    {
        float bump = s.jumpActive ? 0.0f : Clamp(fabsf(s.ay - s.ayLow) / 8.0f, 0.0f, 1.0f) * SmoothStep(4.0f, 25.0f, s.speed);
        s.rough = Smooth(s.rough, bump, dt, bump > s.rough ? 0.04f : 0.25f);
    }

    // --- braking at speed and nitro
    s.brake = s.speed > c.brakeMinSpeed ? Clamp(-s.accel / c.brakeRef, 0.0f, 1.0f) : 0.0f;
    // 0.37: the game's nitrous state (the key + acceleration guess fired with an empty bar too); the instant kind stronger
    float nAmt = 0;
    int ns = NitroGameState(&nAmt);
    {
        static int lastNs = -2;
        if (ns != lastNs) { Log("nitro: state %d (was %d), amount %.0f", ns, lastNs, nAmt); lastNs = ns; }
    }
    bool nitroIn = ns >= 0 ? ns != 0 : (fg && NitroInput() && s.speed > 5.0f && s.accel > c.nitroMinAccel);
    s.nitroOnRaw = nitroIn;   // (0.50: the trails)
    bool punch = ns == 2;
    // 0.38: the instant kind winds up in the game first: its effects wait NitroPunchDelay
    s.punchT = punch ? s.punchT + dt : 0.0f;
    if (punch && s.punchT < c.nitroPunchDelay) nitroIn = false;
    float nTop = punch ? c.nitroPunchPower : 1.0f;
    s.nitro = Smooth(s.nitro, nitroIn ? nTop : 0.0f, dt, nitroIn ? (punch ? c.nitroPunchIn / 3.0f : c.smoothNitroIn) : c.smoothNitroOut);
    // 0.34: the nitro look (blue, colour gone), slow: its own times (about 95% after them)
    {
        bool on = nitroIn && c.nitroFx;
        // 0.38: not an exponential any more (most of it at once): a progress 0..1 at an even pace over the times,
        // the effect = progress ^ NitroCurve (slow at first, the strength towards the end; the way back the same curve)
        s.pFx = Clamp(s.pFx + (on ? dt / (punch ? c.nitroPunchIn : c.nitroFxIn) : -dt / c.nitroFxOut), 0.0f, 1.0f);
        {
            static float top = 1.0f;   // (the kind's strength kept on the way back)
            if (on) top = nTop;
            s.nitroFx = top * powf(s.pFx, c.nitroCurve);
        }
        InterlockedIncrement(&g_fxTick);
        // 0.36: the nitro dolly zoom's weight (applied at the end, on the final camera)
        bool dn = nitroIn && c.nitroDolly;
        s.pDolly = Clamp(s.pDolly + (dn ? dt / (punch ? c.nitroPunchIn : c.nitroDollyIn) : -dt / c.nitroDollyOut), 0.0f, 1.0f);
        {
            static float top = 1.0f;
            if (dn) top = nTop;
            s.dolly = top * powf(s.pDolly, c.nitroCurve);
        }
    }

    // --- pose editor
    bool chase = hd >= c.minChaseDist;  // hood, bumper and cockpit cameras keep their position
    if (fg && chase) {
        bool pd = KeyPressed(c.editDriftKey, s.keyEditDrift);
        bool pl = KeyPressed(c.editDriftLeftKey, s.keyEditDriftLeft);
        bool pb = KeyPressed(c.editBurnoutKey, s.keyEditBurnout);
        bool pj = KeyPressed(c.editJumpKey, s.keyEditJump);
        if (pd) { if (s.edit == EDIT_DRIFT) EditSave(s.speed, slip / kDeg, hd, D.y, headingFound); else EditBegin(EDIT_DRIFT, hd, 1.0f); }
        if (pl) { if (s.edit == EDIT_DRIFT_LEFT) EditSave(s.speed, slip / kDeg, hd, D.y, headingFound); else EditBegin(EDIT_DRIFT_LEFT, hd, 1.0f); }
        if (pb) { if (s.edit == EDIT_BURNOUT) EditSave(s.speed, slip / kDeg, hd, D.y, headingFound); else EditBegin(EDIT_BURNOUT, hd, 1.0f); }
        if (pj) { if (s.edit == EDIT_JUMP) EditSave(s.speed, slip / kDeg, hd, D.y, headingFound); else EditBegin(EDIT_JUMP, hd, 1.0f); }
        if (s.edit) EditControls(dt, hd, D.y);
    }

    s.master = Smooth(s.master, c.enabled ? 1.0f : 0.0f, dt, c.smoothToggle);
    float m = s.edit ? 1.0f : s.master;
    float sn = Clamp(s.speed / c.speedRef, 0.0f, 1.0f);
    float an = Clamp(s.accel / c.accelRef, 0.0f, 1.0f);

    // --- layered offsets from the game camera: dynamics, drift pose, burnout pose
    // Poses orbit around the car's nose when the heading is known, else around the game camera.
    float baseYawErr = headingFound ? WrapPi(carYaw + kPi - yawD) : 0.0f;
    float dyaw = 0, dh = 0, dd = 0, dlook = 0, droll = 0, dfov = 0, dframe = 0;
    float wb = s.edit ? 0.0f : s.burn;
    float wj = s.edit ? 0.0f : s.jump * (1.0f - wb);
    float wd = s.edit ? 0.0f : s.drift * (1.0f - wb) * (1.0f - wj);
    if (s.lookBack) wb = wj = wd = 0.0f;   // (0.44)
    dd += (1.0f - wb) * hd * (c.accelPull * an + c.speedPull * sn - c.brakePull * s.brake + c.nitroPull * s.nitro);
    dfov += (1.0f - wb) * (c.fovSpeed * sn + c.fovAccel * an - c.fovBrake * s.brake + c.fovNitro * s.nitro);
    dfov += c.jumpFov * wj;   // 1.1.0-dev.5: wider in the air
    if (wd > 0.0f && s.speed > c.minSpeed) {
        float yawBack = atan2f(-s.vel.x, -s.vel.z);
        dyaw += WrapPi(yawBack - yawD) * c.driftFollow * wd;
    }
    float limit = c.maxExtraOffset;
    if (s.edit) {
        ApplyPose(s.editPose, 1.0f, 1.0f, baseYawErr, hd, D.y, dyaw, dh, dd, dlook, droll, dfov, dframe);
        limit = 1e6f;
    } else {
        float wr = Clamp(0.5f + 0.5f * s.side, 0.0f, 1.0f);  // side +1 = drifting right
        ApplyPose(c.driftRight, wd * wr, 1.0f, baseYawErr, hd, D.y, dyaw, dh, dd, dlook, droll, dfov, dframe);
        ApplyPose(c.driftLeft, wd * (1.0f - wr), 1.0f, baseYawErr, hd, D.y, dyaw, dh, dd, dlook, droll, dfov, dframe);
        ApplyPose(c.jump, wj, 1.0f, baseYawErr, hd, D.y, dyaw, dh, dd, dlook, droll, dfov, dframe);
        ApplyPose(c.burnout, wb, 1.0f, baseYawErr, hd, D.y, dyaw, dh, dd, dlook, droll, dfov, dframe);
        if (wd > 0.0f || wb > 0.0f || wj > 0.0f) limit = 1e6f;
    }
    dyaw *= m; dh *= m; dd *= m; dlook *= m; droll *= m; dframe *= m;
    dfov = Clamp(dfov * m, -c.fovMaxExtra - 40.0f, c.fovMaxExtra + 40.0f);
    if (!s.edit && wd <= 0.0f && wb <= 0.0f && wj <= 0.0f) dfov = Clamp(dfov, -c.fovMaxExtra, c.fovMaxExtra);

    float sy = s.yaw.Step(dyaw, c.smoothCam, dt);
    float sh = s.height.Step(dh, c.smoothCam, dt);
    float sd = s.dist.Step(dd, c.smoothCam, dt);
    float sl = s.look.Step(dlook, c.smoothCam, dt);
    float sr = s.roll.Step(droll, c.smoothCam, dt);
    float sf = s.fov.Step(dfov, c.smoothFov, dt);
    float sfr = s.frame.Step(dframe, c.smoothCam, dt);

    if (c.logLevel >= 1 && now >= s.nextLog) {
        s.nextLog = now + c.logEvery;
        Log("speed %5.1f m/s (%3.0f km/h) accel %5.1f slip %6.1f drift %.2f side %+.2f burn %.2f brake %.2f nitro %.2f jump %.2f ay %5.1f drone %.2f m bank %+.1f lag %.2f heading %s fov %.1f%+.1f dist %.2f h %.2f edit %d",
            s.speed, s.speed * 3.6f, s.accel, slip / kDeg, s.drift, s.side, s.burn, s.brake, s.nitro, s.jump, s.ay, s.droneDev, s.bank / kDeg, s.camLag,
            headingFound ? "car" : "cam", s.origFov, sf, hd, D.y, s.edit);
    }

    V3 eye = P;
    if (m >= 0.001f || s.edit) {
        *fov = Clamp(s.origFov + sf, 10.0f, 150.0f);
        if (chase) {
            float yaw = yawD + sy;
            float bob = m * c.floatAmp * (0.6f * sinf((float)s.time * 1.3f) + 0.4f * sinf((float)s.time * 2.9f + 1.0f));
            float shake = m * c.nitroShake * s.nitro * (sinf((float)s.time * 31.0f) + 0.7f * sinf((float)s.time * 47.0f + 1.3f));
            bob += shake;
            float newHd = hd + sd;
            if (newHd < 0.8f) newHd = 0.8f;
            V3 newD = { sinf(yaw) * newHd, D.y + sh + bob, cosf(yaw) * newHd };
            V3 delta = newD - D;
            float dl = Len(delta);
            if (dl > limit && dl > 1e-4f) newD = D + delta * (limit / dl);
            V3 wantEye = T + newD;

            // Orientation: keep the game's framing around the car (rotated with the orbit),
            // plus the pose's look height and a little look-ahead.
            float depth = Len(T - P);
            V3 ao = (P + F * depth) - T;
            float cy = cosf(sy), syn = sinf(sy);
            V3 aim = { ao.x * cy + ao.z * syn, ao.y + sl, ao.z * cy - ao.x * syn };
            V3 wantLook = T + aim + s.vel * (s.lookBack ? 0.0f : m * (c.lookahead * (1.0f - wb) + c.driftLookahead * wd));
            if (sfr != 0.0f) {
                // Aim to the left of the car so it sits to the right of the picture.
                V3 toCar = { T.x - wantEye.x, 0.0f, T.z - wantEye.z };
                toCar = Norm(toCar);
                V3 rightH = { toCar.z, 0.0f, -toCar.x };
                wantLook = wantLook - rightH * sfr;
            }

            // Drone: a damped spring chases wantEye. It is integrated relative to the car (the
            // car moves exactly by the game's own step, so frame-time noise cannot shake it);
            // the car's acceleration is fed in, so the drone still lags on turns, braking and
            // bumps, and falls back slightly at speed (velocity match below 1).
            float droneW = (c.droneEnabled && !s.edit && !s.lookBack && !s.lookCut) ? m : 0.0f;   // (0.44: a cut, not a flight)
            V3 relWant = wantEye - T, lookWant = wantLook - T;
            s.carAcc = s.carAcc + ((s.vel - s.prevVel) * (1.0f / dt) - s.carAcc) * (1.0f - expf(-dt / 0.10f));
            s.prevVel = s.vel;
            if (!s.droneInit || droneW <= 0.0f) {
                s.drel = relWant; s.dlookRel = lookWant;
                V3 z = { 0, 0, 0 }; s.du = z; s.dacc = z; s.carAcc = z;
                s.droneInit = true;
            } else {
                float w = 2.0f * kPi * c.droneFreq * (1.0f - (1.0f - c.jumpLoose) * wj);
                float k = w * w, damp = 2.0f * c.droneDamping * w;
                float wv = 2.0f * kPi * c.droneVertFreq * (1.0f - (1.0f - c.jumpLoose) * wj);
                float kv = wv * wv, dampv = 2.0f * c.droneDamping * wv;
                // velocity the drone falls short of the car's (only at speed, drives the trailing)
                V3 slack = { -(1.0f - c.droneVelMatch) * s.vel.x, -(1.0f - c.droneVertVelMatch) * s.vel.y,
                             -(1.0f - c.droneVelMatch) * s.vel.z };
                // 1.1.0-dev.6: room to move vertically (the limits below kept the dev.5 lag and dip to a few cm):
                // opens at once with a jump or a hard vertical kick of the car (a ramp's lip, a landing), closes
                // slowly; the drone is let back in softly, no snap
                {
                    float kick = SmoothStep(8.0f, 20.0f, fabsf(s.carAcc.y));
                    float want = wj > kick ? wj : kick;
                    s.vroom = Smooth(s.vroom, want, dt, want > s.vroom ? 0.03f : 0.9f);
                    if (s.vroom < 1e-3f) s.vroom = 0.0f;
                }
                int steps = (int)(dt * 240.0f) + 1;
                float h = dt / steps;
                V3 accSum = { 0, 0, 0 };
                for (int i = 0; i < steps; ++i) {
                    V3 e = relWant - s.drel, ev = slack - s.du;
                    V3 a = { e.x * k + ev.x * damp, e.y * kv + ev.y * dampv, e.z * k + ev.z * damp };
                    a = a - s.carAcc;  // relative to an accelerating car
                    // 1.1.0-dev.5: the camera's own vertical acceleration (in the world) limited, more downwards than
                    // up: a take-off leaves it behind for a moment, a landing it follows down quicker, no snap either way
                    if (c.vertAccelUp > 0.0f || c.vertAccelDown > 0.0f) {
                        float aw = a.y + s.carAcc.y;
                        if (c.vertAccelUp > 0.0f && aw > c.vertAccelUp) aw = c.vertAccelUp;
                        if (c.vertAccelDown > 0.0f && aw < -c.vertAccelDown) aw = -c.vertAccelDown;
                        a.y = aw - s.carAcc.y;
                    }
                    s.du = s.du + a * h;
                    s.drel = s.drel + s.du * h;
                    accSum = accSum + a;
                }
                s.dacc = accSum * (1.0f / steps) + s.carAcc;  // the drone's own acceleration, for banking
                // Limits: horizontal by DroneMaxLag; vertical travel is small and mostly upward.
                V3 dev = s.drel - relWant;
                V3 devH = { dev.x, 0.0f, dev.z };
                float dl2 = Len(devH);
                if (dl2 > c.droneMaxLag) {
                    V3 n = devH * (1.0f / dl2);
                    s.drel.x = relWant.x + n.x * c.droneMaxLag;
                    s.drel.z = relWant.z + n.z * c.droneMaxLag;
                    float out = Dot(s.du, n);
                    if (out > 0.0f) s.du = s.du - n * out;
                }
                {
                    float room = c.jumpVertRoom * s.vroom;
                    float up = c.droneVertUp > room ? c.droneVertUp : room;
                    float dn = c.droneVertDown > room ? c.droneVertDown : room;
                    // past the limit: hard as before in normal driving, eased in (0.15 s) while the room closes
                    float ke = s.vroom > 0.0f ? 1.0f - expf(-dt / 0.15f) : 1.0f;
                    if (dev.y > up) { s.drel.y -= (dev.y - up) * ke; if (s.du.y > 0.0f) s.du.y = 0.0f; }
                    if (dev.y < -dn) { s.drel.y += (-dn - dev.y) * ke; if (s.du.y < 0.0f) s.du.y = 0.0f; }
                    // the log: how far it went
                    if (s.vroom > 0.05f) {
                        if (!s.vdLog) { s.vdLog = true; s.vdMin = 0.0f; s.vdMax = 0.0f; }
                        if (dev.y < s.vdMin) s.vdMin = dev.y;
                        if (dev.y > s.vdMax) s.vdMax = dev.y;
                    } else if (s.vdLog) {
                        s.vdLog = false;
                        Log("jump camera: travel %.2f m up, %.2f m down", s.vdMax, -s.vdMin);
                    }
                }
                if (s.drel.y < c.droneMinHeight) { s.drel.y = c.droneMinHeight; if (s.du.y < 0.0f) s.du.y = 0.0f; }
                // Aim eases toward the framing point (also relative to the car).
                float ka = c.droneAimSmooth > 1e-3f ? 1.0f - expf(-dt / c.droneAimSmooth) : 1.0f;
                s.dlookRel = s.dlookRel + (lookWant - s.dlookRel) * ka;
            }
            s.dpos = T + s.drel;
            s.dlook = T + s.dlookRel;
            s.droneDev = Len(s.drel - relWant);

            float tt = (float)s.time;
            V3 turb = { sinf(tt * 0.71f + 1.1f) * 0.6f + sinf(tt * 1.37f + 0.3f) * 0.4f,
                        sinf(tt * 0.53f + 2.0f) * 0.6f + sinf(tt * 1.11f + 0.9f) * 0.4f,
                        sinf(tt * 0.83f + 0.4f) * 0.6f + sinf(tt * 1.29f + 2.6f) * 0.4f };
            eye = wantEye + (s.dpos - wantEye) * droneW + turb * (c.droneTurb * droneW);
            // 0.25: the pilot (RealDrone; 0.24's steps and hard limits were "torn, tied to the car, corrections several
            // times a second"): the drone flown freely in the world. The spot it wants: the wanted spot's distance and
            // height round the car, at an angle that swings after the wanted one late (a smooth spring, PilotOrbitLag).
            // The pilot asks for the car's speed plus the gap over PilotCatchUp; the drone takes that speed over
            // PilotResponse, never faster than PilotMaxAccel (its inertia). Nothing holds it to the car but that
            if (c.dronePilot > 0.0f && droneW > 0.0f) {
                float a0 = atan2f(relWant.x, relWant.z), r0 = sqrtf(relWant.x * relWant.x + relWant.z * relWant.z);
                if (!s.pInit || Len(s.pPos - T) > 60.0f) {
                    s.pPos = eye; s.pVel = s.vel; s.pAng = a0; s.pAngV = 0.0f; s.pInit = true;
                }
                // 0.27 (the user: "it does not try to be behind the car: on a turn it is just a free camera"): the angle
                // it swings to is behind the car's travel (with the pose's own offset from the game camera's behind),
                // not the game camera's (late itself); slow or reversing: the game camera's. The swing reaches ~80%
                // in PilotOrbitLag (was a spring of 1 / PilotOrbitLag: ~3 s to settle)
                float aCam = atan2f(-F.x, -F.z), aGo = a0;
                float hv = sqrtf(s.vel.x * s.vel.x + s.vel.z * s.vel.z);
                if (hv > 2.0f && s.vel.x * F.x + s.vel.z * F.z > 0.0f) {
                    float aCar = atan2f(-s.vel.x, -s.vel.z);
                    aGo = WrapPi(a0 + WrapPi(aCar - aCam) * SmoothStep(2.0f, 6.0f, hv));
                }
                Crit(s.pAng, s.pAngV, WrapPi(aGo - s.pAng), 3.0f / c.pilotOrbitLag, dt);
                s.pAng = WrapPi(s.pAng);
                V3 spot = T + V3{ sinf(s.pAng) * r0, relWant.y, cosf(s.pAng) * r0 };
                // 0.26 (the user: "flies off very far"): the car's acceleration fed forward (the drone's response
                // lag no longer adds a gap on a long pull), and past PilotLeash the pilot pushes harder the further it
                // is (up to x3: the catch-up, the drone's acceleration, and its response quicker by as much, so the
                // damping stays the same and it does not swing)
                V3 gap = spot - s.pPos;
                float ex = Len(gap) - c.pilotLeash, push = 1.0f + Clamp(ex / c.pilotLeash, 0.0f, 2.0f);
                float resp = c.pilotResponse / push;
                V3 ask = s.vel + s.carAcc * resp + gap * (push / c.pilotCatchUp);
                {   // (the pilot keeps off the car: no hard push at MinCarDistance later, it eases away before)
                    V3 aw = { s.pPos.x - T.x, 0.0f, s.pPos.z - T.z };
                    float da = Len(aw), keep = c.minCarDistance * 1.6f;
                    if (da < keep && da > 1e-3f) ask = ask + aw * ((keep - da) * 3.0f / da);
                }
                V3 dv = (ask - s.pVel) * (1.0f - expf(-dt / resp));
                float dl = Len(dv), lim = c.pilotMaxAccel * push * dt;
                if (dl > lim) dv = dv * (lim / dl);
                s.pVel = s.pVel + dv;
                s.pPos = s.pPos + s.pVel * dt;
                float wp = c.dronePilot * droneW;
                eye = eye + (s.pPos + turb * c.droneTurb - eye) * wp;
                s.dacc = s.dacc + (dv * (1.0f / dt) - s.dacc) * wp;   // (the bank from the pilot's swerves)
            } else s.pInit = false;
            if (!s.edit) {
                // Comfort limits: effects never take the camera closer or lower than this. A pose the
                // player set closer / lower is allowed, and so is wherever the game camera itself is.
                float minH = c.droneMinHeight, minD = c.minCarDistance;
                const Pose* act[4] = { wb > 0.01f ? &c.burnout : 0, wj > 0.01f ? &c.jump : 0,
                                       wd > 0.01f ? &c.driftRight : 0, wd > 0.01f ? &c.driftLeft : 0 };
                for (int i = 0; i < 4; ++i) {
                    if (!act[i]) continue;
                    if (act[i]->height < minH) minH = act[i]->height;
                    if (act[i]->dist > 0.0f && act[i]->dist < minD) minD = act[i]->dist;
                }
                if (D.y < minH) minH = D.y;
                if (hd < minD) minD = hd;
                if (eye.y < T.y + minH) eye.y = T.y + minH;
                V3 hv = { eye.x - T.x, 0.0f, eye.z - T.z };
                float hl = Len(hv);
                if (hl < minD && hl > 1e-3f) { eye.x = T.x + hv.x * (minD / hl); eye.z = T.z + hv.z * (minD / hl); }
            }
            V3 look = wantLook + (s.dlook - wantLook) * droneW;
            // 0.25: the pilot's aim: turned by hand, smooth (a critically damped spring over PilotAimLag); the further the
            // car gets off the aim past PilotMaxOff, the harder (smoothly) the pilot turns; never faster than PilotTurnRate
            if (c.dronePilot > 0.0f && droneW > 0.0f) {
                V3 d = look - eye;
                float dl = Len(d);
                if (dl > 0.1f) {
                    float ty = atan2f(d.x, d.z), tp = atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z) + 1e-4f);
                    if (!s.droneInit || !s.pAimInit) { s.pYaw = ty; s.pPitch = tp; s.pYawV = s.pPitchV = 0.0f; s.pAimInit = true; }
                    float ey = WrapPi(ty - s.pYaw), ep = tp - s.pPitch;
                    float off = sqrtf(ey * ey + ep * ep) / (c.pilotMaxOff * kDeg);
                    float w = (1.0f / c.pilotAimLag) * (1.0f + (off > 1.0f ? (off - 1.0f) * (off - 1.0f) * 2.0f : 0.0f));
                    if (w > 30.0f) w = 30.0f;
                    Crit(s.pYaw, s.pYawV, ey, w, dt);
                    Crit(s.pPitch, s.pPitchV, ep, w * 1.2f, dt);
                    float mr = c.pilotTurnRate * kDeg;
                    s.pYawV = Clamp(s.pYawV, -mr, mr);
                    s.pPitchV = Clamp(s.pPitchV, -mr * 0.6f, mr * 0.6f);
                    s.pYaw = WrapPi(s.pYaw);
                    float cp = cosf(s.pPitch);
                    V3 pl = eye + V3{ sinf(s.pYaw) * cp, sinf(s.pPitch), cosf(s.pYaw) * cp } * dl;
                    look = look + (pl - look) * (c.dronePilot * droneW);
                }
            } else s.pAimInit = false;   // (starts again from the target)

            // --- drone crash scene
            float wc = 0.0f;
            if (InterlockedExchange(&g_crashPending, 0) && !s.edit && s.haveLastEye) {
                g_crash.active = true;
                g_crash.t = 0.0f;
                g_crash.pos = s.lastEye;
                g_crash.vel = s.lastEyeVel;
                // The impact may already have stopped the car this frame: take the speed from just before it.
                int j1 = s.hist.Older(0.10), j2 = s.hist.Older(0.30);
                if (j1 >= 0 && j2 >= 0 && s.hist.t[j1] > s.hist.t[j2]) {
                    V3 pre = (s.hist.p[j1] - s.hist.p[j2]) * (1.0f / (float)(s.hist.t[j1] - s.hist.t[j2]));
                    if (Len(pre) > Len(g_crash.vel)) g_crash.vel = pre;
                }
                g_crash.look = s.lastLook;
                {
                    V3 d0 = s.lastLook - s.lastEye;
                    g_crash.aimYaw = atan2f(d0.x, d0.z);
                    g_crash.aimPitch = atan2f(d0.y, sqrtf(d0.x * d0.x + d0.z * d0.z) + 1e-4f);
                    g_crash.yawVel = g_crash.pitchVel = 0.0f;
                    g_crash.acquired = false;
                }
                g_crash.lastT = T;
                g_crash.prevVel = g_crash.vel;
                g_crash.self = g_pendingSelf;
                g_crash.bank = 0.0f;
                {
                    // the side of the car's path we pass on: the one the camera already leans to (else right)
                    V3 dir = { g_crash.vel.x, 0.0f, g_crash.vel.z };
                    if (Len(dir) < 1.0f) dir = V3{ F.x, 0.0f, F.z };
                    dir = Norm(dir);
                    V3 side = { dir.z, 0.0f, -dir.x };
                    float lean = Dot(s.lastEye - T, side);
                    if (lean < -0.3f) side = side * -1.0f;
                    g_crash.side = side;
                }
                g_crash.verifying = g_pendingSelf && !g_pendingVerified;
                g_crash.preSpeed = sqrtf(g_crash.vel.x * g_crash.vel.x + g_crash.vel.z * g_crash.vel.z);
                g_crash.minSpeed = s.speed;
                g_pendingSelf = 0;
                Log("crash: scene start, camera speed %.1f m/s (car now %.1f m/s)%s", Len(g_crash.vel), s.speed,
                    g_crash.verifying ? ", checking it was our car" : "");
                if (c.crashBlockInput) Control_Suspend();
                if (c.crashTelemetry && !g_telActive) TelemetryStart(now);
            }
            if (g_crash.active) {
                CrashScene& k = g_crash;
                k.t += dt;
                if (Len(T - k.lastT) > 25.0f || s.edit) k.active = false;  // respawn / reset: abort
                k.lastT = T;
                float tCoast = c.crashHold + c.crashBrake;
                float tShow = tCoast + c.crashApproach;

                // Was it really our car? It must lose a good part of its speed right away.
                if (k.verifying) {
                    if (s.speed < k.minSpeed) k.minSpeed = s.speed;
                    if (k.t >= 0.25f) {
                        k.verifying = false;
                        float drop = k.preSpeed - k.minSpeed;
                        if (drop > 6.0f && drop > 0.15f * k.preSpeed) {
                            LearnPlayerCrashObject(k.self, 0);
                        } else {
                            for (int i = 7; i > 0; --i) g_notPlayer[i] = g_notPlayer[i - 1];
                            g_notPlayer[0] = k.self;
                            Log("crash: object %p is not our car (speed %.1f -> %.1f), scene cancelled", k.self, k.preSpeed, k.minSpeed);
                            Control_Resume();
                            if (k.t < tShow) k.t = tShow;  // straight to the hand-back
                        }
                    }
                }

                V3 carVel = s.vel;
                if (k.t < tCoast && c.crashArc > 0.0f) {
                    float d = k.yawVel * c.crashArc * dt;
                    V3 vr = k.vel - carVel;
                    float cd = cosf(d), sd = sinf(d);
                    V3 vr2 = { vr.x * cd + vr.z * sd, vr.y, vr.z * cd - vr.x * sd };
                    k.vel = carVel + vr2;
                }
                if (k.t < c.crashHold) {
                    // The drone keeps flying with the speed it had before the crash (world space), but
                    // first slips into its own lane beside the car's path, a little higher, so it passes
                    // the car instead of running into it.
                    float lane = c.crashMinDist + 1.0f;
                    float lat = Dot(k.pos - T, k.side);
                    float vlat = Dot(k.vel - carVel, k.side);
                    if (lat < lane) k.vel = k.vel + k.side * (((lane - lat) * 80.0f - vlat * 16.0f) * dt);
                    float up = (T.y + c.crashViewHeight) - k.pos.y;
                    k.vel.y += (up * 20.0f - (k.vel.y - carVel.y) * 8.0f) * dt;
                } else if (k.t < tCoast) {
                    // then brakes to (almost) a stop
                    k.vel = k.vel * expf(-dt / (c.crashBrake / 3.0f));
                } else {
                    // A drone, not a rail: a loose spring that follows the car only partly. First it
                    // comes in to show the car from the side we are on, then it flies home to the spot
                    // the normal camera wants.
                    V3 goal;
                    float w, follow;
                    if (k.t < tShow) {
                        V3 side = { k.pos.x - T.x, 0.0f, k.pos.z - T.z };
                        if (Len(side) < 0.5f) side = V3{ -F.x, 0.0f, -F.z };
                        side = Norm(side);
                        goal = V3{ T.x + side.x * c.crashViewDist, T.y + c.crashViewHeight, T.z + side.z * c.crashViewDist };
                        w = 2.6f / c.crashApproach;
                        follow = 0.5f;
                    } else {
                        Control_Resume();
                        goal = eye;
                        w = 3.2f / c.crashReturn;
                        follow = 0.8f;
                    }
                    V3 a = (goal - k.pos) * (w * w) + (carVel * follow - k.vel) * (2.0f * 0.85f * w);
                    k.vel = k.vel + a * dt;
                }

                // Fly around the car, never into it: look ahead to the closest approach and steer
                // sideways (to the side we are already on) and a little up, keeping the speed.
                V3 rel = k.pos - T, vr = k.vel - carVel;
                float vr2 = Dot(vr, vr);
                if (vr2 > 1.0f) {
                    float tca = -Dot(rel, vr) / vr2;
                    if (tca > 0.0f && tca < 1.5f) {
                        V3 cl = rel + vr * tca;
                        V3 clH = { cl.x, 0.0f, cl.z };
                        float d = Len(clH);
                        if (d < c.crashMinDist) {
                            V3 side = { vr.z, 0.0f, -vr.x };
                            side = Norm(side);
                            if (Dot(side, rel) < 0.0f) side = side * -1.0f;
                            V3 away = d > 0.3f ? clH * (1.0f / d) : side;
                            away = Norm(away + V3{ 0.0f, 0.45f, 0.0f });
                            float accel = 2.0f * (c.crashMinDist - d) / (tca * tca > 0.04f ? tca * tca : 0.04f);
                            if (accel > 120.0f) accel = 120.0f;
                            vr = vr + away * (accel * dt);  // sideways / up on top, forward speed kept
                            k.vel = carVel + vr;
                        }
                    }
                }
                k.pos = k.pos + k.vel * dt;
                // last resort: never inside the circle (slide along it, keep the speed)
                V3 rh = { k.pos.x - T.x, 0.0f, k.pos.z - T.z };
                float rl = Len(rh);
                if (rl < c.crashMinDist * 0.85f) {
                    float lim = c.crashMinDist * 0.85f;
                    V3 n = rl > 1e-3f ? rh * (1.0f / rl) : V3{ -F.z, 0.0f, F.x };
                    k.pos.x = T.x + n.x * lim;
                    k.pos.z = T.z + n.z * lim;
                    V3 v2 = k.vel - carVel;
                    float in = Dot(v2, n);
                    if (in < 0.0f) k.vel = carVel + (v2 - n * in);  // drop only the part into the car
                }
                if (k.pos.y < T.y - 0.3f) { k.pos.y = T.y - 0.3f; if (k.vel.y < 0.0f) k.vel.y = 0.0f; }
                V3 off = k.pos - T;
                float ol = Len(off);
                if (ol > c.crashMaxDist) k.pos = T + off * (c.crashMaxDist / ol);
                // Aim like a drone: first it looks where it flies (free flight), then turns to the car
                // with a limited turn rate that spins up and down smoothly (yaw and pitch as angles,
                // so a 180 never flips through the camera).
                {
                    V3 dir = T + carVel * 0.15f - k.pos;
                    if (k.t < c.crashLookDelay && Len(k.vel) > 1.0f) dir = k.vel;
                    float ty = atan2f(dir.x, dir.z);
                    float tp = atan2f(dir.y, sqrtf(dir.x * dir.x + dir.z * dir.z) + 1e-4f);
                    tp = Clamp(tp, -60.0f * kDeg, 45.0f * kDeg);
                    float lag = c.crashAimSmooth > 0.05f ? c.crashAimSmooth : 0.05f;
                    // the slow, drone-like limits are for the big turn; once the car is in view the aim
                    // just keeps it there (the flight itself is smooth, so the aim stays smooth too)
                    if (!k.acquired && k.t >= c.crashLookDelay && fabsf(WrapPi(ty - k.aimYaw)) < 10.0f * kDeg) k.acquired = true;
                    float rate = c.crashTurnRate * (k.acquired ? 3.0f : 1.0f);
                    float acc = c.crashTurnAccel * (k.acquired ? 3.0f : 1.0f);
                    AimStep(k.aimYaw, k.yawVel, ty, rate, acc, lag, dt);
                    AimStep(k.aimPitch, k.pitchVel, tp, rate * 0.6f, acc, lag, dt);
                    float dl = Len(T - k.pos);
                    if (dl < 3.0f) dl = 3.0f;
                    float cp = cosf(k.aimPitch);
                    k.look = k.pos + V3{ sinf(k.aimYaw) * cp, sinf(k.aimPitch), cosf(k.aimYaw) * cp } * dl;
                }
                // bank into the drone's own sideways acceleration
                {
                    V3 acc = (k.vel - k.prevVel) * (1.0f / dt);
                    k.prevVel = k.vel;
                    V3 view = { k.look.x - k.pos.x, 0.0f, k.look.z - k.pos.z };
                    view = Norm(view);
                    V3 rightH = { view.z, 0.0f, -view.x };
                    float lat = Dot(acc, rightH);
                    k.bank = Smooth(k.bank, Clamp(-lat * c.crashBank, -8.0f, 8.0f) * kDeg, dt, 0.3f);
                }
                wc = 1.0f;
                if (k.t > tShow) {
                    Control_Resume();
                    float u = (k.t - tShow) / c.crashReturn;
                    wc = 1.0f - SmoothStep(0.55f, 1.0f, u);  // it flies home itself; the blend only finishes it
                    if (u >= 1.0f) k.active = false;
                }
                if (k.active || wc > 0.0f) {
                    // Blend around the car (angle, distance, height), not in a straight line, so the
                    // hand-back never cuts through the car.
                    float tw = (float)s.time;
                    V3 wob = { sinf(tw * 0.93f) * 0.05f, sinf(tw * 0.71f + 1.0f) * 0.05f, sinf(tw * 1.13f + 2.0f) * 0.05f };
                    V3 ra = (k.pos + wob) - T, rb = eye - T;
                    float ya = atan2f(ra.x, ra.z), yb = atan2f(rb.x, rb.z);
                    float da = sqrtf(ra.x * ra.x + ra.z * ra.z), db = sqrtf(rb.x * rb.x + rb.z * rb.z);
                    float yw = yb + WrapPi(ya - yb) * wc;
                    float dw = db + (da - db) * wc;
                    eye = V3{ T.x + sinf(yw) * dw, T.y + rb.y + (ra.y - rb.y) * wc, T.z + cosf(yw) * dw };
                    look = look + (k.look - look) * wc;
                    // zoom: in smoothly but briskly once the drone faces the car, out quickly when it heads home
                    float total = tShow + c.crashReturn;
                    float zEnd = total * c.crashZoomInFrac;
                    float zin = SmoothStep(c.crashZoomStart, zEnd > c.crashZoomStart + 0.05f ? zEnd : c.crashZoomStart + 0.05f, k.t);
                    float zHold = total * (c.crashZoomInFrac + c.crashZoomHoldFrac);
                    float zout = SmoothStep(zHold, total, k.t);
                    *fov = Clamp(*fov + c.crashFov * zin * (1.0f - zout), 10.0f, 150.0f);
                    sr = sr * (1.0f - wc) + k.bank * wc;
                }
                if (!k.active) Log("crash: scene finished");
                g_sceneRunning = k.active;
            }
            // --- 0.29: the cop scene. The pursuit started: time slows down (the sim clock's scale, written every
            // update), the camera rises a little and turns (yaw / pitch, so a cop behind us is reached the short way
            // round) to the cop who spotted us, holds, then everything goes back. Not during the crash scene or editing
            if (g_cop.pending) {
                g_cop.pending = false;
                V3 cpos;
                DWORD sa = ClockScaleAddr();
                float sc = 0;
                if (!g_sceneRunning && !s.edit && !g_bb.active && VehiclePos(g_cop.car, cpos) && Len(cpos - T) < c.copMaxDist && sa &&
                    SafeRead((void*)sa, &sc, 4) && sc > 0.9f && sc < 1.1f) {
                    g_cop.active = true; g_cop.t = 0.0f; g_cop.pos = cpos; g_cop.scaleAt = sa; g_cop.origScale = sc;
                    g_cop.nextOk = now + c.copCooldown;
                    V3 d0 = look - eye;
                    g_cop.aimYaw = atan2f(d0.x, d0.z);
                    g_cop.aimPitch = atan2f(d0.y, sqrtf(d0.x * d0.x + d0.z * d0.z) + 1e-4f);
                    Log("cop scene: start, the cop %.1f m away", Len(cpos - T));
                } else Log("cop scene: skipped (crash scene %d, cop found %d, far %.0f m, clock %08X x %.3f)", g_sceneRunning ? 1 : 0,
                           g_cop.car ? 1 : 0, Len(cpos - T), sa, sc);
            }
            if (g_cop.active) {
                CopScene& q = g_cop;
                q.touched = true;
                q.t += dt;
                V3 np;
                if (VehiclePos(q.car, np) && Len(np - T) < c.copMaxDist * 2.0f) q.pos = np;
                float tin = c.copIn, tout = c.copOut, tot = c.copSceneTime;
                if (tin + tout > tot) { float k = tot / (tin + tout); tin *= k; tout *= k; }   // (0.33: both fit the length)
                float w = SmoothStep(0.0f, tin, q.t) * (1.0f - SmoothStep(tot - tout, tot, q.t));
                float scale = 1.0f - (1.0f - c.copSlowMo) * w;
                __try { *(float*)q.scaleAt = q.origScale * scale; }
                __except (EXCEPTION_EXECUTE_HANDLER) { q.scaleAt = 0; }
                // the camera: up and back a little, the aim turned toward the cop (the point between it and the car,
                // mostly the cop's: both in the picture)
                V3 back = Norm(V3{ eye.x - T.x, 0.0f, eye.z - T.z });
                eye = eye + (V3{ 0, c.copRise, 0 } + back * c.copBack) * w;
                V3 tgt = q.pos + V3{ 0, 0.6f, 0 };
                tgt = T + (tgt - T) * c.copAim;
                V3 dc = tgt - eye, dl0 = look - eye;
                float yc = atan2f(dc.x, dc.z), pc = atan2f(dc.y, sqrtf(dc.x * dc.x + dc.z * dc.z) + 1e-4f);
                float yl = atan2f(dl0.x, dl0.z), pl = atan2f(dl0.y, sqrtf(dl0.x * dl0.x + dl0.z * dl0.z) + 1e-4f);
                float yw = WrapPi(yl + WrapPi(yc - yl) * w), pw = pl + (pc - pl) * w;
                float dist = Len(dl0) > 1.0f ? Len(dl0) : 5.0f;
                look = eye + V3{ sinf(yw) * cosf(pw), sinf(pw), cosf(yw) * cosf(pw) } * dist;
                *fov = Clamp(*fov + c.copFov * w, 10.0f, 150.0f);
                if (q.t >= tot) CopRestore("finished");
            }
            // --- 1.1.1-dev.4: the billboard scene: time down (ease-in), held, back (smooth); the camera back and up a little,
            // still on the car, the view wider and tilted, over BillboardFovTime; all back with the time
            if (g_bb.active) {
                BbScene& b = g_bb;
                b.touched = true;
                b.t += dt;
                float tHold = c.bbSlowIn + c.bbHold, tot = tHold + c.bbOut;
                float scale;
                if (b.t < c.bbSlowIn) scale = 1.0f - (1.0f - c.bbScale) * powf(b.t / c.bbSlowIn, c.bbEase);
                else if (b.t < tHold) scale = c.bbScale;
                else scale = c.bbScale + (1.0f - c.bbScale) * SmoothStep(tHold, tot, b.t);
                b.cur = scale;
                __try { *(float*)b.scaleAt = b.origScale * scale; }
                __except (EXCEPTION_EXECUTE_HANDLER) { b.scaleAt = 0; }
                float w;
                if (b.t < tHold) { w = SmoothStep(0.0f, c.bbFovTime, b.t); b.w0 = w; }
                else w = b.w0 * (1.0f - SmoothStep(tHold, tot, b.t));
                b.w = w;
                V3 back = Norm(V3{ eye.x - T.x, 0.0f, eye.z - T.z });
                if (Finite(back)) eye = eye + (V3{ 0, c.bbUp, 0 } + back * c.bbBack) * w;   // (the look point kept: on the car)
                *fov = Clamp(*fov + c.bbFov * w, 10.0f, 150.0f);
                sr += c.bbRoll * kDeg * w * (float)b.side;
                b.flash *= expf(-dt / 0.08f);
                g_bbFx.flash = b.flash * c.bbFlash;
                g_bbFx.desat = c.bbLook * w * 0.6f; g_bbFx.con = c.bbLook * w * 0.5f; g_bbFx.vig = c.bbLook * w * 0.8f;
                InterlockedIncrement(&g_fxTick);
                if (b.t >= tot) BbRestore("finished");
            }
            // --- 1.1.1-dev.7: a near miss: the game's counts (nitrous block + 0x9C near misses, + 0xB4 oncoming ones)
            // went up: the view narrows for a moment (a punch in) and the frame's edges flash; oncoming: stronger
            {
                static int nmPrev = -1, ocPrev = -1, said;
                // 1.1.1-dev.10: a smooth swing (the user: the spring's kick still a poke, a whoosh, not a poke): each near
                // miss a bell: smootherstep up over NearMissIn (no speed at its start), held NearMissHold, smootherstep down
                // over NearMissOut; up to 4 at once added up (sideways signed: away from the car), then NearMissSoft smoothing
                struct NmEv { float t, k, side; bool on; };
                static NmEv ev[4];
                static float nmX, nmP;
                DWORD g = 0, w = 0; int nm = -1, oc = -1;
                if (c.nmOn) NearMissPing(s.speed);
                if (SafeRead((void*)0x10EDAD0, &g, 4) && g && SafeRead((void*)(g + 8), &w, 4) && w) {
                    SafeRead((void*)(w + 0x264E0 + 0x9C), &nm, 4);
                    SafeRead((void*)(w + 0x264E0 + 0xB4), &oc, 4);
                }
                if (nm != nmPrev || oc != ocPrev) {
                    bool up = (nmPrev >= 0 && nm > nmPrev && nm - nmPrev < 20), upOc = (ocPrev >= 0 && oc > ocPrev && oc - ocPrev < 20);
                    if (said < 60) { ++said; Log("near miss: count %d -> %d, oncoming %d -> %d (speed %.1f m/s)", nmPrev, nm, ocPrev, oc, s.speed); }
                    nmPrev = nm; ocPrev = oc;
                    if (c.nmOn && (up || upOc) && s.speed > 8.0f && !g_bb.active && !g_cop.active) {
                        float k = upOc ? c.nmOncoming : 1.0f;
                        float side = NearMissSide(upOc);
                        int slot = 0;
                        for (int i = 0; i < 4; ++i) { if (!ev[i].on) { slot = i; break; } if (ev[i].t > ev[slot].t) slot = i; }
                        ev[slot].on = true; ev[slot].t = 0.0f; ev[slot].k = k; ev[slot].side = side;
                    }
                }
                {
                    auto S5 = [](float x) { x = Clamp(x, 0.0f, 1.0f); return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f); };
                    float wx = 0.0f, wp = 0.0f, tot = c.nmIn + c.nmHold + c.nmOut;
                    for (int i = 0; i < 4; ++i) {
                        if (!ev[i].on) continue;
                        ev[i].t += dt;
                        if (ev[i].t >= tot) { ev[i].on = false; continue; }
                        float tt = ev[i].t;
                        float b = tt < c.nmIn ? S5(tt / c.nmIn) : tt < c.nmIn + c.nmHold ? 1.0f : 1.0f - S5((tt - c.nmIn - c.nmHold) / c.nmOut);
                        wx += b * ev[i].k * ev[i].side; wp += b * ev[i].k;
                    }
                    wx = Clamp(wx, -2.0f, 2.0f); wp = Clamp(wp, 0.0f, 2.0f);
                    float a = c.nmSoft > 0.001f ? 1.0f - expf(-dt / c.nmSoft) : 1.0f;
                    nmX += (wx - nmX) * a; nmP += (wp - nmP) * a;
                    if (fabsf(nmX) < 1e-4f && wx == 0.0f) nmX = 0.0f;
                    if (fabsf(nmP) < 1e-4f && wp == 0.0f) nmP = 0.0f;
                }
                if (nmX != 0.0f || nmP != 0.0f) {
                    *fov = Clamp(*fov + c.nmFov * nmP, 10.0f, 150.0f);
                    V3 ncp, ncr, ncu, ncf;
                    if (nmX != 0.0f && PlayerCarFrame(ncp, ncr, ncu, ncf)) {   // (away from the car, along the car's right; leaning)
                        V3 rf = Norm(V3{ ncr.x, 0.0f, ncr.z });
                        if (Finite(rf)) eye = eye + rf * (-nmX * c.nmShift);
                        sr += c.nmRoll * kDeg * nmX;
                    }
                    g_nmEdge = Clamp(c.nmFlash * fabsf(nmP), 0.0f, 1.0f);
                    InterlockedIncrement(&g_fxTick);
                } else g_nmEdge = 0.0f;
            }
            // --- 0.40: the idle camera's shots: slow moves round the standing car, hard cuts between them (each its
            // own angle from the car's front, turn, distance, height, rise, aim height, zoom); faded in from the drone
            if (s.idleOn) {
                struct Shot { float a0, spd, dist, h, rise, lookH, fov; };
                static const Shot kShots[] = {
                    {  35.0f,  4.0f, 5.5f, 0.45f, 0.15f, 0.5f, -10.0f },   // front three-quarter, low  (0.43: all lower)
                    {  95.0f, -3.0f, 7.0f, 0.8f,  0.0f,  0.6f,  -5.0f },   // along the side
                    { 160.0f,  6.0f, 8.0f, 1.6f,  0.4f,  0.5f,   0.0f },   // round the back
                    { -60.0f,  2.5f, 3.8f, 0.3f,  0.1f,  0.4f,   5.0f },   // close by a wheel
                    {-140.0f,  5.0f, 6.0f, 2.8f, -0.5f,  0.3f,  -5.0f },   // from a little above
                };
                const int kN = sizeof(kShots) / sizeof(kShots[0]);
                double it = now - s.idleStart;
                int k = (int)(it / c.idleShotTime) % kN;
                float u = (float)fmod(it, (double)c.idleShotTime);
                const Shot& q = kShots[k];
                float ang = carYaw + (q.a0 + q.spd * u) * kDeg;
                float qd = q.dist * c.idleDist;
                V3 ie = T + V3{ sinf(ang) * qd, (q.h + q.rise * u / c.idleShotTime) * c.idleHeight, cosf(ang) * qd };
                V3 il = T + V3{ 0.0f, q.lookH + c.idleLook, 0.0f };
                s.idleW = Clamp(s.idleW + dt / 1.5f, 0.0f, 1.0f);
                float w = SmoothStep(0.0f, 1.0f, s.idleW);
                eye = eye + (ie - eye) * w;
                look = look + (il - look) * w;
                *fov = Clamp(*fov + (q.fov + c.idleFov) * w, 10.0f, 150.0f);
            }
            // --- 0.39: the shakes: the wind at speed (it grows with km/h), the nitro's fast buzz, a hit's throw; the
            // camera moved across its view and its aim turned a little, by a few sines at odd frequencies (no repeat)
            if (!s.edit) {
                float sp = SmoothStep(c.speedShakeFrom / 3.6f, c.speedShakeFull / 3.6f, s.speed);
                float nz = s.nitro > 1.5f ? 1.5f : s.nitro;
                float t = (float)s.time, tw = 6.2831853f;
                float wx = 0.5f * sinf(t * tw * 7.3f) + 0.3f * sinf(t * tw * 11.9f + 1.7f) + 0.2f * sinf(t * tw * 4.1f + 0.4f);
                float wy = 0.5f * sinf(t * tw * 6.1f + 2.1f) + 0.3f * sinf(t * tw * 13.3f + 0.6f) + 0.2f * sinf(t * tw * 3.7f + 2.9f);
                float bx = 0.6f * sinf(t * tw * 19.0f + 0.3f) + 0.4f * sinf(t * tw * 23.7f + 1.1f);   // (the buzz: fast)
                float by = 0.6f * sinf(t * tw * 17.3f + 2.4f) + 0.4f * sinf(t * tw * 26.1f + 0.8f);
                float ix = sinf(t * tw * 9.0f), iy = sinf(t * tw * 7.0f + 1.0f);                        // (a hit: a rattle)
                // 1.1.0-dev.5: the landing's jolt (mostly up and down, a quick bounce), the road's bumps (fast, small)
                float lj = s.land, rd = s.rough;
                float jy = sinf(t * tw * 6.0f + 0.5f), jx = sinf(t * tw * 8.5f + 2.0f);
                float px = c.speedShake * sp * wx + c.nitroBuzz * nz * bx + c.impactShake * s.impact * ix + c.impactShake * lj * 0.35f * jx + c.roadShake * rd * (0.5f * wx + 0.5f * bx);
                float py = c.speedShake * sp * wy + c.nitroBuzz * nz * by + c.impactShake * s.impact * iy + c.impactShake * lj * jy + c.roadShake * rd * 1.5f * (0.4f * wy + 0.6f * by);
                float rx = (c.speedShakeRot * sp * wy + c.nitroBuzzRot * nz * by + c.impactShakeRot * s.impact * iy + c.impactShakeRot * lj * 0.6f * jy) * kDeg;
                float ry = (c.speedShakeRot * sp * wx + c.nitroBuzzRot * nz * bx + c.impactShakeRot * s.impact * ix + c.impactShakeRot * lj * 0.25f * jx) * kDeg;
                if (px != 0.0f || py != 0.0f || rx != 0.0f || ry != 0.0f) {
                    V3 dl = look - eye;
                    float ln = Len(dl);
                    V3 f = Norm(dl), up = { 0, 1, 0 };
                    V3 r = Norm(Cross(up, f)), u = Cross(f, r);
                    if (ln > 0.1f && Finite(r)) {
                        eye = eye + r * px + u * py;
                        look = eye + Norm(f + r * tanf(ry) + u * tanf(rx)) * ln;
                    }
                }
            }
            // --- 0.36: the nitro dolly zoom: the FOV wider and the drone closer to the car by the same factor (the car's
            // size in the picture is distance x tan(FOV / 2)), so the car keeps its size while the world stretches out.
            // The look direction kept. Not during the crash or the cop scene
            if (s.dolly > 1e-3f && !g_sceneRunning && !g_cop.active && !s.edit && c.nitroDollyFov > 0.0f) {
                float f0 = *fov, f1 = Clamp(f0 + c.nitroDollyFov * s.dolly, 10.0f, 150.0f);
                float k = tanf(f0 * 0.5f * kDeg) / tanf(f1 * 0.5f * kDeg);
                if (k > 0.2f && k <= 1.0f) {
                    V3 dl = look - eye;
                    eye = T + (eye - T) * k;
                    look = eye + dl;
                    *fov = f1;
                }
            }
            s.lastEye = eye;
            s.lastLook = look;
            s.lastEyeVel = s.vel + s.du * droneW;
            s.haveLastEye = true;

            V3 fwd = Norm(look - eye);
            V3 up0 = { 0, 1, 0 };
            V3 right = Norm(Cross(up0, fwd));
            V3 up = Cross(fwd, right);
            if (Dot(Cross(R, U), F) < 0.0f) right = right * -1.0f;  // match the game's handedness
            // Bank into the drone's own sideways acceleration, plus a little air wobble.
            float lat = Dot(s.dacc, right);
            float bankTarget = Clamp(-lat * c.droneBank, -c.droneBankMax, c.droneBankMax) * kDeg * droneW;
            s.bank = Smooth(s.bank, bankTarget, dt, c.droneBankSmooth);
            sr += s.bank + c.droneTurbRot * kDeg * droneW * (sinf(tt * 0.61f + 0.5f) * 0.7f + sinf(tt * 1.43f) * 0.3f);
            if (sr != 0.0f) {
                float cr = cosf(sr), srn = sinf(sr);
                V3 r2 = right * cr + up * srn;
                V3 u2 = up * cr - right * srn;
                right = r2; up = u2;
            }
            if (Finite(eye) && Finite(fwd) && Finite(right) && Finite(up)) {
                Store(M, right); Store(M + 4, up); Store(M + 8, fwd); Store(M + 12, eye);
            } else {
                eye = P;
            }
        }
    }

    if (!(chase && (m >= 0.001f || s.edit))) { s.droneInit = false; s.haveLastEye = false; g_crash.active = false; g_sceneRunning = 0; }
    if (!g_crash.active) Control_Resume();  // never leave the player without controls

    if (g_telActive && g_telCount < g_telCap) {
        TelemetryRow& r = g_tel[g_telCount++];
        r.t = (float)(now - g_telStart); r.dt = dt;
        r.tx = T.x; r.ty = T.y; r.tz = T.z; r.px = P.x; r.py = P.y; r.pz = P.z;
        r.ex = eye.x; r.ey = eye.y; r.ez = eye.z;
        r.speed = s.speed; r.accel = s.accel;
        r.velYaw = velYaw / kDeg; r.camYaw = camYaw / kDeg; r.carYaw = carYaw / kDeg;
        r.slip = slip / kDeg; r.drift = s.drift; r.side = s.side; r.burn = s.burn;
        r.brake = s.brake; r.nitro = s.nitro;
        r.ay = s.ay; r.jump = s.jump; r.droneDev = s.droneDev; r.bank = s.bank / kDeg;
        r.dyaw = sy / kDeg; r.dh = sh; r.dd = sd;
        r.origFov = s.origFov; r.fov = *fov; r.master = m;
        r.heading = headingFound; r.edit = s.edit;
    }
}

// Read-only state for a screen-effect add-on (not used yet): exported as DroneCam_GetState.
// 0.34: + the nitro look for NewLook's grading: blue and colour gone (0..1, already times their strengths), and a counter
// of the updates that set them (it stops: the camera not updated, a menu: NewLook fades them out itself)
// (0.35: + more contrast, darker edges, after the counter: NewLook dev.27 reads only up to it)
// 1.1.1-dev.7: a near miss's flash at the frame's edges (0..1), for NewLook's grade
extern "C" __declspec(dllexport) float __stdcall DroneCam_GetEdgeFlash() { return GetTickCount() - g_camTick < 300 ? g_nmEdge : 0.0f; }
struct DroneCamState { float nitro, speed, accel, drift, burn, brake, fxBlue, fxDesat; unsigned long fxTick; float fxContrast, fxVignette, fxFlash; };   // (0.39: + the hit's flash)
static DroneCamState g_shared;
extern "C" const DroneCamState* __stdcall DroneCam_GetState() { return &g_shared; }

extern "C" void __cdecl Cam_Post(unsigned char* obj)
{
    if (g_st.faulted || !obj) return;
    __try {
        Update(obj);
        g_shared.nitro = g_st.nitro; g_shared.speed = g_st.speed; g_shared.accel = g_st.accel;
        g_shared.drift = g_st.drift; g_shared.burn = g_st.burn; g_shared.brake = g_st.brake;
        g_shared.fxBlue = g_st.nitroFx * g_cfg.nitroFxBlue; g_shared.fxDesat = g_st.nitroFx * g_cfg.nitroFxDesat;
        g_shared.fxContrast = g_st.nitroFx * g_cfg.nitroFxContrast; g_shared.fxVignette = g_st.nitroFx * g_cfg.nitroFxVignette;
        g_shared.fxFlash = g_st.impact * g_cfg.impactFlash;
        if (g_cp.on) {   // (1.1.1-dev.1: the crash photo replay's flash and look)
            if (g_cpFx.flash > g_shared.fxFlash) g_shared.fxFlash = g_cpFx.flash;
            if (g_cpFx.desat > g_shared.fxDesat) g_shared.fxDesat = g_cpFx.desat;
            if (g_cpFx.con > g_shared.fxContrast) g_shared.fxContrast = g_cpFx.con;
            if (g_cpFx.vig > g_shared.fxVignette) g_shared.fxVignette = g_cpFx.vig;
            g_shared.fxBlue = 0.0f;
        }
        if (g_bb.active) {   // (1.1.1-dev.4: the billboard scene's flash and look)
            if (g_bbFx.flash > g_shared.fxFlash) g_shared.fxFlash = g_bbFx.flash;
            if (g_bbFx.desat > g_shared.fxDesat) g_shared.fxDesat = g_bbFx.desat;
            if (g_bbFx.con > g_shared.fxContrast) g_shared.fxContrast = g_bbFx.con;
            if (g_bbFx.vig > g_shared.fxVignette) g_shared.fxVignette = g_bbFx.vig;
        }
        g_shared.fxTick = (unsigned long)g_fxTick;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_st.faulted = true;
        Log("Cam_Post: exception 0x%08X, mod disabled", GetExceptionCode());
    }
}

// ---------------------------------------------------------------- hook

extern "C" unsigned long g_hookOrig = 0, g_hookRet = 0;

// Replaces `call CameraMethod` at the hook site (the call keeps its E8 opcode,
// only the target changes). The return address is always g_hookRet, so it is
// dropped and the original call is made with the stack exactly as the game left it.
__declspec(naked) static void HookThunk()
{
    __asm {
        add esp, 4
        pushad
        pushfd
        push ecx
        call Cam_Pre
        add esp, 4
        popfd
        popad
        call dword ptr [g_hookOrig]
        pushad
        pushfd
        push esi
        call Cam_Post
        add esp, 4
        popfd
        popad
        jmp dword ptr [g_hookRet]
    }
}

static const unsigned char kPattern[] = {
    0xD1, 0xE9, 0xF6, 0xC1, 0x01, 0x74, 0x13, 0x83, 0xC0, 0x10, 0x8D, 0x77, 0x10, 0x50, 0x8B, 0xCE, 0xE8,
};

static int FindSite(unsigned char* begin, unsigned char* end, unsigned char** first)
{
    int count = 0;
    unsigned char* p = begin;
    while (p < end) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(p, &mi, sizeof(mi))) break;
        unsigned char* rEnd = (unsigned char*)mi.BaseAddress + mi.RegionSize;
        if (rEnd > end) rEnd = end;
        DWORD pr = mi.Protect & 0xFF;
        bool readable = mi.State == MEM_COMMIT && !(mi.Protect & PAGE_GUARD) &&
            (pr == PAGE_READONLY || pr == PAGE_READWRITE || pr == PAGE_EXECUTE_READ ||
             pr == PAGE_EXECUTE_READWRITE || pr == PAGE_EXECUTE_WRITECOPY || pr == PAGE_WRITECOPY);
        if (readable) {
            __try {
                for (unsigned char* q = p; q + sizeof(kPattern) + 4 <= rEnd; ++q) {
                    if (q[0] == kPattern[0] && memcmp(q, kPattern, sizeof(kPattern)) == 0) {
                        if (!count) *first = q;
                        ++count;
                    }
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
        }
        p = rEnd;
    }
    return count;
}

#ifdef DC_RESEARCH   // (1.0.0: the author's local research builds only, never in a released version.dll)
// Saves the decrypted sections of NFS13.exe once, so the game code can be studied offline
// (the file on disk is encrypted). Stays on this PC, under _DroneCam\research.
static void ResearchDump(unsigned char* base, IMAGE_NT_HEADERS* nt)
{
    char dir[MAX_PATH], path[MAX_PATH];
    strcpy(dir, g_iniPath);
    char* slash = strrchr(dir, '\\');
    if (slash) slash[1] = 0;
    strcat(dir, "_DroneCam\\research");
    CreateDirectoryA(dir, NULL);
    _snprintf(path, MAX_PATH, "%s\\NFS13_image_%08lX.bin", dir, (unsigned long)base);
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return;
    Sleep(5000);  // let the wrapper finish unpacking everything
    FILE* f = fopen(path, "wb");
    if (!f) { Log("research: cannot write %s", path); return; }
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    unsigned long size = nt->OptionalHeader.SizeOfImage;
    static unsigned char page[4096];
    unsigned long written = 0, skipped = 0;
    for (unsigned long off = 0; off < size; off += sizeof(page)) {
        if (!SafeRead(base + off, page, sizeof(page))) { memset(page, 0, sizeof(page)); ++skipped; }
        fwrite(page, 1, sizeof(page), f);
        written += sizeof(page);
    }
    fclose(f);
    Log("research: image dump %s (%lu bytes, %lu unreadable pages, %d sections)", path, written, skipped,
        (int)nt->FileHeader.NumberOfSections);
    (void)sec;
}
#endif

static DWORD WINAPI InitThread(LPVOID)
{
    unsigned char* base = (unsigned char*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    unsigned char* tBegin = base + sec[0].VirtualAddress;  // .text
    unsigned char* tEnd = tBegin + sec[0].Misc.VirtualSize;

    // The EA DRM wrapper decrypts .text after start, so keep looking for a while.
    for (int attempt = 0; attempt < 1800; ++attempt) {
        unsigned char* site = NULL;
        int n = FindSite(tBegin, tEnd, &site);
        if (n > 1) { Log("pattern found %d times, refusing to hook", n); return 0; }
        if (n == 1) {
            unsigned char* call = site + sizeof(kPattern) - 1;  // E8 rel32
            long rel = *(long*)(call + 1);
            g_hookRet = (unsigned long)(call + 5);
            g_hookOrig = (unsigned long)(call + 5) + rel;
            long newRel = (long)((unsigned char*)HookThunk - (call + 5));
            DWORD old;
            if (!VirtualProtect(call + 1, 4, PAGE_EXECUTE_READWRITE, &old)) { Log("VirtualProtect failed"); return 0; }
            *(long volatile*)(call + 1) = newRel;
            VirtualProtect(call + 1, 4, old, &old);
            FlushInstructionCache(GetCurrentProcess(), call, 5);
            Log("hooked camera call at %p (original target %08lX) after %d ms", call, g_hookOrig, attempt * 100);
            g_exeBase = base;
            Traffic_Init(base);
            Control_Init(base);
            if (g_cfg.cameraProbe) CameraMsg_Init(base);
            if (g_cfg.crashHook) Crash_Init(base); else Log("crash: hook disabled in the ini");
#ifdef DC_RESEARCH
            if (g_cfg.researchDump) ResearchDump(base, nt);
#endif
            return 0;
        }
        Sleep(100);
    }
    Log("pattern not found after 180 s; game version not supported?");
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID)
{
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(inst);
    if (!Proxy_Load()) return FALSE;

    char exe[MAX_PATH];
    GetModuleFileNameA(NULL, exe, MAX_PATH);
    const char* name = strrchr(exe, '\\');
    name = name ? name + 1 : exe;
    if (_stricmp(name, "NFS13.exe") != 0) return TRUE;

    char dir[MAX_PATH];
    GetModuleFileNameA(inst, dir, MAX_PATH);
    char* slash = strrchr(dir, '\\');
    if (slash) slash[1] = 0;
    _snprintf(g_iniPath, MAX_PATH, "%sDroneCam.ini", dir);
    _snprintf(g_logPath, MAX_PATH, "%sDroneCam.log", dir);
    _snprintf(g_csvPath, MAX_PATH, "%sDroneCam_telemetry", dir);
    _snprintf(g_posesPath, MAX_PATH, "%sDroneCam_poses.txt", dir);

    InitializeCriticalSection(&g_logLock);
    QueryPerformanceFrequency(&g_freq);
    DeleteFileA(g_logPath);
    LoadConfig();
    g_st.lastTime = Now();
    Heading_Reset();
    Log("DroneCam 1.1.1-dev.12 loaded into %s", exe);

    HANDLE h = CreateThread(NULL, 0, InitThread, NULL, 0, NULL);
    if (h) CloseHandle(h);
    return TRUE;
}
