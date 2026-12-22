# GTA V PORT PSP — Driving, Aiming & Combat Prototype

A lightweight PSP Homebrew prototype built with PSPSDK and the GU/GUM renderer. The current test scene uses a large white ground plane, Trevor, one drivable Albany car, three NPC targets, an AK-47, and a supplied skybox.

## Gameplay

- Third-person movement remains available on foot: walk, run, sprint, jump, and smooth camera follow.
- Enter or leave the car with **Triangle** when close to it.
- Drive with the analog stick: up accelerates, down brakes/reverses, left/right steer. **Circle** applies a stronger handbrake.
- Hold **L** to aim. While aiming, use D-pad left/right to rotate the aim direction and **R** to fire the AK-47 automatically.
- NPCs have health; repeated hits trigger a smooth 0.62-second fall animation and they remain lying on the ground. Three hits are normally enough to defeat one.
- A centered **+** crosshair appears while aiming and becomes brighter/larger during each muzzle flash.
- Footstep and AK-47 MP3 files are converted at build time into short mono PCM samples for the PSP audio output.

## Controls

| PSP input | On foot | In vehicle |
|---|---|---|
| Analog stick | Move | Steer / optional throttle / brake |
| Circle | Run | Handbrake |
| R1 (right shoulder) | Fire while aiming | Accelerate |
| L1 (left shoulder) | Hold to aim | Brake; reverse after stopping |
| Square | Sprint | — |
| Cross | Jump | — |
| L1 (hold) | Aim | Brake / reverse |
| R1 (hold while aiming) | Fire AK-47 | Accelerate |
| D-pad left/right while aiming | Turn aim | — |
| Triangle near car | Enter / exit | Exit |
| L / R when not aiming | Orbit camera | — |
| Select + D-pad up/down | Look up/down | — |
| Select + Square | Zoom camera | — |
| Start | Exit | Exit |

## Model and performance budgets

The build converts the supplied GLB models into PSP-friendly vertex arrays and RGB565 textures. Primitives sharing a material are merged into fewer render batches to keep PSP draw-call counts low. Each asset has its own cap, with the repeated NPC geometry counted for every visible NPC:

| Asset | Triangle cap in scene |
|---|---:|
| Trevor | 7,000 |
| Albany car | 5,000 |
| NPC model (each) | 3,000 |
| NPC model × 3 | 9,000 |
| AK-47 | 600 |

A model that contains fewer triangles than its cap is kept at its lower source count; the converter does not add geometry. Texture dimensions are reduced to 64–128 pixels per side. The skybox is reduced to 128×64 RGB565.

## Implementation notes and limits

- Driving uses an improved arcade-style velocity, acceleration, braking, reverse, lateral grip/slip, speed-sensitive steering, and follow-camera model on the flat test plane. R1 accelerates and L1 brakes, then reverses once stopped. It is not a full GTA V vehicle simulation and does not yet include wheel suspension or deformable collision.
- The current GLB assets are static meshes. NPC defeat uses an animated whole-body fall/settle rotation, not skeletal or Euphoria ragdoll physics.
- Aiming and firing use a camera-aligned ray test against the three NPC hit volumes.
- The project uses the supplied sounds and models; it does not contain Rockstar's proprietary GTA V game code or animation systems.

## Build

The GitHub Actions build uses the `pspdev/pspdev` container plus Python, Pillow, and FFmpeg. It:
1. Converts the four GLB files into separately prefixed C model headers.
2. Converts the skybox JPEG to RGB565 and the two MP3 files to mono PCM C arrays.
3. Compiles and links `EBOOT.PBP` and `GTA5PORT.elf`.

Place `EBOOT.PBP` at `PSP/GAME/GTAVPORT/EBOOT.PBP` in PPSSPP or on a PSP memory stick. This is a Homebrew PBP, not a disc ISO.

## Model attribution

The Trevor model metadata attributes the source to Guestfvx0008 (Sketchfab: Trevoncuz2.0), CC BY 4.0:
https://sketchfab.com/3d-models/trevor-gta-5-6ee8293840564af6980b955a740aec51
