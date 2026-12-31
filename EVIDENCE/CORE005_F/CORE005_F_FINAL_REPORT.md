# GENESIS CORE-005-F Final Qualification Report (Performance & HISM Instancing Pass)

## Summary
- Increment: CORE-005-F — Hierarchical Instanced Static Mesh (HISM) batching for all 388 open-world static boxes (6 draw calls) and streamed chunk procedural props (2 draw calls), distant indoor light/label culling, DF/Lumen indirect disabled on matte graphite geometry, and runtime FXAA + zero motion-blur/bloom/VSM/Lumen CVars tuned for Intel Iris Xe.
- Instancing Telemetry: InstancedBatches static_batches=6 static_instances=388 prop_batches=2
- Protected Baseline Integrity (canonical B3 mapping): 198/198 PASS (0 violations).
- Prior Playable Builds: CORE004_A, CORE005_A, CORE005_B, CORE005_C, CORE005_D, CORE005_E all verified untouched.
- CORE005_D Size Audit (read-only): PLAYABLE\CORE005_D is 908.98 MiB because -nodebuginfo was omitted during UAT archive, including GenesisBenchmark.pdb (357.64 MiB). CORE005_E and CORE005_F use -nodebuginfo (~546 MiB).

## Qualification Verdicts
- NullRHI: QUALIFICATION PASS
- D3D12 Editor: QUALIFICATION PASS — Frame samples=300 mean_fps=107.4188 median_ms=9.2223 p95_ms=10.5404 max_ms=13.5131 — 18/18 grayscale PASS (0 violations)
- D3D12 Packaged: QUALIFICATION PASS — Frame samples=300 mean_fps=107.6082 median_ms=9.2368 p95_ms=10.3630 max_ms=16.9927 — 18/18 grayscale PASS (0 violations)

## Playable Build
- Folder: G:\GENESIS\PLAYABLE\CORE005_F (Launch GENESIS.cmd)
- Size: 572,536,629 bytes (546.01 MiB)
- Inner Exe SHA-256: 67353AB83D064C9215FB30B65FC17B49302A033D99C505198539A7A513D486A9
