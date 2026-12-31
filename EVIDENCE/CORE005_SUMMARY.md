# GENESIS CORE-005 Cumulative Summary (Increments A through I)

## Overview
CORE-005 extends the frozen CORE-004-A authoritative inertia laboratory into a seamless, chunk-streamed, strictly achromatic graphite open world running on Unreal Engine 5.8 (Intel Iris Xe integrated graphics, 1280x720 D3D12).
- **Authoritative Physics Contract**: 100% preserved (fixed-point 1 kHz CORE simulation, sole lease, Chaos disabled on both Lab 01 and Field Pad 02 proxies, deterministic F5/F9 save/restore).
- **Protected Baseline Integrity**: **198/198 PASS (0 violations)** verified via canonical B3 mapping.
- **Grayscale Graphite Aesthetic**: **0 grayscale violations** across all 22 automated screenshots (both Performance and Quality graphics presets).

## Feature Progression (CORE-005-A through CORE-005-I)
- **CORE-005-A**: West vaulted lab portal, continuous deterministic procedural terrain, Monolith Array, Observation Ridge, Field Station 02, Horizon Spires, compass HUD.
- **CORE-005-B**: Dynamic 5x5 chunk streaming (bounded <=25 active chunks, >400 m west traversal to Far West Beacon), enterable Archive Vault, and outdoor authoritative physics test pad at Field Station 02.
- **CORE-005-C**: Deterministic per-chunk procedural graphite ruins/pylons (clean unload), Megastructure Catwalk, enterable octagonal Containment Rotunda 03 (5-ring core), and landmark survey tracker.
- **CORE-005-D**: 4 seamless deterministic graphite biomes (Graphite Basin, Fractured Badlands, Graphite Dunes, Rift Canyon), 94 m Rift Canyon Suspension Bridge & -13.5 m Canyon Floor Outpost with 3-flight switchback descent, 8-site Waypoint Compass (`T`/`Tab`), and strictly grayscale Atmosphere Presets (`V`: High Drafting, Low Raking Shadows, Deep Archive Mist).
- **CORE-005-E**: In-World Graphite Architectural Tactical Survey Map (`G`), Site #9 Badlands Observatory Spire (`+16.5 m`), and Elevated East Dune Causeway.
- **CORE-005-F**: Major performance pass — 388 static boxes batched into 6 `UHierarchicalInstancedStaticMeshComponent` (HISM) pools + 2 shared HISM prop batches, distant light/label & DF/Lumen culling, FXAA runtime tuning (**4.15x speedup: 25.95 -> 107.61 FPS packaged**).
- **CORE-005-G**: Site #10 North Polar Relay Tower (`+320 m N`, 48 m mast), 107 m Subterranean Archive Transit Conduit, and 10-site Survey Map with connected architectural transit route lines (**104.72 FPS packaged**).
- **CORE-005-H**: Graphics Quality Preset Toggle (`F2`: `PERFORMANCE` default ~116 FPS vs. `QUALITY` Lumen GI+VSM+TSR ~25.7 FPS), Surveyed-Site Fast Travel (`Enter`/`H`), Climbable Lab 01 Rooftop Stairs + Observation Deck (`+4.8 m`), and long-distance pathway guide pylons.
- **CORE-005-I**: 10 Discoverable Scientific Survey Terminals (`J` to read & archive, `LOGS X/10` HUD counter) and 48 strictly grayscale Ambient Drifting Graphite Dust Motes (single HISM draw call, **118.65 FPS packaged**).

