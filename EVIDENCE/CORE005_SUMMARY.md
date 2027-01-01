# GENESIS CORE-005 Cumulative Summary Report (Increments A through Z)

- **Classification**: **CORE005_OPEN_WORLD_PASS_BOUNDED**
- **Closure baseline**: CORE-005-Z, commit 4525b90. Z was the final content increment; this closeout adds no game content.
- **Testing**: This bounded pass rests on automated qualification. **No human playtest has happened. No DualShock 3 hardware check has happened.**

## Overview
GENESIS CORE-005 expands the qualified CORE-004-A first-person graphite laboratory (Lab 01) into a continuous, chunk-streamed, strictly achromatic grayscale open world built on Unreal Engine 5.8 (GenesisBenchmark) while preserving **198/198 protected CORE/R8/scheduler/Graphite baseline files** with **0 violations** across every increment.

- **Latest Qualified Build**: G:\GENESIS\PLAYABLE\CORE005_Z (546.14 MiB, -nodebuginfo)
- **Latest Executable SHA-256**: 6F887836BE221B6A5DDDBD6EC1CE2DF0272E678D085C5C1BDD9325928422001B
- **Total Untouched G:\GENESIS\PLAYABLE Footprint** (CORE004_A + CORE005_A-Z): **15.29 GiB** (all prior builds untouched; includes the superseded CORE005_S_obstructed_view package)
- **Protected Source Baselines**: **198/198 PASS** (0 violations) via canonical PROTECTED_SOURCE_COMPARISON.csv
- **Grayscale Purity**: **100% PASS** (0 non-grayscale pixels; 38/38 D3D12 screenshots in Editor & Packaged CORE-005-Z)

## World Sites (26 Connected Landmarks)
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
15. **VAULTED DRAFTING GALLERY** (+16500, +15500, Z=+12.0 m): Seven-bay ribbed brutalist drafting hall with a 34 m suspended catwalk and Specimen #07 (1 kg).
16. **CANTILEVER ARCHIVE CITADEL** (+22000, -19500, Z=+26.0 m): Twin archive towers joined by a 36 m sky-catwalk, with Specimen #08 (2 kg).
17. **MONOLITH PENDULUM ROTUNDA** (-26000, -22000, Z=+18.0 m): Octagonal metrology pavilion with a 14 m suspended calibration pendulum and Specimen #09 (1 kg).
18. **SUBTERRANEAN CATWALK CONCOURSE** (+19500, +25500, Z=-6.0 m): Sunken concourse with twin parallel elevated steel catwalks, overhead acoustic ribs, and Specimen #10 (2 kg).
19. **GANTRY DRYDOCK SLIP** (+33000, +9000, Z=+3.0 m): East shipyard drydock with a stepped hull cradle, angled hull ribs, twin lattice gantry towers, an overhead crane beam, and Specimen #11 DRYDOCK KEEL BLOCK (2 kg).
20. **GRAPHITE GEARWORKS HALL** (-36000, +21000, Z=+8.0 m): Northwest machine hall with a large drive gear, a meshing pinion, pipe runs, and Specimen #12 GEARWORKS PINION (1 kg).
21. **VAULTED ARCHIVE READING ROOM** (+8000, +36000, Z=+5.0 m): North reading room with arched ribs, tall archive stacks, reading tables, and Specimen #13 READING ROOM FOLIO (1 kg).
22. **ANNULAR CONTROL GALLERY** (+42000, -22000, Z=+4.0 m): Southeast circular control room with a ring of operator consoles, an upper gallery, a suspended central core, and Specimen #14 CONTROL GALLERY CORE SAMPLE (1 kg).
23. **TERRACED SPECIMEN LABORATORY** (-46000, -14000, Z=+6.0 m): Southwest laboratory with a central stair, side work benches, bookshelf stacks, and Specimen #15 LABORATORY SAMPLE SLIDE (1 kg).
24. **COLLAPSED STACK ALLEY** (+46000, +24000, Z=+2.0 m): Northeast ruined street with stacked broken floors, fallen slabs, and Specimen #16 COLLAPSED STACK FRAGMENT (1 kg).
25. **MOUNTAIN STREAM CROSSING** (+8000, -40000, Z=+3.0 m): Southern rocky stream with stepped stones, raised banks, a low crossing bridge, and Specimen #17 STREAM STONE (1 kg).
26. **ROCKET FUEL DEPOT** (-28000, +40000, Z=+4.0 m): Northern roadside fuel station with a pump canopy, station building, upright rocket display, and Specimen #18 ROCKET FUEL COUPLING (1 kg).

