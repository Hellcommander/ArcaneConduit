"""Table of doors that lead onto one of the mod's planets: door EditorID -> planet.

The engine generates a planet's first terrain tiles during the load that a
door (the test hall's pads, return doors) starts, while the player's cell is
still the departure cell. The DLL's per-planet terrain shape (TerrainOverlay
kPlanetShapes, Foldwake's terraces) only knew the planet from the player's
location ~10 s after arrival, so the tiles around the landing kept the
engine's shape (bot run ship_field_20261205-104611: "tile stage ran with no
planet shape" at load, shaped tiles only 40 s later).

This reads every REFR with XTEL in ArcaneConduit.esm, follows the destination
ref to its cell and worldspace (GRUP labels), and maps the world to the
planet whose PNDT CNAM pins it (pin_landing_worlds.planet_pins). The DLL
loads the table and arms the destination planet's shape when the player
activates one of these doors.

    python planet_doors.py           # show
    python planet_doors.py --stage   # -> Build/Data/SFSE/Plugins/ArcaneConduit/PlanetDoors.json
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402
from pin_landing_worlds import _body, _edid, _subs, planet_pins  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
OUT_REL = Path("SFSE/Plugins/ArcaneConduit/PlanetDoors.json")


def walk(buf: bytes):
    """Yield (offset, sig, form_id, cell, world) for every record, with its enclosing cell and world."""
    def rec(off: int, end: int, cell: int, world: int):
        while off < end:
            sig = buf[off:off + 4]
            size = struct.unpack_from("<I", buf, off + 4)[0]
            if sig == b"GRUP":
                label, gtype = struct.unpack_from("<Ii", buf, off + 8)
                c, w = cell, world
                if gtype == 1:            # world children
                    w = label
                elif gtype in (6, 8, 9, 10):  # cell children / persistent / temporary
                    c = label
                yield from rec(off + 24, off + size, c, w)
                off += size
            else:
                fid = struct.unpack_from("<I", buf, off + 12)[0]
                yield off, sig, fid, cell, world
                off += 24 + size
    head_end = 24 + struct.unpack_from("<I", buf, 4)[0]
    yield from rec(head_end, len(buf), 0, 0)


def build(buf: bytes) -> tuple[list[dict], list[str]]:
    head_end = 24 + struct.unpack_from("<I", buf, 4)[0]
    pins = planet_pins(buf, head_end)
    where: dict[int, tuple[int, int]] = {}
    doors: list[tuple[int, str, int]] = []
    for off, sig, fid, cell, world in walk(buf):
        if sig not in (b"REFR", b"ACHR"):
            continue
        where[fid] = (cell, world)
        body = _body(buf, off)
        for tag, at, n in _subs(body):
            if tag == b"XTEL" and n >= 4:
                doors.append((fid, _edid(body), struct.unpack_from("<I", body, at)[0]))
    out, notes = [], []
    for fid, edid, dest in doors:
        cell, world = where.get(dest, (0, 0))
        if world not in pins:
            continue
        planet = pins[world][0]
        if not edid:
            notes.append(f"door {fid:08X} -> {planet} has no EditorID; not listed")
            continue
        out.append({"door": edid, "planet": planet, "world": f"{world:08X}"})
    return out, notes


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--stage", action="store_true")
    a = ap.parse_args(argv)
    buf = (sfpaths.DATA / PLUGIN).read_bytes()
    doors, notes = build(buf)
    for d in doors:
        print(f"  {d['door']} -> {d['planet']}")
    for n in notes:
        print("  !", n)
    print(f"{len(doors)} door(s) onto the mod's planets")
    if a.stage:
        dest = sfpaths.STAGE / OUT_REL
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(json.dumps({"doors": doors}, indent=1), encoding="utf-8")
        print(f"staged {dest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
