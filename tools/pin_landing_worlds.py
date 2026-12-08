"""Pin each landing world of ArcaneConduit.esm to its planet, in place.

A landing WRLD carries BGSWorldSpaceOverlay_Component with SNAM (star system
ID) and PNAM (planet ID). The mod's worlds were written like PCMShipLanding01,
with -1 / -1: a pad the game drops on whatever planet the ship is landing on.
Entered through a load door (the test hall's teleport pads) such a world has
no planet, so the player arrives in a void: no terrain, 0.00 g, no sky
(bot run pads_20261204-223126). Vanilla worlds that belong to one planet
(NewAtlantis: 0x11720 / 3) carry the pair, and a door into them loads the
planet (bot run door_to_exterior_20261204-222153).

The pair is read from the PNDT whose CNAM pins the world: its GNAM holds
(system, parent planet, planet).

With the pair alone the arrival had a planet and a sky but no ground: the
player fell past z -1400 (bot run pad_ground_20261204-235830). Compared with
every vanilla overlay world a planet CNAM pins (72 in Starfield.esm), the
mod's worlds lacked two more things, both set here:

* WRLD record flag 0x4. 68 of the 72 pinned vanilla worlds carry it (LC172World,
  NewAtlantis); none of the 358 unpinned ones does.
* SFBK NAM5, the base surface block the overlay block was cut from. All 72
  have one; the mod's were 0. PCMShipLanding01, whose layout the mod's blocks
  copy, names OverlayBlockLandingOverlay05 (0x0007F56F), so that is used.

Every change is a same-size overwrite of existing bytes.

    python pin_landing_worlds.py --plan
    python pin_landing_worlds.py --stage                      # from the installed plugin
    python pin_landing_worlds.py --stage --source <plugin>    # e.g. the staged one

Stages to Build/Data; install with tools/install_build.py.
"""
from __future__ import annotations

import argparse
import struct
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
COMPRESSED = 0x40000
OVERLAY = b"BGSWorldSpaceOverlay_Component\0"
PINNED_WORLD_FLAG = 0x4            # WRLD record flag of planet-pinned vanilla worlds
BASE_BLOCK = 0x0007F56F            # OverlayBlockLandingOverlay05, PCMShipLanding01's SFBK NAM5


def _records(buf: bytes, off: int, end: int, want: set[bytes]):
    """(offset, signature) of every wanted record, groups walked in file order."""
    while off < end:
        sig = buf[off:off + 4]
        size = struct.unpack_from("<I", buf, off + 4)[0]
        if sig == b"GRUP":
            yield from _records(buf, off + 24, off + size, want)
            off += size
        else:
            if sig in want:
                yield off, sig
            off += 24 + size


def _subs(body: bytes):
    """(tag, data offset, length) of each subrecord."""
    i = big = 0
    while i + 6 <= len(body):
        tag = body[i:i + 4]
        n = struct.unpack_from("<H", body, i + 4)[0]
        if big:
            n, big = big, 0
        if tag == b"XXXX":
            big = struct.unpack_from("<I", body, i + 6)[0]
        else:
            yield tag, i + 6, n
        i += 6 + n


def _body(buf: bytes, off: int) -> bytes:
    size, flags = struct.unpack_from("<II", buf, off + 4)
    raw = buf[off + 24:off + 24 + size]
    return zlib.decompress(raw[4:]) if flags & COMPRESSED else raw


def _edid(body: bytes) -> str:
    for tag, at, n in _subs(body):
        if tag == b"EDID":
            return body[at:at + n].split(b"\0", 1)[0].decode("latin1")
    return ""


