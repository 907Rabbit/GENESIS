"""Build the GN-001-R6B art-review contact sheet from actual UE captures."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont


ROOT = Path(r"G:/GENESIS/EVIDENCE/GN001_R6B")
SOURCE = ROOT / "art_candidates"
OUTPUT = ROOT / "ART_REVIEW_CONTACT_SHEET.png"
NAMES = [f"A{i}" for i in range(7)]
THUMB_W, THUMB_H = 480, 270
LABEL_H = 42
COLS = 2
ROWS = 4


def main():
    sheet = Image.new("RGB", (COLS * THUMB_W, ROWS * (THUMB_H + LABEL_H)), (238, 236, 230))
    draw = ImageDraw.Draw(sheet)
    for index, name in enumerate(NAMES):
        x = (index % COLS) * THUMB_W
        y = (index // COLS) * (THUMB_H + LABEL_H)
        path = SOURCE / f"{name}_Static.png"
        if path.exists():
            image = Image.open(path).convert("RGB")
            image.thumbnail((THUMB_W, THUMB_H), Image.Resampling.LANCZOS)
            ox = x + (THUMB_W - image.width) // 2
            oy = y + (THUMB_H - image.height) // 2
            sheet.paste(image, (ox, oy))
            draw.rectangle((x, y, x + THUMB_W - 1, y + THUMB_H - 1), outline=(80, 80, 80), width=2)
        else:
            draw.rectangle((x, y, x + THUMB_W - 1, y + THUMB_H - 1), outline=(180, 60, 60), width=2)
            draw.text((x + 18, y + 18), "MISSING CAPTURE", fill=(150, 30, 30))
        draw.text((x + 14, y + THUMB_H + 10), f"{name}  |  {path.name}", fill=(25, 25, 25))
    sheet.save(OUTPUT, format="PNG", optimize=True)
    print(f"wrote {OUTPUT} ({sheet.width}x{sheet.height})")


if __name__ == "__main__":
    main()
