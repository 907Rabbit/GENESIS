# GENESIS CORE-005-W Final Qualification Report - Terraced Specimen Laboratory (Site #23), Specimen #15 & Nearest Unsurveyed Site

## Summary Verdict
- **Canonical Protected Baselines**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance, QUIET)**: QUALIFICATION PASS - **170.2408 FPS** (median 5.7455 ms, p95 7.7483 ms, max 9.9983 ms; pre-run CPU avg 2.57%, max 4.12%, llama-server PID 19404 present and idle, delta 0.062 s), **35/35 grayscale PASS**
- **D3D12 Packaged Qualification (Performance, CONTAMINATED)**: QUALIFICATION PASS - **186.2400 FPS** (median 5.3596 ms, p95 6.6154 ms, max 8.2334 ms; pre-run CPU avg 80.24%, max 88.12%, llama-server PID 19404 present, delta 118.625 s), **35/35 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_W (546.12 MiB, -nodebuginfo, no PDB)
- **Executable SHA-256**: AB0A88E9BFB0708AD173348B43229903B3CB6370CC3087A788D75742147D5558
- **Pre-change snapshot**: EVIDENCE\CORE005_W\PRECHANGE\CORE005_W_PRECHANGE.zip SHA-256 D11F34644F37E37BF1EEDBB0C80C2623A8F2471D2A18E8D52A2C43CFB5955015

## New Features in CORE-005-W
1. **Site #23 - TERRACED SPECIMEN LABORATORY (-46000, -14000, Z = +6.0 m)**: southwest laboratory inspired by the laboratory sketch with stairs, benches and bookshelves in C:\Users\antho\Pictures. Floor, side and rear walls, a central stair rising to a north gallery, work benches on both sides, bookshelf stacks, SURVEY LOG 23, and Specimen #15 LABORATORY SAMPLE SLIDE (1 kg). Qualification recorded sites 23/23 and collected Specimen #15. [U] selects this site while it is undiscovered.
2. **Nearest unsurveyed site on [B]**: the existing survey progress summary now shows the nearest unsurveyed site and its distance. No new key was added. Before site 23, qualification recorded "NEAREST UNSURVEYED: TERRACED SPECIMEN LABORATORY  885 m". After site 23 it recorded "NEAREST UNSURVEYED: NONE".
3. **Binding audit**: mapped_actions=31 bound_actions=31 unbound=0 key_conflicts=0 progress_B=1. The contextual Jump/Exit controller share remains the only allowed share. DefaultInput.ini was not changed.

## Host Note
The packaged measurement retried for about 5 minutes. llama-server stayed busy, so the packaged run is labeled CONTAMINATED: mean CPU 80.24%, max 88.12%, llama-server delta 118.625 s. It measured 186.2400 FPS, above the 65 FPS target. llama-server was left untouched.

No human playtest or DualShock 3 hardware check is claimed. RawInput remains enabled.
