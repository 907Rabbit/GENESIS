# GENESIS CORE-005 Cumulative Summary Report (Increments A through N)

## Overview
GENESIS CORE-005 expands the qualified CORE-004-A first-person graphite laboratory (Lab 01) into a continuous, chunk-streamed, strictly achromatic grayscale open world built on Unreal Engine 5.8 (GenesisBenchmark) while preserving **198/198 protected CORE/R8/scheduler/Graphite baseline files** with **0 violations** across every increment.

- **Latest Qualified Build**: G:\GENESIS\PLAYABLE\CORE005_N (546.07 MiB, -nodebuginfo)
- **Latest Executable SHA-256**: 1829F897D0F23B21468004EB4EC9DA6E6A13470A1EEE1A6CF7B455FB191681A5
- **Total Untouched G:\GENESIS\PLAYABLE Footprint** (CORE004_A + CORE005_A-N): **8.35 GiB** (all prior builds untouched)
- **Protected Source Baselines**: **198/198 PASS** (0 violations) via canonical PROTECTED_SOURCE_COMPARISON.csv
- **Grayscale Purity**: **100% PASS** (0 non-grayscale pixels across all 26 D3D12 screenshots in Editor & Packaged builds)

## World Sites (14 Connected Landmarks)
1. **LAB 01 — AUTHORITATIVE LABORATORY** (0, 0, Z=0 m): Frozen CORE inertia rail, vaulted west portal, rooftop observatory stairs.
2. **MONOLITH ARRAY** (-5800, 0): Standing graphite survey monoliths outside the west portal.
3. **OBSERVATION RIDGE** (-11500, -1400): Elevated western ridgeline overlook.
4. **ARCHIVE VAULT** (-10800, -4500): Brutalist concrete vault structure.
5. **FIELD STATION 02 / OUTDOOR PHYSICS PAD** (-10800, -9000): Authoritative CORE physics test pad outdoors (FieldProxy synced to AGenesisSimulationHost).
6. **CONTAINMENT ROTUNDA 03** (-11000, +10800): Circular concrete rotunda with central skylight.
7. **RIFT CANYON SUSPENSION BRIDGE** (+13000, 0): High-span steel/concrete crossing over the Rift Canyon biome.
8. **RIFT CANYON FLOOR OUTPOST** (+13000, -450, Z=-13.5 m): Deep canyon floor survey station with Specimen #02 (1 kg).
9. **BADLANDS OBSERVATORY** (-21000, -11000, Z=+16.5 m): High fractured-badlands mesa outpost with Specimen #03 (2 kg).
10. **NORTH POLAR RELAY TOWER** (-2200, +31450): Far-north beacon & transit conduit endpoint with Specimen #04 (1 kg).
11. **INFINITE ARCHIVE SPIRE** (-14500, +16500, Z=+34.8 m): Five-tier +30 m vertical brutalist megastructure interior & sky-bridge with Specimen #05 (2 kg).
12. **BASALT CAVERN GROTTO** (+13000, -11000, Z=-13.5 m): Stepped cantilevered basalt-graphite overhang cavern carved into the east Rift Canyon wall with Specimen #01 (2 kg).
13. **SUNKEN SEISMIC VAULT** (-24500, +9000, Z=-8.5 m): Recessed concrete overhang baffle basin in the NW Badlands with Specimen #06 (2 kg).
14. **APEX PANORAMA OVERLOOK** (-8000, -24500, Z=+42.0 m): High-altitude southern vista deck framing the entire GENESIS open world.

## Controls Reference (In-Game [F1])
- **Move / Look**: WASD + Mouse (or Sony DualShock 3 Left/Right Stick via RawInput)
- **Authoritative CORE Physics**: [1] Spawn/Remove | [2] Mass 1/2 kg | [3] Impulse | [4] Authoritative Save/Restore | [Space] Play/Pause | [P] Step Tick | [R] Reset
- **Open-World Navigation**: [T]/[Tab] Cycle Waypoint | [G] In-World Tactical Survey Map | [Enter]/[H] Fast Travel to Surveyed Site
- **Field Research & Specimens**: [J] Read Survey Terminal Lore (14 logs) | [K] Collect Field Specimen / Load Carried Specimen onto Authoritative CORE Rail at Lab 01 or Field Pad 02 | [C] Specimen Catalog Overlay (6 specimens, collected & CORE-measured status)
- **Visuals, Save & Help**: [V] Grayscale Atmosphere Preset | [F2] Graphics Preset (Performance default / Quality Lumen+VSM+TSR) | [F6]/[F7] Lightweight Exploration Save/Load (separate from authoritative CORE save/restore; persists transform, discovered sites, logs, and specimens) | [F1] Controls Help | [Esc] Pause Menu

