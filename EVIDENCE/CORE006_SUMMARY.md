# GENESIS CORE-006 Cumulative Summary Report (Increment F)

CORE-006 is the survival and resources phase, started from the closed CORE-005 open world.

- **Latest Qualified Build**: G:\GENESIS\PLAYABLE\CORE006_F (546.20 MiB, -nodebuginfo)
- **Latest Executable SHA-256**: 40BFFC5D2EF36FBE4B30FACBC29C5B7916C856AAE091D5C544BAC029CFB84202
- **Protected Source Baselines**: **198/198 PASS** (0 violations)
- **Grayscale Purity**: **46/46 PASS** in the editor and packaged CORE-006-F runs (0 non-grayscale pixels)

| Increment | Key Additions | FPS | Build Path | Executable SHA-256 |
|---|---|---|---|---|
| **CORE-006-A** | Finite resource nodes | Packaged **237.3638 FPS** QUIET, EVIDENCE/CORE006_A/d3d12-packaged-final. Editor **220.3048 FPS** QUIET, EVIDENCE/CORE006_A/d3d12-editor-final. | CORE006_A | 77434E58EF48D1C9912667BA43C67E01B9DB1ACFFF06728DD5481FA626BAB4D9 |
| **CORE-006-B** | Inventory, carrying mass, drop and recover | Packaged **188.5565 FPS** QUIET, EVIDENCE/CORE006_B/d3d12-packaged. Editor **174.5913 FPS** CONTAMINATED, EVIDENCE/CORE006_B/d3d12-editor. | CORE006_B | 0C2C2AF265F8B9C80D23A5691569D149EF046FBD0F4C5FEAED15713EF4A14D71 |
| **CORE-006-C** | Versioned survival persistence and CORE-005 save migration | Packaged **192.7350 FPS** CONTAMINATED, EVIDENCE/CORE006_C/d3d12-packaged-final. Editor **168.1613 FPS** CONTAMINATED, EVIDENCE/CORE006_C/d3d12-editor. | CORE006_C | D436F5E095168959C567360204A9FBB7EABC73C00D11A516586AE43FC7FA052B |
| **CORE-006-D** | Stamina for sprinting and a rechargeable energy reserve | Packaged **177.3653 FPS** CONTAMINATED, EVIDENCE/CORE006_D/d3d12-packaged. Editor **167.5045 FPS** CONTAMINATED, EVIDENCE/CORE006_D/d3d12-editor. | CORE006_D | 057C217BCB1E07793BE81A6CC30D4AF467403EFE66CAD01FCCBFD33F9C48BF17 |
| **CORE-006-E** | Cold exposure, shelter recovery, hydration, survival clock | Packaged **249.4704 FPS** QUIET, EVIDENCE/CORE006_E/d3d12-packaged-final. Editor **228.2318 FPS** QUIET, EVIDENCE/CORE006_E/d3d12-editor-final. | CORE006_E | AFC36CF625FFAAFBB7B8E3975B156722B93AFFF34EA02E6BFAB421FFDBD83E63 |
| **CORE-006-F** | Workbench repair, insulation and purified water | Packaged **212.9177 FPS** CONTAMINATED, EVIDENCE/CORE006_F/d3d12-packaged-final. Editor **210.0942 FPS** CONTAMINATED, EVIDENCE/CORE006_F/d3d12-editor-final. | CORE006_F | 40BFFC5D2EF36FBE4B30FACBC29C5B7916C856AAE091D5C544BAC029CFB84202 |

## Controls and Notes
- No new keys. Beside the Lab 01 workbench, [K] repairs or crafts and [Y] selects a recipe after repair.
- Binding audit: 34 mapped actions, 34 bound actions, 0 unbound, 0 key conflicts.
- Survival version 4 persists the workbench. Older survival saves still load.
- Dropped-pile test: with pile visuals disabled, the Far West Beacon black rectangle remained, so it is not the dropped pile visual.
- Prior builds are retained.
- Next increment: CORE-006-G, not started.
- No human playtest has happened. No DualShock 3 hardware check has happened.
