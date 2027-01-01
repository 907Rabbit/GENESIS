# GENESIS CORE-006-B Final Qualification Report - Inventory and Carrying Mass

## Summary Verdict
- **Classification**: CORE006_B_INVENTORY_CARRYING_MASS_PASS_BOUNDED
- **Canonical Protected Baselines**: **198/198 PASS** (0 violations)
- **NullRHI Qualification** (EVIDENCE/CORE006_B/nullrhi): QUALIFICATION PASS (128 checks passed, 0 failed)
- **D3D12 Editor Qualification**, run **EVIDENCE/CORE006_B/d3d12-editor**: QUALIFICATION PASS - **174.5913 FPS**, CONTAMINATED (mean CPU 77.87%, max CPU 82.71%, llama-server delta 116.578 s). The host stayed busy through the five-minute quiet retry. Frame samples=300 mean_fps=174.5913 median_ms=5.6516 p95_ms=7.0178 max_ms=8.5345. Grayscale 42/42 PASS.
- **D3D12 Packaged Qualification**, run **EVIDENCE/CORE006_B/d3d12-packaged**: QUALIFICATION PASS - **188.5565 FPS**, QUIET (mean CPU 5.16%, max CPU 10.55%, llama-server delta 0.016 s). Frame samples=300 mean_fps=188.5565 median_ms=5.2842 p95_ms=6.3111 max_ms=8.0807. Grayscale 42/42 PASS. Packaged performance is above the 65 FPS floor.
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE006_B (546.16 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: 0C2C2AF265F8B9C80D23A5691569D149EF046FBD0F4C5FEAED15713EF4A14D71
- **Pre-change snapshot**: EVIDENCE\CORE006_B\PRECHANGE\CORE006_B_PRECHANGE.zip, SHA-256 C09E55661CF157A2BC5EA3681ECA786F338CD5BB6C5FA822A9BD3533D8820966
- The package was built from the final source after all source changes were done. Source timestamps are 2026-12-31 22:50 AKST; the packaged executable timestamp is 2026-12-31 23:08 AKST. No source change followed packaging.

## Content
- Grayscale inventory overlay on **[I]**. Resources stack: scrap metal, stone and energy cells, each with count, unit mass and stack mass.
- Carrying-mass limit: **6.0 kg**. Unit masses are scrap metal 2.0 kg, stone 3.0 kg and energy cells 1.0 kg.
- **[Y]** cycles the selected stack. **[O]** drops one unit of the selected stack at the player's feet. Dropped piles are session state and are drawn as small grayscale boxes.
- **[K]** recovers a dropped pile within 4.5 m when no research specimen is within 22 m. Lab 01 and Field Pad 02 rail loading keep first priority. A specimen within 22 m keeps the existing specimen behavior.
- Research specimen status is shown in a separate section of the inventory and is not part of the resource stacks or the carrying-mass total.
- One extra finite node, **RN-SCRAP-02** scrap metal at Far West Beacon (-44000, 0), gives the over-capacity check a real node that is still available after the three CORE-006-A nodes have filled the 6.0 kg limit. The three CORE-006-A nodes are unchanged.

## Acceptance
- Pickup, drop and recovery conserve quantities. For each resource, quantity collected from depleted nodes equals inventory plus dropped piles.
- Packaged run: stone drop 1 -> inventory 0 and dropped 1; recovery restored inventory 1 and dropped 0. After dropping stone again, RN-SCRAP-02 was collected. Final state: scrap inventory 1 / dropped 1, stone inventory 1 / dropped 0, energy cells inventory 1 / dropped 0, carrying 6.00 / 6.00 kg. conserved=1.
- Over-capacity pickup: at RN-SCRAP-02 with carrying mass 6.00 / 6.00 kg, [K] was rejected. The node stayed undepleted and the inventory signature was unchanged: inv=1/1/1 drop=0/0/0 piles=0 depleted=3 mass=6.00.
- Specimen counts stayed 13/18 collected and 1 measured through the inventory checks.
- Overlay grayscale audit: 42/42 PASS, 0 non-grayscale pixels, including 42-world-inventory.

## Controls and Binding Audit
New keys are in DefaultInput.ini and bound in GenesisLabCharacter:
- LabInventory = I
- LabInventorySelect = Y
- LabDropResource = O

[F1] shows: [I] Inventory  [Y] Select Stack  [O] Drop One  [K] Recover Dropped Resource.

InputBindingAudit mapped_actions=34 bound_actions=34 input_component=1 unbound=0 [] key_conflicts=0 [] contextual_jump_exit_shares=2 sun_L=1 sun_N=0 step_N=1 inventory_I=1 select_Y=1 drop_O=1

## Limitations
- Inventory, dropped piles and depleted nodes last for the current session. Persistence is planned for CORE-006-C.
- The editor FPS run is CONTAMINATED because llama-server kept the host busy. llama-server was left untouched.
- No human playtest has happened. No DualShock 3 hardware check has happened.
