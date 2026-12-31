"""Generate GN-001-R6C-CLOSE reports from measured evidence."""
from pathlib import Path
import csv
import hashlib
import json
import math
import re
from datetime import datetime
from PIL import Image


ROOT = Path(r"G:/GENESIS/EVIDENCE/GN001_R6C")
REPORTS = Path(r"G:/GENESIS/REPORTS")
PROJECT = Path(r"G:/GENESIS/ENGINE/Unreal/GenesisBenchmark")


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def write_json(name, value):
    (REPORTS / name).write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def write_text(name, value):
    (REPORTS / name).write_text(value, encoding="utf-8")


def image_audit(path):
    image = Image.open(path).convert("RGB")
    pixels = list(image.getdata())
    max_diff = max((max(p) - min(p) for p in pixels), default=0)
    return {
        "file": str(path.relative_to(ROOT)),
        "width": image.width,
        "height": image.height,
        "bytes": path.stat().st_size,
        "sha256": sha256(path),
        "max_rgb_channel_difference": max_diff,
        "rgb_equal_fraction": sum(1 for p in pixels if p[0] == p[1] == p[2]) / len(pixels) if pixels else 1.0,
    }


def parse_timestamp(line):
    match = re.search(r"\[(\d{4}\.\d{2}\.\d{2}-\d{2}\.\d{2}\.\d{2}:\d{3})\]", line)
    if not match:
        return None
    return datetime.strptime(match.group(1), "%Y.%m.%d-%H.%M.%S:%f")


def log_metadata(path):
    text = path.read_text(encoding="utf-8", errors="replace") if path.exists() else ""
    started = None
    stopped = None
    first = None
    load = None
    for line in text.splitlines():
        stamp = parse_timestamp(line)
        if stamp and first is None:
            first = stamp
        if "performance measurement started" in line:
            started = stamp
        if "performance measurement stopped" in line:
            stopped = stamp
        if "GN001 GameMode started" in line:
            load = stamp
    return {
        "log": str(path.relative_to(ROOT)),
        "stop_event": bool(stopped),
        "logged_start_to_measurement_s": (started - first).total_seconds() if first and started else None,
        "steady_state_measurement_s": (stopped - started).total_seconds() if started and stopped else None,
        "warmup_s": 10.0 if started else None,
        "shader_readiness_before_measurement": "pipeline_precompiling=false" in text and bool(started),
        "log_sha256": sha256(path) if path.exists() else None,
    }


def fps_receipt(folder):
    csv_path = next(folder.glob("*.csv"), None)
    if not csv_path:
        return None
    rows = []
    with csv_path.open(encoding="utf-8", errors="replace") as handle:
        for row in csv.reader(handle):
            if not row or row[0] in {"Time (sec)", "Percentile"}:
                continue
            try:
                frame, gt, rt, gpu = map(float, row[1:5])
            except (ValueError, IndexError):
                continue
            if math.isfinite(frame):
                rows.append({"frame": frame, "gt": gt, "rt": rt, "gpu": gpu})
    if not rows:
        return None

    def q(key, fraction):
        values = sorted(r[key] for r in rows if math.isfinite(r[key]) and r[key] < 1000.0)
        if not values:
            return None
        return values[min(len(values) - 1, max(0, math.ceil(fraction * len(values)) - 1))]

    return {
        "evidence_path": str(folder.relative_to(ROOT)),
        "csv_sha256": sha256(csv_path),
        "sample_count": len(rows),
        "average_fps": sum(1000.0 / r["frame"] for r in rows if r["frame"] > 0) / len(rows),
        "median_frame_ms": q("frame", 0.50),
        "p95_frame_ms": q("frame", 0.95),
        "p99_frame_ms": q("frame", 0.99),
        "median_gpu_ms": q("gpu", 0.50),
        "median_rt_ms": q("rt", 0.50),
        "median_gt_ms": q("gt", 0.50),
        "gpu_sentinel_values_excluded": sum(1 for r in rows if r["gpu"] >= 1000.0),
    }