## Controls Reference
| Key / Input | Action |
|---|---|
| `WASD` + Mouse / Left & Right Stick | First-person movement & camera look |
| `Left Shift` / `L1`, `Space` / `Cross` | Sprint, Jump |
| `Q`, `M`, `E` / `LMB`, `F` | Spawn sample, toggle 1/2 kg mass, view-trace select (Lab 01 & Field Pad 02), apply impulse |
| `P`, `N`, `R`, `Del` | Pause/resume sim, single 1 ms step, reset lab/player, remove body |
| `F5` / `F9` | Authoritative CORE world + scheduler binary save / restore |
| `T` / `Tab` | Cycle active navigation waypoint across all 10 sites |
| `G` | Toggle In-World Graphite Architectural Tactical Survey Map |
| `Enter` / `H` | Fast travel to active waypoint (once surveyed) |
| `J` | Read & archive nearest Scientific Survey Terminal log (`LOGS X/10`) |
| `V` | Cycle grayscale atmosphere (`HIGH DRAFTING`, `LOW RAKING SHADOWS`, `DEEP ARCHIVE MIST`) |
| `F2` | Toggle graphics preset (`PERFORMANCE` default ~118 FPS / `QUALITY` Lumen+VSM+TSR) |
| `Esc` | Pause menu & mouse sensitivity (`[` / `]`) |

## 10 Connected Survey Sites
1. **LAB 01** `(3.6 m, 0 m)` — Authoritative Inertia Laboratory + Rooftop Observatory (`+4.8 m`)
2. **MONOLITH ARRAY** `(-48 m, +12 m)` — Nine resonance pillars
3. **OBSERVATION RIDGE** `(-22 m, +78 m)` — `+10 m` geodetic vantage
4. **FIELD STATION 02** `(-36 m, -72 m)` — Outdoor authoritative physics test pad
5. **ARCHIVE VAULT** `(-22 m, +185 m)` — Enterable ribbed concrete specimen gallery
6. **CONTAINMENT ROTUNDA 03** `(-104 m, +12 m)` — Enterable octagonal 5-ring core via Megastructure Catwalk
7. **FAR WEST BEACON** `(-440 m, 0 m)` — Outer-expanse streaming verification spire
8. **RIFT CANYON OUTPOST** `(+130 m, 0 m)` — 94 m Suspension Bridge + `-13.5 m` Canyon Floor Outpost
9. **BADLANDS OBSERVATORY** `(-210 m, -110 m)` — `+16.5 m` Fractured Badlands mesa spire
10. **NORTH POLAR RELAY** `(-22 m, +320 m)` — 48 m mast connected via 107 m Subterranean Archive Transit Conduit

## Packaged D3D12 Performance History (Intel Iris Xe, 1280x720)
| Increment | Packaged D3D12 300-Frame Profile |
|---|---|
| `CORE005_A` | `Frame samples=300 mean_fps=28.3143 median_ms=35.2274 p95_ms=36.9054 max_ms=41.1694` |
| `CORE005_B` | `Frame samples=300 mean_fps=27.2339 median_ms=36.6132 p95_ms=38.4335 max_ms=42.8192` |
| `CORE005_C` | `Frame samples=300 mean_fps=27.2611 median_ms=36.5731 p95_ms=38.5144 max_ms=41.6624` |
| `CORE005_D` | `Frame samples=300 mean_fps=28.0134 median_ms=35.7293 p95_ms=36.9704 max_ms=52.6765` |
| `CORE005_E` | `Frame samples=300 mean_fps=25.9520 median_ms=38.5219 p95_ms=39.7611 max_ms=42.4374` |
| `CORE005_F` | `Frame samples=300 mean_fps=107.6082 median_ms=9.2368 p95_ms=10.3630 max_ms=16.9927` |
| `CORE005_G` | `Frame samples=300 mean_fps=104.7201 median_ms=10.1611 p95_ms=11.7229 max_ms=16.2823` |
| `CORE005_H` | `Frame samples=300 mean_fps=115.8118 median_ms=8.6774 p95_ms=9.9982 max_ms=10.9569` |
| `CORE005_I` | `Frame samples=300 mean_fps=118.6547 median_ms=8.4424 p95_ms=9.8734 max_ms=11.9944` |

