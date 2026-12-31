# GENESIS CORE-005-M Final Qualification Report — Apex Panorama Overlook, Specimen Catalog & Controls Reference

## Summary Verdict
- **Protected Baselines (Canonical 198/198)**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance)**: QUALIFICATION PASS — **49.2220 FPS** (median 19.3349 ms, p95 24.0275 ms, max 153.6039 ms), **26/26 grayscale PASS** (0 violations)
- **D3D12 Packaged Qualification (Performance)**: QUALIFICATION PASS — **52.4108 FPS** (median 18.4016 ms, p95 26.0077 ms, max 36.7960 ms), **26/26 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_M (546.07 MiB, -nodebuginfo)
- **Executable SHA-256**: AC1392793860EEC390E7F0B59D46A3FDB5F21753F483D4B72A4B17B87187B1A4

## New Features in CORE-005-M
1. **Site #14 — APEX PANORAMA OVERLOOK (-8000, -24500, Z = +42.0 m)**:
   - High-altitude brutalist vista terrace overlooking the entire GENESIS open world with a cantilevered north observation balcony, monumental sightline frame, survey rangefinder plinths, SURVEY LOG 14, and HISM batching (static_batches=6, prop_batches=2).
2. **Specimen Catalog Overlay ([C] — LabSpecimenCatalog)**:
   - Graphite modal card listing all 6 field specimens, nominal mass (1 kg / 2 kg), collection status, and authoritative CORE rail measurement status (MEASURED ON CORE RAIL) updated automatically when a specimen is loaded at Lab 01 or Field Pad 02.
3. **Controls Reference Overlay ([F1] — LabHelp)**:
   - Clean graphite keybinding card grouping movement, authoritative CORE lab controls, sim time controls, open-world navigation, field research, visuals, and save/load.
4. **RawInput / DualShock 3 Note**:
   - Kept RawInput enabled because DualShock 3 (USB\VID_054C&PID_0268) hardware bindings rely on it and physical DS3 hardware confirmation is still pending.

## Post-Review FPS Verification & Contention Finding
- **Original Overlapped Measurements (CONTAMINATED)**: Editor 49.22 FPS (max 153.60 ms) / Packaged 52.41 FPS (overlapped with UAT packaging and Python grayscale audit).
- **Contended Isolated Re-Run (d3d12-package-isolated, 11:25 PM)**: QUALIFICATION PASS — **55.4049 FPS** (median 17.7758 ms, p95 22.3968 ms; llama-server actively pinning host CPU).
- **Quiet-Machine Re-Run (d3d12-package-quiet, 3:10 AM)**: QUALIFICATION PASS — **57.5778 FPS** (median 17.2988 ms, p95 21.6897 ms, max 24.9852 ms; pre-run CPU avg 16.12%, llama-server delta 0.172 s), **26/26 grayscale PASS** (0 violations).
- **Controlled A/B Proof (No Code Regression)**: Re-benchmarking the untouched CORE005_L binary (AFED6289...DEF0, previously 102.23 FPS at 10:15 PM before llama-server started at 10:41 PM) on the same quiet machine (CPU avg 10.61%, llama-server delta 0.094 s) measured **57.92 FPS** (median 16.90 ms) — within 0.34 FPS (0.6%) of CORE-005-M. The drop from ~102 FPS to ~58 FPS is caused by resident llama-server (PID 9432, Qwen4-35B-A3B-Uncensored-Q6_K.gguf --ctx-size 1048576) holding unified RAM/iGPU memory bandwidth on DESKTOP-9BGF97S.
- **Superseded by CORE-005-N**: Because CORE-005-M measured below the 60 FPS floor (57.58 FPS packaged) under resident llama-server state, it is superseded by **CORE-005-N** (62.0347 FPS packaged / 69.6508 FPS editor under the same quiet-machine state).
