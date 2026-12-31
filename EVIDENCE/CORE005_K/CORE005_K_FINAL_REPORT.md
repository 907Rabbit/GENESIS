# GENESIS CORE-005-K Final Qualification Report — Basalt Cavern Grotto & Collectible Authoritative Specimens

## Summary Verdict
- **Protected Baselines (Canonical 198/198)**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance)**: QUALIFICATION PASS — **97.3687 FPS** (median 10.1951 ms, p95 11.6611 ms, max 14.2024 ms), **24/24 grayscale PASS** (0 violations)
- **D3D12 Packaged Qualification (Performance)**: QUALIFICATION PASS — **97.4191 FPS** (median 10.4016 ms, p95 11.5050 ms, max 14.3332 ms), **24/24 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_K (546.14 MiB, -nodebuginfo)
- **Executable SHA-256**: 674DB06021DEB052B9042286BA17695122658FC5671421B3E6D5E1196327B7BF

## New Features in CORE-005-K
1. **Site #12 — BASALT CAVERN GROTTO (+13000, -11000, Z = -13.5 m)**:
   - Cantilevered stepped graphite-basalt overhang strata forming a vaulted subterranean cavern carved into the east Rift Canyon wall, complete with side buttresses, central steel support pillars, cavern work-lamps, SURVEY LOG 12, and HISM batching (static_batches=6, static_instances=591, prop_batches=2).
2. **5 Collectible Graphite Field Specimens ([K] — LabCollectSpecimen)**:
   - Placed on survey plinths across the open world: **Basalt Cavern Core (2 kg)**, **Rift Canyon Strata (1 kg)**, **Badlands Mesa Sample (2 kg)**, **Polar Relay Alloy (1 kg)**, and **Archive Spire Plate (2 kg)**.
   - Press K in the field to collect a specimen (SPEC X/5 [K] on HUD), then carry it back to **Lab 01** or **Field Pad 02** and press K to load that exact specimen mass (1 kg or 2 kg) onto the frozen authoritative CORE inertia rail via ChangeMass() + SpawnBody() with zero changes to CORE/R8/scheduler.
