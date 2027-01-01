# GENESIS CORE-005-U Final Qualification Report - Vaulted Archive Reading Room (Site #21), Specimen #13 & Discovery Toast

## Summary Verdict
- **Canonical Protected Baselines**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance, CONTAMINATED)**: QUALIFICATION PASS - **224.7131 FPS** (median 4.4620 ms, p95 5.3338 ms, max 6.6372 ms; pre-run CPU avg 77.37%, llama-server PID 19404 present, delta 118.062 s), **33/33 grayscale PASS**
- **D3D12 Packaged Qualification (Performance, QUIET)**: QUALIFICATION PASS - **260.4604 FPS** (median 3.8398 ms, p95 4.4705 ms, max 4.9597 ms; pre-run CPU avg 4.24%, max 7.93%, llama-server PID 19404 present and idle, delta 0.062 s), **33/33 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_U (546.11 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: 49C6916B70AA6227496BF87C55BC4DC641F9FAC46D568075E3B073E376F7A59E
- **Pre-change snapshot**: EVIDENCE\CORE005_U\PRECHANGE\CORE005_U_PRECHANGE.zip SHA-256 844383923B8FE1E94F45AEDEA6132EEE52C2D262D5C5A6C3E4E07596E784B7D2

## New Features in CORE-005-U
1. **Site #21 - VAULTED ARCHIVE READING ROOM (+8000, +36000, Z = +5.0 m)**: north reading room inspired by the arched archive-stacks reference in C:\Users\antho\Pictures. Long floor, tall archive stacks with shelves on both sides, repeated vault ribs, reading tables, a north end arch, SURVEY LOG 21, and Specimen #13 READING ROOM FOLIO (1 kg). Qualification recorded sites 21/21 and collected Specimen #13.
2. **Discovery toast**: the first time the player enters a site radius, a sound-free banner shows the existing survey note, for example "Site surveyed: VAULTED ARCHIVE READING ROOM (21/21)", for 4.5 seconds. No new key was added.
3. **Binding audit**: mapped_actions=31 bound_actions=31 unbound=0 key_conflicts=0 progress_B=1. The contextual Jump/Exit controller share remains the only allowed share. No keyboard key is shared.

## Host Note
The first packaged measurement was CONTAMINATED (CPU 79.14%, llama-server delta 118.094 s) at 246.2087 FPS. Two later retry windows stayed contaminated (about 85% CPU). A later rerun was quiet: mean CPU 4.24%, max 7.93%, llama-server delta 0.062 s, and measured 260.4604 FPS. llama-server was left untouched. The >= 65 FPS packaged target is met.

No human playtest or DualShock 3 hardware check is claimed. RawInput remains enabled.
