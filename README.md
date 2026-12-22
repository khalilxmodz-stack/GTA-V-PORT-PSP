# GTA V PORT PSP — Trevor Animation Prototype

A PSP Homebrew prototype using PSPSDK and the PSP Graphics Utility (GU). It currently uses a simple test floor and the Trevor GLB model in the models directory.

## Current prototype

- PSP Homebrew executable (EBOOT.PBP) for PPSSPP and compatible PSP environments.
- Trevor GLB converted to PSP-friendly static triangle arrays.
- Embedded PNG textures resized to a maximum of 256 pixels on the longest side and packed as RGB565.
- Spring-damped, over-the-shoulder third-person camera with smooth recentering, orbit, pitch and zoom.
- Analog-stick and D-pad movement relative to camera direction.
- Accelerated walking, sprinting, jumping, gravity, ground contact and smooth turning.
- Procedural spatially weighted arm, forearm, leg and knee motion, plus torso bounce and subtle head motion.
- Fixed 60 Hz player-physics update with frame-time clamping.
- Simple green test floor and grid. The GTA V map, vehicles and weapons are not included yet.

## Controls

| PSP input | Action |
|---|---|
| Analog stick / D-pad | Move |
| Circle | Run |
| Cross | Jump |
| L / R trigger | Orbit camera |
| Hold Select + D-pad up/down | Look up/down |
| Square | Zoom camera closer |
| Triangle | Reset player |
| Start | Exit |

## Model animation limitation

The supplied models/trevor_gta_5.glb contains seven static mesh parts and embedded textures, but no glTF skin, skeleton, or animation clips. This version uses a lightweight procedural spatial rig: vertices around the arm and leg regions are transformed with independent swing, elbow, and knee motion. It is an approximation, not the original GTA V motion-capture animation. A properly rigged Trevor model with animation clips is still needed for exact limb deformation.

## Run on PPSSPP

This is a PSP Homebrew application, so its correct executable format is EBOOT.PBP, not a disc ISO. Put it at:

PSP/GAME/GTAVPORT/EBOOT.PBP

Then open PPSSPP and launch it from the Games list. Renaming a PBP file to .iso does not convert it into a valid PSP disc image.

## Build

Use the pspdev/pspdev development container with PSPSDK. Run make clean, then make. The generated EBOOT.PBP is placed in the repository root. GitHub Actions builds and uploads it as the GTA-V-PORT-PSP-EBOOT artifact.

## Model attribution

The Trevor model is attributed in its GLB metadata to Guestfvx0008 (Sketchfab: Trevoncuz2.0) and is marked Creative Commons Attribution 4.0 (CC BY 4.0). Source: https://sketchfab.com/3d-models/trevor-gta-5-6ee8293840564af6980b955a740aec51
