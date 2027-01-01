# CORE-006-F Final Report

Workbench repair and crafting.

## Content
- One broken workbench in Lab 01 at (120, -250).
- Existing [K] repairs it with 1 scrap metal when the player is beside it and is not loading a specimen. Specimen loading on the CORE rail keeps priority.
- After repair, existing [Y] selects a recipe while beside the repaired bench, and [K] crafts it.
- Insulation costs 1 scrap metal and 1 stone. While insulation is carried, polar cold exposure is halved.
- Purified water costs 1 stone and 1 energy cell. The recipe unlocks when a specimen is analyzed on the existing CORE rail. A crafted supply is consumed and restores hydration when hydration is below 40 away from the stream.
- A failed repair or craft changes nothing.
- Survival save version 4 stores the repaired state, water-recipe unlock, insulation count, purified-water count and selected recipe. Survival versions 1, 2 and 3 still load, with the workbench unrepaired.
- No new key. F1 notes that [Y] also selects a recipe and [K] also uses the workbench.
- CORE physics is unchanged.

## Qualification
- NullRHI: EVIDENCE/CORE006_F/nullrhi-final3, QUALIFICATION PASS.
- Editor: EVIDENCE/CORE006_F/d3d12-editor-final, QUALIFICATION PASS. Editor FPS 210.0942, CONTAMINATED. Pre-run CPU mean 79.78%, max 84.79%, llama-server PID 26208 delta 227.672 s.
- Packaged: EVIDENCE/CORE006_F/d3d12-packaged-final, QUALIFICATION PASS. Packaged FPS 212.9177, CONTAMINATED. Pre-run CPU mean 84.38%, max 85.98%, llama-server PID 26208 delta 234.266 s.
- Grayscale audit covers every PNG: editor 46/46 PASS, packaged 46/46 PASS, 0 violations.
- Binding audit: 34 mapped actions, 34 bound actions, 0 unbound, 0 key conflicts.
- Canonical protected check: 198/198, 0 violations.

## Build
- PLAYABLE/CORE006_F, packaged with -nodebuginfo from the final source. 546.20 MiB.
- Executable SHA-256: 40BFFC5D2EF36FBE4B30FACBC29C5B7916C856AAE091D5C544BAC029CFB84202
- Pre-change snapshot: EVIDENCE/CORE006_F/PRECHANGE/CORE006_F_PRECHANGE.zip SHA-256 35E8636C204471D272BC2D7B9173BBF79304FB67FE3493E08C2100D786D00F38

## Dropped-pile test
Pile visual spawning was disabled and the Far West Beacon survival-save shot was captured in EVIDENCE/CORE006_F/d3d12-editor-pile-disabled. The qualification then failed because the pile visual was missing, which confirms spawning was disabled. The nearly black rectangle below the inventory panel was still present. It is not the dropped pile visual. What it actually is was not identified quickly, and no further pile investigation was done. The CORE-006-E known-limitation note is unchanged. The disable was removed before the final source was packaged.

No human playtest and no DualShock 3 hardware check.
