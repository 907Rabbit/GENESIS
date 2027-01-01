# GENESIS CORE-005-X Final Qualification Report - Collapsed Stack Alley (Site #24), Specimen #16 & Compass Nearest-Unsurveyed Line

## Summary Verdict
- **Canonical Protected Baselines**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance, CONTAMINATED)**: QUALIFICATION PASS - **186.3365 FPS** (median 5.0708 ms, p95 7.5906 ms, max 8.9666 ms; pre-run CPU avg 85.04%, max 86.33%, llama-server PID 19404 present, delta 117.906 s), **36/36 grayscale PASS**
- **D3D12 Packaged Qualification (Performance, CONTAMINATED)**: QUALIFICATION PASS - **231.2618 FPS** (median 4.3047 ms, p95 5.1005 ms, max 6.3523 ms; pre-run CPU avg 77.87%, max 79.70%, llama-server PID 19404 present, delta 118.906 s), **36/36 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_X (546.13 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: 24C7B2FB4D2D2898516A9B8C3F432657C0F0BEF2885DBF2110DA72ED18A3CF1B
- **Pre-change snapshot**: EVIDENCE\CORE005_X\PRECHANGE\CORE005_X_PRECHANGE.zip SHA-256 6592E5F94E6ED52FC0C1E41B5D2C712A010BBEF4CB34416AE90E905AECAED1A0

## W lab cost check
The CORE-005-W terraced specimen laboratory builds its floor, walls, stairs, benches, bookshelf cases and shelves with SpawnBox. SpawnBox adds each box to a Hierarchical Instanced Static Mesh batch keyed by material and collision. It falls back to a standalone mesh actor only if the batch host is missing.
- CORE-005-V editor: static_batches=6, static_instances=1046, prop_batches=2
- CORE-005-W editor: static_batches=6, static_instances=1125, prop_batches=2
- CORE-005-X editor: static_batches=6, static_instances=1154, prop_batches=2
W added 79 static instances and no extra static batches. The bookshelves and benches are already HISM-batched, so no batching fix was made. The W editor FPS of 170.24 was measured while the host was quiet; the later X editor run, with the same batched lab plus site 24, measured 186.34 FPS while contaminated. The instance count does not show an unbatched draw-call increase.

## New Features in CORE-005-X
1. **Site #24 - COLLAPSED STACK ALLEY (+46000, +24000, Z = +2.0 m)**: northeast ruined street inspired by the ruined stacked-street reference in C:\Users\antho\Pictures. Alley floor, stacked broken side walls of varying height, partial upper floor slabs, fallen blocks, a partial overhead span, SURVEY LOG 24, and Specimen #16 COLLAPSED STACK FRAGMENT (1 kg). Qualification recorded sites 24/24 and collected Specimen #16.
2. **Compass nearest-unsurveyed line**: the existing compass strip now includes the nearest unsurveyed site and distance, using the CORE-005-W summary. No new key was added. The packaged screenshot shows "NEAREST UNSURVEYED: NONE" after all 24 sites were surveyed.
3. **Binding audit**: mapped_actions=31 bound_actions=31 unbound=0 key_conflicts=0 progress_B=1. DefaultInput.ini was not changed.

## Host Note
The packaged measurement retried for about 5 minutes. llama-server stayed busy, so the packaged run is labeled CONTAMINATED: mean CPU 77.87%, max 79.70%, llama-server delta 118.906 s. It measured 231.2618 FPS, above the 65 FPS target. llama-server was left untouched.

No human playtest or DualShock 3 hardware check is claimed. RawInput remains enabled.