def planet_pins(buf: bytes, head_end: int) -> dict[int, tuple[str, int, int]]:
    """{world FormID: (planet EditorID, system ID, planet ID)} from every PNDT that pins a world."""
    out: dict[int, tuple[str, int, int]] = {}
    for off, _sig in _records(buf, head_end, len(buf), {b"PNDT"}):
        body = _body(buf, off)
        worlds: list[int] = []
        ids = None
        for tag, at, n in _subs(body):
            if tag == b"CNAM" and n and n % 20 == 0:        # (latitude, longitude, world) per pin
                worlds += [struct.unpack_from("<I", body, at + k + 16)[0] for k in range(0, n, 20)]
            elif tag == b"GNAM" and n == 12:                # system, parent planet, planet
                ids = struct.unpack_from("<iii", body, at)
        for world in worlds:
            if ids is None:
                raise SystemExit(f"{_edid(body)} pins world {world:08X} but has no 12-byte GNAM")
            if world in out and out[world][1:] != (ids[0], ids[2]):
                raise SystemExit(f"world {world:08X} is pinned by two planets: {out[world][0]} and {_edid(body)}")
            out[world] = (_edid(body), ids[0], ids[2])
    return out


def pin(buf: bytes) -> tuple[bytes, list[str], int]:
    """(patched file, plan lines, worlds changed)."""
    head_end = 24 + struct.unpack_from("<I", buf, 4)[0]
    pins = planet_pins(buf, head_end)
    out = bytearray(buf)
    plan: list[str] = []
    changed = 0
    seen: set[int] = set()
    # {SFBK FormID: (file offset of its 4-byte NAM5, current value)}
    base_at: dict[int, tuple[int, int]] = {}
    for off, _sig in _records(buf, head_end, len(buf), {b"SFBK"}):
        flags, form_id = struct.unpack_from("<II", buf, off + 8)
        if flags & COMPRESSED:
            continue
        body = buf[off + 24:off + 24 + struct.unpack_from("<I", buf, off + 4)[0]]
        for tag, at, n in _subs(body):
            if tag == b"NAM5" and n == 4:
                base_at[form_id] = (off + 24 + at, struct.unpack_from("<I", body, at)[0])
    for off, _sig in _records(buf, head_end, len(buf), {b"WRLD"}):
        flags, form_id = struct.unpack_from("<II", buf, off + 8)
        body = buf[off + 24:off + 24 + struct.unpack_from("<I", buf, off + 4)[0]]
        if flags & COMPRESSED:
            if form_id in pins:
                raise SystemExit(f"{form_id:08X}: compressed WRLD, cannot be patched in place")
            continue
        inside, star_at, planet_at, block = False, None, None, 0
        for tag, at, n in _subs(body):
            if tag == b"BFCB":
                inside = body[at:at + n] == OVERLAY
            elif tag == b"BFCE":
                inside = False
            elif inside and n == 4 and tag == b"SNAM":
                star_at = at
            elif inside and n == 4 and tag == b"PNAM":
                planet_at = at
            elif inside and n == 4 and tag == b"BNAM":
                block = struct.unpack_from("<I", body, at)[0]
        edid = _edid(body)
        if star_at is None or planet_at is None:
            if form_id in pins:
                raise SystemExit(f"{edid}: pinned by {pins[form_id][0]} but has no overlay component")
            continue
        now = struct.unpack_from("<i", body, star_at)[0], struct.unpack_from("<i", body, planet_at)[0]
        if form_id not in pins:
            plan.append(f"  {edid}: no planet pins this world, left at system {now[0]} planet {now[1]}")
            continue
        seen.add(form_id)
        planet, star_id, planet_id = pins[form_id]
        notes = []
        if now != (star_id, planet_id):
            struct.pack_into("<i", out, off + 24 + star_at, star_id)
            struct.pack_into("<i", out, off + 24 + planet_at, planet_id)
            notes.append(f"system {now[0]} planet {now[1]} -> system {star_id} planet {planet_id}")
        if not flags & PINNED_WORLD_FLAG:
            struct.pack_into("<I", out, off + 8, flags | PINNED_WORLD_FLAG)
            notes.append(f"record flag {flags:#x} -> {flags | PINNED_WORLD_FLAG:#x}")
        if block in base_at:
            at, value = base_at[block]
            if value == 0:
                struct.pack_into("<I", out, at, BASE_BLOCK)
                base_at[block] = (at, BASE_BLOCK)
                notes.append(f"surface block {block:08X} base 0 -> {BASE_BLOCK:08X}")
        elif block >> 24 == form_id >> 24:
            notes.append(f"!! surface block {block:08X} not found in this plugin")
        if notes:
            changed += 1
            plan.append(f"  {edid} ({planet}): " + "; ".join(notes))
        else:
            plan.append(f"  {edid} ({planet}): already pinned (system {star_id} planet {planet_id}, flag, base block)")
    for world in sorted(set(pins) - seen):
        plan.append(f"  {pins[world][0]} pins world {world:08X}, which is not in this plugin")
    return bytes(out), plan, changed


