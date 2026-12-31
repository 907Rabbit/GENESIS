# GENESIS CORE-005-N Final Qualification Report — Performance & Culling Optimization Pass

## Summary Verdict
- **Protected Baselines (Canonical 198/198)**: **198/198 PASS** (0 violations)
- **NullRHI Qualification**: QUALIFICATION PASS
- **D3D12 Editor Qualification (Performance, QUIET host)**: QUALIFICATION PASS — **69.6508 FPS** (median 14.0241 ms, p95 17.4558 ms, max 27.6061 ms; pre-run CPU avg 12.38%, llama-server delta 0.109 s), **26/26 grayscale PASS** (0 violations)
- **D3D12 Packaged Qualification (Performance, QUIET host)**: QUALIFICATION PASS — **62.0347 FPS** (median 16.0702 ms, p95 19.1368 ms, max 23.3694 ms; pre-run CPU avg 16.09%, llama-server delta 0.156 s), **26/26 grayscale PASS** (0 violations)
- **Playable Build**: G:\GENESIS\PLAYABLE\CORE005_N (546.07 MiB, -nodebuginfo)
- **Executable SHA-256**: 1829F897D0F23B21468004EB4EC9DA6E6A13470A1EEE1A6CF7B455FB191681A5

## Root-Cause Diagnosis (CORE-005-M FPS Drop vs CORE-005-L)
- **Quiet-machine CORE-005-M packaged (d3d12-package-quiet)**: **57.5778 FPS** (median 17.2988 ms, p95 21.6897 ms; pre-run CPU avg 16.12%, llama-server delta 0.172 s).
- **Controlled A/B on untouched CORE-005-L executable (AFED6289...DEF0)**: Previously **102.23 FPS** at 10:15 PM (before llama-server started at 10:41 PM). Re-measured on the exact same quiet machine (CPU avg 10.61%, llama-server delta 0.094 s): **57.92 FPS** (median 16.90 ms, p95 22.44 ms). Under earlier active contention (11:25 PM): **48.50 FPS**.
- **Confirmed Root Cause**: Travis's resident llama-server process (PID 9432, Qwen4-35B-A3B-Uncensored-Q6_K.gguf --ctx-size 1048576, started 10:41 PM; untouched per policy) holds a massive unified RAM/iGPU memory footprint on DESKTOP-9BGF97S, reducing Intel Iris Xe graphics throughput from ~102 FPS to ~57.6–57.9 FPS even when CPU-idle (~10–16% CPU). CORE-005-M had **zero code regression** (57.58 FPS vs untouched L 57.92 FPS, within 0.6%).
- **CORE-005-N Gain**: Even with llama-server still resident, CORE-005-N lifts packaged FPS back above the 60 FPS floor to **62.0347 FPS** (and **69.6508 FPS** in Editor, +20.3% over untouched L under identical host state).

## Optimizations Applied in CORE-005-N (Zero New Features)
1. **HISM, Procedural Terrain, Label & Light Culling (GenesisOpenWorldBuilder.cpp)**:
   - Static HISM cull distance tightened 48000 -> 32000 cm (320 m), procedural field prop HISMs tightened to 18000 cm (180 m), ambient dust HISM culled at 6000 cm, 3D text labels culled at 7500 cm, point lights culled at 9000 cm, and far-corner procedural terrain chunks set to SetCachedMaxDrawDistance(32000.f) with bCastContactShadow = false.
   - Apex Panorama Overlook (+42.0 m) remains fully intact and functional.
2. **Surgical Performance Preset CVars (GenesisLabGameMode.cpp, native 1280x720 preserved)**:
   - Disabled expensive Iris Xe deferred passes in Performance mode (r.AmbientOcclusionLevels=0, r.DefaultFeature.AmbientOcclusion=0, r.DistanceFieldAO=0, r.SSR.Quality=0, r.Shadow.MaxCSMResolution=512, r.Shadow.CSM.MaxCascades=1, r.ContactShadows=0, r.VolumetricFog=0, r.VolumetricCloud=0, r.SkyAtmosphere.FastSkyLUT=1, r.SkyAtmosphere.SampleCountMax=8, r.DepthOfFieldQuality=0, r.LensFlareQuality=0, r.LightShaftQuality=0, r.EyeAdaptationQuality=0), while restoring full Quality preset settings on [F2].
