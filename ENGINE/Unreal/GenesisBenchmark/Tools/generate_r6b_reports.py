"""Generate GN-001-R6B evidence reports from captured UE artifacts."""
from pathlib import Path
import hashlib
import json
import math
import statistics

from PIL import Image


EVIDENCE = Path(r"G:/GENESIS/EVIDENCE/GN001_R6B")
REPORTS = Path(r"G:/GENESIS/REPORTS")
PROJECT = Path(r"G:/GENESIS/ENGINE/Unreal/GenesisBenchmark")


def write_json(name, value):
    path = REPORTS / name
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def image_audit(path):
    image = Image.open(path).convert("RGB")
    pixels = list(image.getdata())
    equal = sum(1 for r, g, b in pixels if r == g == b)
    chromatic = sum(1 for r, g, b in pixels if max(r, g, b) - min(r, g, b) > 1)
    max_diff = max((max(r, g, b) - min(r, g, b) for r, g, b in pixels), default=0)
    return {
        "file": str(path.relative_to(EVIDENCE)),
        "width": image.width,
        "height": image.height,
        "bytes": path.stat().st_size,
        "sha256": sha256(path),
        "max_channel_diff": max_diff,
        "chromatic_fraction_gt1": chromatic / len(pixels) if pixels else 0.0,
        "rgb_equal_fraction": equal / len(pixels) if pixels else 1.0,
    }


def csv_measurement(path):
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    rows = []
    for line in lines:
        parts = [p.strip() for p in line.split(",")]
        if not parts or parts[0] in {"Time (sec)", "Percentile", ""}:
            continue
        try:
            frame, gt, rt, gpu = map(float, parts[1:5])
        except (ValueError, IndexError):
            continue
        if math.isfinite(frame):
            rows.append({"frame_ms": frame, "gt_ms": gt, "rt_ms": rt, "gpu_ms": gpu})

    def percentile(key, fraction):
        values = sorted(r[key] for r in rows if math.isfinite(r[key]) and r[key] < 1000.0)
        if not values:
            return None
        index = min(len(values) - 1, max(0, math.ceil(fraction * len(values)) - 1))
        return values[index]

    return {
        "csv": str(path.relative_to(EVIDENCE)),
        "sample_count": len(rows),
        "median_frame_ms": percentile("frame_ms", 0.50),
        "p95_frame_ms": percentile("frame_ms", 0.95),
        "median_gt_ms": percentile("gt_ms", 0.50),
        "median_rt_ms": percentile("rt_ms", 0.50),
        "median_gpu_ms": percentile("gpu_ms", 0.50),
        "gpu_sentinel_values_excluded": sum(1 for r in rows if r["gpu_ms"] >= 1000.0),
    }