## Playable Builds under `G:\GENESIS\PLAYABLE` (Total: 5.69 GiB across 10 builds)
| Build Folder | Size (MiB) | Inner Exe SHA-256 |
|---|---|---|
| `PLAYABLE\CORE004_A` | 545.94 | `FD0554D6C5D1A9DA343960E372CADC4EE6D69CDF1D6D9454B4E6CED578DB17FC` |
| `PLAYABLE\CORE005_A` | 545.96 | `609D4ADAD67504C0A966DE2D00A41FDA16C7B59034CBBCC5F24E91FB34DC2D7B` |
| `PLAYABLE\CORE005_B` | 545.98 | `F5F5A327C01CE828097898F502F33BF25F877A7B428D2771538CC0641FEF2D4E` |
| `PLAYABLE\CORE005_C` | 545.99 | `425397903F85551C2935F073957858C3D750542D55BA54FDE73CCAA7FE309471` |
| `PLAYABLE\CORE005_D` | 908.98 | `87EDFEB2D7EA472EF164D89A7B682650B6DD7856BDB04BF7958CBC8C36C6D55C` |
| `PLAYABLE\CORE005_E` | 546.01 | `60D992EE6270622E9674A76AFF2D14D9F9285506AED420B2C27F074A5E61708C` |
| `PLAYABLE\CORE005_F` | 546.01 | `67353AB83D064C9215FB30B65FC17B49302A033D99C505198539A7A513D486A9` |
| `PLAYABLE\CORE005_G` | 546.02 | `0EAC359DD2F603F9E3DB7DB320BBA9B4E6C1D8FB6C965B48F6A3D606664A63AD` |
| `PLAYABLE\CORE005_H` | 546.03 | `4225D19E4969B68A4F5B00F9C96E086229E2E32A010BA20A85D869FA1DFA2A11` |
| `PLAYABLE\CORE005_I` | 546.04 | `D1FC56C4B9A984845E13A9BC77F05BFC42C06C54FBF6C45DA5E9E6AF257D5370` |

*(Note: `CORE005_D` is 908.98 MiB because `-nodebuginfo` was omitted on D, archiving the 357.64 MiB `.pdb`; all subsequent builds use `-nodebuginfo` at ~546 MiB. All prior builds are preserved untouched.)*

## Recent GitHub Commits (`https://github.com/907Rabbit/GENESIS`, branch `main`)
- `343cc55 CORE-005-I: 10 discoverable scientific survey terminals [J] & 48 ambient drifting graphite dust motes (~115+ FPS)`
- `eee1898 CORE-005-H: Graphics preset toggle [F2] (Performance/Quality), surveyed-site Fast Travel [Enter/H], Lab 01 rooftop stairs & pathway pylons`
- `dd334a3 CORE-005-G: North Polar Relay Tower (Site #10, +320m N), 107m Subterranean Transit Conduit, 10-site Survey Map routes (~115+ FPS)`
- `8fd2116 CORE-005-F: HISM batching (388 boxes -> 6 draw calls), light/DF culling, FXAA render tuning (~100+ FPS), canonical 198/198 CSVs`
- `86b30fa CORE-005-E: In-world graphite tactical survey map [G], Badlands Observatory spire (Site #9), East Dune causeway`
- `e82d4d9 CORE-005-D: 4 graphite biomes, Rift Canyon bridge & floor outpost, 8-site waypoint compass, grayscale atmosphere presets`
- `2ec0fdf CORE-005-C: Containment Rotunda 03, Megastructure Catwalk, per-chunk procedural ruins, 7-site survey tracker, and qualification evidence`
- `92a254c CORE-005-B: Chunk-streamed terrain (>400 m), Enterable Archive Vault, Outdoor Field Pad 02, and qualification evidence`
- `7ccd71c CORE-005-A: Connected Graphite Open World, procedural terrain, landmarks, and qualification evidence`
- `6dc511a CORE-004-A: First playable laboratory closure, source, and qualification evidence`
- `7f83642 Initial commit`

## Known Limitations & Pending Human Verification
- **Interactive Human Playtest**: Launch `G:\GENESIS\PLAYABLE\CORE005_I\Launch GENESIS.cmd` to walk all 10 sites, test both `PERFORMANCE` and `QUALITY` (`F2`), and verify feel on keyboard/mouse.
- **Physical Sony DualShock 3 (`USB\VID_054C&PID_0268`)**: Mappings are implemented and preserved from CORE-004-A, awaiting physical controller plug-in confirmation.
- **Audio**: Qualification runs `-NoSound`; no external audio assets are bundled yet.
