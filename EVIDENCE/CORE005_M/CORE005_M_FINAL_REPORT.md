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