## Controls Reference (In-Game [F1])
- **Move / Look**: WASD + Mouse (or Sony DualShock 3 Left/Right Stick via RawInput)
- **Authoritative CORE Physics**: [1] Spawn/Remove | [2] Mass 1/2 kg | [3] Impulse | [4] Authoritative Save/Restore | [Space] Play/Pause | [P] Step Tick | [N] Single-step (kept on N) | [R] Reset
- **Open-World Navigation**: [T]/[Tab] Cycle Waypoint | [U] Next Undiscovered Site | [G] In-World Tactical Survey Map | [Enter]/[H] Fast Travel to Surveyed Site
- **Field Research & Specimens**: [J] Read Survey Terminal Lore (26 logs) | [K] Collect Field Specimen / Load Carried Specimen onto Authoritative CORE Rail at Lab 01 or Field Pad 02 | [C] Specimen Catalog Overlay (18 specimens, collected & CORE-measured status, nearest uncollected specimen) | [B] Survey Progress summary (sites and specimens, nearest unsurveyed site and nearest uncollected specimen)
- **Visuals, Save & Help**: [V] Grayscale Atmosphere Preset | [L] Visual-only grayscale sun cycle (moved from [N] in CORE-005-S) | [F2] Graphics Preset (Performance default / Quality Lumen+VSM+TSR) | [F6]/[F7] Lightweight Exploration Save/Load (separate from authoritative CORE save/restore; persists transform, discovered sites, logs, and specimens) | [F1] Controls Help | [Esc] Pause Menu

