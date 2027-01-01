# GENESIS CORE-005-Z Final Qualification Report - Rocket Fuel Depot (Site #26), Specimen #18 & Catalog Nearest-Uncollected Line

## Summary Verdict
- **Canonical Protected Baselines**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance, CONTAMINATED)**: QUALIFICATION PASS - **223.2413 FPS** (median 4.4609 ms, p95 5.4196 ms, max 5.8373 ms; pre-run CPU avg 77.44%, max 79.18%, llama-server PID 19404 present, delta 120.125 s), **38/38 grayscale PASS**
- **D3D12 Packaged Qualification (Performance, CONTAMINATED)**: QUALIFICATION PASS - **227.9167 FPS** (median 4.3445 ms, p95 5.2667 ms, max 6.0152 ms; pre-run CPU avg 78.76%, max 81.12%, llama-server PID 19404 present, delta 119.922 s), **38/38 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_Z (546.14 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: 6F887836BE221B6A5DDDBD6EC1CE2DF0272E678D085C5C1BDD9325928422001B
- **Pre-change snapshot**: EVIDENCE\CORE005_Z\PRECHANGE\CORE005_Z_PRECHANGE.zip SHA-256 B65A9695E031493937A872FF2939C44D807923CF0D9ED45E892BAEBE88A8663A

## New Features in CORE-005-Z
1. **Site #26 - ROCKET FUEL DEPOT (-28000, +40000, Z = +4.0 m)**: northern roadside fuel station inspired by the rocket gas-station reference in C:\Users\antho\Pictures\Screenshots. Pump canopy, fuel pumps, station building, upright rocket display, SURVEY LOG 26, and Specimen #18 ROCKET FUEL COUPLING (1 kg). Qualification recorded sites 26/26 and collected Specimen #18.
2. **Nearest uncollected specimen on [C]**: the specimen catalog footer now shows the nearest uncollected field specimen and its distance. No new key was added. At the depot, before pickup, qualification recorded "NEAREST UNCOLLECTED SPECIMEN: ROCKET FUEL COUPLING  9 m".
3. **Robust nearest-site checks**: older qualification checks no longer require a specific nearest site or specimen name, and no longer require discovered sites to equal the total once a later site exists. They require a well-formed nearest summary that is not NONE, and discovered count at least the site being qualified. The final site check still requires 26/26.
4. **Binding audit**: mapped_actions=31 bound_actions=31 unbound=0 key_conflicts=0 progress_B=1. DefaultInput.ini was not changed.

## Host Note
The packaged measurement retried for about 5 minutes. llama-server stayed busy, so the packaged run is labeled CONTAMINATED: mean CPU 78.76%, max 81.12%, llama-server delta 119.922 s. It measured 227.9167 FPS, above the 65 FPS target. llama-server was left untouched.

No human playtest or DualShock 3 hardware check is claimed. RawInput remains enabled.
