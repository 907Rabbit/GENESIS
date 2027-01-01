# GENESIS CORE-005-V Final Qualification Report - Annular Control Gallery (Site #22), Specimen #14 & Route Breadcrumb

## Summary Verdict
- **Canonical Protected Baselines**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance, CONTAMINATED)**: QUALIFICATION PASS - **217.6718 FPS** (median 4.5490 ms, p95 5.8477 ms, max 6.8483 ms; pre-run CPU avg 85.96%, max 88.12%, llama-server PID 19404 present, delta 117.922 s), **34/34 grayscale PASS**
- **D3D12 Packaged Qualification (Performance, CONTAMINATED)**: QUALIFICATION PASS - **225.6070 FPS** (median 4.3619 ms, p95 5.5375 ms, max 6.4418 ms; pre-run CPU avg 83.63%, max 85.43%, llama-server PID 19404 present, delta 127.875 s), **34/34 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_V (546.12 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: 131D2F834F5F11F9F639E34629CF367DFEF5E31DF29B38FA09C2E3A1AE73BDC5
- **Pre-change snapshot**: EVIDENCE\CORE005_V\PRECHANGE\CORE005_V_PRECHANGE.zip SHA-256 DCBF5301042E5337811945F1041FB0F23364A9820FD38D3E2A57D546998B933C

## New Features in CORE-005-V
1. **Site #22 - ANNULAR CONTROL GALLERY (+42000, -22000, Z = +4.0 m)**: southeast circular control room inspired by the circular control-room reference in C:\Users\antho\Pictures (including the Screenshots folder; the 2D3D folder is charts). Circular floor, outer drum wall with a south entrance, upper gallery ring, ring of operator consoles, suspended central core, SURVEY LOG 22, and Specimen #14 CONTROL GALLERY CORE SAMPLE (1 kg). Qualification recorded sites 22/22 and collected Specimen #14. [U] selects this site while it is undiscovered.
2. **Route breadcrumb**: while outdoors, a trail of achromatic markers is drawn from the player toward the active waypoint. No new key was added. Qualification recorded waypoint 21 and breadcrumb=1 at the gallery.
3. **Binding audit**: mapped_actions=31 bound_actions=31 unbound=0 key_conflicts=0 progress_B=1. The contextual Jump/Exit controller share remains the only allowed share. No keyboard key is shared. DefaultInput.ini was not changed.

## Host Note
Packaged measurement waited through about 5 minutes of retries. llama-server stayed busy (mean CPU 83.63%, max 85.43%, llama-server delta 127.875 s), so the packaged run is labeled CONTAMINATED. It measured 225.6070 FPS, above the 65 FPS target. llama-server was left untouched. The package was built at 6:53 PM AKST, after the V source edits at 6:42 PM AKST, and the packaged executable contains the V site, specimen, and breadcrumb strings.

No human playtest or DualShock 3 hardware check is claimed. RawInput remains enabled.
