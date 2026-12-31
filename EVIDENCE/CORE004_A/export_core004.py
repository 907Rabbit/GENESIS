import csv
import difflib
import hashlib
import io
import json
import sys
import zipfile
from pathlib import Path


def digest(data):
    return hashlib.sha256(data).hexdigest().upper()


def files_under(directory):
    return [path for path in directory.rglob("*") if path.is_file()]


def main():
    root = Path(sys.argv[1]).resolve()
    evidence = root / "EVIDENCE/CORE004_A"
    b3 = root / "EVIDENCE/CORE003E_2_B3"
    baseline_archive = root / "EXPORTS/GENESIS_CORE003E_2_B3_PORTABLE.zip"
    project = root / "ENGINE/Unreal/GenesisBenchmark"
    files = {}

    with zipfile.ZipFile(baseline_archive) as prior:
        comparison = list(csv.DictReader(io.StringIO(
            prior.read("PROTECTED_SOURCE_COMPARISON.csv").decode("utf-8-sig"))))
        assert len(comparison) == 198
        for row in comparison:
            name = row["candidate_path"]
            path = Path(name)
            if path.parts[0] == "GenesisBenchmark":
                source = project.joinpath(*path.parts[1:])
            elif path.parts[0] == "R8_CANONICAL":
                source = b3 / "candidate" / path
            else:
                source = root / path
            data = source.read_bytes()
            actual = digest(data)
            assert actual == row["baseline_sha256"], source
            row["post_change_sha256"] = actual
            files[name] = data
        for name in prior.namelist():
            if name.startswith("GenesisBenchmark/") and name not in files:
                source = project.joinpath(*Path(name).parts[1:])
                if source.is_file():
                    files[name] = source.read_bytes()
        for name in ("CORE004_INTERFACE_CONTRACT.md", "CORE004_FIRST_PLAYABLE_SPECIFICATION.md",
                     "KNOWN_LIMITATIONS.md", "PERFORMANCE_BASELINE.json"):
            files["Baseline/" + name] = prior.read(name)

    with (evidence / "PROTECTED_SOURCE_COMPARISON.csv").open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=comparison[0].keys())
        writer.writeheader()
        writer.writerows(comparison)
    patch = []
    changed = []
    with zipfile.ZipFile(evidence / "PLAYABLE_PRECHANGE.zip") as old:
        for name in sorted(old.namelist()):
            before = old.read(name)
            after = (project / name).read_bytes()
            if before == after:
                continue
            changed.append(name)
            patch.extend(difflib.unified_diff(
                before.decode("utf-8-sig").splitlines(keepends=True),
                after.decode("utf-8-sig").splitlines(keepends=True),
                fromfile="baseline/" + name, tofile="playable/" + name))
    for source in [project / "Config/DefaultGame.ini", *files_under(project / "Source/GenesisBenchmark/Gameplay")]:
        name = source.relative_to(project).as_posix()
        changed.append(name)
        files["GenesisBenchmark/" + name] = source.read_bytes()
        patch.extend(difflib.unified_diff([], source.read_text(encoding="utf-8").splitlines(keepends=True),
            fromfile="/dev/null", tofile="playable/" + name))
    (evidence / "SOURCE_CHANGES.patch").write_text("".join(patch), encoding="utf-8", newline="\n")
    (evidence / "SOURCE_CHANGES.json").write_text(json.dumps(changed, indent=2) + "\n", encoding="utf-8")

    for path in evidence.iterdir():
        if path.is_file() and path.suffix in (".md", ".json", ".txt", ".csv", ".patch", ".py", ".ps1", ".cmd", ".log"):
            files["Evidence/" + path.name] = path.read_bytes()
    for subdir in ("nullrhi-release", "d3d12-packaged"):
        for path in (evidence / subdir).iterdir():
            if path.suffix in (".png", ".json", ".txt", ".csv", ".log"):
                files["Evidence/" + path.relative_to(evidence).as_posix()] = path.read_bytes()
    for run in evidence.glob("smoke_NullRHI_*"):
        for name in ("RUNTIME.log", "EXECUTION.json"):
            files["Evidence/retained/" + name] = (run / name).read_bytes()
    files["SHA256SUMS"] = "".join(f"{digest(data)}  {name}\n" for name, data in sorted(files.items())).encode()
    output = root / "EXPORTS/GENESIS_CORE004_A_PORTABLE.zip"
    extract = evidence / "export-verification"
    extract.mkdir()
    with zipfile.ZipFile(output, "x", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        for name, data in sorted(files.items()):
            archive.writestr(name, data)
    with zipfile.ZipFile(output) as archive:
        assert archive.testzip() is None
        assert set(archive.namelist()) == set(files)
        archive.extractall(extract)
    entries = (extract / "SHA256SUMS").read_text().splitlines()
    for entry in entries:
        expected, name = entry.split("  ", 1)
        assert digest((extract / name).read_bytes()) == expected, name
    report = {
        "path": str(output), "bytes": output.stat().st_size, "sha256": digest(output.read_bytes()),
        "manifest_verified": len(entries), "protected_verified": len(comparison),
    }
    (evidence / "EXPORT_VERIFICATION.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
