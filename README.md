# GTA V PORT PSP — Advanced Vehicle Physics Test

A PSP Homebrew driving and third-person combat prototype built with PSPSDK and the GU/GUM renderer. The current scene focuses on Trevor, the Albany vehicle, four independently animated wheels, a saturated blue ground plane, three driveable ramps, and solid concrete test barriers. NPCs are removed from the runtime scene.

## Current test scene

- Trevor is built at a 5,000-triangle cap.
- The Albany GLB declares 115,966 triangles across all mesh resources. Its active scene hierarchy instantiates 97,690 triangles (14,654 chassis + 20,759 per wheel); all active scene triangles are preserved instead of being reduced to the previous 10,000-triangle cap. The remaining 18,276 triangles belong to unreferenced mesh resources and are not part of the rendered car.
- The four named wheel groups are extracted from the GLB hierarchy and emitted as separate mesh batches, so they can steer, spin, and move independently.
- Three ramps are placed around the starting vehicle: one large launch ramp, one small ramp, and one medium ramp.
- A large saturated blue ground plane remains centred on the player.
- Concrete barriers are visible in the test lane and use oriented-box collision response.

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

The vehicle simulation now includes:

- Four independent wheel states with wheel spin, front-wheel steering, suspension travel, spring force, damping, and per-wheel ground samples.
- Speed-sensitive steering with softer steering lock at high speed.
- Tire lateral grip, slip, handbrake drift, and increased grip while braking.
- Ramp grade force, four-wheel terrain sampling, air gravity, take-off from a ramp lip, air pitch/roll control, landing detection, and suspension compression.
- Collision against concrete barriers with position correction, velocity reflection, speed loss, and camera shake.
- A chase camera that moves with speed and reacts subtly to impacts and landings.

The aiming camera now moves to the left shoulder, gets closer to the player, and narrows its field of view while L1 is held.

Entering and exiting the car uses a timed character transition with a reach/crouch pose rather than instantly hiding or moving the player.

This is a PSP-friendly custom approximation, not a port of GTA V's proprietary vehicle physics, Euphoria, or deformation system. Full source car geometry is retained, while the renderer batches each material group and skips separate wheel detail when the car is far away.

## Aiming and animation

- Holding L1 blends the character's upper body into a two-handed aiming pose.
- A red horizontal aiming line and centre tick appear while aiming.
- Automatic fire remains on R1, with a brief arm/weapon recoil and muzzle flash.
- Trevor's procedural vertex animation adds an entry/exit reach pose and a stronger shoulder/elbow aiming pose.

## Build

The GitHub Actions workflow uses the pspdev toolchain plus Python, Pillow, and FFmpeg. It converts Trevor, the full Albany body plus four wheel groups, and the AK-47 GLB assets into PSP-friendly C headers, converts the skybox and sound effects, and builds EBOOT.PBP plus GTA5PORT.elf.

Place EBOOT.PBP at PSP/GAME/GTAVPORT/EBOOT.PBP in PPSSPP or on a PSP memory stick. This is a Homebrew PBP, not a disc ISO.

## Model attribution

The Trevor model metadata attributes the source to Guestfvx0008 (Sketchfab: Trevoncuz2.0), CC BY 4.0:
https://sketchfab.com/3d-models/trevor-gta-5-6ee8293840564af6980b955a740aec51