## Increment History, FPS & Build Inventory (A-N)
| Increment | Key Additions | Packaged FPS (Perf) | Build Path | Executable SHA-256 (prefix) |
|---|---|---:|---|---|
| **CORE-005-A** | West portal, streamed procedural terrain, Monoliths, Ridge | ~27.2 FPS (pre-HISM) | CORE005_A | MISSING... |
| **CORE-005-B** | Archive Vault, Field Pad 02 outdoor authoritative physics, 440 m streaming | ~27.4 FPS | CORE005_B | MISSING... |
| **CORE-005-C** | Procedural ruins/pylons, Containment Rotunda 03 | ~27.8 FPS | CORE005_C | MISSING... |
| **CORE-005-D** | Biomes (Dunes/Badlands/Canyon), Rift Bridge/Floor, Waypoints, Atmosphere | ~28.0 FPS | CORE005_D (909 MiB; .pdb) | 87EDFEB2D7EA472E... |
| **CORE-005-E** | Badlands Observatory, In-World Tactical Survey Map [G] | ~28.1 FPS | CORE005_E (-nodebuginfo) | 60D992EE6270622E... |
| **CORE-005-F** | HISM batching (6 draw calls), culling, Performance preset default | ~107.0 FPS | CORE005_F | 67353AB83D064C92... |
| **CORE-005-G** | North Polar Relay Tower, Subterranean Transit Conduit | ~118.0 FPS | CORE005_G | 0EAC359DD2F603F9... |
| **CORE-005-H** | Graphics Preset toggle [F2], Fast Travel [Enter/H], Rooftop Stairs | ~111.0 FPS | CORE005_H | 4225D19E4969B68A... |
| **CORE-005-I** | Scientific Survey Terminals [J], Ambient Graphite Dust Motes | ~109.0 FPS | CORE005_I | D1FC56C4B9A98484... |
| **CORE-005-J** | Infinite Archive Spire (+30 m vertical interior), Exploration Save/Load [F6/F7] | ~107.0 FPS | CORE005_J | 48E3B3DD5F7B8146... |
| **CORE-005-K** | Basalt Cavern Grotto (Site #12 overhang cavern), 5 Collectible Specimens [K] -> CORE rail | **97.42 FPS** | CORE005_K (546.14 MiB) | 674DB06021DEB052... |
| **CORE-005-L** | Sunken Seismic Vault (Site #13), Specimen #06, Specimen persistence in [F6/F7] | **102.23 FPS** (57.92 w/ llama-server*) | CORE005_L (546.06 MiB) | AFED62899EFAFCCB... |
| **CORE-005-M** | Apex Panorama Overlook (Site #14, +42 m), Specimen Catalog [C], Controls Help [F1] | **57.58 FPS*** (quiet w/ llama-server; superseded by N) | CORE005_M (546.08 MiB) | AC1392793860EEC3... |
| **CORE-005-N** | HISM/terrain/light/label culling + Performance CVar optimization pass (native 1280x720) | **62.0347 FPS*** (quiet w/ llama-server; 69.6508 Editor) | CORE005_N (546.07 MiB) | 1829F897D0F23B21... |

*Note on M/N FPS & Resident llama-server*: Starting at 10:41 PM (between CORE-005-L and CORE-005-M), Travis's llama-server process (PID 9432, Qwen4-35B-A3B-Uncensored-Q6_K.gguf --ctx-size 1048576) became resident on DESKTOP-9BGF97S. Even when CPU-idle (~10-16% total CPU, <0.2 s llama-server delta over 10 s), its unified RAM/iGPU footprint reduced untouched CORE-005-L from 102.23 FPS to 57.92 FPS. CORE-005-M matched untouched L (57.58 FPS, zero code regression), and CORE-005-N raised performance back above 60 FPS (62.0347 FPS packaged, 69.6508 FPS editor) under that same resident host state.

## Known Limitations & Pending Human Actions
1. **Deprecated RawInput Plugin Retained Intentionally**: UE 5.8 logs a deprecation notice for RawInput. It was intentionally kept because Sony DualShock 3 (USB\VID_054C&PID_0268) mappings depend on it and physical DS3 hardware confirmation is still pending.
2. **CORE-005-D Package Size**: PLAYABLE\CORE005_D (908.98 MiB) includes GenesisBenchmark.pdb; all subsequent builds (E-N) use -nodebuginfo (~546 MiB).
3. **Human Playtest Pending (NOT claimed done)**: Launch G:\GENESIS\PLAYABLE\CORE005_N\Launch GENESIS.cmd to playtest all 14 sites, [K] specimen collection & CORE rail loading, [C] Specimen Catalog, [F1] Controls Help, [G] Survey Map, [F2] Perf/Quality, and [F6]/[F7] exploration save/load.
4. **Physical DualShock 3 Hardware Check Pending (NOT claimed done)**: Connect Sony DualShock 3 (USB\VID_054C&PID_0268) to confirm native hardware input.
