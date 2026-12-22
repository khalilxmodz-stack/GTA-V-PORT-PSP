# GTA V PORT PSP — Rendering and Performance Fix

PSP Homebrew prototype for PPSSPP and PSP, using PSPSDK and the GU/GUM renderer.

## Latest fixes

- Uses sceGumDrawArray for floor, grid and Trevor so GUM projection/view/model matrices are committed before each draw.
- Explicit 16-byte alignment and cache writeback for floor geometry.
- Initializes the camera from a neutral controller state before the first rendered frame.
- Uses the latest controller state each render frame with sceCtrlPeekBufferPositive.
- Caches procedural Trevor vertex deformation and updates it at 20 Hz instead of recalculating all vertices every displayed frame.
- Flushes generated static model and texture data once during renderer initialization.
- Keeps the fixed 60 Hz physics update independent from the lower-rate visual animation update.

## Controls

| PSP input | Action |
|---|---|
| Analog stick / D-pad | Move |
| Circle | Run |
| Square | Sprint |
| Cross | Jump |
| L / R trigger | Orbit camera |
| Hold Select + D-pad up/down | Look up/down |
| Select + Square | Zoom camera closer |
| Triangle | Reset player |
| Start | Exit |

## Limitations

Trevor's source GLB has static mesh parts only and no skeleton/animation clips. The game uses spatially weighted procedural limb deformation. Capsule collision is currently limited to the test floor and its invisible boundary walls. The real map and its collision are not included yet.

## Run

Use the homebrew executable EBOOT.PBP at PSP/GAME/GTAVPORT/EBOOT.PBP. This is not a disc ISO; renaming PBP to ISO does not create a valid UMD image.

## Build

Use the pspdev/pspdev container with PSPSDK. Run make clean then make. GitHub Actions publishes the EBOOT.PBP and ELF artifacts.