## Increment History, FPS & Build Inventory (A-Z)
| Increment | Key Additions | Packaged FPS (Perf) | Build Path | Executable SHA-256 (prefix) |
|---|---|---:|---|---|
| **CORE-005-A** | West portal, streamed procedural terrain, Monoliths, Ridge | ~27.2 FPS (pre-HISM) | CORE005_A | not recorded |
| **CORE-005-B** | Archive Vault, Field Pad 02 outdoor authoritative physics, 440 m streaming | ~27.4 FPS | CORE005_B | not recorded |
| **CORE-005-C** | Procedural ruins/pylons, Containment Rotunda 03 | ~27.8 FPS | CORE005_C | not recorded |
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
| **CORE-005-O** | Vaulted Drafting Gallery (Site #15), Specimen #07, visual-only grayscale sun cycle [N] | **65.80 FPS** (quiet w/ llama-server; 69.50 Editor) | CORE005_O (546.07 MiB) | 5FE7A6A94B4E4127... |
| **CORE-005-P** | Cantilever Archive Citadel (Site #16), Specimen #08, live compass bearing & dZ strip | **63.55 FPS** (quiet w/ llama-server; 71.53 Editor) | CORE005_P (546.08 MiB) | 3DFE5D9903FBAD97... |
| **CORE-005-Q** | Monolith Pendulum Rotunda (Site #17), Specimen #09, live altimeter, cull/LOD headroom pass | **208.81 FPS** post-reboot (quiet, llama-server resident idle); morning attempts 60.92 / 61.82 w/ llama-server | CORE005_Q (546.08 MiB) | F40E6E8935BC207D... |
| **CORE-005-R** | Subterranean Catwalk Concourse (Site #18), Specimen #10, [U] next undiscovered waypoint, exploration input binding fix | **251.15 FPS** (quiet, llama-server resident idle; 237.09 Editor) | CORE005_R (546.09 MiB) | 64644F3316BA8C44... |
| **CORE-005-S** | Gantry Drydock Slip (Site #19), Specimen #11, sun cycle moved from [N] to [L], runtime input binding audit | **242.58 FPS** (quiet, llama-server resident idle; Editor 212.32 CONTAMINATED) | CORE005_S (546.10 MiB) | 59CBF7507757841C... |
| **CORE-005-T** | Graphite Gearworks Hall (Site #20), Specimen #12, [B] survey progress summary | **199.71 FPS** (quiet by mean CPU 29.56%; llama-server delta 34.141 s; Editor 211.59 quiet) | CORE005_T (546.11 MiB) | D0CC51A9EE017F44... |
| **CORE-005-U** | Vaulted Archive Reading Room (Site #21), Specimen #13, discovery toast on first site entry | **260.46 FPS** (quiet, llama-server resident idle; Editor 224.71 CONTAMINATED) | CORE005_U (546.11 MiB) | 49C6916B70AA6227... |
| **CORE-005-V** | Annular Control Gallery (Site #22), Specimen #14, route breadcrumb to the active waypoint | **225.61 FPS** (CONTAMINATED, llama-server busy; mean CPU 83.63%, max 85.43%, llama delta 127.875 s; Editor 217.67 CONTAMINATED) | CORE005_V (546.12 MiB) | 131D2F834F5F11F9... |
| **CORE-005-W** | Terraced Specimen Laboratory (Site #23), Specimen #15, nearest unsurveyed site on the [B] survey progress summary | **186.24 FPS** (CONTAMINATED, llama-server busy; mean CPU 80.24%, max 88.12%, llama delta 118.625 s; Editor 170.24 quiet) | CORE005_W (546.12 MiB) | AB0A88E9BFB0708A... |
| **CORE-005-X** | Collapsed Stack Alley (Site #24), Specimen #16, nearest unsurveyed site on the compass strip | **231.26 FPS** (CONTAMINATED, llama-server busy; mean CPU 77.87%, max 79.70%, llama delta 118.906 s; Editor 186.34 CONTAMINATED) | CORE005_X (546.13 MiB) | 24C7B2FB4D2D2898... |
| **CORE-005-Y** | Mountain Stream Crossing (Site #25), Specimen #17, nearest uncollected specimen on the [B] survey progress summary | **234.79 FPS** (quiet, llama-server resident idle; mean CPU 3.24%, max 8.48%, llama delta 0.062 s; Editor 197.65 CONTAMINATED) | CORE005_Y (546.13 MiB) | 68FB3BBF0BBBCEF6... |
| **CORE-005-Z** | Rocket Fuel Depot (Site #26), Specimen #18, nearest uncollected specimen on the [C] catalog, robust nearest-site qualification checks | **227.92 FPS** (CONTAMINATED, llama-server busy; mean CPU 78.76%, max 81.12%, llama delta 119.922 s; Editor 223.24 CONTAMINATED) | CORE005_Z (546.14 MiB) | 6F887836BE221B6A... |

*Note on M/N FPS & Resident llama-server*: Starting at 10:41 PM (between CORE-005-L and CORE-005-M), Travis's llama-server process (PID 9432, Qwen4-35B-A3B-Uncensored-Q6_K.gguf --ctx-size 1048576) became resident on DESKTOP-9BGF97S. Even when CPU-idle (~10-16% total CPU, <0.2 s llama-server delta over 10 s), its unified RAM/iGPU footprint reduced untouched CORE-005-L from 102.23 FPS to 57.92 FPS. CORE-005-M matched untouched L (57.58 FPS, zero code regression), and CORE-005-N raised performance back above 60 FPS (62.0347 FPS packaged, 69.6508 FPS editor) under that same resident host state.

*Note on Q/R FPS & reboot*: The PC went offline around 06:38 AKST on Dec 31 and rebooted. Afterwards llama-server was restarted as PID 19404. The unchanged CORE-005-Q attempt 1 and attempt 2 executables, which measured 60.92 and 61.82 FPS packaged in the morning, measured 145.38 (llama busy) and 160.65 (quiet) FPS in the afternoon. The final Q build measured 208.81 FPS and R measured 251.15 FPS packaged. Most of the jump above the morning ~60 FPS level is host state, not code.

## Known Limitations & Pending Human Actions
1. **Deprecated RawInput Plugin Retained Intentionally**: UE 5.8 logs a deprecation notice for RawInput. It was intentionally kept because Sony DualShock 3 (USB\VID_054C&PID_0268) mappings depend on it and physical DS3 hardware confirmation is still pending.
2. **CORE-005-D Package Size**: PLAYABLE\CORE005_D (908.98 MiB) includes GenesisBenchmark.pdb; all subsequent builds (E-Z) use -nodebuginfo (~546 MiB).
3. **Human Playtest Pending (NOT claimed done)**: Launch G:\GENESIS\PLAYABLE\CORE005_Z\Launch GENESIS.cmd to playtest all 26 sites, [K] specimen collection & CORE rail loading, [C] Specimen Catalog, [F1] Controls Help, [G] Survey Map, [F2] Perf/Quality, and [F6]/[F7] exploration save/load.
4. **Physical DualShock 3 Hardware Check Pending (NOT claimed done)**: Connect Sony DualShock 3 (USB\VID_054C&PID_0268) to confirm native hardware input.
5. **PLAYABLE\CORE005_S_obstructed_view is a discarded 546 MB package from the first CORE-005-S camera. It is left on disk and is not a shipped build.**

## Final Closure

- **CORE-005 is closed at Z.** The completed world contains 26 sites, 26 survey logs and 18 specimens. No rebuild was needed for this documentation closeout; the final build remains G:\GENESIS\PLAYABLE\CORE005_Z.
- **Final qualification**: CORE-005-Z NullRHI, D3D12 editor and packaged runs passed. The packaged build measured 227.9167 FPS (CONTAMINATED), above the 65 FPS target. The final binding audit reported 31 mapped actions, 31 bound actions, 0 unbound actions and 0 key conflicts.
- **Controls history**: Before CORE-005-R, several exploration actions were mapped in DefaultInput.ini but were not bound in character code. They worked only through automated qualification. CORE-005-R bound them, and CORE-005-S added the runtime binding audit.
- **Performance bounds**: Earlier increments A through E were about 27–28 FPS. M (57.58 FPS), N (62.03 FPS) and P (63.55 FPS) were also below 65 FPS. The final Z result is labeled CONTAMINATED; the preceding Y increment measured 234.79 FPS under QUIET conditions. These results do not establish performance on other hardware.
- **Portable export**: G:\GENESIS\EXPORTS\GENESIS_CORE005_PORTABLE.zip covers A through Z (source, configs, scripts and evidence; no PLAYABLE builds). Its size, file count and SHA-256 are recorded separately in G:\GENESIS\EXPORTS\GENESIS_CORE005_EXPORT_VERIFICATION.json. The previous A–U export is retained as G:\GENESIS\EXPORTS\GENESIS_CORE005_PORTABLE_AU.zip, and the earlier A–I export as G:\GENESIS\EXPORTS\GENESIS_CORE005_PORTABLE_AI.zip. Exports are local and are not committed to git.
- **Human testing**: No human playtest has happened. No DualShock 3 hardware check has happened.
- **Next phase**: EVIDENCE\CORE006_PLAN.md proposes the survival and resources phase. It is planning only.

**Final classification**: **CORE005_OPEN_WORLD_PASS_BOUNDED**