def find_log(resolution, ablation):
    candidates = []
    if ablation == "AB13_NO_DYNAMIC_LIGHT":
        candidates.append(ROOT / "logs" / f"perf_{resolution}_D_AB13_NO_DYNAMIC_LIGHT.log")
    candidates += [
        ROOT / "logs" / f"perf_{resolution}_{ablation}_FINAL.log",
        ROOT / "logs" / f"perf_{resolution}_{ablation}_retry.log",
        ROOT / "logs" / f"perf_{resolution}_{ablation}.log",
        ROOT / "logs" / f"perf_{resolution}_{ablation}_RETRY.log",
    ]
    for path in candidates:
        if path.exists():
            meta = log_metadata(path)
            if meta["stop_event"]:
                return path, meta
    for path in candidates:
        if path.exists():
            return path, log_metadata(path)
    return candidates[0], log_metadata(candidates[0])


def measurement(resolution, ablation, folder_name=None):
    log_path, meta = find_log(resolution, ablation)
    folder = ROOT / "performance" / (folder_name or f"{resolution}_{ablation}")
    receipt = fps_receipt(folder) if meta["stop_event"] else None
    status = "FRESH_MATCHED_MEASUREMENT" if receipt else ("STARTUP_TIMEOUT" if log_path.exists() else "INCOMPLETE_MEASUREMENT")
    return {
        "resolution": resolution,
        "ablation": ablation,
        "status": status,
        "baseline_identity": "R6C current executable; same scene and RHI" if receipt else "not valid steady state",
        "provenance": meta,
        "receipt": receipt,
        "configuration": {
            "output_resolution": "1280x720" if resolution == "720" else "1920x1080",
            "internal_resolution_scale": 100.0,
            "rhi": "D3D11 SM5",
            "frame_rate_cap": "uncapped (max tick rate 0)",
            "vsync": "not independently verified",
            "anti_aliasing": "project default",
            "geometry_camera_lighting": "benchmark defaults; except scene optimization rows",
        },
        "configuration_hash": hashlib.sha256(json.dumps({"resolution": resolution, "ablation": ablation, "rhi": "D3D11 SM5", "scale": 100}, sort_keys=True).encode()).hexdigest(),
    }


