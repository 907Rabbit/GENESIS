# GENESIS CORE-006 Cumulative Summary Report (Increment D)

CORE-006 is the survival and resources phase, started from the closed CORE-005 open world.

- **Latest Qualified Build**: G:\GENESIS\PLAYABLE\CORE006_D (546.18 MiB, -nodebuginfo)
- **Latest Executable SHA-256**: 057C217BCB1E07793BE81A6CC30D4AF467403EFE66CAD01FCCBFD33F9C48BF17
- **Protected Source Baselines**: **198/198 PASS** (0 violations)
- **Grayscale Purity**: **44/44 PASS** in the editor and packaged CORE-006-D runs (0 non-grayscale pixels)

| Increment | Key Additions | FPS | Build Path | Executable SHA-256 |
|---|---|---|---|---|
| **CORE-006-A** | Finite resource nodes | Packaged **237.3638 FPS** QUIET, EVIDENCE/CORE006_A/d3d12-packaged-final. Editor **220.3048 FPS** QUIET, EVIDENCE/CORE006_A/d3d12-editor-final. | CORE006_A | 77434E58EF48D1C9912667BA43C67E01B9DB1ACFFF06728DD5481FA626BAB4D9 |
| **CORE-006-B** | Inventory, carrying mass, drop and recover | Packaged **188.5565 FPS** QUIET, EVIDENCE/CORE006_B/d3d12-packaged. Editor **174.5913 FPS** CONTAMINATED, EVIDENCE/CORE006_B/d3d12-editor. | CORE006_B | 0C2C2AF265F8B9C80D23A5691569D149EF046FBD0F4C5FEAED15713EF4A14D71 |
| **CORE-006-C** | Versioned survival persistence and CORE-005 save migration | Packaged **192.7350 FPS** CONTAMINATED, EVIDENCE/CORE006_C/d3d12-packaged-final. Editor **168.1613 FPS** CONTAMINATED, EVIDENCE/CORE006_C/d3d12-editor. | CORE006_C | D436F5E095168959C567360204A9FBB7EABC73C00D11A516586AE43FC7FA052B |
| **CORE-006-D** | Stamina for sprinting and a rechargeable energy reserve | Packaged **177.3653 FPS** CONTAMINATED, EVIDENCE/CORE006_D/d3d12-packaged. Editor **167.5045 FPS** CONTAMINATED, EVIDENCE/CORE006_D/d3d12-editor. | CORE006_D | 057C217BCB1E07793BE81A6CC30D4AF467403EFE66CAD01FCCBFD33F9C48BF17 |

## Controls and Notes
- No new keys. Sprint remains Shift.
- Binding audit: 34 mapped actions, 34 bound actions, 0 unbound, 0 key conflicts.
- Pause freezes stamina and energy. Reset restores them to full without deleting inventory progress.
- Prior builds are retained.
- Next increment: CORE-006-E, environmental conditions. Not started.
- No human playtest has happened. No DualShock 3 hardware check has happened.
