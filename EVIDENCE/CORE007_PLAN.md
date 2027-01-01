# GENESIS CORE-007 Kickoff Plan — Scientific Systems

**Status**: Proposed plan only. No CORE-007 implementation has started.
**Baseline**: CORE-006-G (PLAYABLE/CORE006_G). CORE-006 is closed for content as CORE006_SURVIVAL_PASS_BOUNDED; the G packaged FPS gate (65 FPS) is still unmet because of host contamination and should be remeasured on a quiet host first.

## Goal

The gameplay roadmap describes CORE-007 as **Scientific systems: materials, chemistry, experimentation and technological progression**. Build on the CORE rail, the 18 specimens, the specimen catalog, survey logs and the CORE-006 workbench so that studying the world unlocks knowledge and new recipes.

## Existing systems to build on

- CORE rail in Lab 01: loads a specimen, measures its mass authoritatively, and already unlocks the purified-water recipe when a specimen is analyzed.
- 18 collectible specimens (1 or 2 kg) across 26 sites, [K] collection, [C] catalog, [J] survey logs.
- CORE-006 resources (scrap metal, stone, energy cells), inventory and carrying mass, workbench with insulation and purified-water recipes, survival saves version 1 through 4, and the [F3] survival setting.
- Time controls (pause, single-step) and the authoritative fixed-tick simulation.

## Bounded increments

| Increment | Scope | Acceptance |
|---|---|---|
| **CORE-007-A — Specimen analysis records** | Give each specimen a deterministic material profile (for example density class, hardness and conductivity class) derived from its stable ID and measured mass. Record analysis results when a specimen is analyzed on the CORE rail. | Analyzing the same specimen twice gives identical results; results match the authoritative rail mass; existing rail measurement checks still pass. |
| **CORE-007-B — Research journal** | Add a grayscale research journal listing analyzed specimens and discovered material properties. Prefer an existing key; any new key is mapped, bound, shown in [F1] and audited. | Journal shows exactly the analyzed specimens; overlay passes the grayscale audit; binding audit passes. |
| **CORE-007-C — Material reactions at the workbench** | Add a small bounded reaction table at the repaired workbench, such as combining two materials into one intermediate material. | Each reaction consumes exactly its inputs or changes nothing; inventory quantities are conserved. |
| **CORE-007-D — Experiment station** | Add one experiment station that uses the existing time controls to run a short deterministic experiment on a sample and record the outcome. | Same inputs and step count give the same outcome; pause and single-step behave as documented; CORE physics is unchanged. |
| **CORE-007-E — Technology progression** | Unlock a small set of recipes or tools from accumulated analysis and experiment results, for example a survey instrument upgrade. | Unlocks happen only when requirements are met; locked recipes cannot be crafted; failed attempts change nothing. |
| **CORE-007-F — Persistence and migration** | Save analysis records, journal entries, reaction products and unlocks in a new survival save version. | Round trip preserves all CORE-007 state; CORE-005 and CORE-006 saves still load with empty CORE-007 defaults; malformed data is rejected without changing state. |
| **CORE-007-G — Full scientific loop and closeout** | Qualify one loop: collect a specimen, analyze it, run an experiment, craft an unlocked item, save and reload. Then close out CORE-007 and draft the CORE-008 plan. | Full loop and all earlier regression checks pass; canonical 198/198; packaged FPS at least 65 with CPU telemetry recorded. |

## Rules for every increment

- One increment at a time. Keep changes in the gameplay layer and preserve all 198 protected CORE/R8/scheduler/Graphite files.
- Keep the graphite grayscale look. Run NullRHI, D3D12 editor and packaged qualification, the grayscale audit and the canonical check. Record CPU telemetry before FPS measurements and label contaminated runs honestly. Leave llama-server untouched.
- Package into a new PLAYABLE directory with -nodebuginfo, preserve prior builds, and keep C: above 15 GiB free. Push only from the clean push clone, without force-pushing and without builds or zips.
- Do not claim a human playtest or a DualShock 3 hardware check unless it actually occurs.

## Out of scope

Combat, NPCs and world intelligence (CORE-008), narrative, multiplayer, and any claim that simulated material behavior matches real-world chemistry.

