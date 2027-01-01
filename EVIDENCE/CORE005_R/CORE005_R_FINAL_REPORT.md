# GENESIS CORE-005-R Final Qualification Report - Subterranean Catwalk Concourse (Site #18) & [U] Next Undiscovered Waypoint

## Summary Verdict
- **Canonical Protected Baselines (from GENESIS_CORE003E_2_B3_PORTABLE.zip, candidate_path/baseline_sha256 mapping)**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance, QUIET)**: QUALIFICATION PASS - **237.0931 FPS** (median 4.1746 ms, p95 4.9646 ms, max 6.2801 ms; pre-run CPU avg 8.05%, llama-server PID 19404 present and idle, delta 0.094 s), **30/30 grayscale PASS** (0 violations)
- **D3D12 Packaged Qualification (Performance, QUIET)**: QUALIFICATION PASS - **251.1456 FPS** (median 3.9275 ms, p95 4.8031 ms, max 7.4430 ms; pre-run CPU avg 8.89%, llama-server PID 19404 present and idle, delta 0.031 s), **30/30 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_R (546.09 MiB, -nodebuginfo)
- **Executable SHA-256**: 64644F3316BA8C448A54CF23B46944A34437B6FD3A0867FFFF1943FDED11E537

## New Features in CORE-005-R
1. **Site #18 - SUBTERRANEAN CATWALK CONCOURSE (+19500, +25500, Z = -6.0 m)**: sunken brutalist concourse with a floor slab, flanking retaining walls, twin parallel elevated steel catwalks (+3.2 m) with railings and support columns, end cross-bridges, a stepped access stair, eleven overhead acoustic ribs, SURVEY LOG 18, and Specimen #10 (Concourse Inertial Slug, 2 kg). All HISM-batched (static_batches=6, static_instances=766, prop_batches=2).
2. **[U] Next Undiscovered Site Waypoint**: selects the next site after the active waypoint that has not yet been surveyed, wrapping around, and reports when all sites are surveyed. Qualification verifies it selects site #18 while that site is still undiscovered.
3. **Input binding fix**: GenesisLabCharacter::SetupPlayerInputComponent bound only the CORE-004 lab actions. The exploration actions mapped in DefaultInput.ini (LabWaypoint [T/Tab], LabAtmosphere [V], LabMap [G], LabGraphicsPreset [F2], LabFastTravel [Enter/H], LabSurveyLog [J], LabSaveExploration [F6], LabLoadExploration [F7], LabCollectSpecimen [K], LabSpecimenCatalog [C], LabHelp [F1], LabSunCycle [N]) had handlers but no BindAction, in every commit since CORE-004-A. They are now bound, together with the new LabNextUndiscovered [U]. This was found by source inspection; keyboard behaviour was not exercised by a human playtest. Note [N] is mapped to both LabStep and LabSunCycle.

## Host Note
FPS is far above the morning CORE-005-P level (63.55 packaged). As documented for CORE-005-Q, the same Q executables ran about 2.4-2.6x faster after the PC reboot, so the high absolute numbers are largely host state. R keeps the Q headroom settings (static/terrain cull 18000 cm, props 10000 cm, labels 3800 cm, lights 4500 cm, Performance screen percentage 75). The >= 65 FPS packaged target is met.

No human playtest or DualShock 3 hardware check is claimed. RawInput remains enabled.
