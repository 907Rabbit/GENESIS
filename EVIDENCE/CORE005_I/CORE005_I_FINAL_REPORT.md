# GENESIS CORE-005-I Final Qualification Report

## Summary
- Increment: CORE-005-I — 10 Discoverable Scientific Survey Terminals (in-world HISM pedestals + readable Archive Lore Card [J] + LOGS X/10 telemetry) and 48 Ambient Drifting Graphite Dust Motes (strictly grayscale, single HISM draw call, outdoor-only).
- Instancing Telemetry: InstancedBatches static_batches=6 static_instances=510 prop_batches=2
- Survey Terminal & Dust Telemetry: SurveyTerminal logged=1/10 dust_motes=48
- Protected Baseline Integrity (canonical B3 mapping): 198/198 PASS (0 violations).
- Prior Playable Builds: CORE004_A through CORE005_H (9 builds) all verified untouched.

## Qualification Verdicts
- NullRHI: QUALIFICATION PASS
- D3D12 Editor: QUALIFICATION PASS — Frame samples=300 mean_fps=117.5121 median_ms=8.4021 p95_ms=10.0037 max_ms=14.3611 — 22/22 grayscale PASS (0 violations)
- D3D12 Packaged: QUALIFICATION PASS — Frame samples=300 mean_fps=118.6547 median_ms=8.4424 p95_ms=9.8734 max_ms=11.9944 — 22/22 grayscale PASS (0 violations)

## Playable Build
- Folder: G:\GENESIS\PLAYABLE\CORE005_I (Launch GENESIS.cmd)
- Size: 572,560,693 bytes (546.04 MiB)
- Inner Exe SHA-256: D1FC56C4B9A984845E13A9BC77F05BFC42C06C54FBF6C45DA5E9E6AF257D5370
