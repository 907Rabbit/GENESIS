import hashlib, json, sys
from pathlib import Path

sys.path.insert(0, str(Path(r"G:\GENESIS\EVIDENCE\CORE004_A")))
from validate_r4b_images import decode_png

def main():
    root = Path(sys.argv[1])
    paths = sorted(root.glob("*.png"))
    results = []
    for path in paths:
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
    passed = len(results) > 0 and all(image["pass"] for image in results)
    report = {"pass": passed, "count": len(results), "images": results}
    (root / "grayscale-audit.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"pass": passed, "count": len(results), "total_violations": sum(i["grayscale_violations"] for i in results), "files": [i["file"] for i in results]}, indent=2))
    return 0 if passed else 1

if __name__ == "__main__":
    raise SystemExit(main())
