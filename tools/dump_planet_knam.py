"""Dump PNDT body KNAM (Biome Noise) from Starfield.esm.

xEdit: Noise Filename, Biome Frequency, Terrain Height Frequency,
Noise Type, Terrain Height Seed, Terrain Max Height (m). This is the
Genesis heightfield knob on the planet record — not overlay BTD sculpt.

  python dump_planet_knam.py
"""
from __future__ import annotations

import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import DATA, load_index, read_record  # noqa: E402

OUT = Path(__file__).resolve().parent / "_planet_knam_dump.txt"

NAMED = (
    "JemisonPlanetData",
    "LinnaeusIV-bPlanetData",
    "VoliiAlphaPlanetData",
    "AkilaPlanetData",
    "MarsPlanetData",
    "EarthPlanetData",
    "TitanPlanetData",
    "VecteraPlanetData",
)


def parse_knam(blob: bytes) -> dict | None:
    if len(blob) < 4:
        return None
    nlen = struct.unpack_from("<I", blob, 0)[0]
    off = 4
    name = ""
    if nlen:
        if off + nlen > len(blob):
            return None
        name = blob[off : off + nlen].split(b"\x00", 1)[0].decode("utf-8", "replace")
        off += nlen
    if off + 25 > len(blob):
        return {"name": name, "raw": len(blob), "short": True}
    freq, terrain_freq = struct.unpack_from("<dd", blob, off)
    off += 16
    noise_type, seed, max_h = struct.unpack_from("<Bif", blob, off)
    return {
        "name": name,
        "freq": freq,
        "terrain_freq": terrain_freq,
        "noise_type": noise_type,
        "seed": seed,
        "max_h": max_h,
        "raw": len(blob),
    }


def body_knam(rec) -> bytes | None:
    in_body = False
    for s in rec.subs:
        if s.tag == b"BDST":
            in_body = True
            continue
        if s.tag == b"BDED":
            in_body = False
            continue
        if in_body and s.tag == b"KNAM":
            return s.data
    return None


def main() -> int:
    src = DATA / "Starfield.esm"
    print(f"indexing {src} ...")
    entries = [e for e in load_index(src) if e.sig == "PNDT"]
    print(f"  {len(entries)} PNDT")

    lines = ["Starfield PNDT KNAM (Biome Noise) dump", ""]
    parsed: list[tuple[str, dict]] = []
    types = Counter()
    named_ok = 0
    for e in entries:
        rec = read_record(src, e)
        blob = body_knam(rec)
        if blob is None:
            continue
        info = parse_knam(blob)
        if not info or info.get("short"):
            continue
        parsed.append((e.edid, info))
        types[info["noise_type"]] += 1
        if e.edid in NAMED:
            named_ok += 1
            lines.append(
                f"{e.edid}  file={info['name'] or '(empty)'}  "
                f"biome_f={info['freq']:.6g}  terrain_f={info['terrain_freq']:.6g}  "
                f"type={info['noise_type']}  seed={info['seed']}  "
                f"max_h={info['max_h']:.3f} m  bytes={info['raw']}"
            )

    lines.append("")
    lines.append(f"=== {len(parsed)} PNDT with parsed KNAM ===")
    lines.append(f"noise_type counts {dict(sorted(types.items()))}")
    if parsed:
        freqs = [p[1]["freq"] for p in parsed]
        tfs = [p[1]["terrain_freq"] for p in parsed]
        hs = [p[1]["max_h"] for p in parsed]
        seeds = [p[1]["seed"] for p in parsed]
        names = Counter(p[1]["name"] or "(empty)" for p in parsed)
        lines.append(f"biome_freq min/max/median {min(freqs):.6g} {max(freqs):.6g} {sorted(freqs)[len(freqs)//2]:.6g}")
        lines.append(f"terrain_freq min/max/median {min(tfs):.6g} {max(tfs):.6g} {sorted(tfs)[len(tfs)//2]:.6g}")
        lines.append(f"max_h min/max/median {min(hs):.3f} {max(hs):.3f} {sorted(hs)[len(hs)//2]:.3f}")
        nonzero_h = [h for h in hs if h]
        lines.append(f"max_h nonzero {len(nonzero_h)} / {len(hs)}")
        if nonzero_h:
            lines.append(f"  nonzero min/max {min(nonzero_h):.3f} {max(nonzero_h):.3f}")
        lines.append(f"seed zero {sum(1 for s in seeds if s == 0)} / {len(seeds)}")
        lines.append("filenames:")
        for fname, n in names.most_common(20):
            lines.append(f"  {fname!r}  x{n}")

        lines.append("")
        lines.append("=== non-default KNAM (not empty/1/1/0/0/0) ===")
        outliers = []
        for edid, info in parsed:
            default = (
                not info["name"]
                and info["freq"] == 1.0
                and info["terrain_freq"] == 1.0
                and info["noise_type"] == 0
                and info["seed"] == 0
                and info["max_h"] == 0.0
            )
            if not default:
                outliers.append((edid, info))
        lines.append(f"count {len(outliers)}")
        for edid, info in outliers:
            lines.append(
                f"  {edid}  file={info['name']!r}  "
                f"biome_f={info['freq']:.6g}  terrain_f={info['terrain_freq']:.6g}  "
                f"type={info['noise_type']}  seed={info['seed']}  max_h={info['max_h']:.3f}"
            )

        lines.append("")
        lines.append("=== extremes (max_h) ===")
        by_h = sorted(parsed, key=lambda p: p[1]["max_h"], reverse=True)
        for edid, info in by_h[:12]:
            lines.append(
                f"  {info['max_h']:8.1f} m  f={info['freq']:.4g}/{info['terrain_freq']:.4g}  "
                f"t={info['noise_type']} seed={info['seed']}  {edid}  {info['name'] or '-'}"
            )
        lines.append("")
        lines.append("=== extremes (terrain_freq) ===")
        by_tf = sorted(parsed, key=lambda p: p[1]["terrain_freq"], reverse=True)
        for edid, info in by_tf[:8]:
            lines.append(
                f"  tf={info['terrain_freq']:.6g}  max_h={info['max_h']:.1f}  {edid}"
            )

    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {OUT}  named={named_ok} parsed={len(parsed)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
