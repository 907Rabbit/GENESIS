# GENESIS CORE-006 Cumulative Summary Report (Increment B)

CORE-006 is the survival and resources phase, started from the closed CORE-005 open world.

- **Latest Qualified Build**: G:\GENESIS\PLAYABLE\CORE006_B (546.16 MiB, -nodebuginfo)
- **Latest Executable SHA-256**: 0C2C2AF265F8B9C80D23A5691569D149EF046FBD0F4C5FEAED15713EF4A14D71
- **Protected Source Baselines**: **198/198 PASS** (0 violations)
- **Grayscale Purity**: **42/42 PASS** in the editor and packaged CORE-006-B runs (0 non-grayscale pixels)

| Increment | Key Additions | FPS | Build Path | Executable SHA-256 |
|---|---|---|---|---|
| **CORE-006-A** | Finite resource nodes RN-SCRAP-01, RN-STONE-01, RN-CELL-01; existing [K] | Packaged **237.3638 FPS** QUIET, EVIDENCE/CORE006_A/d3d12-packaged-final. Editor **220.3048 FPS** QUIET, EVIDENCE/CORE006_A/d3d12-editor-final. | CORE006_A | 77434E58EF48D1C9912667BA43C67E01B9DB1ACFFF06728DD5481FA626BAB4D9 |
| **CORE-006-B** | Grayscale inventory [I], stack selection [Y], drop [O], recover with [K], 6.0 kg carrying limit, specimen status kept separate; RN-SCRAP-02 at Far West Beacon | Packaged **188.5565 FPS** QUIET, EVIDENCE/CORE006_B/d3d12-packaged. Editor **174.5913 FPS** CONTAMINATED (max CPU 82.71%, llama-server delta 116.578 s), EVIDENCE/CORE006_B/d3d12-editor. | CORE006_B | 0C2C2AF265F8B9C80D23A5691569D149EF046FBD0F4C5FEAED15713EF4A14D71 |

## Controls and Notes
- **[I]** opens the inventory. **[Y]** selects a stack. **[O]** drops one unit. **[K]** recovers a nearby dropped pile when no specimen is within 22 m.
- Binding audit: 34 mapped actions, 34 bound actions, 0 unbound, 0 key conflicts.
- Prior builds, including PLAYABLE\CORE006_A and PLAYABLE\CORE006_A_initial_unshipped, are retained.
- Inventory and depleted nodes last for the current session; persistence is planned for CORE-006-C.
- Next increment: CORE-006-C, persistence and migration. Not started.
- No human playtest has happened. No DualShock 3 hardware check has happened.