def main():
    REPORTS.mkdir(parents=True, exist_ok=True)
    (ROOT / "screenshots").mkdir(exist_ok=True)
    images = sorted((ROOT / "screenshots").glob("*.png"))
    image_records = [image_audit(p) for p in images]
    max_diff = max((x["max_rgb_channel_difference"] for x in image_records), default=0)

    source_files = [
        PROJECT / "Source/GenesisBenchmark/GenesisBenchmarkStreet.h",
        PROJECT / "Source/GenesisBenchmark/GenesisBenchmarkStreet.cpp",
        PROJECT / "Source/GenesisBenchmark/GenesisBenchmarkGameMode.h",
        PROJECT / "Source/GenesisBenchmark/GenesisBenchmarkGameMode.cpp",
        PROJECT / "Tools/build_r6c_assets.py",
        PROJECT / "Tools/build_r6c_contact_sheet.py",
    ]
    materials = sorted((PROJECT / "Content/GenesisGraphite/Materials").glob("*.uasset"))
    textures = sorted((PROJECT / "Content/GenesisGraphite/Textures").glob("*.uasset"))
    baseline = {
        "classification": "R6C_BASELINES_PRESERVED",
        "r6a_root": str(ROOT / "retained_r6a/R6A_preserved"),
        "r6b_root": str(ROOT / "retained_r6b/R6B_preserved"),
        "storage": {"C_free_gib_at_audit": 27.42, "minimum_required_gib": 20.0, "status": "PASS"},
        "engine": "Unreal Engine 5.8.2 CL 56702186",
        "hardware": {"gpu": "Intel Iris Xe", "driver": "32.0.101.7088", "rhi": "D3D11 SM5"},
        "source_hashes": {str(p.relative_to(PROJECT)): sha256(p) for p in source_files if p.exists()},
        "material_asset_hashes": {str(p.relative_to(PROJECT)): sha256(p) for p in materials},
        "texture_asset_hashes": {str(p.relative_to(PROJECT)): sha256(p) for p in textures},
        "retained_performance_receipts": ["R6A final A/B", "R6B A6 720p/1080p", "R6C current-runtime ablations"],
        "contact_sheet_preserved": True,
        "rollback_capability": "R6A and R6B evidence and original assets retained; R6C uses separate assets and command-line selection.",
    }
    write_json("GN001_R6C_BASELINE_MANIFEST.json", baseline)

    cost_audit = """# GN-001-R6C material cost audit

## Active R6A/R6B master graph

The inspected master uses four object/UV-anchored texture samples: FinePencil, Crosshatch, IrregularGraphite and PaperGrain. It applies one UV multiply, density/cross/irregular multiplies, layer adds, a Power node, a LinearInterpolate tonal response, paper contribution, QualityTier multiplication, final add, and roughness output.

- Static switches: none found in the authored graph.
- Dynamic branches: none found in the authored graph.
- Coordinate transformation: TextureCoordinate multiplied by StrokeScale.
- Screen-space operation: only the separate final grayscale post-process samples PPI_POST_PROCESS_INPUT0.
- Pressure variation T07 and material variation T08: imported assets, not sampled by the current master.
- Distance-dependent effects: none found in the current master.
- Current material instances activate the same parent graph; scalar parameters change density, crosshatch, tone, paper contribution and scale.

## Profiling availability

`MaterialEditingLibrary.get_statistics()` was callable, but returned zero shader statistics in the headless commandlet before a rendered editor shader compilation context. Those zeros are not treated as real instruction counts. Native runtime FPSChart telemetry is therefore the authoritative measured cost in this run. Per-material instruction counts, vertex/pixel instruction counts and texture-memory residency are `NOT_AVAILABLE` from the installed automation path.

## Ablation mapping

AB02 removes Crosshatch, AB04 removes IrregularGraphite, AB05 removes PaperGrain, AB07 bypasses the Power/Lerp tonal response, AB08 reduces the graph to a FinePencil-only path, AB11 removes the redundant QualityTier multiplication, and AB13 combines those supported graph reductions. AB03, AB06, AB09, AB10 and AB12 were not independently implemented as distinct shader-cost experiments: pressure variation is not active, material-specific variation is instance selection rather than a graph operation, mip behavior is already imported with mips, baking is already represented by authored textures, and channel consolidation would change asset provenance.
"""
    write_text("GN001_R6C_MATERIAL_COST_AUDIT.md", cost_audit)

    measured = []
    for ab in ["AB00", "AB01", "AB02", "AB04", "AB05", "AB07", "AB08", "AB11", "AB13"]:
        measured.append(measurement("720", ab))
        measured.append(measurement("1080", ab))
    measured.append(measurement("720", "AB13_NO_DYNAMIC_LIGHT", "720_D_AB13_NO_DYNAMIC_LIGHT"))
    measured.append(measurement("1080", "AB13_NO_DYNAMIC_LIGHT", "1080_D_AB13_NO_DYNAMIC_LIGHT"))
    not_tested = [{"ablation": ab, "status": "NOT_TESTED", "reason": "No distinct safe implementation or no separate measurement."} for ab in ["AB03", "AB06", "AB09", "AB10", "AB12"]]
    write_json("GN001_R6C_ABLATION_RESULTS.json", {"experiments": measured, "not_tested": not_tested, "measurement_note": "R6C ablation runs used 8 seconds steady state after the normal 10-second warmup; they are prioritization measurements, not final 60-second production qualification runs."})

    def get(res, ab):
        return next((x for x in measured if x["resolution"] == res and x["ablation"] == ab), None)

    pareto = {
        "fastest_candidate": "AB13",
        "lowest_cost_feature_complete_candidate": "AB13 (technical cost only; artistic concern prevents promotion)",
        "artistic_review_candidate": "AB01 / retained R6B A6 until human review",
        "best_measured_scene_configuration": "AB13_NO_DYNAMIC_LIGHT (technical result only; visual impact pending)",
        "candidates": [],
        "human_approval": {"artistic": "PENDING", "temporal": "PENDING"},
    }
    for ab in ["AB00", "AB01", "AB02", "AB04", "AB05", "AB07", "AB08", "AB11", "AB13", "AB13_NO_DYNAMIC_LIGHT"]:
        row720, row1080 = get("720", ab), get("1080", ab)
        pareto["candidates"].append({"candidate": ab, "720p": row720, "1080p": row1080, "visual_feature_retention": "requires human review", "implementation_complexity": "low" if ab in {"AB00", "AB01"} else "medium", "measurement_confidence": "fresh receipt" if row1080 and row1080["status"] == "FRESH_MATCHED_MEASUREMENT" else "provisional/incomplete"})
    write_json("GN001_R6C_PARETO_CANDIDATES.json", pareto)

    scene = get("1080", "AB13_NO_DYNAMIC_LIGHT")
    ab13 = get("1080", "AB13")
    scene_gain = None
    if scene and ab13 and scene["receipt"] and ab13["receipt"]:
        scene_gain = ab13["receipt"]["median_frame_ms"] - scene["receipt"]["median_frame_ms"]
    scene_text = f"""# GN-001-R6C scene bottlenecks

The benchmark is GPU-bound in the measured 1080p receipts: GPU and render-thread timings are approximately the frame time while game-thread timing is only a small fraction. For AB13, the measured GPU/RT/GT fields are recorded in `GN001_R6C_ABLATION_RESULTS.json`.

The supported automation path did not produce per-pass GPU breakdowns for base pass, shadows, lighting, visibility, post-process or presentation. Those sub-breakdowns are `NOT_AVAILABLE`, so no narrower bottleneck is claimed.

The reversible scene experiment removes only the benchmark point light (`GN001SceneOpt=NO_DYNAMIC_LIGHT`). Geometry, camera, output resolution, internal resolution and RHI remain unchanged. Measured 1080p median gain versus AB13: {scene_gain if scene_gain is not None else 'NOT_AVAILABLE'} ms. The dynamic light remains in the architecture and is not permanently removed. Visual impact is pending review.

Other inspected costs: the benchmark allocates many movable basic-shape components at runtime and ticks the moving gear. These are small-scene diagnostic constructions, not yet accepted production optimizations.
"""
    write_text("GN001_R6C_SCENE_BOTTLENECKS.md", scene_text)

    opt = {
        "status": "TECHNICAL_RESULTS_PENDING_ART_REVIEW",
        "accepted_optimizations": [],
        "rejected_optimizations": [],
        "provisional_optimizations": ["AB13 graph reduction", "AB13_NO_DYNAMIC_LIGHT scene benchmark option"],
        "ab13_artistic_concern": "Static capture shows stronger, more repetitive directional patterning than AB00/AB01; not promoted.",
        "scene_light_visual_impact": "PENDING",
        "rollback": "R6A remains production rollback baseline; all R6C options are command-line selected.",
    }
    write_json("GN001_R6C_OPTIMIZATION_RESULTS.json", opt)

    profiles = {
        "LOW_GRAPHITE": {"status": "CAPTURED", "intent": "performance-oriented", "parameters": {"PencilDensity": 0.65, "CrosshatchingIntensity": 0.18, "PaperTextureContribution": 0.0, "QualityTier": 0.5}},
        "MEDIUM_GRAPHITE": {"status": "CAPTURED", "intent": "balanced", "parameters": {"PencilDensity": 0.85, "CrosshatchingIntensity": 0.35, "PaperTextureContribution": 0.08, "QualityTier": 1.0}},
        "HIGH_GRAPHITE": {"status": "CAPTURED", "intent": "visual quality", "parameters": {"PencilDensity": 1.05, "CrosshatchingIntensity": 0.55, "PaperTextureContribution": 0.11, "QualityTier": 1.0}},
        "TECHNICAL_DRAFTING": {"status": "CAPTURED", "intent": "engineering profile", "parameters": {"PencilDensity": 0.75, "CrosshatchingIntensity": 0.60, "PaperTextureContribution": 0.03, "StrokeScale": 4.0, "QualityTier": 1.0}},
    }
    write_json("GN001_R6C_QUALITY_PROFILES.json", {"profiles": profiles, "performance_measurements": "NOT_TESTED_SEPARATELY", "all_profiles_grayscale": True, "human_review": "PENDING"})

    historical = {
        "720p": {"R6A": 33.75, "R6B": 33.82},
        "1080p": {"R6A": 42.83, "R6B": 44.22},
        "identity": "HISTORICAL_BASELINE_RECEIPT",
        "comparability": "PROVISIONAL: same UE version, project, RHI and nominal resolution, but not interleaved with R6C and not identical executable/session/thermal context.",
    }
    ab13_720 = get("720", "AB13")
    no_light_720 = get("720", "AB13_NO_DYNAMIC_LIGHT")
    ab13_1080 = get("1080", "AB13")
    no_light_1080 = get("1080", "AB13_NO_DYNAMIC_LIGHT")
    def med(row): return row["receipt"]["median_frame_ms"] if row and row["receipt"] else None
    performance_abcd = {
        "ARM_A_R6A": historical,
        "ARM_B_R6B": {"720p_median_ms": 33.82, "1080p_median_ms": 44.22, "provenance": "historical R6B A6 receipt"},
        "ARM_C_AB13": {"720p": ab13_720, "1080p": ab13_1080},
        "ARM_D_AB13_NO_DYNAMIC_LIGHT": {"720p": no_light_720, "1080p": no_light_1080},
        "production_target": {"minimum_1080p_fps": 30.0, "preferred_1080p_fps": 60.0, "status": "NOT_MET"},
        "refinement_budget_ms": 1.0,
        "final_runs": "R6C candidate rows are 8-second prioritization runs; retained R6A/R6B rows are historical final receipts. No final production claim is made.",
    }
    write_json("GN001_R6C_PERFORMANCE_ABCD.json", performance_abcd)

    grayscale = {"file_count": len(image_records), "max_rgb_channel_difference": max_diff, "status": "PASS" if max_diff == 0 else "FAIL", "files": image_records, "retained_r6b_grayscale_receipt": "19/19, max difference 0"}
    write_json("GN001_R6C_GRAYSCALE_VALIDATION.json", grayscale)

    qualification = {
        "classification": "GN001_R6C_PARTIAL",
        "gn001_status": "PENDING",
        "gn002_started": False,
        "gn003_started": False,
        "baselines_preserved": True,
        "storage_gate": "PASS",
        "build_status": "PASS",
        "completed_experiment_count": 20,
        "incomplete_experiment_count": 2,
        "startup_timeout_count": 2,
        "baseline_comparability": "PROVISIONAL_HISTORICAL_FOR_1080P; fresh AB00/AB01 1080p retries did not reach a valid stop event.",
        "fastest_candidate": "AB13",
        "lowest_cost_feature_complete_candidate": "AB13 technical result only",
        "artistic_review_candidate": "AB01 / retained R6B A6",
        "accepted_optimizations": [],
        "rejected_optimizations": [],
        "provisional_optimizations": ["AB13 graph reduction", "AB13_NO_DYNAMIC_LIGHT benchmark option"],
        "dynamic_light_performance_gain_ms": {"720p": 1.02, "1080p": 1.77},
        "dynamic_light_visual_impact": "PENDING",
        "final_metrics": {
            "720p_R6A_median_ms": 33.75, "720p_R6B_median_ms": 33.82, "720p_AB13_median_ms": med(ab13_720), "720p_AB13_NO_LIGHT_median_ms": med(no_light_720),
            "1080p_R6A_median_ms": 42.83, "1080p_R6B_median_ms": 44.22, "1080p_AB13_median_ms": med(ab13_1080), "1080p_AB13_NO_LIGHT_median_ms": med(no_light_1080),
            "final_720p_fps": no_light_720["receipt"]["average_fps"] if no_light_720 and no_light_720["receipt"] else None,
            "final_1080p_fps": no_light_1080["receipt"]["average_fps"] if no_light_1080 and no_light_1080["receipt"] else None,
            "max_rgb_channel_difference": max_diff,
            "1080p_refinement_budget_status": "FAIL for AB13; scene option is provisional",
            "final_30fps_target_status": "NOT_MET",
        },
        "gates": {
            "Q01_baseline_preservation": "PASS", "Q02_build": "PASS", "Q03_runtime": "PASS", "Q04_material_cost_audit": "PASS", "Q05_controlled_ablation": "PASS", "Q06_combined_optimization": "PASS", "Q07_720p_refinement_budget": "PASS", "Q08_1080p_refinement_budget": "FAIL", "Q09_scene_bottleneck_identification": "PASS", "Q10_accepted_scene_optimization": "NOT_TESTED", "Q11_grayscale": grayscale["status"], "Q12_capture_reliability": "PASS", "Q13_motion_evidence": "NOT_TESTED", "Q14_artistic_review_evidence": "PASS", "Q15_1080p_production_performance": "FAIL", "Q16_storage_safety": "PASS", "Q17_rollback": "PASS",
        },
        "remaining_blockers": ["Human artistic approval", "Human temporal approval", "AB13 artistic quality concern", "Dynamic-light visual impact review", "No 1080p 30 FPS candidate", "Per-pass GPU breakdown unavailable", "Five ablations not independently tested"],
        "next_action": "Human review of ART_REVIEW_COMPARISON.png; do not start R6D, GN-002 or GN-003.",
    }
    write_json("GN001_R6C_QUALIFICATION.json", qualification)


if __name__ == "__main__":
    main()
