# GENESIS CORE-005-H Final Qualification Report

## Summary
- Increment: CORE-005-H — Graphics Quality Preset Toggle (F2: PERFORMANCE default vs. QUALITY Lumen GI+VSM+TSR), Surveyed-Site Fast Travel (Enter/H via active waypoint & Survey Map), Climbable Lab 01 Rooftop Stairs + Observation Deck (+4.8 m), and Long-Distance Pathway Guide Pylons connecting all 10 sites.
- Instancing Telemetry: InstancedBatches static_batches=6 static_instances=490 prop_batches=2
- Quality Preset Sample (packaged): QualityPreset gfx=QUALITY pos=(11000.0,0.0,270.1) dt_ms=38.87
- Protected Baseline Integrity (canonical B3 mapping): 198/198 PASS (0 violations).
- Prior Playable Builds: CORE004_A through CORE005_G (8 builds) all verified untouched.

## Qualification Verdicts
- NullRHI: QUALIFICATION PASS
- D3D12 Editor: QUALIFICATION PASS — Frame samples=300 mean_fps=118.0164 median_ms=8.4084 p95_ms=9.6483 max_ms=12.3815 — 21/21 grayscale PASS (0 violations, both presets)
- D3D12 Packaged: QUALIFICATION PASS — Frame samples=300 mean_fps=115.8118 median_ms=8.6774 p95_ms=9.9982 max_ms=10.9569 — 21/21 grayscale PASS (0 violations, both presets)

## Playable Build
- Folder: G:\GENESIS\PLAYABLE\CORE005_H (Launch GENESIS.cmd)
- Size: 572,549,429 bytes (546.03 MiB)
- Inner Exe SHA-256: 4225D19E4969B68A4F5B00F9C96E086229E2E32A010BA20A85D869FA1DFA2A11
