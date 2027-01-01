import hashlib, json, sys
from pathlib import Path

sys.path.insert(0, str(Path(r"G:\GENESIS\EVIDENCE\CORE004_A")))
from validate_r4b_images import decode_png

def main():
    root = Path(sys.argv[1])
    names = (
        "01-entry", "02-exploration", "03-selection", "04-motion",
        "05-paused", "06-measurements", "07-menu",
        "08-world-portal", "09-world-monoliths", "10-world-ridge",
        "11-world-archive-vault", "12-world-field-pad", "13-world-streamed-440m",
        "14-world-rotunda-03", "15-world-rift-bridge", "16-world-canyon-floor",
        "17-world-badlands-observatory", "18-world-survey-map", "19-world-polar-relay",
        "20-world-quality-preset", "21-world-lab-rooftop", "22-world-survey-terminal",
        "23-world-archive-spire", "24-world-basalt-cavern", "25-world-seismic-vault",
        "26-world-apex-overlook", "27-world-drafting-gallery", "28-world-archive-citadel",
        "29-world-pendulum-rotunda", "30-world-catwalk-concourse", "31-world-gantry-drydock", "32-world-gearworks-hall", "33-world-reading-room", "34-world-control-gallery", "35-world-specimen-laboratory", "36-world-collapsed-alley", "37-world-stream-crossing", "38-world-rocket-depot", "39-world-resource-scrap", "40-world-resource-stone", "41-world-resource-cells", "42-world-inventory",
    )
    results = []
    for name in names:
        path = root / f"{name}.png"
        blob, width, height, channels, pixels = decode_png(path)
        red = pixels[0::channels]
        green = pixels[1::channels]
        blue = pixels[2::channels]
        bad = sum(r != g or g != b for r, g, b in zip(red, green, blue))
        distinct = len(set(red))
        results.append({
            "file": path.name,
            "sha256": hashlib.sha256(blob).hexdigest().upper(),
            "width": width,
            "height": height,
            "grayscale_violations": bad,
            "distinct_gray_levels": distinct,
            "minimum": min(red),
            "maximum": max(red),
            "mean": sum(red) / len(red),
            "pass": (width, height) == (1280, 720) and bad == 0 and distinct > 32,
        })
    passed = all(image["pass"] for image in results)
    report = {"pass": passed, "images": results}
    (root / "grayscale-audit.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"pass": passed, "count": len(results), "total_violations": sum(i["grayscale_violations"] for i in results)}, indent=2))
    return 0 if passed else 1

if __name__ == "__main__":
    raise SystemExit(main())
