# GENESIS CORE-004-A Final Closure Report

- **Classification**: `CORE004_A_FIRST_PLAYABLE_PASS_BOUNDED`
- **Closure Timestamp (PC local)**: 2026-12-30 20:20:01 -0900
- **Project Root**: `G:\GENESIS`
- **Unreal Project**: `G:\GENESIS\ENGINE\Unreal\GenesisBenchmark\GenesisBenchmark.uproject` (UE 5.8)
- **Playable Build (separate, unmodified)**: `G:\GENESIS\PLAYABLE\CORE004_A`

## 1. Baseline & Protected-Source Integrity

- **Baseline Archive**: `G:\GENESIS\EXPORTS\GENESIS_CORE003E_2_B3_PORTABLE.zip` (3,285,162 bytes; SHA-256 `4E168A23ED6CF33FBEEC3E9949E61DFD46D1D029BD68C6328538A41E18747F0F`; manifest 331/331)
- **Protected-Source Verification**: **198 / 198 PASS** (`PROTECTED_SOURCE_COMPARISON.csv`). Zero modifications to frozen CORE mathematical sources, canonical R8, frozen scheduler, or protected GenesisGraphite baseline assets.
- **Historical Limitation Retained**: The historical `GenesisGraphite` provenance limitation documented in `CORE003E_2_B3/KNOWN_LIMITATIONS.md` remains retained unchanged.

## 2. Implementation Summary

- Dedicated gameplay layer under `Source/GenesisBenchmark/Gameplay/`: `GenesisLabGameMode`, `GenesisLabCharacter`, `GenesisLabHUD`, `GenesisLabDualShock3`, `GenesisLabQualification`.
- Runtime laboratory construction in `/Engine/Maps/Entry` (`GlobalDefaultGameMode=GenesisLabGameMode`).
- Keyboard/mouse, XInput `Gamepad_*`, and DualShock 3 `GenericUSBController_*` bindings in `Config/DefaultInput.ini`.
- Authoritative physics proxies have Unreal Chaos simulation disabled; physical state changes pass through `AGenesisSimulationHost`. Player locomotion uses ordinary Unreal `ACharacter` navigation.

## 3. Qualification Results (Final Runs)

| Run | Target | Verdict | Key Measurements | Grayscale Audit |
| --- | --- | --- | --- | --- |
| `nullrhi-ps3` | Editor `-nullrhi` (`UnrealEditor-Cmd.exe`) | **QUALIFICATION PASS** | 1 kg + 1 N*s -> `+1.000 m/s`; 2 kg + 1 N*s -> `+0.500 m/s`; travel limit `10.7985 m` at `+1.500 m/s`; deterministic save/restore PASS; malformed save rejected; teardown `released=1 stale_lease_rejected=1` | N/A (`-nullrhi`) |
| `d3d12-editor-ps3` | Editor `-d3d12` 1280x720 (`UnrealEditor-Cmd.exe`) | **QUALIFICATION PASS** | 300 frames: `mean_fps=27.0601`, `median_ms=36.8113`, `p95_ms=39.1232`, `max_ms=42.4062`; all physics & lifecycle checks PASS | **PASS** (7/7 images, 1280x720, 0 violations) |
| `d3d12-package-ps3` | Packaged Win64 `-d3d12` 1280x720 (`GenesisBenchmark.exe`) | **QUALIFICATION PASS** | 300 frames: `mean_fps=26.7916`, `median_ms=37.2808`, `p95_ms=38.6154`, `max_ms=44.0289`; all physics & lifecycle checks PASS | **PASS** (7/7 images, 1280x720, 0 violations) |

## 4. Standalone Playable Package

- **Location**: `G:\GENESIS\PLAYABLE\CORE004_A` (Win64 Development, launched via `Launch GENESIS.cmd`)
- **Total Package Size**: 572,461,216 bytes (545.94 MiB)
- **Inner Executable**: `Windows\GenesisBenchmark\Binaries\Win64\GenesisBenchmark.exe`
  - **SHA-256**: `FD0554D6C5D1A9DA343960E372CADC4EE6D69CDF1D6D9454B4E6CED578DB17FC` (matches `d3d12-package-ps3/execution.json`)

## 5. Known Limitations & Bounded Conditions

1. **Native DualShock 3 Hardware Confirmation Outstanding**: Per `PS3_HARDWARE_20261230.md`, `USB\VID_054C&PID_0268` was not connected during hardware probing (only an idle Xbox 360 XInput pad was present). Native DS3 bindings are implemented in software but unconfirmed on physical hardware.
2. **No Human Playtest Recorded**: All qualification runs are automated; interactive human playtesting by the project owner has not yet been recorded.
3. **RawInput Deprecation**: UE 5.8 flags the RawInput plugin as deprecated; legacy `BindAction`/`BindAxis` bindings are used.
4. **Bounded Prototype Scope**: Single active authoritative test body inside a runtime-constructed laboratory in `/Engine/Maps/Entry`. Player locomotion uses Unreal `ACharacter` navigation rather than an authoritative GENESIS rigid body.
5. **Hardware Performance Envelope**: DESKTOP-9BGF97S (Intel Iris Xe integrated graphics, no discrete NVIDIA GPU, ~95.74 GiB RAM) measured ~26.8-27.1 FPS at 1280x720 D3D12.
6. **Historical Provenance & Clock Note**: Historical `GenesisGraphite` provenance limitation from B3 remains unchanged. Local timestamps reflect the Windows system clock on DESKTOP-9BGF97S.
