# GTA V PORT PSP — Driving & Vehicle Physics Test

A compact PSP Homebrew driving and third-person combat prototype built with PSPSDK and the GU/GUM renderer. The current test scene deliberately removes NPCs and focuses on the Albany car, Trevor, an AK-47, a vivid blue ground plane, and three driveable test ramps.

## Current test scene

- One drivable Albany vehicle, converted with a 10,000-triangle cap.
- NPCs are removed from the runtime scene and are no longer built or rendered.
- A large saturated blue ground plane remains centred on the player to avoid losing the floor while moving.
- Three ramps are placed around the starting vehicle: one large launch ramp, one small ramp, and one medium ramp.
- The ramp collision surface is sampled under four wheel positions. The vehicle body pitches and rolls with the sampled slope.
- The vehicle can leave a ramp, travel through the air under gravity, and land with a short suspension-compression response.
- The player can still walk, run, sprint, jump, aim, and fire while outside the car.

## Driving and controls

| PSP input | On foot | In vehicle |
|---|---|---|
| Analog stick | Move | Steer; up/down also throttle/brake |
| R1 | Fire while aiming | Accelerate |
| L1 | Aim with a red centre line | Brake, then reverse after slowing |
| Circle | Run | Handbrake / controlled rear slip |
| Square | Sprint | — |
| Cross | Jump | — |
| Triangle | Animated enter/exit when close | Animated exit |
| D-pad left/right while aiming | Adjust aim direction | — |
| Start | Exit the game | Exit the game |

The shoulder controls change meaning by mode: L1/R1 aim and fire on foot, but brake/reverse and accelerate in the vehicle.

## Vehicle physics

The driving model now includes speed-sensitive steering, a softened steering rack at high speed, acceleration and drag, braking, reverse, lateral tire grip, handbrake slip, ramp grade forces, four-wheel ground sampling, airborne gravity, ramp take-off, landing detection, and a brief suspension-compression response. The chase camera moves farther back as speed increases.

Entering and exiting the car uses a timed character transition with a reach/crouch pose rather than instantly hiding or moving the player.

This is a PSP-friendly custom approximation, not a port of GTA V's proprietary vehicle physics, Euphoria, or deformation system. It is designed to make the ramp-driving test substantially more physical while keeping the computation lightweight.

## Aiming and animation

- Holding L1 blends the character's upper body into a two-handed aiming pose.
- A red horizontal aiming line and centre tick appear while aiming.
- Automatic fire remains on R1, with a brief arm/weapon recoil and muzzle flash.
- Trevor's procedural vertex animation adds an entry/exit reach pose and a stronger shoulder/elbow aiming pose.

## Build

The GitHub Actions workflow uses the pspdev toolchain plus Python, Pillow, and FFmpeg. It converts the Trevor, vehicle, and AK-47 GLB assets into PSP-friendly C headers, converts the skybox and sound effects, and builds EBOOT.PBP plus GTA5PORT.elf.

Place EBOOT.PBP at PSP/GAME/GTAVPORT/EBOOT.PBP in PPSSPP or on a PSP memory stick. This is a Homebrew PBP, not a disc ISO.

## Model attribution

The Trevor model metadata attributes the source to Guestfvx0008 (Sketchfab: Trevoncuz2.0), CC BY 4.0:
https://sketchfab.com/3d-models/trevor-gta-5-6ee8293840564af6980b955a740aec51
