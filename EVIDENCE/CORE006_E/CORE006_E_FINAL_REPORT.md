# CORE-006-E Final Report

Environmental conditions.

## Content
- Simplified cold exposure at North Polar Relay Tower. Warmth falls while the player is in the polar zone and outside a shelter.
- Recovery inside selected existing shelters: Lab 01 interior and the Field Station 02 shelter.
- Hydration falls over time and recovers at Mountain Stream Crossing.
- Explicit survival clock. It advances with simulation time while not paused. [L] remains visual-only and does not drive the clock.
- Deterministic checks cover EXPOSED, SHELTERED and RECOVERED.
- Warmth and hydration stay in 0..100. HUD warnings COLD and LOW WATER are grayscale.
- Survival save version 3 stores the survival clock, warmth and hydration. Survival versions 1 and 2, and CORE-005 v1 exploration saves, still load with default environment values.
- Separate polar-tower energy recharge test: surveyed North Polar Relay Tower recharged energy from 20.00 to 47.00 and spent energy cells 1 -> 0.

## Qualification
- NullRHI: EVIDENCE/CORE006_E/nullrhi-ship, QUALIFICATION PASS.
- Editor: EVIDENCE/CORE006_E/d3d12-editor-final, QUALIFICATION PASS. Editor FPS 228.2318, QUIET. Pre-run CPU mean 3.30%, max 4.96%, llama-server PID 26208 delta 0.078 s.
- Packaged: EVIDENCE/CORE006_E/d3d12-packaged-final, QUALIFICATION PASS. Packaged FPS 249.4704, QUIET. Pre-run CPU mean 3.51%, max 7.11%, llama-server PID 26208 delta 0.047 s.
- Grayscale audit covers every PNG in each run: editor 45/45 PASS, packaged 45/45 PASS, 0 violations.
- Binding audit: 34 mapped actions, 34 bound actions, 0 unbound, 0 key conflicts. No new key.
- Canonical protected check: 198/198, 0 violations.

## Build
- PLAYABLE/CORE006_E, packaged with -nodebuginfo from the final source. 546.19 MiB.
- Executable SHA-256: AFC36CF625FFAAFBB7B8E3975B156722B93AFFF34EA02E6BFAB421FFDBD83E63
- Pre-change snapshot: EVIDENCE/CORE006_E/PRECHANGE/CORE006_E_PRECHANGE.zip SHA-256 FE92917E7DA56E42B79D6C3E3C1F35D07E2BE9DF19D2A297AF1FB6D40EB3FED8
- Prior playable builds were left in place.

## Dropped-pile outcome
Known limitation: dropped piles were not confirmed to read as clearly visible grayscale graphite objects.

The shipped pile visual is a deferred AStaticMeshActor, Static mobility, with the existing lit MI_Graphite_Concrete material, no shadow, and the same distance-field flags as the visible world boxes. Qualification confirms that material and Static mobility. The packaged survival-save capture at Far West Beacon still shows a nearly black rectangle below the inventory panel.

Tried, and not kept:
- Static mobility on the original steel pile.
- A hierarchical instanced mesh, including concrete and the engine basic shape material.
- Raising or moving the pile in front of the camera.
- An emissive engine material.
- Looking down with the inventory closed.

A later look-down capture showed a large black box. A hide-the-visual run did not compile, because unreachable code after an early return is an error, so that run still used the previous binary and did not prove whether the black box is the pile. Diagnostic offsets, logs, hidden visuals, and the closed-inventory camera change were removed before packaging.

Superseded diagnostic directories, not qualification evidence:
- EVIDENCE/CORE006_E/d3d12-editor-pile-ahead
- EVIDENCE/CORE006_E/d3d12-editor-pile-basicmat
- EVIDENCE/CORE006_E/d3d12-editor-pile-bounds
- EVIDENCE/CORE006_E/d3d12-editor-pile-emissive
- EVIDENCE/CORE006_E/d3d12-editor-pile-hidden
- EVIDENCE/CORE006_E/d3d12-editor-pile-hism
- EVIDENCE/CORE006_E/d3d12-editor-pile-log
- EVIDENCE/CORE006_E/d3d12-editor-pile-openview
- EVIDENCE/CORE006_E/d3d12-editor-pile-placed
- EVIDENCE/CORE006_E/d3d12-editor-pile-raised
- EVIDENCE/CORE006_E/d3d12-editor-pile-clean
- EVIDENCE/CORE006_E/d3d12-editor-pile-lookdown
- EVIDENCE/CORE006_E/d3d12-editor-pile-look28
- EVIDENCE/CORE006_E/d3d12-editor-pile-hide2
- EVIDENCE/CORE006_E/nullrhi
- EVIDENCE/CORE006_E/nullrhi-final
- EVIDENCE/CORE006_E/nullrhi-clean
- EVIDENCE/CORE006_E/d3d12-editor

No human playtest and no DualShock 3 hardware check.
