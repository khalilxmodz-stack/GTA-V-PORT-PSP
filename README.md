# GTA V PORT PSP — Lighting, Collisions and FPS Prototype

PSP Homebrew prototype built with PSPSDK and the GU/GUM renderer.

## Current features

- Trevor GLB model rendered with generated flat triangle normals and RGB565 textures.
- Directional sunlight with ambient fill and dynamic animated mesh normals.
- Lightweight translucent contact shadow under Trevor (no shadow-map pass).
- Third-person follow camera with spring smoothing, orbit, pitch, sprint FOV and zoom.
- Camera boom collision against the visible test props and the prototype boundary walls.
- Capsule player collision against the flat floor, invisible perimeter walls and three visible low-poly test props.
- Separate walk, run, sprint, jump-rise, jump-fall and landing states with procedural limb movement.
- Adaptive animation mesh update rate: 30 Hz when performance is high, 20 Hz in normal conditions, 15 Hz when FPS is low.
- On-screen FPS counter with green/yellow/red performance colors.
- Fixed 60 Hz physics update, bounded frame-time and cache-aware model buffers.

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

## Collision and animation limits

The three low-poly props are test geometry with matching AABB colliders. The capsule and camera now collide with these objects, but the full GTA V map is not integrated yet. Trevor's supplied GLB does not include a skeleton or animation clips, so arm/leg motion remains procedural. Generated triangle normals are refreshed after deformation to keep lighting coherent.

## Performance

FPS is measured from elapsed wall-clock frame time. The animation mesh update rate is reduced automatically when FPS drops; the 60 Hz fixed-step physics loop remains separate. The contact shadow is a small alpha-blended ellipse rather than an expensive shadow map.

## Run on PPSSPP

Use EBOOT.PBP at PSP/GAME/GTAVPORT/EBOOT.PBP. This PSP Homebrew executable is not a disc ISO; renaming it to .iso will not make a valid UMD image.

## Build

Use the pspdev/pspdev container with PSPSDK. Run make clean then make. GitHub Actions publishes EBOOT.PBP and GTA5PORT.elf.

## Model attribution

The Trevor model is attributed in its GLB metadata to Guestfvx0008 (Sketchfab: Trevoncuz2.0), CC BY 4.0:
https://sketchfab.com/3d-models/trevor-gta-5-6ee8293840564af6980b955a740aec51
