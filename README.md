# GTA V-Inspired PSP Driving Prototype

> **Project status: Experimental prototype — development has ended.**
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
- Impact-based landing recovery that absorbs some momentum on hard landings and drives a stronger procedural crouch/flinch pose.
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
- Meshes are grouped into batches to reduce draw calls.
- Vehicle wheel detail and the vehicle itself use basic distance-based visibility checks.

These are prototype implementations. They are not intended to match the quality, accuracy, or complexity of the corresponding GTA V systems.

## Vehicle model size and PSP limitations

The Albany source model contains **97,690 triangles** before conversion. The build applies a dedicated wheel-only budget while preserving the body mesh detail:

| Part | Source triangles | Built triangles |
|---|---:|---:|
| Vehicle body | 14,654 | 14,654 |
| Four wheel groups combined | 83,036 | **At most 10,000** |
| **Total vehicle** | **97,690** | **At most 24,654** |

The 10,000-triangle limit applies to all four animated wheel groups together, not to each wheel individually. The converter distributes the budget across wheel material batches and keeps all four wheel pivots separate for steering, spin, and suspension. This reduces wheel geometry by at least 87% while retaining the original vehicle body geometry. Distance checks still cull wheel detail at longer ranges; they are not a complete Level of Detail system or a guarantee of a stable frame rate.

Other generated model budgets:

| Model | Triangle count |
|---|---:|
| Trevor | Up to 5,000 |
| AK-47 | 600 |

The PSP has strict limits in processing power, memory bandwidth, and graphics throughput. Performance can vary significantly between real PSP hardware and PPSSPP, and also depends on the device and emulator settings. No fixed FPS target is promised.

## Known limitations

The following are outside the scope of this experiment:

- No GTA V source code, proprietary engine, or original gameplay systems are included.
- No GTA V Euphoria physics, full vehicle simulation, soft-body deformation, or production ragdoll system.
- No open-world Los Santos map, traffic system, missions, story, or pedestrian/NPC population.
- No complete combat, police, wanted-level, or multiplayer systems.
- No advanced vehicle damage, tyre deformation, or realistic drivetrain simulation. Character falls remain procedural rather than a full skeletal rigid-body ragdoll.
- No guarantee of full speed or feature parity with GTA V.

The vehicle handling, suspension, collision, and character animation are custom simplified approximations written for this prototype. They should not be described as the actual GTA V physics or animation systems.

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
