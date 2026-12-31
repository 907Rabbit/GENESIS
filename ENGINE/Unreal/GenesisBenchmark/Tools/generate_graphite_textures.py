#!/usr/bin/env python3
"""Deterministic, original grayscale graphite texture generator for GN-001-R6A."""
from __future__ import annotations

import argparse
import math
import random
import struct
import zlib
from pathlib import Path


def png_gray(path: Path, width: int, height: int, pixels: list[int]) -> None:
    def chunk(kind: bytes, payload: bytes) -> bytes:
        return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF)

    rows = b"".join(b"\x00" + bytes(pixels[y * width:(y + 1) * width]) for y in range(height))
    data = b"\x89PNG\r\n\x1a\n"
    data += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(rows, 9))
    data += chunk(b"IEND", b"")
    path.write_bytes(data)


def make_texture(kind: str, size: int, seed: int) -> list[int]:
    rng = random.Random(seed)
    out: list[int] = []
    phase = rng.random() * math.tau
    for y in range(size):
        for x in range(size):
            u = x / size
            v = y / size
            value = 238.0
            if kind == "fine_strokes":
                line = (math.sin((u * 92.0 + v * 18.0) * math.tau + phase) + 1.0) * 0.5
                value -= 120.0 * max(0.0, line - 0.75) / 0.25
                value -= rng.random() * 18.0
            elif kind == "medium_strokes":
                line = (math.sin((u * 38.0 - v * 7.0) * math.tau + phase) + 1.0) * 0.5
                value -= 150.0 * max(0.0, line - 0.68) / 0.32
                value -= rng.random() * 14.0
            elif kind == "heavy_strokes":
                line = (math.sin((u * 21.0 + v * 4.0) * math.tau + phase) + 1.0) * 0.5
                value -= 195.0 * max(0.0, line - 0.58) / 0.42
                value -= rng.random() * 22.0
            elif kind == "crosshatch":
                a = abs(math.sin((u * 28.0 + v * 8.0) * math.tau + phase))
                b = abs(math.sin((u * 8.0 - v * 28.0) * math.tau + phase * 1.7))
                value -= 150.0 * max(0.0, 1.0 - a * 8.0)
                value -= 115.0 * max(0.0, 1.0 - b * 8.0)
                value -= rng.random() * 15.0
            elif kind == "irregular":
                value -= 85.0 * (0.5 + 0.5 * math.sin(u * 13.0 + v * 17.0 + phase))
                value -= rng.random() * 42.0
            elif kind == "paper_grain":
                value = 226.0 + rng.random() * 25.0 + 4.0 * math.sin(u * 90.0 + phase)
            elif kind == "pressure":
                stroke = max(0.0, math.sin((u * 17.0 + v * 3.0) * math.tau + phase))
                value -= stroke * (40.0 + 90.0 * rng.random())
            elif kind == "material_variation":
                value -= 35.0 * math.sin(u * 5.0 + phase) * math.sin(v * 7.0 + phase * 0.5)
                value -= rng.random() * 55.0
            if kind != "paper_grain":
                value = 255.0 - value
            out.append(max(0, min(255, int(value))))
    return out


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", required=True)
    parser.add_argument("--size", type=int, default=256)
    args = parser.parse_args()
    output = Path(args.output)
    output.mkdir(parents=True, exist_ok=True)
    manifest = [
        ("T01_FinePencil", "fine_strokes", 1001),
        ("T02_MediumPencil", "medium_strokes", 1002),
        ("T03_HeavyPencil", "heavy_strokes", 1003),
        ("T04_DirectionalCrosshatch", "crosshatch", 1004),
        ("T05_IrregularGraphite", "irregular", 1005),
        ("T06_PaperGrain", "paper_grain", 1006),
        ("T07_PressureVariation", "pressure", 1007),
        ("T08_MaterialVariation", "material_variation", 1008),
    ]
    for name, kind, seed in manifest:
        png_gray(output / f"{name}.png", args.size, args.size, make_texture(kind, args.size, seed))
    (output / "generation_manifest.txt").write_text(
        "GN001-R6A deterministic texture generation\n"
        f"size={args.size}x{args.size}\n"
        "format=8-bit grayscale PNG\n"
        "seeds=" + ",".join(f"{name}:{seed}" for name, _, seed in manifest) + "\n",
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
