# GTA V PORT PSP — Procedural Mini City

PSP Homebrew prototype built with PSPSDK and the GU/GUM renderer. The test yard has been replaced with a streamed procedural city block system.

## City and environment

- Large terrain tiles streamed in a 5x5 sector grid around Trevor.
- Interconnected asphalt roads with broken yellow centre lines.
- Raised concrete sidewalks beside the streets.
- Four low-poly buildings and two streetlights per sector.
- Procedural building heights and warm/cool facade color palettes.
- Dark window panels, roof colors and directional sunlight.
- Blue sky clear color with atmospheric fog fading the far skyline.
- Lightweight streetlamp poles and warm lamp heads.

## Streaming and visibility

- Sector size: 64 world units.
- Stream radius: 2 sectors (5x5 loaded sectors).
- As Trevor crosses a sector boundary, distant sectors are replaced by nearby sectors.
- Frustum culling rejects buildings behind/outside the camera view.
- Three building LOD levels: detailed facade/windows, simple low-poly box, distant billboard.
- Far building rendering is limited to 178 world units.
- Road and sidewalk geometry is cached and submitted as one colored-vertex batch.
- City buildings are grouped into three batched LOD draw calls.

## Character and collision

- Trevor remains at 8,000 triangles with his existing animation and textures.
- Capsule collision uses the streamed building boxes.
- Camera obstruction checks use the same streamed collision boxes.
- Movement, run, sprint, jump and landing behavior is retained.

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

## Performance note

The world is procedural and uses flat vertex colors rather than heavy per-building textures. Geometry is restricted to nearby streamed sectors, culled by the camera frustum and simplified by distance. Actual FPS on PPSSPP must be measured on the target device; the previous 29–30 FPS result does not guarantee the same rate with the city active.

## Run on PPSSPP

Use EBOOT.PBP at PSP/GAME/GTAVPORT/EBOOT.PBP. This is a PSP Homebrew application, not a disc ISO.

## Build

Use the pspdev/pspdev container with PSPSDK. Run make clean then make. GitHub Actions publishes EBOOT.PBP and GTA5PORT.elf.

## Model attribution

The Trevor model is attributed in its GLB metadata to Guestfvx0008 (Sketchfab: Trevoncuz2.0), CC BY 4.0:
https://sketchfab.com/3d-models/trevor-gta-5-6ee8293840564af6980b955a740aec51
