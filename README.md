# GTA V PORT PSP — Trevor Character Physics Prototype

A PSP Homebrew prototype built with PSPSDK and the PSP GU renderer. It currently uses a simple test floor and the Trevor GLB model in the models directory.

## Character systems

- Camera-relative analog and D-pad movement.
- Ground acceleration with separate walking, running and sprint speed targets.
- Ground friction and momentum-preserving braking.
- Reduced air steering and air drag to preserve jump momentum.
- Variable jump height by releasing Cross early.
- Faster falling gravity, jump buffering and coyote-time support.
- Vertical capsule collider (radius 0.27, height 1.82) against the test floor and invisible perimeter collision boxes.
- Distinct idle, walk, run, sprint, jump-rise, jump-fall and landing motion states.
- Procedural arm swing, elbow flex, hip/leg swing, knee flex, ankle follow-through, jump tuck and landing compression.
- Spring-damped over-the-shoulder camera with orbit, pitch, zoom and movement-sensitive field of view.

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

## Animation limitation

The supplied models/trevor_gta_5.glb contains seven static mesh parts and embedded textures, but no glTF skin, skeleton or animation clips. Limb motion is a procedural spatial rig that separately transforms estimated leg and arm regions. It provides different walk/run/sprint/jump/landing poses, but it is not the original GTA V motion-capture animation. A rigged Trevor model is still required for true bone-driven animation.

## Collision limitation

The capsule controller resolves contact with the flat prototype floor and invisible boundary boxes. Its AABB resolver is reusable for future building and map collision shapes. There are no buildings in the current test scene.

## Run on PPSSPP

This is a PSP Homebrew application. Use the PSP executable EBOOT.PBP, not a disc ISO. Place it at:

PSP/GAME/GTAVPORT/EBOOT.PBP

Then scan/open the PSP/GAME folder in PPSSPP. Renaming EBOOT.PBP to .iso does not create a valid PSP disc image.

## Build

Use the pspdev/pspdev development container with PSPSDK. Run make clean, then make. GitHub Actions builds and uploads EBOOT.PBP and GTA5PORT.elf.

## Model attribution

The Trevor model is attributed in its GLB metadata to Guestfvx0008 (Sketchfab: Trevoncuz2.0) and is marked Creative Commons Attribution 4.0 (CC BY 4.0). Source: https://sketchfab.com/3d-models/trevor-gta-5-6ee8293840564af6980b955a740aec51
