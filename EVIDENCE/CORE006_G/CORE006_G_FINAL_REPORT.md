# CORE-006-G Final Report

Survival settings, incapacitation recovery at Lab 01, and one automated expedition loop.

## Content
- Survival setting with two values: Simplified (default) and Disabled. New [F3] toggles it. [F3] is mapped in DefaultInput.ini as LabSurvivalMode, bound in GenesisLabCharacter, listed in the [F1] controls help, and covered by the binding audit.
- The setting persists in GenesisSurvivalSettings.sav. A missing file means Simplified.
- Disabled holds stamina, energy, warmth and hydration full, removes the depleted-energy slowdown and the sprint restriction, and never incapacitates the player, so CORE-005 exploration stays available.
- In Simplified, the player is incapacitated when energy is depleted and warmth or hydration is 0. Recovery returns the player to the Lab 01 entry and restores stamina, energy, warmth and hydration. Inventory, dropped piles, depleted nodes, the workbench and discoveries are kept, and the exploration save file is checked to be unchanged.
- Automated expedition check: leave Lab 01, collect a resource, manage energy and hydration, repair and craft, and return.
- CORE physics is unchanged.

## Qualification
- NullRHI: EVIDENCE/CORE006_G/nullrhi, QUALIFICATION PASS. All four CORE-006-G checks pass.
- Editor: EVIDENCE/CORE006_G/d3d12-editor-final, QUALIFICATION PASS. Editor FPS 50.8693, CONTAMINATED, below 65. Pre-run CPU mean 99.40%, max 100%, llama-server PID 26208 delta 186.641 s.
- Packaged: EVIDENCE/CORE006_G/d3d12-packaged-final, QUALIFICATION PASS. Packaged FPS 43.8020, CONTAMINATED, below 65. Pre-run CPU mean 99.27%, max 100%, llama-server PID 26208 delta 177.828 s.
- Packaged FPS retries, each with its own pre-run CPU telemetry, all CONTAMINATED and all QUALIFICATION PASS:
  - d3d12-packaged-retry2: 46.3686 FPS, CPU mean 99.81%, llama delta 153.906 s.
  - d3d12-packaged-retry3: 46.9515 FPS, CPU mean 99.72%, llama delta 139.781 s.
  - d3d12-packaged-retry4: 45.7411 FPS, CPU mean 99.25%, llama delta 201.938 s.
  - d3d12-packaged-retry5: 46.1038 FPS, CPU mean 99.56%, llama delta 161.172 s.
  - d3d12-packaged-retry6: 33.6966 FPS, CPU mean 98.77%, llama delta 213.594 s.
- Best packaged result: 46.9515 FPS (d3d12-packaged-retry3), CONTAMINATED.
- FPS gate: BLOCKED_BY_HOST_CONTAMINATION (not a pass). No packaged run reached the 65 FPS minimum. The host stayed at about 99% CPU, mostly llama-server plus other desktop processes, through every retry over about 30 minutes. llama-server was not touched.
- Host-load comparison: the unchanged CORE-006-F packaged executable, which measured 212.9177 FPS when qualified, was run under the same host load in EVIDENCE/CORE006_G/diag-packaged-F-under-load and measured 47.4520 FPS, CONTAMINATED (CPU mean 99.83%, llama delta 192.016 s). The low G numbers are consistent with host load; G is not a regression relative to F under the same load. This does not satisfy the 65 FPS gate. G needs a packaged measurement on a quieter host.
- Grayscale audit covers every PNG: editor 47/47 PASS, packaged 47/47 PASS, 0 violations.
- All retry screenshots also pass the grayscale audit: retries 2 through 6, 47/47 each; diagnostic F run, 46/46; 0 violations.
- Binding audit: 35 mapped actions, 35 bound actions, 0 unbound, 0 key conflicts.
- Canonical protected check: 198/198, 0 violations.

## Build
- PLAYABLE/CORE006_G, packaged with -nodebuginfo from the final source. 546.21 MiB. No PDB files.
- Executable SHA-256: F0789054F7E9CD71E6071F8DC77B8F101DE32DCBD0A6DAD207DEECC4BA40B797
- Pre-change snapshot: EVIDENCE/CORE006_G/PRECHANGE/CORE006_G_PRECHANGE.zip SHA-256 FD1C571EF0B5531C7505FA6CEF9F1908E088CCD1659EDC1F2DC50F732999961A
- Source was last modified at 2:33:16 AM PC time, before the NullRHI run (2:35 AM) and the editor run (2:45 AM).

## Classification
CORE-006-G functional qualification PASS. Packaged FPS gate BLOCKED_BY_HOST_CONTAMINATION (best 46.9515 FPS, CONTAMINATED, minimum 65).

No human playtest and no DualShock 3 hardware check.

