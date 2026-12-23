# GTA V-Inspired PSP Driving Prototype

> **Project status: Active PSP homebrew prototype.**
>
> This repository contains a small technical experiment made for PSP homebrew and PPSSPP. It is **not a complete game and not an official GTA V port**. The project was intentionally kept limited because of the hardware and technical constraints of the PSP.

## What this project is

The prototype explores a few GTA V-inspired ideas in a small, controlled test scene:

- Trevor as a controllable third-person character.
- One Albany vehicle with four separately animated wheel groups.
- A basic AK-47 aiming and firing presentation.
- A simple blue ground plane, three test ramps, and concrete collision barriers.
- A PSP GU/GUM-based renderer and a PSPSDK homebrew build.

There is no open-world city in the current scene, and NPCs are not part of the runtime build. The scene is intentionally small; it is a vehicle and character experiment, not a recreation of GTA V's world.

## Implemented prototype features

### Character

- Basic on-foot movement using the analog stick.
- A procedural two-handed aiming pose.
- A closer left-shoulder aiming camera with a tighter field of view.
- Basic weapon firing presentation with recoil and muzzle flash.
- Hitscan firing with deterministic spread, barrier ray tests, visible bullet tracers, and short impact sparks.
- Capsule collision against the test barriers and the parked vehicle.
- Impact-based landing recovery, momentum absorption, and strong-impact knockdown.
- A lightweight procedural ragdoll-style pose with fall, stagger, limb response, and automatic get-up.
- Hit reactions for collision impacts, plus a `gameplay_player_hit()` API for future projectile damage.
- Improved walk/run/sprint cadence, foot lift, jump tuck, landing compression, weapon sway, and recoil response.
- A timed enter/exit vehicle transition with a character reach/crouch pose.

### Vehicle

- One drivable Albany vehicle.
- Four wheel groups extracted from the source GLB hierarchy.
- Independent wheel spin and front-wheel steering animation.
- Per-wheel ground sampling and a simple spring/damper suspension model.
- Acceleration, braking, reverse, and handbrake input.
- Basic traction, lateral grip, and controlled sliding.
- Simple ramps, jumps, gravity, and landing response.
- OBB/SAT vehicle collision against barriers, with positional correction, rebound, and impact response.
- A chase camera with basic impact and landing shake.

### PSP rendering

- Geometry is converted into C headers for the PSP build.
- Trevor animation output uses one aligned vertex allocation grouped by material, reducing heap fragmentation and allowing one submission per compatible material batch.
- All three static ramps are submitted in one draw call; all three collision barriers are submitted in one draw call.
- Vehicle wheel detail and the vehicle itself use basic distance-based visibility checks.

These are prototype implementations. They are not intended to match the quality, accuracy, or complexity of the corresponding GTA V systems.

## Vehicle model size and PSP limitations

The Albany source model contains **97,690 triangles** before conversion. The current PSP build preserves the vehicle body and applies a separate hard budget to the four animated wheel groups:

| Part | Source triangles | Built triangles |
|---|---:|---:|
| Vehicle body | 32,706 | 32,706 |
| Four wheel groups combined | 64,984 | **10,000** |
| **Total vehicle** | **97,690** | **42,706** |

The 10,000-triangle budget applies to all four wheels together (2,500 triangles per wheel in this build), not to each wheel separately. The converter keeps the four wheel pivots separate for independent steering, spin, and suspension. This reduces wheel geometry by approximately **84.6%** while preserving the body mesh. Distance checks still cull wheel detail at longer ranges; they are not a complete Level of Detail system or a guarantee of a stable frame rate.

Other generated model budgets:

| Model | Triangle count | Texture limit |
|---|---:|---:|
| Trevor | Up to 4,000 | 96 × 96 px maximum |
| AK-47 | 600 | 64 × 64 px maximum |

Trevor's eight texture images are capped at 96 px on the longest side (down from 128 px), and its geometry budget is reduced from 5,000 to 4,000 triangles. This trades a little distant/small-detail sharpness for a smaller static model, animated-vertex buffer, and texture footprint on the PSP.

The PSP has strict limits in processing power, memory bandwidth, and graphics throughput. Performance can vary significantly between real PSP hardware and PPSSPP, and also depends on the device and emulator settings. No fixed FPS target is promised.

## Known limitations

The following are outside the scope of this experiment:

- No GTA V source code, proprietary engine, or original gameplay systems are included.
- No GTA V Euphoria physics, full vehicle simulation, soft-body deformation, or production ragdoll system.
- No open-world Los Santos map, traffic system, missions, story, or pedestrian/NPC population.
- No complete combat, police, wanted-level, or multiplayer systems.
- No advanced vehicle damage, tyre deformation, or realistic drivetrain simulation.
- Character falls are PSP-friendly procedural ragdoll approximations, not a true skeletal rigid-body solver or GTA V Euphoria. The test scene has no enemy/NPC shooter; future projectile code can call `gameplay_player_hit()` to apply health loss and a hit reaction.
- No guarantee of full speed or feature parity with GTA V.

The vehicle handling, suspension, collision, character fall, and animation are custom PSP-focused approximations. Static ramps and barriers are batched into two GPU submissions, while character animation uses a single aligned vertex allocation instead of many small allocations. These changes reduce submission overhead and heap fragmentation; they do not guarantee a specific frame rate without PPSSPP/PSP testing.

## Controls

| PSP input | On foot | In vehicle |
|---|---|---|
| Analog stick | Move | Steer; up/down also throttle/brake |
| R1 | Fire while aiming | Accelerate |
| L1 | Aim | Brake; reverse after slowing down |
| Circle | Run | Handbrake / controlled slide |
| Square | Sprint | — |
| Cross | Jump | — |
| Triangle | Enter vehicle when nearby | Exit vehicle |
| D-pad left/right while aiming | Adjust aim direction | — |
| Start | Exit the game | Exit the game |

L1 and R1 change functions depending on whether the character is on foot or inside the vehicle.

## Build

The GitHub Actions workflow uses the **pspdev / PSPSDK toolchain**, along with Python, Pillow, and FFmpeg for asset conversion. It generates PSP-friendly C headers from the model assets and builds:

- `EBOOT.PBP` — the PSP Homebrew application.
- `GTA5PORT.elf` — the ELF executable.

The PBP is a homebrew application, **not a disc ISO**.

### Run with PPSSPP or on PSP

1. Download the `EBOOT.PBP` build artifact from the repository's successful GitHub Actions run.
2. Create the folder `PSP/GAME/GTAVPORT/` on the PSP memory stick or the storage used by PPSSPP.
3. Place `EBOOT.PBP` inside that folder.
4. Launch the application from the PSP or PPSSPP game list.

Actual performance and compatibility may differ between PPSSPP configurations and PSP hardware.

## Model attribution

The Trevor model metadata attributes the source to Guestfvx0008 (Sketchfab: Trevoncuz2.0), licensed under CC BY 4.0:

https://sketchfab.com/3d-models/trevor-gta-5-6ee8293840564af6980b955a740aec51

Please check the original source and license terms for each other asset before redistributing it.

## Final note

This repository is preserved as a learning and experimentation project. Its purpose is to document what was tested on a constrained PSP homebrew target, not to promise a full GTA V recreation or ongoing feature development.