def move_pin(buf: bytes, stem: str, lat_deg: float, lon_deg: float) -> tuple[bytes, str]:
    """Put a planet's landing pin (PNDT CNAM latitude, longitude; radians in the file) somewhere else.

    The generator's pins are spread by planet ID with no regard for the terrain
    under them. The overlay block is laid at the height the planet has at the
    pin, flat, 300 m across: on a hillside it stands out as a butte (Foldwake's
    pad at z 85 with the ground 250 m east at z 23, bot run
    foldwake_terraces_20261205-003401). Moving the pin is the fix; the terrain
    at a pin is only known by going there.
    """
    import math
    head_end = 24 + struct.unpack_from("<I", buf, 4)[0]
    want = f"arc_pndt_{stem}".lower()
    for off, _sig in _records(buf, head_end, len(buf), {b"PNDT"}):
        flags = struct.unpack_from("<I", buf, off + 8)[0]
        body = _body(buf, off)
        if _edid(body).lower() != want:
            continue
        if flags & COMPRESSED:
            raise SystemExit(f"Arc_Pndt_{stem}: compressed record, cannot be patched in place")
        for tag, at, n in _subs(body):
            if tag == b"CNAM" and n == 20:
                old = struct.unpack_from("<2d", body, at)
                out = bytearray(buf)
                struct.pack_into("<2d", out, off + 24 + at, math.radians(lat_deg), math.radians(lon_deg))
                return bytes(out), (f"  Arc_Pndt_{stem}: pin ({math.degrees(old[0]):.2f}, {math.degrees(old[1]):.2f}) deg"
                                    f" -> ({lat_deg:.2f}, {lon_deg:.2f}) deg")
        raise SystemExit(f"Arc_Pndt_{stem}: no single 20-byte CNAM pin")
    raise SystemExit(f"Arc_Pndt_{stem}: not in this plugin")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true", help="show what would change; write nothing")
    ap.add_argument("--stage", action="store_true", help="write the patched plugin to Build/Data")
    ap.add_argument("--source", type=Path, help=f"plugin to patch (default: the installed {PLUGIN})")
    ap.add_argument("--move", action="append", default=[], metavar="STEM=LAT,LON",
                    help="move a planet's landing pin, degrees (repeatable), e.g. Foldwake=-4,60")
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    src = args.source or sfpaths.DATA / PLUGIN
    buf = src.read_bytes()
    out, plan, changed = pin(buf)
    for spec in args.move:
        stem, _, where = spec.partition("=")
        lat, _, lon = where.partition(",")
        out, line = move_pin(out, stem.strip(), float(lat), float(lon))
        plan.append(line)
        changed += 1
    print(f"{src}: {changed} landing world(s) to pin")
    print("\n".join(plan))
    if len(out) != len(buf):
        raise SystemExit("patched size differs: nothing written")
    if args.stage:
        if not changed:
            print("nothing to change, nothing written")
            return 0
        dest = sfpaths.STAGE / PLUGIN
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(out)
        print(f"staged {dest}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
