import csv, datetime, difflib, hashlib, io, json, shutil, sys, zipfile
from pathlib import Path

def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest().upper()

def digest_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest().upper()

def files_under(directory: Path):
    return sorted([p for p in directory.rglob("*") if p.is_file()])

def main():
    root = Path(r"G:\GENESIS")
    evidence = root / "EVIDENCE/CORE004_A"
    b3 = root / "EVIDENCE/CORE003E_2_B3"
    baseline_archive = root / "EXPORTS/GENESIS_CORE003E_2_B3_PORTABLE.zip"
    project = root / "ENGINE/Unreal/GenesisBenchmark"
    output_zip = root / "EXPORTS/GENESIS_CORE004_A_PORTABLE.zip"
    verify_dir = root / "tmp/agent/core004_a_export_verify"

    files = {}
    passed_count = 0
    failed_paths = []
    with zipfile.ZipFile(baseline_archive) as prior:
        comparison = list(csv.DictReader(io.StringIO(
            prior.read("PROTECTED_SOURCE_COMPARISON.csv").decode("utf-8-sig")
        )))
        assert len(comparison) == 198, f"Expected 198 protected paths, got {len(comparison)}"
        for row in comparison:
            name = row["candidate_path"]
            rel = Path(name)
            if rel.parts[0] == "GenesisBenchmark":
                source = project.joinpath(*rel.parts[1:])
            elif rel.parts[0] == "R8_CANONICAL":
                source = b3 / "candidate" / rel
            else:
                source = root / rel
            data = source.read_bytes()
            actual = digest(data)
            ok = (actual == row["baseline_sha256"])
            row["post_change_sha256"] = actual
            row["post_change_result"] = "PASS" if ok else "FAIL"
            if ok:
                passed_count += 1
            else:
                failed_paths.append(str(source))
            files[name] = data

        for name in prior.namelist():
            if name.startswith("GenesisBenchmark/") and name not in files:
                source = project.joinpath(*Path(name).parts[1:])
                if source.is_file():
                    files[name] = source.read_bytes()

        for name in ("CORE004_INTERFACE_CONTRACT.md", "CORE004_FIRST_PLAYABLE_SPECIFICATION.md", "KNOWN_LIMITATIONS.md", "PERFORMANCE_BASELINE.json"):
            if name in prior.namelist():
                files["Baseline/" + name] = prior.read(name)

    assert passed_count == 198, f"Protected source verification failed: {failed_paths}"

    fieldnames = list(comparison[0].keys())
    with (evidence / "PROTECTED_SOURCE_COMPARISON.csv").open("w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames)
        w.writeheader()
        w.writerows(comparison)

    patch = []
    changed = []
    with zipfile.ZipFile(evidence / "PLAYABLE_PRECHANGE.zip") as old:
        old_names = set(old.namelist())
        for name in sorted(old_names):
            before = old.read(name)
            after_path = project / name
            if not after_path.is_file():
                continue
            after = after_path.read_bytes()
            if before == after:
                continue
            changed.append(name)
            patch.extend(difflib.unified_diff(
                before.decode("utf-8-sig", errors="replace").splitlines(keepends=True),
                after.decode("utf-8-sig", errors="replace").splitlines(keepends=True),
                fromfile="baseline/" + name, tofile="playable/" + name,
            ))

    extra_sources = [project / "Config/DefaultGame.ini", *files_under(project / "Source/GenesisBenchmark/Gameplay")]
    for source in extra_sources:
        if not source.is_file():
            continue
        name = source.relative_to(project).as_posix()
        if name not in changed:
            changed.append(name)
        files["GenesisBenchmark/" + name] = source.read_bytes()
        if name not in old_names:
            patch.extend(difflib.unified_diff(
                [], source.read_text(encoding="utf-8", errors="replace").splitlines(keepends=True),
                fromfile="/dev/null", tofile="playable/" + name,
            ))

    (evidence / "SOURCE_CHANGES.patch").write_text("".join(patch), encoding="utf-8", newline="\n")
    (evidence / "SOURCE_CHANGES.json").write_text(json.dumps(changed, indent=2) + "\n", encoding="utf-8")

    now_local = datetime.datetime.now().astimezone().strftime("%Y-%m-%d %H:%M:%S %z")
    report_lines = [
        "# GENESIS CORE-004-A Final Closure Report",
        "",
        "- **Classification**: `CORE004_A_FIRST_PLAYABLE_PASS_BOUNDED`",
        f"- **Closure Timestamp (PC local)**: {now_local}",
        "- **Project Root**: `G:\\GENESIS`",
        "- **Unreal Project**: `G:\\GENESIS\\ENGINE\\Unreal\\GenesisBenchmark\\GenesisBenchmark.uproject` (UE 5.8)",
        "- **Playable Build (separate, unmodified)**: `G:\\GENESIS\\PLAYABLE\\CORE004_A`",
        "",
        "## 1. Baseline & Protected-Source Integrity",
        "",
        "- **Baseline Archive**: `G:\\GENESIS\\EXPORTS\\GENESIS_CORE003E_2_B3_PORTABLE.zip` (3,285,162 bytes; SHA-256 `4E168A23ED6CF33FBEEC3E9949E61DFD46D1D029BD68C6328538A41E18747F0F`; manifest 331/331)",
        "- **Protected-Source Verification**: **198 / 198 PASS** (`PROTECTED_SOURCE_COMPARISON.csv`). Zero modifications to frozen CORE mathematical sources, canonical R8, frozen scheduler, or protected GenesisGraphite baseline assets.",
        "- **Historical Limitation Retained**: The historical `GenesisGraphite` provenance limitation documented in `CORE003E_2_B3/KNOWN_LIMITATIONS.md` remains retained unchanged.",
        "",
        "## 2. Implementation Summary",
        "",
        "- Dedicated gameplay layer under `Source/GenesisBenchmark/Gameplay/`: `GenesisLabGameMode`, `GenesisLabCharacter`, `GenesisLabHUD`, `GenesisLabDualShock3`, `GenesisLabQualification`.",
        "- Runtime laboratory construction in `/Engine/Maps/Entry` (`GlobalDefaultGameMode=GenesisLabGameMode`).",
        "- Keyboard/mouse, XInput `Gamepad_*`, and DualShock 3 `GenericUSBController_*` bindings in `Config/DefaultInput.ini`.",
        "- Authoritative physics proxies have Unreal Chaos simulation disabled; physical state changes pass through `AGenesisSimulationHost`. Player locomotion uses ordinary Unreal `ACharacter` navigation.",
        "",
        "## 3. Qualification Results (Final Runs)",
        "",
        "| Run | Target | Verdict | Key Measurements | Grayscale Audit |",
        "| --- | --- | --- | --- | --- |",
        "| `nullrhi-ps3` | Editor `-nullrhi` (`UnrealEditor-Cmd.exe`) | **QUALIFICATION PASS** | 1 kg + 1 N*s -> `+1.000 m/s`; 2 kg + 1 N*s -> `+0.500 m/s`; travel limit `10.7985 m` at `+1.500 m/s`; deterministic save/restore PASS; malformed save rejected; teardown `released=1 stale_lease_rejected=1` | N/A (`-nullrhi`) |",
        "| `d3d12-editor-ps3` | Editor `-d3d12` 1280x720 (`UnrealEditor-Cmd.exe`) | **QUALIFICATION PASS** | 300 frames: `mean_fps=27.0601`, `median_ms=36.8113`, `p95_ms=39.1232`, `max_ms=42.4062`; all physics & lifecycle checks PASS | **PASS** (7/7 images, 1280x720, 0 violations) |",
        "| `d3d12-package-ps3` | Packaged Win64 `-d3d12` 1280x720 (`GenesisBenchmark.exe`) | **QUALIFICATION PASS** | 300 frames: `mean_fps=26.7916`, `median_ms=37.2808`, `p95_ms=38.6154`, `max_ms=44.0289`; all physics & lifecycle checks PASS | **PASS** (7/7 images, 1280x720, 0 violations) |",
        "",
        "## 4. Standalone Playable Package",
        "",
        "- **Location**: `G:\\GENESIS\\PLAYABLE\\CORE004_A` (Win64 Development, launched via `Launch GENESIS.cmd`)",
        "- **Total Package Size**: 572,461,216 bytes (545.94 MiB)",
        "- **Inner Executable**: `Windows\\GenesisBenchmark\\Binaries\\Win64\\GenesisBenchmark.exe`",
        "  - **SHA-256**: `FD0554D6C5D1A9DA343960E372CADC4EE6D69CDF1D6D9454B4E6CED578DB17FC` (matches `d3d12-package-ps3/execution.json`)",
        "",
        "## 5. Known Limitations & Bounded Conditions",
        "",
        "1. **Native DualShock 3 Hardware Confirmation Outstanding**: Per `PS3_HARDWARE_20261230.md`, `USB\\VID_054C&PID_0268` was not connected during hardware probing (only an idle Xbox 360 XInput pad was present). Native DS3 bindings are implemented in software but unconfirmed on physical hardware.",
        "2. **No Human Playtest Recorded**: All qualification runs are automated; interactive human playtesting by the project owner has not yet been recorded.",
        "3. **RawInput Deprecation**: UE 5.8 flags the RawInput plugin as deprecated; legacy `BindAction`/`BindAxis` bindings are used.",
        "4. **Bounded Prototype Scope**: Single active authoritative test body inside a runtime-constructed laboratory in `/Engine/Maps/Entry`. Player locomotion uses Unreal `ACharacter` navigation rather than an authoritative GENESIS rigid body.",
        "5. **Hardware Performance Envelope**: DESKTOP-9BGF97S (Intel Iris Xe integrated graphics, no discrete NVIDIA GPU, ~95.74 GiB RAM) measured ~26.8-27.1 FPS at 1280x720 D3D12.",
        "6. **Historical Provenance & Clock Note**: Historical `GenesisGraphite` provenance limitation from B3 remains unchanged. Local timestamps reflect the Windows system clock on DESKTOP-9BGF97S.",
        "",
    ]
    (evidence / "CORE004_A_FINAL_REPORT.md").write_text("\n".join(report_lines), encoding="utf-8", newline="\n")

    manifest_rows = []
    for p in files_under(evidence):
        rel = p.relative_to(evidence).as_posix()
        if rel in ("EVIDENCE_MANIFEST_SHA256.csv", "EXPORT_VERIFICATION.json"):
            continue
        manifest_rows.append((rel, p.stat().st_size, digest_file(p)))
    with (evidence / "EVIDENCE_MANIFEST_SHA256.csv").open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["path", "bytes", "sha256"])
        w.writerows(manifest_rows)

    for p in sorted(evidence.iterdir()):
        if p.is_file() and p.suffix.lower() in (".md", ".json", ".txt", ".csv", ".patch", ".py", ".ps1", ".cmd", ".log"):
            if p.name == "EXPORT_VERIFICATION.json":
                continue
            files["Evidence/" + p.name] = p.read_bytes()

    for subdir in ("nullrhi-ps3", "d3d12-editor-ps3", "d3d12-package-ps3"):
        sub = evidence / subdir
        if sub.is_dir():
            for p in sorted(sub.iterdir()):
                if p.is_file() and p.suffix.lower() in (".png", ".json", ".txt", ".csv", ".log"):
                    files["Evidence/" + p.relative_to(evidence).as_posix()] = p.read_bytes()

    for run in sorted(evidence.glob("smoke_NullRHI_*")):
        for name in ("RUNTIME.log", "EXECUTION.json"):
            fp = run / name
            if fp.is_file():
                files["Evidence/retained/" + name] = fp.read_bytes()

    sha_lines = "".join(f"{digest(data)}  {name}\n" for name, data in sorted(files.items()))
    files["SHA256SUMS"] = sha_lines.encode("utf-8")

    output_zip.parent.mkdir(parents=True, exist_ok=True)
    if output_zip.exists():
        output_zip.unlink()

    with zipfile.ZipFile(output_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for name, data in sorted(files.items()):
            zf.writestr(name, data)

    if verify_dir.exists():
        shutil.rmtree(verify_dir)
    verify_dir.mkdir(parents=True, exist_ok=True)

    with zipfile.ZipFile(output_zip, "r") as zf:
        assert zf.testzip() is None
        assert set(zf.namelist()) == set(files.keys())
        zf.extractall(verify_dir)

    entries = (verify_dir / "SHA256SUMS").read_text(encoding="utf-8").splitlines()
    verified_entries = 0
    for entry in entries:
        expected, name = entry.split("  ", 1)
        actual = digest_file(verify_dir / name)
        assert actual == expected, f"Mismatch on extracted {name}"
        verified_entries += 1

    shutil.rmtree(verify_dir)

    zip_bytes = output_zip.stat().st_size
    zip_sha = digest_file(output_zip)
    verification = {
        "classification": "CORE004_A_FIRST_PLAYABLE_PASS_BOUNDED",
        "archive_path": str(output_zip),
        "archive_bytes": zip_bytes,
        "archive_sha256": zip_sha,
        "total_archive_entries": len(files),
        "manifest_verified": verified_entries,
        "protected_sources_verified": passed_count,
        "protected_sources_total": len(comparison),
        "evidence_manifest_files": len(manifest_rows),
        "clean_extract_verified": True,
        "self_contained": False,
        "external_dependencies": [
            "Unreal Engine 5.8 (G:\\EpicGames\\UE_5.8)",
            "Visual Studio 2022 / Windows SDK (MSVC Win64 toolchain)",
            "Standalone playable build kept separate at G:\\GENESIS\\PLAYABLE\\CORE004_A"
        ],
        "verified_at_local": now_local,
    }
    (evidence / "EXPORT_VERIFICATION.json").write_text(json.dumps(verification, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(verification, indent=2))

if __name__ == "__main__":
    main()