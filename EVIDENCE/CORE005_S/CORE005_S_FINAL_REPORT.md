# GENESIS CORE-005-S Final Qualification Report - Gantry Drydock Slip (Site #19), Sun Cycle moved to [L], Input Binding Audit

## Summary Verdict
- **Canonical Protected Baselines (from GENESIS_CORE003E_2_B3_PORTABLE.zip, candidate_path/baseline_sha256 mapping)**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance, CONTAMINATED)**: QUALIFICATION PASS - **212.3238 FPS** (median 4.5875 ms, p95 5.7542 ms, max 7.9347 ms; pre-run CPU avg 83.93%, llama-server PID 19404 present, delta 116.312 s), **31/31 grayscale PASS** (0 violations)
- **D3D12 Packaged Qualification (Performance, QUIET)**: QUALIFICATION PASS - **242.5787 FPS** (median 3.9955 ms, p95 5.2351 ms, max 12.4690 ms; pre-run CPU avg 4.12%, llama-server PID 19404 present and idle, delta 0.062 s), **31/31 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_S (546.10 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: 59CBF7507757841C5F2F08EC0B737A79BB7D3312C23A87EFA2D18BCE692E88A2
- **Pre-change snapshot**: EVIDENCE\CORE005_S\PRECHANGE\CORE005_S_PRECHANGE.zip SHA-256 2227C0C3C9B20A1E28037F2087AEF862C3C2E9369D775C0911E9F0C782D5B316

## New Features in CORE-005-S
1. **[N] key conflict resolved**: LabStep (simulation single-step, CORE-004-A) stays on [N]. LabSunCycle moved from [N] to [L], which was unused. The F1 controls overlay now lists [L] Sun Cycle. The bottom HUD hint now includes [L] Sun Cycle. The sun-cycle on/off messages now say [L]. The pause menu still lists N as advance one tick, which remains correct.
2. **Input binding audit**: qualification enumerates UInputSettings action mappings and the possessed pawn InputComponent action bindings. It fails if any mapped action has no binding, or if one key is mapped to two different actions. Result: mapped_actions=30 bound_actions=30 input_component=1 unbound=0 key_conflicts=0 sun_L=1 sun_N=0 step_N=1. One documented exception: LabJump and LabExit share Gamepad_FaceButton_Bottom and GenericUSBController_Button15 (contextual_jump_exit_shares=2). Exit only quits while the pause menu is open, so those two controller shares are not counted as conflicts. No keyboard key is shared.
3. **Site #19 - GANTRY DRYDOCK SLIP (+33000, +9000, Z = +3.0 m)**: grayscale graphite shipyard drydock inspired by the reference images in C:\Users\antho\Pictures. Floor slab with a recessed central slip, stepped hull cradle, angled steel hull ribs, twin lattice gantry towers, overhead crane beam and hoist, SURVEY LOG 19, and Specimen #11 DRYDOCK KEEL BLOCK (2 kg) at (32700, 10000). [U] selects this site while it is undiscovered. Qualification collected Specimen #11 and recorded sites 19/19.

## Screenshot note
The first packaged capture looked straight into the centre south hull rib. The qualification viewpoint was moved to (32380, 7660) looking yaw 68, pitch 8, so the slip, cradle, ribs and gantry are visible. An intermediate viewpoint at Y=7560 cleared the rib but ended just outside the 22 m specimen pickup radius, so the specimen check failed; Y=7660 is inside that radius and still shows the site. The superseded package is kept as G:\GENESIS\PLAYABLE\CORE005_S_obstructed_view and was not shipped as the S build.

## Host Note
Packaged 242.5787 FPS is far above the 65 FPS target. As documented for CORE-005-Q and CORE-005-R, post-reboot host state accounts for most of the jump above the morning ~60 FPS level. The editor measurement was CONTAMINATED by host CPU load and is not used as the FPS claim. llama-server was left untouched.

No human playtest or DualShock 3 hardware check is claimed. RawInput remains enabled.
