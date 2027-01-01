# GENESIS CORE-006-C Final Qualification Report - Persistence and Migration

## Summary Verdict
- **Classification**: CORE006_C_PERSISTENCE_MIGRATION_PASS_BOUNDED
- **Canonical Protected Baselines**: **198/198 PASS** (0 violations)
- **NullRHI Qualification** (EVIDENCE/CORE006_C/nullrhi): QUALIFICATION PASS (132 checks passed, 0 failed)
- **D3D12 Editor Qualification**, run **EVIDENCE/CORE006_C/d3d12-editor**: QUALIFICATION PASS - **168.1613 FPS**, CONTAMINATED (mean CPU 86.34%, max CPU 89.71%, llama-server delta 117.141 s). Frame samples=300 mean_fps=168.1613 median_ms=5.9796 p95_ms=7.4641 max_ms=9.9717. Grayscale 43/43 PASS.
- **D3D12 Packaged Qualification**, qualifying run **EVIDENCE/CORE006_C/d3d12-packaged-final**: QUALIFICATION PASS - **192.7350 FPS**, CONTAMINATED (mean CPU 79.60%, max CPU 82.33%, llama-server delta 119.516 s). Frame samples=300 mean_fps=192.7350 median_ms=5.1641 p95_ms=6.1075 max_ms=7.9065. Grayscale 43/43 PASS. Packaged performance is above the 65 FPS floor.
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE006_C (546.17 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: D436F5E095168959C567360204A9FBB7EABC73C00D11A516586AE43FC7FA052B
- **Pre-change snapshot**: EVIDENCE\CORE006_C\PRECHANGE\CORE006_C_PRECHANGE.zip, SHA-256 5E5B465E2A24B8C1DE924B274AA4D042B26C12A756BC873B4FCACE1261C21F6B
- The package was built from the final source after all source changes were done. Source timestamps are 2026-12-31 23:17-23:18 AKST; the packaged executable timestamp is 2026-12-31 23:31 AKST. No source change followed packaging.

## Content
- [F6] exploration saves are now version **v2** and append a versioned survival block: `survival 1` plus inventory counts, selected stack, depleted-node mask, and dropped piles (kind, count, position).
- [F7] loads v2 and restores inventory, dropped items and depleted nodes, including dropped-pile visuals.
- A CORE-005 **v1** exploration save has no survival block. Loading it applies default survival values: empty inventory, no dropped piles, and no depleted nodes.
- Malformed survival data is validated before any state is applied. Rejection leaves position, specimens and survival state unchanged.
- Authoritative CORE saves remain in their own file (QualificationExperiment.gnl / Lab/Experiment.gnl) and are not written by [F6/F7].
- No new keys. DefaultInput.ini is unchanged.

## Acceptance
- Round trip: saved signature `inv=1/1/1 drop=1/0/0 piles=1 depleted=4 mass=6.00 selected=0`. After a drop changed it to `inv=0/1/1 drop=2/0/0 piles=2 depleted=4 mass=4.00 selected=0`, load restored the saved signature.
- Legacy load: a written CORE-005 v1 save loaded with inventory 0/0/0, 0 dropped piles and 0 depleted nodes. Specimen counts stayed 13/18 collected and 1 measured.
- Malformed load: `survival 1 -1 0 0 0 0 0` was rejected. The non-default signature stayed `inv=1/1/1 drop=1/0/0 piles=1 depleted=4 mass=6.00 selected=0`.
- CORE save separation: QualificationExperiment.gnl hash was unchanged across the malformed load. The alternate Lab/Experiment.gnl path was absent before and after.

## Binding Audit
InputBindingAudit mapped_actions=34 bound_actions=34 input_component=1 unbound=0 [] key_conflicts=0 [] contextual_jump_exit_shares=2 sun_L=1 sun_N=0 step_N=1 inventory_I=1 select_Y=1 drop_O=1

## Other Packaged Run
EVIDENCE/CORE006_C/d3d12-packaged passed at **195.0245 FPS**. Its pre-run telemetry recorded mean CPU 24.76% and max CPU 55.9%, but llama-server restarted during that sample (pid 19404 before, pid 26208 after, start 2026-12-31 23:38:23 AKST). The recorded llama delta of -295186.688 s is invalid, so that run is not labeled QUIET. It is retained and superseded by d3d12-packaged-final, whose telemetry is valid and CONTAMINATED.

## Limitations
- llama-server was left untouched.
- No human playtest has happened. No DualShock 3 hardware check has happened.
