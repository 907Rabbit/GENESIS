"""Independent PNG decode and absolute grayscale audit for CORE-003E R4B captures."""
import csv, hashlib, json, struct, sys, zlib
from pathlib import Path

NAMES = [
    "01_initial.png",
    "02_first_displacement.png",
    "03_second_displacement.png",
    "04_paused.png",
    "05_resumed.png",
]

def read_chunks(data):
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("bad_signature")
    pos = 8
    chunks = []
    while pos + 12 <= len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        ctype = data[pos + 4:pos + 8]
        start = pos + 8
        end = start + length
        if end + 4 > len(data):
            raise ValueError("truncated_chunk")
        chunk = data[start:end]
        expected = zlib.crc32(ctype + chunk) & 0xFFFFFFFF
        actual = struct.unpack(">I", data[end:end + 4])[0]
        if expected != actual:
            raise ValueError("bad_crc_" + ctype.decode("ascii", "replace"))
        chunks.append((ctype, chunk))
        pos = end + 4
        if ctype == b"IEND":
            break
    else:
        raise ValueError("missing_iend")
    return chunks

def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c

def decode_png(path):
    data = Path(path).read_bytes()
    chunks = read_chunks(data)
    ihdr = next(chunk for ctype, chunk in chunks if ctype == b"IHDR")
    width, height, bit_depth, color_type, interlace = struct.unpack(">IIBBBxx", ihdr[:13])
    if bit_depth != 8 or interlace != 0 or color_type not in (2, 6):
        raise ValueError(f"unsupported_png_{bit_depth}_{color_type}_{interlace}")
    channels = 3 if color_type == 2 else 4
    raw = b"".join(chunk for ctype, chunk in chunks if ctype == b"IDAT")
    rows = zlib.decompress(raw)
    stride = width * channels
    out = bytearray(height * stride)
    src = 0
    prior = bytearray(stride)
    for y in range(height):
        filter_type = rows[src]
        src += 1
        row = bytearray(rows[src:src + stride])
        src += stride
        if filter_type == 1:
            for i in range(stride):
                left = row[i - channels] if i >= channels else 0
                row[i] = (row[i] + left) & 255
        elif filter_type == 2:
            for i in range(stride):
                row[i] = (row[i] + prior[i]) & 255
        elif filter_type == 3:
            for i in range(stride):
                left = row[i - channels] if i >= channels else 0
                row[i] = (row[i] + ((left + prior[i]) // 2)) & 255
        elif filter_type == 4:
            for i in range(stride):
                left = row[i - channels] if i >= channels else 0
                up_left = prior[i - channels] if i >= channels else 0
                row[i] = (row[i] + paeth(left, prior[i], up_left)) & 255
        elif filter_type != 0:
            raise ValueError("bad_filter")
        out[y * stride:(y + 1) * stride] = row
        prior = row
    return data, width, height, channels, out

def audit(root):
    root = Path(root)
    images = []
    violations = 0
    for name in NAMES:
        path = root / name
        blob, width, height, channels, pixels = decode_png(path)
        digest = hashlib.sha256(blob).hexdigest().upper()
        bad = 0
        total = width * height
        nonblack = 0
        acc = [0, 0, 0]
        for i in range(total):
            o = i * channels
            r, g, b = pixels[o], pixels[o + 1], pixels[o + 2]
            if r != g or g != b:
                bad += 1
            if r or g or b:
                nonblack += 1
            acc[0] += r
            acc[1] += g
            acc[2] += b
        violations += bad
        images.append({
            "filename": name,
            "sha256": digest,
            "width": width,
            "height": height,
            "channels": channels,
            "pixels": total,
            "grayscale_violations": bad,
            "nonblack_pixels": nonblack,
            "mean_rgb": [acc[0] / total, acc[1] / total, acc[2] / total],
            "png_structure": "valid",
        })
    visual = list(csv.DictReader((root / "VISUAL_CHECKPOINT_RESULTS.csv").open(newline="")))
    hash_errors = []
    for row, image in zip(visual, images):
        recorded = row.get("image_sha256", "")
        if recorded not in ("", "PENDING_INDEPENDENT_HASH") and recorded.upper() != image["sha256"]:
            hash_errors.append(image["filename"])
        row["image_sha256"] = image["sha256"]
        if int(row["image_width"]) != image["width"] or int(row["image_height"]) != image["height"]:
            hash_errors.append(image["filename"] + "_dimensions")
        if row["image_filename"] != image["filename"]:
            hash_errors.append(image["filename"] + "_name")
    captures = [row["capture_id"] for row in visual]
    result = {
        "images": images,
        "grayscale_violations": violations,
        "distinct_capture_ids": len(set(captures)) == 5,
        "capture_ids": captures,
        "hash_or_identity_errors": hash_errors,
        "absolute_grayscale": violations == 0,
    }
    (root / "IMAGE_VALIDATION.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    (root / "GRAYSCALE_AUDIT.json").write_text(json.dumps({
        "rule": "R=G=B on every decoded RGB pixel",
        "tolerance": "none",
        "post_process_applied": False,
        "grayscale_violations": violations,
        "per_image": [{k: image[k] for k in ("filename", "sha256", "width", "height", "pixels", "grayscale_violations", "nonblack_pixels")} for image in images],
    }, indent=2), encoding="utf-8")
    with (root / "VISUAL_CHECKPOINT_RESULTS.csv").open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(visual[0].keys()))
        writer.writeheader()
        writer.writerows(visual)
    print(json.dumps({"grayscale_violations": violations, "errors": hash_errors, "captures": captures}))
    return 0 if violations == 0 and not hash_errors and len(set(captures)) == 5 else 1

if __name__ == "__main__":
    sys.exit(audit(sys.argv[1]))
