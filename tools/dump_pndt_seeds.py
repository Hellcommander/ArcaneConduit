"""Dump PNDT resource / HNAM random seeds (runtime PlanetData + starmap CSV).

xEdit: RSCS Resource Creation Seed is the named i32 on BGSPlanet::PlanetData
(resourceCreationSpeed). HNAM Random Seed is the last-but-one u32 of body
HNAM (survey CSV). Unique inhabited worlds may differ from generic globes.

  python dump_pndt_seeds.py
"""
from __future__ import annotations

import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import DATA, load_index, read_record  # noqa: E402
from sfform import unpack_biome_noise  # noqa: E402

OUT = Path(__file__).resolve().parent / "_planet_seed_dump.txt"

NAMED = (
    "JemisonPlanetData",
    "LinnaeusIV-bPlanetData",
    "KreetPlanetData",
    "VecteraPlanetData",
    "VenusPlanetData",
    "MarsPlanetData",
    "AkilaPlanetData",
    "HuygensIIIPlanetData",
    "BohrVI-bPlanetData",
    "PlutoPlanetData",
)


def body_sub(rec, tag: bytes) -> bytes | None:
    in_body = False
    for s in rec.subs:
        if s.tag == b"BDST":
            in_body = True
            continue
        if s.tag == b"BDED":
            in_body = False
            continue
        if in_body and s.tag == tag:
            return s.data
    return None


def header_rscs(rec) -> int | None:
    for s in rec.subs:
        if s.tag == b"RSCS" and len(s.data) >= 4:
            return struct.unpack_from("<i", s.data, 0)[0]
    return None


def unique_cell(dnam: bytes | None) -> bool | None:
    if not dnam or len(dnam) < 5:
        return None
    nlen = struct.unpack_from("<I", dnam, 0)[0]
    if 4 + nlen + 1 > len(dnam):
        return None
    return bool(dnam[4 + nlen])


def hnam_tail(blob: bytes | None) -> dict | None:
    """Last 16 bytes: Asteroids, Geostationary, Random Seed, Rings."""
    if not blob or len(blob) < 16:
        return None
    ast, geo, seed, rings = struct.unpack_from("<IIII", blob, len(blob) - 16)
    return {"asteroids": ast, "geostationary": geo, "seed": seed, "rings": rings, "bytes": len(blob)}


def knam_seed(rec) -> int | None:
    blob = body_sub(rec, b"KNAM")
    if not blob:
        return None
    try:
        return int(unpack_biome_noise(blob)["seed"])
    except ValueError:
        return None


def main() -> int:
    src = DATA / "Starfield.esm"
    print(f"indexing {src} ...")
    idx = load_index(src)
    pndt = [e for e in idx if e.sig == "PNDT"]
    lines = ["Starfield PNDT RSCS / HNAM random seed dump", ""]
    rscs_c: Counter[int] = Counter()
    hnam_c: Counter[int] = Counter()
    unique_rscs: list[tuple[str, int, int | None]] = []
    named_lines: list[str] = []
    n_hnam = 0
    n_rscs = 0
    n_unique = 0

    for e in pndt:
        rec = read_record(src, e)
        rscs = header_rscs(rec)
        hnam = hnam_tail(body_sub(rec, b"HNAM"))
        uniq = unique_cell(body_sub(rec, b"DNAM"))
        kseed = knam_seed(rec)
        if rscs is not None:
            n_rscs += 1
            rscs_c[rscs] += 1
        if hnam:
            n_hnam += 1
            hnam_c[hnam["seed"]] += 1
        if uniq:
            n_unique += 1
            unique_rscs.append((e.edid or "?", rscs if rscs is not None else 0, kseed))
        if e.edid in NAMED:
            named_lines.append(
                f"{e.edid}  unique={uniq}  RSCS={rscs}  "
                f"HNAM_seed={hnam['seed'] if hnam else None}  "
                f"KNAM_seed={kseed}  HNAM_bytes={hnam['bytes'] if hnam else 0}"
            )

    lines.extend(named_lines)
    lines.append("")
    lines.append(f"=== {len(pndt)} PNDT  RSCS={n_rscs}  HNAM={n_hnam}  unique_cell={n_unique} ===")
    lines.append(f"RSCS zero {rscs_c.get(0, 0)} / {n_rscs}  uniq_values={len(rscs_c)}")
    lines.append("RSCS top: " + ", ".join(f"{v}x{n}" for v, n in rscs_c.most_common(8)))
    lines.append(f"HNAM seed zero {hnam_c.get(0, 0)} / {n_hnam}  uniq_values={len(hnam_c)}")
    lines.append("HNAM seed top: " + ", ".join(f"{v}x{n}" for v, n in hnam_c.most_common(8)))
    nonzero_u = [(ed, r, k) for ed, r, k in unique_rscs if r]
    lines.append(f"unique_cell RSCS nonzero {len(nonzero_u)} / {n_unique}")
    lines.append("=== unique_cell with nonzero RSCS (first 40) ===")
    shown = 0
    for ed, r, k in unique_rscs:
        if not r:
            continue
        lines.append(f"  {ed:40} RSCS={r}  KNAM={k}")
        shown += 1
        if shown >= 40:
            break

    our = DATA / "ArcaneConduit.esm"
    if our.is_file():
        lines.append("")
        lines.append("=== ArcaneConduit PNDT seeds ===")
        oidx = load_index(our)
        for e in oidx:
            if e.sig != "PNDT" or not (e.edid or "").startswith("Arc_Pndt_"):
                continue
            rec = read_record(our, e)
            rscs = header_rscs(rec)
            hnam = hnam_tail(body_sub(rec, b"HNAM"))
            uniq = unique_cell(body_sub(rec, b"DNAM"))
            kseed = knam_seed(rec)
            lines.append(
                f"{e.edid}  unique={uniq}  RSCS={rscs}  "
                f"HNAM={hnam['seed'] if hnam else None}  KNAM={kseed}"
            )

    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {OUT} pndt={len(pndt)} unique={n_unique}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
