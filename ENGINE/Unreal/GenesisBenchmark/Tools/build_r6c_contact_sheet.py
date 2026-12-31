"""Build the R6C review sheet from captured PNGs without image enhancement."""
from pathlib import Path
from PIL import Image, ImageDraw


ROOT = Path(r"G:/GENESIS/EVIDENCE/GN001_R6C")
OUT = ROOT / "ART_REVIEW_COMPARISON.png"
THUMB_W, THUMB_H, LABEL_H = 320, 180, 34
COLS = 4


def main():
    items = [
        ("R6A rollback", ROOT / "retained_r6a/R6A_preserved/screenshots/S02_Diagnostic_Illuminated.png"),
        ("R6B A6 baseline", ROOT / "retained_r6b/R6B_preserved/art_candidates/A6_Static.png"),
        ("AB13 optimized", ROOT / "screenshots/R6C_AB13_Static.png"),
        ("AB13 no dynamic light", ROOT / "screenshots/R6C_AB13_NO_DYNAMIC_LIGHT_Static.png"),
        ("LOW_GRAPHITE", ROOT / "screenshots/R6C_LOW_GRAPHITE_Static.png"),
        ("MEDIUM_GRAPHITE", ROOT / "screenshots/R6C_MEDIUM_GRAPHITE_Static.png"),
        ("HIGH_GRAPHITE", ROOT / "screenshots/R6C_HIGH_GRAPHITE_Static.png"),
        ("TECHNICAL_DRAFTING", ROOT / "screenshots/R6C_TECHNICAL_DRAFTING_Static.png"),
        ("Concrete", ROOT / "screenshots/R6C_Concrete_Static.png"),
        ("Steel", ROOT / "screenshots/R6C_Steel_Static.png"),
        ("Wood", ROOT / "screenshots/R6C_Wood_Static.png"),
        ("Stone", ROOT / "screenshots/R6C_Stone_Static.png"),
        ("Glass", ROOT / "screenshots/R6C_Glass_Static.png"),
        ("Vegetation", ROOT / "screenshots/R6C_Vegetation_Static.png"),
        ("Wide city", ROOT / "retained_r6b/R6B_preserved/screenshots/R6B_M01_Static.png"),
        ("Close architecture", ROOT / "retained_r6b/R6B_preserved/screenshots/R6B_M04_Approach.png"),
        ("Moving machinery", ROOT / "retained_r6b/R6B_preserved/screenshots/R6B_M09_Gear.png"),
        ("Bright lighting", ROOT / "retained_r6b/R6B_preserved/screenshots/R6B_M10_DynamicLight.png"),
        ("Dark/away lighting", ROOT / "retained_r6b/R6B_preserved/screenshots/R6B_M05_Away.png"),
    ]
    rows = (len(items) + COLS - 1) // COLS
    sheet = Image.new("RGB", (COLS * THUMB_W, rows * (THUMB_H + LABEL_H)), (235, 233, 227))
    draw = ImageDraw.Draw(sheet)
    for i, (label, path) in enumerate(items):
        x = (i % COLS) * THUMB_W
        y = (i // COLS) * (THUMB_H + LABEL_H)
        if path.exists():
            image = Image.open(path).convert("RGB")
            image.thumbnail((THUMB_W, THUMB_H), Image.Resampling.LANCZOS)
            sheet.paste(image, (x + (THUMB_W - image.width) // 2, y + (THUMB_H - image.height) // 2))
            draw.rectangle((x, y, x + THUMB_W - 1, y + THUMB_H - 1), outline=(80, 80, 80), width=2)
        else:
            draw.rectangle((x, y, x + THUMB_W - 1, y + THUMB_H - 1), outline=(170, 50, 50), width=2)
            draw.text((x + 12, y + 70), "NOT CAPTURED", fill=(150, 30, 30))
        draw.text((x + 10, y + THUMB_H + 8), label, fill=(20, 20, 20))
    sheet.save(OUT, format="PNG", optimize=True)
    print(f"wrote {OUT} ({sheet.width}x{sheet.height})")


if __name__ == "__main__":
    main()
