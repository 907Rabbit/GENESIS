# GENESIS CORE-005-Y Final Qualification Report - Mountain Stream Crossing (Site #25), Specimen #17 & Nearest Uncollected Specimen

## Summary Verdict
- **Canonical Protected Baselines**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance, CONTAMINATED)**: QUALIFICATION PASS - **197.6519 FPS** (median 4.8775 ms, p95 7.3743 ms, max 9.0014 ms; pre-run CPU avg 86.30%, max 88.09%, llama-server PID 19404 present, delta 117.500 s), **37/37 grayscale PASS**
- **D3D12 Packaged Qualification (Performance, QUIET)**: QUALIFICATION PASS - **234.7947 FPS** (median 4.0422 ms, p95 5.8909 ms, max 14.5582 ms; pre-run CPU avg 3.24%, max 8.48%, llama-server PID 19404 present and idle, delta 0.062 s), **37/37 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_Y (546.13 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: 68FB3BBF0BBBCEF6050A5E9CAC289ACD67BF02DB00FF968A3F0390533A66903A
- **Pre-change snapshot**: EVIDENCE\CORE005_Y\PRECHANGE\CORE005_Y_PRECHANGE.zip SHA-256 07AA8AF3A0339F99ED2604B551B4DB56EBEBF100B41DBDE687F92E6779C7B1FF

## New Features in CORE-005-Y
1. **Site #25 - MOUNTAIN STREAM CROSSING (+8000, -40000, Z = +3.0 m)**: southern rocky stream inspired by the mountain-stream reference in C:\Users\antho\Pictures. Stream bed, raised banks, stepped stones, a low crossing bridge, SURVEY LOG 25, and Specimen #17 STREAM STONE (1 kg). Qualification recorded sites 25/25 and collected Specimen #17.
2. **Nearest uncollected specimen on [B]**: the existing survey progress summary now names the nearest uncollected field specimen and its distance. No new key was added. At the stream, before pickup, qualification recorded "NEAREST UNCOLLECTED SPECIMEN: STREAM STONE  6 m". After pickup it recorded "NEAREST UNCOLLECTED SPECIMEN: RIFT CANYON STRATA  413 m".
3. **Binding audit**: mapped_actions=31 bound_actions=31 unbound=0 key_conflicts=0 progress_B=1. DefaultInput.ini was not changed.

## Host Note
The packaged measurement was quiet on the first sample: mean CPU 3.24%, max 8.48%, llama-server delta 0.062 s. It measured 234.7947 FPS, above the 65 FPS target. llama-server was left untouched.

No human playtest or DualShock 3 hardware check is claimed. RawInput remains enabled.