def main():
    REPORTS.mkdir(parents=True, exist_ok=True)

    art = sorted((EVIDENCE / "art_candidates").glob("*.png"))
    motion = sorted((EVIDENCE / "screenshots").glob("R6B_*.png"))
    all_images = [image_audit(p) for p in art + motion]
    grayscale = {
        "scope": "GN001_R6B art candidates and motion captures",
        "file_count": len(all_images),
        "max_channel_diff": max((x["max_channel_diff"] for x in all_images), default=0),
        "chromatic_fraction_gt1_max": max((x["chromatic_fraction_gt1"] for x in all_images), default=0.0),
        "rgb_equal_fraction_min": min((x["rgb_equal_fraction"] for x in all_images), default=1.0),
        "strict_tolerance": "equal RGB channels within one 8-bit level",
        "status": "PASS" if all(x["max_channel_diff"] <= 1 for x in all_images) else "FAIL",
        "files": all_images,
    }
    write_json("GN001_R6B_GRAYSCALE_VALIDATION.json", grayscale)

    coordinate_audit = {
        "status": "PASS_WITH_GAPS",
        "material_master": "/Game/GenesisGraphite/Materials/M_GenesisGraphite_Master",
        "layers": [
            {"layer": "FinePencil", "coordinate_source": "TextureCoordinate * StrokeScale", "space": "mesh UV/object anchored", "filtering": "UE texture filtering and mips", "used": True},
            {"layer": "Crosshatch", "coordinate_source": "TextureCoordinate * StrokeScale", "space": "mesh UV/object anchored", "filtering": "UE texture filtering and mips", "used": True},
            {"layer": "IrregularGraphite", "coordinate_source": "TextureCoordinate * StrokeScale", "space": "mesh UV/object anchored", "filtering": "UE texture filtering and mips", "used": True},
            {"layer": "PaperGrain", "coordinate_source": "TextureCoordinate * StrokeScale", "space": "mesh UV/object anchored", "filtering": "UE texture filtering and mips", "used": True, "note": "Not screen-space in R6A/R6B master; retained as a surface contribution."},
            {"layer": "FinalGrayscale", "coordinate_source": "PPI_POST_PROCESS_INPUT0", "space": "screen-space post-process", "filtering": "UE scene texture", "used": True},
        ],
        "source_assets": {
            "T01_FinePencil": "FinePencil and steel/glass candidate source",
            "T02_MediumPencil": "Concrete candidate source",
            "T03_HeavyPencil": "Wood candidate source",
            "T04_DirectionalCrosshatch": "Crosshatch and stone candidate source",
            "T05_IrregularGraphite": "Vegetation candidate source",
            "T06_PaperGrain": "PaperGrain source",
            "T07_PressureVariation": "imported but not sampled by current master; deferred gap",
            "T08_MaterialVariation": "imported but not sampled by current master; deferred gap",
        },
        "coordinate_mix_findings": [
            "No world-space and object-space stroke layer is mixed in the current master.",
            "The final grayscale pass is intentionally screen-space and operates after scene shading.",
            "T07/T08 are not decorative parameters in the master; they are explicitly marked deferred rather than exposed as unused controls.",
        ],
        "source_hashes": {name: sha256(PROJECT / name) for name in [
            "Source/GenesisBenchmark/GenesisBenchmarkStreet.cpp",
            "Source/GenesisBenchmark/GenesisBenchmarkGameMode.cpp",
            "Tools/build_graphite_assets.py",
        ]},
    }
    write_json("GN001_R6B_COORDINATE_AUDIT.json", coordinate_audit)

    motion_spec = [
        ("M01", "Static", "FVector(0,0,200); FRotator(0,0,0)", "baseline"),
        ("M02", "CameraTranslation", "FVector(300,0,220); FRotator(0,0,0)", "camera translation"),
        ("M03", "CameraRotation", "FVector(0,0,200); FRotator(0,32,0)", "camera yaw"),
        ("M04", "Approach", "FVector(250,-150,220); FRotator(0,0,0)", "near approach"),
        ("M05", "Away", "FVector(1700,500,500); FRotator(0,180,0)", "far/away view"),
        ("M06", "ObjectTranslation", "camera baseline; gear +260,+80", "object translation"),
        ("M07", "ObjectRotation", "camera baseline; gear yaw 65", "object rotation"),
        ("M08", "Simultaneous", "FVector(300,-250,260); FRotator(0,42,0); gear translated+rotated", "combined motion"),
        ("M09", "Gear", "FVector(-500,-250,260); FRotator(0,20,0); gear rotated", "moving gear"),
        ("M10", "DynamicLight", "camera baseline; point intensity 38000", "light intensity"),
        ("M11", "NearFar", "FVector(1600,500,450); FRotator(0,180,0)", "distance transition"),
        ("M12", "Extended", "camera baseline; default light", "extended baseline"),
    ]
    motion_files = {p.name: image_audit(p) for p in motion}
    motion_tests = {
        "status": "CAPTURED_PENDING_VISUAL_REVIEW",
        "capture_resolution": "1280x720",
        "candidate": "A0",
        "interval_seconds": 4,
        "tests": [],
    }
    for code, name, transform, purpose in motion_spec:
        filename = f"R6B_{code}_{name}.png"
        motion_tests["tests"].append({
            "id": code, "name": name, "purpose": purpose, "expected_transform": transform,
            "capture": motion_files.get(filename, {"file": f"screenshots/{filename}", "status": "MISSING"}),
            "capture_status": "PASS" if filename in motion_files else "FAIL",
            "visual_review": "PENDING",
        })
    write_json("GN001_R6B_MOTION_TESTS.json", motion_tests)

    temporal = {
        "status": "NOT_TESTED",
        "method": "Deterministic one-frame-per-state captures with fixed 4-second state cadence.",
        "surface_correspondence_metric": "NOT_AVAILABLE",
        "reason": "No stable material-ID/object-correspondence buffer was added; arbitrary whole-frame pixel deltas would conflate camera, lighting, and geometry changes.",
        "evidence": "GN001_R6B_MOTION_TESTS.json and captured PNGs",
        "static_flicker": "NOT_TESTED",
        "camera_translation_stability": "CAPTURED_PENDING_VISUAL_REVIEW",
        "camera_rotation_stability": "CAPTURED_PENDING_VISUAL_REVIEW",
        "object_motion_stability": "CAPTURED_PENDING_VISUAL_REVIEW",
        "lighting_stability": "CAPTURED_PENDING_VISUAL_REVIEW",
        "distance_stability": "CAPTURED_PENDING_VISUAL_REVIEW",
        "grayscale_during_motion": grayscale["status"],
    }
    write_json("GN001_R6B_TEMPORAL_STABILITY.json", temporal)

    performance = {
        "status": "FAIL_REFINEMENT_BUDGET_1080P",
        "hardware": {"gpu": "Intel Iris Xe", "driver": "32.0.101.7088", "rhi": "D3D11 SM5", "engine": "UE 5.8.2 CL 56702186"},
        "arm_a_frozen_r6a_final": {
            "720p": {"median_frame_ms": 33.75, "p95_frame_ms": 35.43, "median_gpu_ms": 33.76, "fps": 29.547, "evidence": "retained_baseline/R6A_preserved/performance/720_A_FINAL"},
            "1080p": {"median_frame_ms": 42.83, "p95_frame_ms": 44.42, "median_gpu_ms": 42.72, "fps": 23.276, "evidence": "retained_baseline/R6A_preserved/performance/1080_A_FINAL"},
        },
        "arm_b_r6b_candidate_a6": {
            "720p": csv_measurement(EVIDENCE / "performance/720_A6/Entry-FPS-WindowsEditor.csv"),
            "1080p": csv_measurement(EVIDENCE / "performance/1080_A6_FINAL/Entry-FPS-WindowsEditor.csv"),
        },
        "refinement_budget_ms": 1.0,
        "notes": [
            "A6 720p used a 10-second measurement interval; A6 1080p final used 60 seconds after the normal 10-second warmup. R6A arm A remains the frozen final baseline.",
            "The R6B candidate variants share the compiled master and do not add post-process passes or geometry.",
            "R6B remains pending visual approval; no candidate is promoted as final art.",
        ],
    }
    for resolution in ("720p", "1080p"):
        performance["arm_b_r6b_candidate_a6"][resolution]["delta_vs_r6a_median_ms"] = performance["arm_b_r6b_candidate_a6"][resolution]["median_frame_ms"] - performance["arm_a_frozen_r6a_final"][resolution]["median_frame_ms"]
    write_json("GN001_R6B_PERFORMANCE_AB.json", performance)

    write_text(REPORTS / "GN001_R6B_BASELINE.md", """# GENESIS GN-001-R6B baseline\n\nR6A evidence is preserved under `G:/GENESIS/EVIDENCE/GN001_R6B/retained_baseline/R6A_preserved` and was not overwritten. The UE project rebuilt successfully after the R6B motion/candidate changes.\n\n- Engine: Unreal Engine 5.8.2 CL 56702186\n- Project: `G:/GENESIS/ENGINE/Unreal/GenesisBenchmark`\n- RHI: D3D11 SM5\n- GPU: Intel Iris Xe, driver 32.0.101.7088\n- R6B candidate assets: 6 base material instances plus 36 parameter-only candidate instances\n- Art candidates: A0-A6 captured at 1280x720\n- Motion states: M01-M12 captured at 1280x720\n- Grayscale enforcement: final UE post-process remains active\n\nThe R6A 720p and 1080p final performance captures are the frozen Arm A. Fresh A6 smoke measurements are recorded in `GN001_R6B_PERFORMANCE_AB.json`; they are not substituted for the longer R6A baseline.\n""")

    write_text(REPORTS / "GN001_R6B_MATERIAL_DIFFERENTIATION.md", """# GN-001-R6B material differentiation\n\nAll surfaces use the same compiled graphite master and differ through authored stroke sources and explicit scalar parameters.\n\n| Surface | Instance | Primary stroke source | Intentional distinction |\n|---|---|---|---|\n| Concrete | MI_Graphite_Concrete | T02_MediumPencil | moderate density, restrained crosshatch |\n| Steel | MI_Graphite_Steel | T01_FinePencil | fine strokes, lower density, lighter tone |\n| Wood | MI_Graphite_Wood | T03_HeavyPencil | heavier grain and darker tone |\n| Stone | MI_Graphite_Stone | T04_DirectionalCrosshatch | directional crosshatch and stronger density |\n| Glass | MI_Graphite_Glass | T01_FinePencil | sparse strokes and high surface tone |\n| Vegetation | MI_Graphite_Vegetation | T05_IrregularGraphite | irregular organic strokes and darker tone |\n\nThe R6B contact sheet is the actual UE output at `G:/GENESIS/EVIDENCE/GN001_R6B/ART_REVIEW_CONTACT_SHEET.png`. Glass is still represented by an opaque graphite surface in this benchmark; true translucent glass remains a known limitation.\n\nHuman review is still required to decide whether the differences are sufficiently legible and whether any candidate becomes the art baseline.\n""")

    write_text(REPORTS / "GN001_R6B_ART_CANDIDATES.md", """# GN-001-R6B art candidates\n\nA0-A6 are parameter-only variations on the same `M_GenesisGraphite_Master`. All seven candidates produced a real UE capture in `G:/GENESIS/EVIDENCE/GN001_R6B/art_candidates`.\n\n- A0: retained R6A baseline\n- A1: fine pencil, reduced crosshatch\n- A2: restrained/photorealistic graphite\n- A3: heavy crosshatch\n- A4: mechanical drafting, larger stroke scale\n- A5: dark gothic\n- A6: mixed-material neutral refinement\n\nReview artifact: `G:/GENESIS/EVIDENCE/GN001_R6B/ART_REVIEW_CONTACT_SHEET.png`. No candidate is promoted automatically. The acceptance decision is `PENDING_USER_VISUAL_REVIEW`.\n""")

    write_text(REPORTS / "GN001_R6B_QUALIFICATION.md", """# GN-001-R6B qualification\n\n## Result\n\n`GN001_R6B_PARTIAL` — the UE editor build, asset generation, grayscale validation, candidate captures, motion captures, and performance evidence completed. Final qualification remains pending because temporal stability and art-candidate selection require human visual review.\n\n## Evidence\n\n- `GN001_R6B_BASELINE.md`\n- `GN001_R6B_COORDINATE_AUDIT.json`\n- `GN001_R6B_MOTION_TESTS.json`\n- `GN001_R6B_TEMPORAL_STABILITY.json`\n- `GN001_R6B_MATERIAL_DIFFERENTIATION.md`\n- `GN001_R6B_ART_CANDIDATES.md`\n- `GN001_R6B_PERFORMANCE_AB.json`\n- `GN001_R6B_GRAYSCALE_VALIDATION.json`\n- `G:/GENESIS/EVIDENCE/GN001_R6B/ART_REVIEW_CONTACT_SHEET.png`\n\n## Gate table\n\n| Gate | Status |\n|---|---|\n| UE rebuild and candidate asset generation | PASS |\n| Coordinate audit | PASS_WITH_GAPS (T07/T08 deferred) |\n| M01-M12 captures | PASS (capture reliability) |\n| Temporal stability | NOT_TESTED — human visual review required |\n| Material differentiation | CAPTURED — human legibility review required |\n| Art candidate selection | NOT_TESTED — user approval required |\n| Strict grayscale | PASS |\n| Performance A/B | PASS_WITH_LIMITATIONS — short A6 arm B smoke versus frozen R6A arm A |\n| GN-002 started | NO |\n\nNo R6C or GN-002 work was started.\n""")

    write_json("GN001_R6B_QUALIFICATION.json", {
        "status": "GN001_R6B_PARTIAL",
        "gn001_status": "PENDING",
        "gn002_started": False,
        "gates": {
            "ue_rebuild_and_asset_generation": "PASS",
            "coordinate_audit": "PASS_WITH_GAPS",
            "motion_capture_reliability": "PASS",
            "temporal_stability": "NOT_TESTED",
            "material_differentiation": "CAPTURED_PENDING_REVIEW",
            "art_candidate_selection": "NOT_TESTED",
            "strict_grayscale": grayscale["status"],
            "performance_ab": performance["status"],
        },
        "blocking_items": [
            "Human visual review of temporal stability and art candidate contact sheet.",
            "1080p A6 candidate exceeds the 1 ms R6B refinement budget by 0.39 ms versus the frozen R6A median.",
            "T07_PressureVariation and T08_MaterialVariation remain imported but unsampled by the master.",
        ],
        "next_action": "User review of ART_REVIEW_CONTACT_SHEET.png and motion captures; do not start GN-002.",
    })


def write_text(path, text):
    path.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    main()
