# GTA V PORT PSP — Trevor Character & Physics Test

A lightweight PSP Homebrew prototype focused on Trevor's third-person movement, procedural character animation, and a stable large test ground. Built with PSPSDK and the GU/GUM renderer.

## Test environment

- One large, flat ground plane that follows the player, so its edges never enter the camera view.
- No streamed sectors, city buildings, roads, streetlights, or world collision loops.
- Stable ground support at Y = 0, independent of rendering or sector updates.
- Simple low-cost contact shadow under the player.
- Blue clear sky and a compact FPS overlay.

## Character movement

- Camera-relative analog and D-pad movement.
- Smooth acceleration, deceleration, turning, and momentum.
- Walk, run, sprint, jump, variable jump height, coyote time, jump buffering, and landing recovery.
- Third-person follow camera with eased yaw, pitch, distance, and sprint FOV changes.
- Capsule-style ground support on the flat plane.

## Procedural animation

The supplied Trevor GLB is a static mesh without a skeleton or animation clips. The prototype therefore uses procedural vertex deformation rather than a true GTA V skeletal animation system.

- Idle breathing and subtle head motion.
- Walk/run/sprint stride blending with knee flex, ankle follow-through, and foot lift.
- Arm swing with elbow and wrist motion.
- Additional hand-region flex to make relaxed and running hand poses more readable.
- Forward body lean at higher speeds, jump pose, and landing compression.
- Triangle normals are rebuilt after deformation to preserve directional shading.

This is a GTA-inspired approximation for the PSP prototype, not a port of Rockstar's proprietary GTA V animation or physics engine. Exact GTA V animation clips, Euphoria behavior, and full vehicle/ragdoll physics are not included.

## Performance

- No city geometry generation, sector streaming, building visibility tests, or building collision checks.
- A single six-vertex ground draw call.
- Animation buffers are allocated once and reused.
- Vertex deformation is throttled according to measured FPS to balance movement quality and CPU cost.

## Controls

| PSP input | Action |
|---|---|
| Analog / D-pad | Move |
| Circle | Run |
| Square | Sprint |
| Cross | Jump |
| L / R trigger | Orbit camera |
| Hold Select + D-pad up/down | Look up/down |
| Select + Square | Zoom camera closer |
| Triangle | Reset player |
| Start | Exit |

## Run on PPSSPP

Place EBOOT.PBP at PSP/GAME/GTAVPORT/EBOOT.PBP. This is a PSP Homebrew application, not a disc ISO.

## Build

Use the pspdev/pspdev container with PSPSDK. Run make clean then make. GitHub Actions publishes EBOOT.PBP and GTA5PORT.elf.

## Model attribution

The Trevor model is attributed in its GLB metadata to Guestfvx0008 (Sketchfab: Trevoncuz2.0), CC BY 4.0:
https://sketchfab.com/3d-models/trevor-gta-5-6ee8293840564af6980b955a740aec51
