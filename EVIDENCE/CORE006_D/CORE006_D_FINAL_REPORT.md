# GENESIS CORE-006-D Final Qualification Report - Stamina and Energy

## Summary Verdict
- **Classification**: CORE006_D_STAMINA_ENERGY_PASS_BOUNDED
- **Canonical Protected Baselines**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**, qualifying run **EVIDENCE/CORE006_D/nullrhi-final**: QUALIFICATION PASS (138 checks passed, 0 failed)
- **D3D12 Editor Qualification**, run **EVIDENCE/CORE006_D/d3d12-editor**: QUALIFICATION PASS - **167.5045 FPS**, CONTAMINATED (mean CPU 78.86%, max CPU 82.01%, llama-server delta 119.797 s, PID 26208 stable). Frame samples=300 mean_fps=167.5045 median_ms=5.4943 p95_ms=7.1528 max_ms=30.3839. Grayscale 44/44 PASS.
- **D3D12 Packaged Qualification**, run **EVIDENCE/CORE006_D/d3d12-packaged**: QUALIFICATION PASS - **177.3653 FPS**, CONTAMINATED (mean CPU 85.23%, max CPU 90.29%, llama-server delta 117.672 s, PID 26208 stable). Frame samples=300 mean_fps=177.3653 median_ms=5.4689 p95_ms=7.0106 max_ms=9.6395. Grayscale 44/44 PASS. Packaged performance is above the 65 FPS floor.
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE006_D (546.18 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: 057C217BCB1E07793BE81A6CC30D4AF467403EFE66CAD01FCCBFD33F9C48BF17
- **Pre-change snapshot**: EVIDENCE\CORE006_D\PRECHANGE\CORE006_D_PRECHANGE.zip, SHA-256 8E98CA443ABC48FB7C5B7B1C8ABEFE5221AAF546DFB680D573F16E1ED88728FC
- The package was built from the final source after all source changes were done. The last source change is timestamped 2026-12-31 23:56 AKST; the packaged executable is timestamped 2027-01-01 00:08 AKST.

## Content
- Stamina, 0 to 100, drains at 18 per second while sprinting and recovers at 12 per second otherwise. Sprint is unavailable while stamina is empty.
- Energy reserve, 0 to 100. It drains at 2 per second while sprinting and 0.35 per second while moving without sprinting.
- Lab 01 recharges energy at 20 per second without spending cells.
- A surveyed Rocket Fuel Depot or North Polar Relay Tower recharges energy at 12 per second by spending energy cells, at 25 energy per cell. The qualification exercised the surveyed Rocket Fuel Depot. North Polar Relay Tower uses the same recharge rule.
- When energy is depleted, movement speed is scaled to 0.55. Inventory, dropped items, depleted nodes and specimens are not deleted.
- The status panel shows stamina and energy.
- Survival save version is now 2 and stores stamina and energy. Survival version 1, used by current CORE-006-C v2 exploration saves, still loads and sets stamina and energy to 100. CORE-005 v1 exploration saves still load with default survival values, including full stamina and energy.
- No new keys. DefaultInput.ini is unchanged.

## Pause and Reset
- Pause: while the simulation is paused or the pause menu is open, stamina, energy and recharge do not change.
- Reset: [R] restores stamina and energy to 100. It does not delete inventory, dropped items or depleted nodes.

## Acceptance
- Frame-rate independence: 1.0 s of sprinting in 0.10 s steps and in 0.25 s steps both ended at stamina 82.000 and energy 98.000.
- Bounds: continued sprinting left stamina and energy at or above 0 and at or below 100.
- Pause freeze: a frozen update left stamina and energy unchanged.
- Depleted energy: speed scale 0.55, walk speed 165.0, and inventory, drops, depleted nodes and specimens unchanged.
- Lab recharge: energy rose from 40.00 to 45.00.
- Depot recharge: energy rose from 20.00 to 47.00 and energy cells fell from 1 to 0.
- Persistence: stamina 42 and energy 37 survived save/load. A survival version 1 save loaded with stamina 100 and energy 100.
- Reset: stamina and energy returned to 100, and inventory progress was unchanged.

## Status-Line Finding
The dark rectangle in the CORE-006-C packaged capture is not the bottom status line. The lower-left status line remains readable and says "Inventory opened [I]". The rectangle is world geometry in the lower center of the view. It is absent from the earlier inventory capture at Far West Beacon, and it appears after a dropped scrap pile is restored at the player's feet. It is that dropped pile, rendered nearly black, not a failed status-text draw. This is not a HUD status-line bug, and no HUD fix was made.

## Binding Audit
InputBindingAudit mapped_actions=34 bound_actions=34 input_component=1 unbound=0 [] key_conflicts=0 [] contextual_jump_exit_shares=2 sun_L=1 sun_N=0 step_N=1 inventory_I=1 select_Y=1 drop_O=1

## Other NullRHI Run
EVIDENCE/CORE006_D/nullrhi failed because the CORE-006-C check required the saved text to contain "survival 1". New saves write "survival 2". The check was updated to accept either version. That earlier directory is retained and superseded by nullrhi-final.

## Limitations
- llama-server PID 26208 was left untouched.
- No human playtest has happened. No DualShock 3 hardware check has happened.
