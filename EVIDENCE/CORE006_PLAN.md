# GENESIS CORE-006 Kickoff Plan — Survival and Resources

**Status**: Proposed plan only. No CORE-006 implementation has started.
**Baseline**: CORE-005-Z (4525b90), closed as CORE005_OPEN_WORLD_PASS_BOUNDED.

## Goal

Turn exploration of the existing world into a short, repeatable expedition: recover resources, manage carried mass and energy, respond to environmental conditions, and return to Lab 01 to repair a workbench and craft useful supplies.

The gameplay development roadmap places this phase immediately after CORE-005 world and exploration. It defines **CORE-006 — Survival and resources** as resource acquisition, inventory, energy and environmental conditions. CORE-007 scientific systems follows it. That roadmap was presented as a recommended progression, not a frozen specification; it is recorded in the local development history at C:\Users\antho\Desktop\pasted-text.txt. The corresponding tracked repository gate is **GN-006 Inventory — Resources, salvage and persistence** (DESIGN\ConceptLibrary\GENESIS-V0.4-Source.txt, section 24).

## Background

- **Directive history**: The repository's early directives (DOCUMENTATION\Codex-GN000-GN001-Implementation-Prompt.md and DOCUMENTATION\Development-Gates.md) established a gated sequence: foundation and graphite rendering first, then first-person interaction, engineering and later inventory. EVIDENCE\CORE004_A\CORE004_A_FINAL_REPORT.md records the first playable laboratory (6dc511a). The CORE-005 commit history from A (7ccd71c) through Z (4525b90) records bounded increments, canonical baseline checks and automated evidence. The local directive history shows the same progression from deterministic physics and scheduling through the Unreal bridge to gameplay, and deferred advanced survival systems during CORE-004-A.
- **Design**: DESIGN\Constitution\V0.4.md describes the first player-facing slice as recovering resources and repairing a workbench, later assembling a dimensional projector. Knowledge is the primary progression system, and players are not restricted to a profession. V0.4 makes survival requirements and environmental hazards configurable.
- **Existing systems**: 26 sites across chunk-streamed terrain and graphite biomes, including Mountain Stream Crossing, Basalt Cavern Grotto, North Polar Relay Tower and Rocket Fuel Depot; 18 collectible specimens weighing 1 or 2 kg, with [K] collection and CORE rail loading and the [C] specimen catalog; 26 survey-terminal logs [J]; waypoints, map and fast travel; atmosphere presets; the visual-only sun cycle [L]; time controls; and [F6/F7] exploration save/load, separate from authoritative CORE saves.
- **Gaps**: Current gameplay collects and catalogs specimens, but has no general resource inventory, player energy model, environmental exposure model or repair workbench.

## Bounded increments

| Increment | Scope | Acceptance |
|---|---|---|
| **CORE-006-A — Resource nodes** | Add three resources (scrap metal, stone and energy cells) as finite nodes at existing sites, such as Collapsed Stack Alley, Mountain Stream Crossing and Rocket Fuel Depot. Use stable node IDs and leave the 18 research specimens unchanged. | Collecting a node grants its resource exactly once; depleted nodes stay depleted; specimen collection and CORE rail loading still pass. |
| **CORE-006-B — Inventory and carrying mass** | Add a grayscale inventory with stackable resources, a carrying-mass limit, and drop and recover actions. Keep research specimen status separate. | Pickup, drop and recovery conserve quantities; over-capacity pickups are rejected without changes; the overlay passes the grayscale audit. |
| **CORE-006-C — Persistence and migration** | Add versioned survival data to [F6/F7] exploration saves. Load CORE-005 saves with default survival values and reject malformed data without changing current state. | Save/load preserves inventory and depleted nodes; a CORE-005 save loads correctly; authoritative CORE saves remain separate. |
| **CORE-006-D — Stamina and energy** | Add simplified stamina for sprinting and a rechargeable energy reserve. Recharge at Lab 01, or at the surveyed Rocket Fuel Depot or North Polar Relay Tower, using energy cells. | Changes are bounded and frame-rate independent; pause and reset behavior is documented; depleted energy slows the player without deleting progress. |
| **CORE-006-E — Environmental conditions** | Add simplified cold exposure at North Polar Relay Tower, recovery inside selected existing shelters, and hydration with a water source at Mountain Stream Crossing. Use an explicit survival clock and keep [L] visual-only. | Deterministic tests cover exposed, sheltered and recovered states; values remain bounded; HUD warnings are grayscale. |
| **CORE-006-F — Workbench repair and crafting** | Add one broken workbench at Lab 01. Repair it with salvage, then enable two recipes: insulation and a purified-water supply. Unlock one recipe by analyzing a specimen on the existing CORE rail. | Each transaction consumes exactly the required resources or changes nothing; repaired state and unlocked recipes persist; CORE physics is unchanged. |
| **CORE-006-G — Settings, recovery and full loop** | Add disabled and simplified survival settings, with simplified as the default. Add recovery at Lab 01 when the player is incapacitated. Qualify one expedition from Lab 01 into the world and back. | Disabled mode preserves CORE-005 exploration; recovery keeps saved progress; the full loop and all CORE-005 regression checks pass. |

## Rules for every increment

- Implement one increment at a time and stop for review before the next. Keep changes in the gameplay layer and preserve all 198 protected CORE/R8/scheduler/Graphite files.
- Prefer existing controls. Put any new key in DefaultInput.ini, bind it in character code, show it in [F1], and cover it with the binding audit. Extend later persistence within each increment that adds state.
- Write qualification checks that tolerate later additions, following the CORE-005-Z fix for hard-coded nearest-site expectations.
- Run NullRHI, D3D12 editor and packaged qualification, the grayscale audit and the canonical 198/198 check. Record CPU telemetry before each FPS measurement; packaged performance must be at least 65 FPS. If the host is not quiet after about five minutes, measure anyway and label the run CONTAMINATED with maximum CPU and llama-server delta. Leave llama-server untouched.
- Package into a new G:\GENESIS\PLAYABLE\CORE006_<X> directory with -nodebuginfo, preserve prior builds, and keep C: above 15 GiB free. Push only from the clean push clone, without force-pushing and without builds or zips.
- Do not claim a human playtest or a DualShock 3 hardware check unless it actually occurs. Neither has happened for CORE-005. A human playtest of CORE005_Z would be useful before or during CORE-006-A.

## Out of scope

Combat, NPCs, detailed anatomy and injury, offline progression, dimensional doors, full construction and multiplayer. The dimensional projector is deferred beyond this phase.
