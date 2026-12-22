# GTA V PORT PSP — Trevor Movement Prototype

A PSP Homebrew movement prototype built with PSPSDK and the PSP Graphics Utility (GU). It uses a simple test floor and the Trevor GLB model already present in the models directory.

## Current prototype

- PSP native executable (EBOOT.PBP) for PPSSPP and compatible PSP homebrew environments.
- GLB conversion into PSP-friendly static triangle arrays.
- Embedded PNG textures resized to a maximum of 256 pixels on the longest side and packed as RGB565.
- Third-person follow camera.
- Analog-stick and D-pad movement relative to camera direction.
- Accelerated walking, sprinting, jumping, gravity, ground contact and smooth turning.
- Procedural body bob and lean for idle, walking, running and jumping.
- Fixed 60 Hz player-physics update with frame-time clamping.
- Simple green test floor and grid. The GTA V map, vehicles and weapons are not included yet.

## Controls

| PSP input | Action |
|---|---|
| Analog stick / D-pad | Move |
| Circle | Run |
| Cross | Jump |
| L trigger | Rotate camera left |
| R trigger | Rotate camera right |
| Triangle | Reset player |
| Start | Exit |

## Build

Use the pspdev/pspdev development container with PSPSDK. Run make clean, then make. The generated EBOOT.PBP is placed in the repository root. GitHub Actions also builds it and uploads the executable as the GTA-V-PORT-PSP-EBOOT artifact.

## Model animation note

The supplied models/trevor_gta_5.glb contains seven static mesh parts and embedded textures, but no glTF skin, skeleton or animation clips. The current prototype therefore uses procedural whole-body motion (bobbing and leaning) while moving. It does not yet animate the legs and arms independently. A rigged Trevor model or a separately licensed animation source is required for a full walk/run/jump animation cycle.

## Model attribution

The Trevor model is attributed in its GLB metadata to Guestfvx0008 (Sketchfab: Trevoncuz2.0) and is marked Creative Commons Attribution 4.0 (CC BY 4.0). Source: https://sketchfab.com/3d-models/trevor-gta-5-6ee8293840564af6980b955a740aec51

## Next work

1. Replace procedural whole-body motion with a rigged animation set.
2. Add better character collision shapes and step handling.
3. Add the real map in streamed sectors.
4. Add vehicles and vehicle physics.
