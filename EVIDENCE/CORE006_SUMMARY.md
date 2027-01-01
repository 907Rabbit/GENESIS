# GENESIS CORE-006 Cumulative Summary Report (Increment G, phase closeout)

CORE-006 is the survival and resources phase, started from the closed CORE-005 open world.

- **Latest Build**: G:\GENESIS\PLAYABLE\CORE006_G (546.21 MiB, -nodebuginfo)
- **Latest Executable SHA-256**: F0789054F7E9CD71E6071F8DC77B8F101DE32DCBD0A6DAD207DEECC4BA40B797
- **Protected Source Baselines**: **198/198 PASS** (0 violations)
- **Grayscale Purity**: **47/47 PASS** in the editor and packaged CORE-006-G runs (0 non-grayscale pixels)
- **CORE-006-G FPS gate**: **BLOCKED_BY_HOST_CONTAMINATION.** Best packaged result 46.9515 FPS, CONTAMINATED, below the 65 FPS minimum.

| Increment | Key Additions | FPS | Build Path | Executable SHA-256 |
|---|---|---|---|---|
| **CORE-006-A** | Finite resource nodes | Packaged **237.3638 FPS** QUIET, EVIDENCE/CORE006_A/d3d12-packaged-final. Editor **220.3048 FPS** QUIET, EVIDENCE/CORE006_A/d3d12-editor-final. | CORE006_A | 77434E58EF48D1C9912667BA43C67E01B9DB1ACFFF06728DD5481FA626BAB4D9 |
| **CORE-006-B** | Inventory, carrying mass, drop and recover | Packaged **188.5565 FPS** QUIET, EVIDENCE/CORE006_B/d3d12-packaged. Editor **174.5913 FPS** CONTAMINATED, EVIDENCE/CORE006_B/d3d12-editor. | CORE006_B | 0C2C2AF265F8B9C80D23A5691569D149EF046FBD0F4C5FEAED15713EF4A14D71 |
| **CORE-006-C** | Versioned survival persistence and CORE-005 save migration | Packaged **192.7350 FPS** CONTAMINATED, EVIDENCE/CORE006_C/d3d12-packaged-final. Editor **168.1613 FPS** CONTAMINATED, EVIDENCE/CORE006_C/d3d12-editor. | CORE006_C | D436F5E095168959C567360204A9FBB7EABC73C00D11A516586AE43FC7FA052B |
| **CORE-006-D** | Stamina for sprinting and a rechargeable energy reserve | Packaged **177.3653 FPS** CONTAMINATED, EVIDENCE/CORE006_D/d3d12-packaged. Editor **167.5045 FPS** CONTAMINATED, EVIDENCE/CORE006_D/d3d12-editor. | CORE006_D | 057C217BCB1E07793BE81A6CC30D4AF467403EFE66CAD01FCCBFD33F9C48BF17 |
| **CORE-006-E** | Cold exposure, shelter recovery, hydration, survival clock | Packaged **249.4704 FPS** QUIET, EVIDENCE/CORE006_E/d3d12-packaged-final. Editor **228.2318 FPS** QUIET, EVIDENCE/CORE006_E/d3d12-editor-final. | CORE006_E | AFC36CF625FFAAFBB7B8E3975B156722B93AFFF34EA02E6BFAB421FFDBD83E63 |
| **CORE-006-F** | Workbench repair, insulation and purified water | Packaged **212.9177 FPS** CONTAMINATED, EVIDENCE/CORE006_F/d3d12-packaged-final. Editor **210.0942 FPS** CONTAMINATED, EVIDENCE/CORE006_F/d3d12-editor-final. | CORE006_F | 40BFFC5D2EF36FBE4B30FACBC29C5B7916C856AAE091D5C544BAC029CFB84202 |
| **CORE-006-G** | Survival setting (Simplified/Disabled) on [F3], Lab 01 recovery after incapacitation, automated expedition loop | Packaged best **46.9515 FPS** CONTAMINATED, below 65, EVIDENCE/CORE006_G/d3d12-packaged-retry3. First packaged run 43.8020 FPS CONTAMINATED, EVIDENCE/CORE006_G/d3d12-packaged-final. Editor **50.8693 FPS** CONTAMINATED, EVIDENCE/CORE006_G/d3d12-editor-final. | CORE006_G | F0789054F7E9CD71E6071F8DC77B8F101DE32DCBD0A6DAD207DEECC4BA40B797 |

## Controls and Notes
- New key in G: [F3] toggles the survival setting between Simplified and Disabled. It is mapped, bound, shown in [F1] and covered by the binding audit.
- Binding audit: 35 mapped actions, 35 bound actions, 0 unbound, 0 key conflicts.
- The survival setting persists in GenesisSurvivalSettings.sav. Survival saves from versions 1 through 4 still load.
- Prior builds are retained.
- No human playtest has happened. No DualShock 3 hardware check has happened.

## Final Closure

- **CORE-006 content is complete at G**: finite resource nodes, inventory with carrying mass, versioned survival persistence, stamina and energy, environmental conditions, workbench repair and crafting, survival settings, incapacitation recovery and a full automated expedition loop.
- **Functional qualification**: CORE-006-G NullRHI, D3D12 editor and packaged runs all report QUALIFICATION PASS, including all four CORE-006-G checks and the CORE-005 and CORE-006-A through F regression checks.
- **Performance gate not met for G**: six packaged measurements between 3:32 AM and 4:23 AM PC time ranged from 33.6966 to 46.9515 FPS, all CONTAMINATED, with host CPU around 99% (llama-server PID 26208 busy, plus other desktop processes). The unchanged CORE-006-F packaged executable, previously 212.9177 FPS, measured 47.4520 FPS under the same load (EVIDENCE/CORE006_G/diag-packaged-F-under-load), which points to host load rather than a G regression. That comparison does not satisfy the gate. G still needs a packaged FPS measurement of at least 65 on a quieter host. llama-server was not touched.
- **Known limitation carried from E/F**: the nearly black rectangle in the Far West Beacon survival-save shot is not the dropped pile visual; its cause is unidentified.
- **Portable export**: G:\GENESIS\EXPORTS\GENESIS_CORE006_PORTABLE.zip covers CORE-006 A through G plus the earlier source and evidence. It is local and not committed.
- **Human testing**: No human playtest has happened. No DualShock 3 hardware check has happened.
- **Next phase**: EVIDENCE\CORE007_PLAN.md proposes scientific systems. It is planning only.

- **Scope**: this closeout covers CORE-006-A through CORE-006-G.

**Final classification**: **CORE006_SURVIVAL_PASS_BOUNDED**, with the caveat that the CORE-006-G packaged FPS gate is **BLOCKED_BY_HOST_CONTAMINATION** (best 46.9515 FPS CONTAMINATED; 65 FPS minimum not met).

