"""Write the biome map (.biom) that makes a planet a real, generated planet.

Without `Data/PlanetData/BiomeMaps/<planet name>.biom` the engine has nothing
to generate for a planet, and it can only be visited through a hand-built
landing overlay. Format (checked against vanilla jemison/mars/vectera.biom
from "Starfield - PlanetData.ba2", 2026-12-03):

    u16 0x0105, u32 biome count, u32 biome FormID x count,
    u32 2 (hemispheres), then per hemisphere:
        u32 256, u32 256,
        u32 65536, u32 biome FormID x 65536   (row-major)
        u32 65536, u8 resource index x 65536

The FormIDs are RUNTIME ids. For a small master (ArcaneConduit.esm) that is
0xFE000000 | small-file index << 12 | local id, and the small-file index
depends on the load order, so a staged file is only right for one load
order. `--small-index` must match the running game (the MadScience log line
"[WorldGate] paused: place changed (0xfe015055)" shows it: 0x015). A
load-order-proof fix (remap at load in the DLL) is not built yet.

    python planet_biom.py Foldwake --small-index 0x015          # stage
    python planet_biom.py --read "Data/.../x.biom"              # inspect

The map is written from the planet's own PPBD biome list: each biome gets a
share of latitude bands in proportion to its chance, so one-biome planets
are uniform. Stages to Build/Data; install with tools/install_build.py.
"""
from __future__ import annotations

import argparse
import struct
import sys
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
sys.path.insert(0, str(HERE))
import sfpaths  # noqa: E402
import index as ix  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
MAGIC = 0x0105
GRID = 256
REL_DIR = Path("PlanetData") / "BiomeMaps"


def read_biom(blob: bytes) -> dict:
    magic, count = struct.unpack_from("<HI", blob, 0)
    if magic != MAGIC:
        raise ValueError(f"not a .biom (magic {magic:#x})")
    biomes = list(struct.unpack_from(f"<{count}I", blob, 6))
    off = 6 + 4 * count
    hemis = struct.unpack_from("<I", blob, off)[0]
    off += 4
    out = {"biomes": biomes, "hemispheres": []}
    for _ in range(hemis):
        w, h, n = struct.unpack_from("<III", blob, off)
        off += 12
        grid = struct.unpack_from(f"<{n}I", blob, off)
        off += 4 * n
        rn = struct.unpack_from("<I", blob, off)[0]
        off += 4
        res = blob[off:off + rn]
        off += rn
        out["hemispheres"].append({"size": (w, h), "biomes": Counter(grid), "resources": Counter(res)})
    if off != len(blob):
        raise ValueError(f"{len(blob) - off} trailing byte(s)")
    return out


def write_biom(biome_ids: list[int], shares: list[float]) -> bytes:
    """Latitude bands per hemisphere: row 0 is the equator side for both, so the
    first (largest-share) biomes sit at low latitudes and the last at the poles."""
    total = sum(shares) or 1.0
    rows: list[int] = []
    acc = 0.0
    for biome, share in zip(biome_ids, shares):
        acc += share / total * GRID
        rows += [biome] * (round(acc) - len(rows))
    rows = (rows + [biome_ids[-1]] * GRID)[:GRID]
    grid = b"".join(struct.pack("<I", b) * GRID for b in rows)
    hemi = struct.pack("<III", GRID, GRID, GRID * GRID) + grid + struct.pack("<I", GRID * GRID) + bytes(GRID * GRID)
    return struct.pack("<HI", MAGIC, len(biome_ids)) + struct.pack(f"<{len(biome_ids)}I", *biome_ids) \
        + struct.pack("<I", 2) + hemi + hemi


def planet_biomes(stem: str) -> tuple[str, list[tuple[int, float, str]]]:
    """(planet display name, [(local biome FormID, chance, EditorID)]) from the installed plugin."""
    src = sfpaths.DATA / PLUGIN
    entries = ix.load_index(src)
    by_id = {e.form_id: e for e in entries}
    planet = next((e for e in entries if e.sig == "PNDT" and e.edid == f"Arc_Pndt_{stem}"), None)
    if planet is None:
        raise SystemExit(f"Arc_Pndt_{stem} is not in {PLUGIN}")
    rec = ix.read_record(src, planet)
    name = ""
    biomes = []
    for s in rec.subs:
        if s.tag == b"ANAM" and not name:
            name = s.data.split(b"\0", 1)[0].decode("utf-8")
        elif s.tag == b"PPBD" and len(s.data) >= 8:
            fid, chance = struct.unpack_from("<If", s.data, 0)
            e = by_id.get(fid)
            if e is None or e.sig != "BIOM":
                raise SystemExit(f"PPBD biome {fid:08X} of {stem} is not a BIOM in {PLUGIN}")
            biomes.append((fid & 0xFFF, chance, e.edid))
    if not name or not biomes:
        raise SystemExit(f"{stem}: no ANAM name or no PPBD biome rows")
    return name, biomes


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("stem", nargs="?", help="planet stem, e.g. Foldwake")
    ap.add_argument("--small-index", help="small-file index of ArcaneConduit.esm in the running load order (hex)")
    ap.add_argument("--read", help="print what a .biom file holds")
    args = ap.parse_args(argv)

    if args.read:
        doc = read_biom(Path(args.read).read_bytes())
        print("biomes:", ", ".join(f"{b:08X}" for b in doc["biomes"]))
        for i, h in enumerate(doc["hemispheres"]):
            print(f"hemisphere {i}: {h['size']}, biome cells "
                  + ", ".join(f"{b:08X} x{n}" for b, n in h["biomes"].most_common())
                  + f"; resources {dict(h['resources'].most_common(4))}")
        return 0
    if not args.stem or args.small_index is None:
        ap.error("give a planet stem and --small-index (or --read FILE)")

    small = int(args.small_index, 16)
    if not 0 <= small <= 0xFFF:
        ap.error("--small-index is 0..0xFFF")
    name, biomes = planet_biomes(args.stem)
    ids = [0xFE000000 | (small << 12) | local for local, _c, _e in biomes]
    blob = write_biom(ids, [c for _l, c, _e in biomes])
    read_biom(blob)  # round-trip check

    dest = sfpaths.STAGE / REL_DIR / f"{name}.biom"
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(blob)
    print(f"staged {dest} ({len(blob)} bytes)")
    for (local, chance, edid), rid in zip(biomes, ids):
        print(f"  {edid} local {local:03X} -> runtime {rid:08X}, chance {chance:g}")
    print(f"install: python tools/install_build.py --only {(REL_DIR / dest.name).as_posix()} --apply")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
