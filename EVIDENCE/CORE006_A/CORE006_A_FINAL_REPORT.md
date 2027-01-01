# GENESIS CORE-006-A Final Qualification Report - Resource Nodes

## Summary Verdict
- **Classification**: CORE006_A_RESOURCE_NODES_PASS_BOUNDED
- **Canonical Protected Baselines**: **198/198 PASS** (0 violations)
- **NullRHI Qualification** (nullrhi-final): QUALIFICATION PASS (125 checks passed, 0 failed)
- **D3D12 Editor Qualification**, qualifying run **EVIDENCE/CORE006_A/d3d12-editor-final**: QUALIFICATION PASS - **220.3048 FPS**, QUIET (mean CPU 6.04%, max CPU 8.55%, llama-server delta 0.266 s). Frame samples=300 mean_fps=220.3048 median_ms=4.4386 p95_ms=5.9117 max_ms=7.5826. Grayscale 41/41 PASS.
- **D3D12 Packaged Qualification**, qualifying run **EVIDENCE/CORE006_A/d3d12-packaged-final**: QUALIFICATION PASS - **237.3638 FPS**, QUIET (mean CPU 7.13%, max CPU 12.29%, llama-server delta 1.281 s). Frame samples=300 mean_fps=237.3638 median_ms=4.0314 p95_ms=4.9169 max_ms=18.1743. Grayscale 41/41 PASS.
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE006_A (546.14 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: 77434E58EF48D1C9912667BA43C67E01B9DB1ACFFF06728DD5481FA626BAB4D9
- **Pre-change snapshot**: EVIDENCE\CORE006_A\PRECHANGE\CORE006_A_PRECHANGE.zip, SHA-256 383C6B9A659E369D2E674EB47FBF8A187598B6656DAF42AEC3510F9BCCA5911E

## Content
| Stable ID | Resource | Existing site | Node position (cm) | Yield |
|---|---|---|---|---:|
| RN-SCRAP-01 | Scrap metal | Collapsed Stack Alley | (46000, 25800) | 1 |
| RN-STONE-01 | Stone | Mountain Stream Crossing, west bank | (7220, -38200) | 1 |
| RN-CELL-01 | Energy cells | Rocket Fuel Depot | (-29300, 40600) | 1 |

Each node is finite and grants its resource once. A second collection attempt is rejected and leaves the count unchanged. The interaction message and the existing [B] survey progress overlay show a minimal count of scrap metal, stone and energy cells. There is no inventory or carrying-mass system in this increment; those remain CORE-006-B.

**Controls**: Existing [K] is reused. Lab 01 and Field Pad 02 CORE rail loading keep first priority. Within 22 m of a research specimen, [K] keeps its existing specimen behavior. Only when no specimen is within 22 m does [K] collect a resource node within 9 m. No new key was added, and DefaultInput.ini is unchanged. [F1] describes the resource use of [K].

## Specimens and CORE Rail
The 18 research specimen definitions and the specimen lookup, collection and restored-state code are unchanged from the pre-change snapshot. In all three final runs, the existing specimen checks passed, including CORE-005-K: a 2 kg specimen collected and measured on the authoritative CORE rail. Collecting resources did not change the collected-specimen count (13/18 at the end of the scripted route) or the measured-specimen count (1).

## Binding Audit
InputBindingAudit mapped_actions=31 bound_actions=31 input_component=1 unbound=0 [] key_conflicts=0 [] contextual_jump_exit_shares=2 sun_L=1 sun_N=0 step_N=1 progress_B=1

## Editor Runs
The qualifying editor directory is **EVIDENCE/CORE006_A/d3d12-editor-final**. All other editor directories are retained locally and are **superseded**.

| Directory | Result | FPS | Disposition |
|---|---|---:|---|
| d3d12-editor | PASS | 211.5275 | Superseded. Initial layout and packaging version; resource nodes were not visible in its screenshots. |
| d3d12-editor-v2 | PASS | 224.7336 | Superseded. Camera adjustment; 224.7336 FPS recorded here was an editor run, not the packaged run. |
| d3d12-editor-v3 | PASS | 225.8454 | Superseded. Further camera adjustment. |
| d3d12-editor-v4 | PASS | 217.6937 | Superseded. Node placement and size adjustment. |
| d3d12-editor-v5 | PASS | 218.6542 | Superseded. Energy cell placement trial. |
| d3d12-editor-v6 | PASS | 211.7651 | Superseded. Camera adjustment. |
| d3d12-editor-v7 | PASS | 221.0779 | Superseded. Functional check of the final source without pre-run CPU telemetry; final editor measurement followed. |
| **d3d12-editor-final** | **PASS** | **220.3048** | **Qualifying editor run**, final source. |

The first package was built before the node placement and camera adjustments. It is retained, not shipped, as G:\GENESIS\PLAYABLE\CORE006_A_initial_unshipped (SHA-256 88AB790C1A7BC957C5D9445CDADB2196B478DC7526002939225985B2976E72F6). Its superseded packaged run, **d3d12-packaged**, passed at **229.2623 FPS**, CONTAMINATED (mean CPU 79.23%, max CPU 81.3%, llama-server delta 119.625 s). Because the source had changed afterward, the final source was repackaged and requalified. The initial **nullrhi** directory belongs to that earlier version and is also superseded by **nullrhi-final**.

## Limitations
- Depleted resource nodes and resource counts persist for the current session, including across terrain streaming. Saving them with [F6/F7] is planned for CORE-006-C. The exploration save format is unchanged.
- Node meshes remain visible after depletion; the interaction message and [B] overlay report the depleted state.
- llama-server was left untouched.
- No human playtest has happened. No DualShock 3 hardware check has happened.
