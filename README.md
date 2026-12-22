# GTA V PORT PSP — Low-Poly Trevor Performance Build

PSP Homebrew prototype built with PSPSDK and the GU/GUM renderer.

## Trevor asset optimization

- Convert the static GLB model into PSP-friendly triangle arrays.
- Reduce polygon count using spatial vertex clustering. The converter targets 55% of source triangles while preserving UV coordinates and triangle winding.
- Small primitives below 500 triangles are left unchanged to avoid destroying small details.
- Downscale embedded textures to a maximum dimension of 128 pixels and pack as RGB565.
- Generate per-triangle normals after simplification for directional lighting.
- Report original and retained triangle counts for each mesh primitive in the GitHub Actions log.

## Runtime

- Texture filtering uses nearest-neighbour sampling to reduce filtering cost on PSP-class hardware.
- Adaptive procedural animation update rate remains independent from the fixed 60 Hz physics loop.
- Directional light and ambient fill.
- Lightweight contact shadow under Trevor.
- Three low-poly props share render bounds with capsule and camera colliders.
- On-screen FPS counter.
- Third-person camera with spring smoothing, orbit, pitch, sprint FOV and obstruction tests.
- Capsule player collision with floor, perimeter walls and test props.
- Walk, run, sprint, jump-rise, jump-fall and landing states.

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

## Current limitations

Trevor's source GLB has no skeleton or animation clips, so arm/leg motion remains procedural. Polygon reduction is a conservative spatial-clustering approximation rather than a full artist-authored retopology. Texture detail is reduced to 128 px. The real GTA V map and its collision are not integrated yet.

## Run on PPSSPP

Use EBOOT.PBP at PSP/GAME/GTAVPORT/EBOOT.PBP. This is a PSP Homebrew executable, not a disc ISO.

## Build

Use the pspdev/pspdev container with PSPSDK. Run make clean then make. The generated model is rebuilt from models/trevor_gta_5.glb with 128 px textures and a 0.55 triangle retention target. GitHub Actions publishes EBOOT.PBP and GTA5PORT.elf.

## Model attribution

The Trevor model is attributed in its GLB metadata to Guestfvx0008 (Sketchfab: Trevoncuz2.0), CC BY 4.0:
https://sketchfab.com/3d-models/trevor-gta-5-6ee8293840564af6980b955a740aec51
