# GENESIS CORE-005-T Final Qualification Report - Graphite Gearworks Hall (Site #20), Specimen #12 & [B] Survey Progress

## Summary Verdict
- **Canonical Protected Baselines**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance, QUIET)**: QUALIFICATION PASS - **211.5861 FPS** (median 4.7035 ms, p95 5.6595 ms, max 6.8284 ms; pre-run CPU avg 10.79%, llama-server PID 19404 present and idle, delta 0.062 s), **32/32 grayscale PASS** (0 violations)
- **D3D12 Packaged Qualification (Performance, QUIET)**: QUALIFICATION PASS - **199.7119 FPS** (median 4.7894 ms, p95 6.4506 ms, max 25.1212 ms; pre-run CPU avg 29.56%, llama-server PID 19404 present, delta 34.141 s), **32/32 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_T (546.11 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: D0CC51A9EE017F441A0091AC1BC8BEF1F2A4D985AD9FDAAAD560192C72DF2499
- **Pre-change snapshot**: EVIDENCE\CORE005_T\PRECHANGE\CORE005_T_PRECHANGE.zip SHA-256 2791CF04EE56688641679736A65CACCB7CB61DB8FD540CD4867A2B84FA6E14BD

## New Features in CORE-005-T
1. **Site #20 - GRAPHITE GEARWORKS HALL (-36000, +21000, Z = +8.0 m)**: northwest machine hall inspired by the gear-train reference sketch in C:\Users\antho\Pictures. Open south bay, side and rear walls, roof beams, machine bed, a large drive gear with radial teeth and spokes, a smaller meshing gear, pipe columns and an overhead pipe run, SURVEY LOG 20, and Specimen #12 GEARWORKS PINION (1 kg). Qualification recorded sites 20/20 and collected Specimen #12.
2. **[B] Survey Progress summary**: new action LabSurveyProgress mapped to B in DefaultInput.ini and bound in SetupPlayerInputComponent. The overlay lists surveyed sites and collected/measured specimen counts, and marks SURVEY COMPLETE when every site and specimen is done. F1 help, the specimen catalog footer, and the bottom HUD hint mention [B].
3. **Binding audit**: mapped_actions=31 bound_actions=31 unbound=0 key_conflicts=0 progress_B=1. The existing contextual Jump/Exit controller share remains the only allowed share (contextual_jump_exit_shares=2). No keyboard key is shared.

## Host Note
The first packaged measurement was CONTAMINATED (CPU 82.32%, llama-server delta 119.625 s) at 199.0911 FPS. A later packaged rerun met the quiet rule (mean CPU 29.56% <= 30%) and measured 199.7119 FPS. That quiet sample still had llama-server CPU delta 34.141 s and a max sample of 82.81%, so llama-server was not fully idle. llama-server was left untouched. The >= 65 FPS packaged target is met.

PLAYABLE\CORE005_S_obstructed_view is a discarded 546 MB package from CORE-005-S. It was left in place and is not a shipped build.

No human playtest or DualShock 3 hardware check is claimed. RawInput remains enabled.
