"""Tone down the solid purple chamber fill baked into weap_conduit TRELLIS albedo.

Rewrites baseColor (and optionally prep) GLB textures in place:
  - Detect saturated purple / magenta / violet pixels
  - Desaturate + darken toward gunmetal glass
  - Keep a faint cool rim so the chamber still reads as aether, not a purple blob

    python tone_conduit_chamber.py
    python tone_conduit_chamber.py --strength 0.85
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import io
import json
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = sfpaths.GAME_ROOT
JOB = ROOT / "SFMAG" / "dist" / "jobs" / "weap_conduit"
TARGETS = (
    JOB / "input" / "model.glb",
    JOB / "prep" / "model_prep.glb",
)


def _parse_glb(data: bytes) -> tuple[dict, bytes]:
    magic, version, length = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF":
        raise ValueError("not a GLB")
    off = 12
    js = bin_chunk = None
    while off + 8 <= len(data):
        clen, ctype = struct.unpack_from("<I4s", data, off)
        off += 8
        chunk = data[off : off + clen]
        off += clen
        if ctype == b"JSON":
            js = json.loads(chunk.decode("utf-8"))
        elif ctype == b"BIN\x00":
            bin_chunk = chunk
    if js is None or bin_chunk is None:
        raise ValueError("GLB missing JSON or BIN")
    return js, bin_chunk


def _pack_glb(js: dict, bin_chunk: bytes) -> bytes:
    js_bytes = json.dumps(js, separators=(",", ":")).encode("utf-8")
    # Pad JSON to 4-byte boundary with spaces.
    pad_js = (4 - (len(js_bytes) % 4)) % 4
    js_bytes = js_bytes + (b" " * pad_js)
    pad_bin = (4 - (len(bin_chunk) % 4)) % 4
    bin_padded = bin_chunk + (b"\x00" * pad_bin)
    total = 12 + 8 + len(js_bytes) + 8 + len(bin_padded)
    out = bytearray()
    out += struct.pack("<4sII", b"glTF", 2, total)
    out += struct.pack("<I4s", len(js_bytes), b"JSON")
    out += js_bytes
    out += struct.pack("<I4s", len(bin_padded), b"BIN\x00")
    out += bin_padded
    return bytes(out)


def _image_bytes(js: dict, bin_chunk: bytes, image_index: int) -> tuple[bytes, int]:
    image = js["images"][image_index]
    bv = js["bufferViews"][image["bufferView"]]
    start = bv.get("byteOffset", 0)
    length = bv["byteLength"]
    return bin_chunk[start : start + length], image["bufferView"]


def tone_rgba(arr: np.ndarray, strength: float) -> tuple[np.ndarray, float]:
    """Desaturate/darken purple chamber fill. Returns (rgba uint8-ready, purple_frac)."""
    rgba = arr.astype(np.float32) / 255.0
    r, g, b, a = rgba[..., 0], rgba[..., 1], rgba[..., 2], rgba[..., 3]
    mx = np.maximum(np.maximum(r, g), b)
    mn = np.minimum(np.minimum(r, g), b)
    sat = np.divide(mx - mn, mx, out=np.zeros_like(mx), where=mx > 1e-5)

    # Purple / magenta / violet: blue-leaning with red, green depressed.
    purple_amt = np.clip((r + b) * 0.5 - g, 0.0, 1.0)
    blue_bias = np.clip(b - g * 0.85, 0.0, 1.0)
    mask = (sat > 0.22) & (purple_amt > 0.06) & (blue_bias > 0.04) & (b > 0.18)
    purple_frac = float(mask.mean())

    # Target: dark cool glass / faint aether, not a solid purple fill.
    # Keep a little cool chroma so the chamber still reads as charged.
    lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
    glass = np.stack(
        [
            lum * 0.55 + 0.04,
            lum * 0.58 + 0.045,
            lum * 0.72 + 0.08,
            a,
        ],
        axis=-1,
    )
    aether_rim = np.stack(
        [
            np.clip(lum * 0.35 + 0.10, 0, 1),
            np.clip(lum * 0.40 + 0.12, 0, 1),
            np.clip(lum * 0.55 + 0.22, 0, 1),
            a,
        ],
        axis=-1,
    )
    # Brighter purple edges keep a thin cool rim; deep fill goes glass-dark.
    rim = np.clip((sat - 0.35) / 0.45, 0.0, 1.0)[..., None]
    target = glass * (1.0 - rim * 0.55) + aether_rim * (rim * 0.55)

    mix = (mask.astype(np.float32) * strength)[..., None]
    out = rgba * (1.0 - mix) + target * mix

    # Extra: crush leftover high-sat purple so the chamber does not read "filled".
    mx2 = np.maximum(np.maximum(out[..., 0], out[..., 1]), out[..., 2])
    mn2 = np.minimum(np.minimum(out[..., 0], out[..., 1]), out[..., 2])
    sat2 = np.divide(mx2 - mn2, mx2, out=np.zeros_like(mx2), where=mx2 > 1e-5)
    purple2 = np.clip((out[..., 0] + out[..., 2]) * 0.5 - out[..., 1], 0.0, 1.0)
    leftover = (sat2 > 0.40) & (purple2 > 0.10) & (out[..., 2] > out[..., 1])
    crush = (leftover.astype(np.float32) * strength * 0.75)[..., None]
    grey = np.stack([mx2 * 0.45, mx2 * 0.48, mx2 * 0.55, out[..., 3]], axis=-1)
    out = out * (1.0 - crush) + grey * crush

    return (np.clip(out, 0, 1) * 255.0).astype(np.uint8), purple_frac


def rebuild_bin_with_image(
    js: dict, bin_chunk: bytes, image_index: int, png_bytes: bytes
) -> tuple[dict, bytes]:
    """Replace one image bufferView and rebuild a contiguous BIN + bufferViews."""
    images = js["images"]
    views = js["bufferViews"]
    # Collect every bufferView payload in order of appearance in BIN.
    ordered = sorted(
        enumerate(views),
        key=lambda iv: (iv[1].get("byteOffset", 0), iv[0]),
    )
    new_bin = bytearray()
    new_views = [None] * len(views)
    target_bv = images[image_index]["bufferView"]

    for idx, view in ordered:
        if idx == target_bv:
            payload = png_bytes
        else:
            start = view.get("byteOffset", 0)
            payload = bin_chunk[start : start + view["byteLength"]]
        # Align each view to 4 bytes (glTF recommendation).
        pad = (4 - (len(new_bin) % 4)) % 4
        new_bin.extend(b"\x00" * pad)
        new_view = dict(view)
        new_view["byteOffset"] = len(new_bin)
        new_view["byteLength"] = len(payload)
        new_views[idx] = new_view
        new_bin.extend(payload)

    js = dict(js)
    js["bufferViews"] = new_views
    if "buffers" in js and js["buffers"]:
        buf0 = dict(js["buffers"][0])
        buf0["byteLength"] = len(new_bin)
        js["buffers"] = [buf0] + list(js["buffers"][1:])
    return js, bytes(new_bin)


def tone_glb(path: Path, strength: float, dry_run: bool = False) -> dict:
    data = path.read_bytes()
    js, bin_chunk = _parse_glb(data)
    if not js.get("images"):
        return {"path": str(path), "skipped": "no images"}

    # Base color is image 0 for this TRELLIS export.
    img_bytes, _ = _image_bytes(js, bin_chunk, 0)
    img = Image.open(io.BytesIO(img_bytes)).convert("RGBA")
    toned, purple_frac = tone_rgba(np.asarray(img), strength)
    out_img = Image.fromarray(toned, "RGBA")
    buf = io.BytesIO()
    out_img.save(buf, format="PNG", optimize=True)
    png_bytes = buf.getvalue()

    js2, bin2 = rebuild_bin_with_image(js, bin_chunk, 0, png_bytes)
    packed = _pack_glb(js2, bin2)
    result = {
        "path": str(path),
        "purple_frac_before": round(purple_frac, 4),
        "png_before": len(img_bytes),
        "png_after": len(png_bytes),
        "glb_before": len(data),
        "glb_after": len(packed),
        "strength": strength,
    }
    if not dry_run:
        bak = path.with_suffix(path.suffix + ".pre_tone.bak")
        if not bak.exists():
            bak.write_bytes(data)
            result["backup"] = str(bak)
        path.write_bytes(packed)
        # Preview next to job for quick eyeballing.
        preview = path.parent / f"{path.stem}_chamber_toned.png"
        out_img.save(preview)
        result["preview"] = str(preview)
    return result


def main() -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--strength",
        type=float,
        default=0.88,
        help="0..1 how hard to crush purple fill (default 0.88)",
    )
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()
    strength = float(np.clip(args.strength, 0.0, 1.0))
    any_ok = False
    for path in TARGETS:
        if not path.is_file():
            print(f"skip missing {path}")
            continue
        info = tone_glb(path, strength, dry_run=args.dry_run)
        print(json.dumps(info, indent=2))
        any_ok = True
    return 0 if any_ok else 2


if __name__ == "__main__":
    raise SystemExit(main())
