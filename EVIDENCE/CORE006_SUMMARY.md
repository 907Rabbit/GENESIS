# GENESIS CORE-006 Cumulative Summary Report (Increment C)

CORE-006 is the survival and resources phase, started from the closed CORE-005 open world.

- **Latest Qualified Build**: G:\GENESIS\PLAYABLE\CORE006_C (546.17 MiB, -nodebuginfo)
- **Latest Executable SHA-256**: D436F5E095168959C567360204A9FBB7EABC73C00D11A516586AE43FC7FA052B
- **Protected Source Baselines**: **198/198 PASS** (0 violations)
- **Grayscale Purity**: **43/43 PASS** in the editor and packaged CORE-006-C runs (0 non-grayscale pixels)

| Increment | Key Additions | FPS | Build Path | Executable SHA-256 |
|---|---|---|---|---|
| **CORE-006-A** | Finite resource nodes RN-SCRAP-01, RN-STONE-01, RN-CELL-01; existing [K] | Packaged **237.3638 FPS** QUIET, EVIDENCE/CORE006_A/d3d12-packaged-final. Editor **220.3048 FPS** QUIET, EVIDENCE/CORE006_A/d3d12-editor-final. | CORE006_A | 77434E58EF48D1C9912667BA43C67E01B9DB1ACFFF06728DD5481FA626BAB4D9 |
| **CORE-006-B** | Grayscale inventory [I], stack selection [Y], drop [O], recover with [K], 6.0 kg carrying limit | Packaged **188.5565 FPS** QUIET, EVIDENCE/CORE006_B/d3d12-packaged. Editor **174.5913 FPS** CONTAMINATED, EVIDENCE/CORE006_B/d3d12-editor. | CORE006_B | 0C2C2AF265F8B9C80D23A5691569D149EF046FBD0F4C5FEAED15713EF4A14D71 |
| **CORE-006-C** | Versioned survival data in [F6/F7] exploration saves; CORE-005 saves load with default survival values; malformed survival data rejected without changing state; CORE saves stay separate | Packaged **192.7350 FPS** CONTAMINATED, EVIDENCE/CORE006_C/d3d12-packaged-final. Editor **168.1613 FPS** CONTAMINATED, EVIDENCE/CORE006_C/d3d12-editor. | CORE006_C | D436F5E095168959C567360204A9FBB7EABC73C00D11A516586AE43FC7FA052B |

## Controls and Notes
- [F6] saves exploration plus versioned survival data. [F7] loads it. No new keys.
- Binding audit: 34 mapped actions, 34 bound actions, 0 unbound, 0 key conflicts.
- Prior builds, including PLAYABLE\CORE006_A, PLAYABLE\CORE006_A_initial_unshipped and PLAYABLE\CORE006_B, are retained.
- Next increment: CORE-006-D, stamina and energy. Not started.
- No human playtest has happened. No DualShock 3 hardware check has happened.
