# GENESIS CORE-005-Q Final Qualification Report - Monolith Pendulum Rotunda (Site #17) & Live Altimeter

## Summary Verdict
- **Canonical Protected Baselines (from GENESIS_CORE003E_2_B3_PORTABLE.zip, candidate_path/baseline_sha256 mapping)**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (final source)**: QUALIFICATION PASS - **193.3631 FPS** (median 5.1941 ms, p95 6.4019 ms, max 10.2725 ms). Pre-run host CPU was **CONTAMINATED** (82.16% mean; llama-server PID 19404 actively busy, delta 117.9 s over 10 s). 29/29 grayscale PASS (0 violations).
- **D3D12 Packaged Qualification (final source, QUIET)**: QUALIFICATION PASS - **208.8064 FPS** (median 4.7737 ms, p95 5.5563 ms, max 6.7711 ms; pre-run CPU avg 5.19%, llama-server present but idle, delta 0.047 s). 29/29 grayscale PASS (0 violations).
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_Q (546.08 MiB, -nodebuginfo)
- **Executable SHA-256**: F40E6E8935BC207DFEB98B929909E7C4C79327165D2516397A9AE9B46F271DD6

## New Features in CORE-005-Q
1. **Site #17 - MONOLITH PENDULUM ROTUNDA (-26000, -22000, Z = +18.0 m)**: octagonal brutalist metrology pavilion with eight perimeter columns, a coffered oculus, a 14 m suspended steel calibration pendulum, SURVEY LOG 17, and Specimen #09 (Pendulum Calibration Mass, 1 kg). All HISM-batched (static_batches=6, static_instances=714, prop_batches=2).
2. **Live Altimeter**: the top-center compass strip now shows absolute player altitude, e.g. "HDG 000 (E) | ALT +16.9m | WP 17/17 ... | dZ ...".

## FPS Headroom History
| Attempt | Source state | Host | Packaged FPS | Editor FPS |
|---|---|---|---|---|
| 1 (morning) | initial Q cull pass (static 26000, props 14000, labels 5500, lights 7000) | llama-server PID 9432 resident, idle | **60.92** (QUIET) | 67.11 (QUIET) |
| 2 (morning) | tighter cull (static/terrain 22000, props 12000, labels 4500, lights 5500), Performance screen 90%, shadow/tonemapper/translucency trims | llama-server PID 9432 resident, idle | **61.82** (QUIET) | 66.23 (QUIET) |
| PC offline ~06:38 AKST; reboot before 15:13 AKST | | | | |
| 1 re-measured (afternoon) | same exe as attempt 1 (AAFD6997...DA3B) | llama-server PID 19404 resident, busy | 145.38 (CONTAMINATED) | - |
| 2 re-measured (afternoon) | same exe as attempt 2 (6ECF0252...A6E6) | llama-server PID 19404 resident, idle | **160.65** (QUIET) | - |
| 3 (final) | cull static/terrain 18000, props 10000, labels 3800, lights 4500, dust 4500; Performance screen 75%; deprecated r.TranslucencyLightingVolumeDim renamed to r.TranslucencyLightingVolume.Dim | llama-server PID 19404 resident, idle | **208.81** (QUIET) | 193.36 (CONTAMINATED) |

Honest note: after the reboot the same attempt 1 and attempt 2 executables run about 2.4-2.6x faster than in the morning, with llama-server still resident. The host state changed across the reboot, so the jump from ~61 to 208 FPS is mostly host-side, not code. On the same afternoon host state, attempt 3 (208.81) is about 30% faster than attempt 2 (160.65), so the final headroom pass did add real margin. The >= 65 FPS packaged target is met on the current host state. No human playtest or DualShock 3 hardware check is claimed.

## Known Limitations
- RawInput plugin retained (DS3 dependency); human playtest and physical DS3 check remain pending.
