"""Add the mod's own test cell, ArcCELLTestRange, to ArcaneConduit.esm in place.

Same contract as trim_planets.py / patch_record.py: the CK-maintained plugin
is never regenerated. One interior CELL with its children, and the STAT
records its showpieces need, are inserted (and replaced on a re-run); every
other byte stays. Stages to Build/Data; install with tools/install_build.py.

The cell is a hall, 180 x 150 m, floored with the vanilla 6 m gravel tile
(the tile has engine collision, so every part of the floor can be walked).
From the vanilla QA room QASmoke it keeps the COC marker, the lights and the
navmesh, which covers only the arena (x -15..9, y -9..15). Laid out on it:

    arena        named spawn markers (ArcTestRange_Spawn1..4) and a centre
    stations     one marker per area (ArcTestRange_Items, _Hazards, _Fixtures,
                 _ShipYard, _Rift<Stem>) for the bot to move the player to;
                 SFCoreFixes/tools/modbot/scenarios/test_range.json walks them
    east of it   items: weapons, ammo, aid, books, misc (one of each)
    west of it   nothing by default. It held one placed hazard per HAZD (the
                 spell/creature ground effects: Well, Sink, Swirl,
                 MicroSingularity pulled creatures and companions across the
                 arena); they are no longer placed (user request 2026-12-07).
                 --with-hazards puts them back. The ArcTestRange_Hazards
                 station stays so the station IDs after it do not move.
    north of it  activators, flora, furniture, statics
    far east     ship yard: every Meshes/ArcaneConduit/hull_sc*.nif, packed by
                 measured size; the strips run past the floor's edge. A hull
                 with a whole ship in MadScience_Biometal.esm is an activator
                 (ship picker, arc_shipterminal): activating it takes the
                 Foldwake pad and lands that ship there for the player.
    north        Infinite Rift bays: each exported level (Build/RiftLevels/
                 <Stem>, pieces staged or installed) assembled at 1:1

The Rift pieces have no engine collision yet (see rift_level_build.py), so a
bay shows a level standing on the hall floor; it cannot be climbed.

Object IDs 0xA80-0xFFF are reserved for this cell and its statics.

    python build_test_cell.py --plan
    python build_test_cell.py --stage
    python build_test_cell.py --stage --with-hazards   # also place every HAZD west of the arena
"""
from __future__ import annotations

import argparse
import array
import json
import math
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

from index import load_index, read_record  # noqa: E402
from sfform import acti, from_record, phzd, refr, stat  # noqa: E402
import ship_usables  # noqa: E402
from sfplugin import (  # noqa: E402
    Sub,
    zstring,
    _read_record,
    build_cell_children,
    build_group,
    interior_cell_block,
    iter_records,
    read_tes4,
)

PLUGIN = "ArcaneConduit.esm"
MASTER = "Starfield.esm"
DONOR_CELL = "QASmoke"
CELL_EDID = "ArcCELLTestRange"
CELL_FULL = "Arcane Conduit Test Range"
STAT_PREFIX = "Arc_TestRange_"   # EditorID prefix of the statics this tool owns

OWN = 0xFE000000          # file prefix of this small master's own records
ID_FIRST, ID_LAST = 0xA80, 0xFFF
PAD_FIRST = 0xFC0         # teleport pads keep fixed IDs at the end of the block: hall door, world door per landing world

TILE = 6.0                # the donor floor tile, centred on multiples of 6
FLOOR_TILE = "xxxMineGroundGravel6x6A"
# The hall floor itself: 32 m slabs (top at z 0, box collision, white metal tile).
# 750 donor 6 m gravel tiles used up most of the A80-FFF block; 30 slabs do the
# same job (2026-12-06, the ship fit-outs outgrew the block).
BIG_FLOOR = "BKit_Floor32x32_01"
BIG_TILE = 32.0
DROPPED = {FLOOR_TILE.lower(), "xxxminewallsmooth6x6a"}   # donor floor and walls: the hall has its own floor
HALL_X = (-60.0, 114.0)   # first and last tile centre
HALL_Y = (-6.0, 138.0)
LIGHT = "defaultLight04"  # donor light repeated over the hall
LIGHT_STEP = 24.0

FLOOR_Z = 0.4             # items are dropped from here and settle on the gravel

# (origin x, origin y, columns, step) per zone; rows grow in +y.
ITEM_SIGS = (b"WEAP", b"AMMO", b"ALCH", b"BOOK", b"MISC")
ITEM_ZONE = (15.0, -6.0, 14, 1.5)
FIXTURE_SIGS = (b"ACTI", b"FLOR", b"FURN", b"STAT")
FIXTURE_ZONE = (-11.5, 24.0, 4, 5.0)
HAZARD_ZONE = (-56.0, -6.0, 9, 4.0)
# Ship yard: (west edge x, south edge y, gap between hulls). Hulls are 4-35 m
# (SFMAG/tools/hull_sizes.py), so they are packed by their measured footprint:
# a strip of hulls runs north to the end of the hall, the next strip starts
# east of the widest hull in it. The strips run past the east edge of the
# floor - a static needs no floor, and the player looks at them from the
# ShipYard station, which stands 6 m west of the first hull.
HULL_YARD = (48.0, -3.0, 3.0)
HULL_BOX_UNMEASURED = (-4.0, -4.0, -3.0, 4.0, 4.0, 3.0)
HULL_GLOB = "hull_sc*.nif"
RIFT_BAY = (-58.0, 86.0, 2, 88.0, 54.0)   # first bay's min corner, bays per row, pitch x, pitch y
# Stations the bot walks between: (x, y, facing in degrees; 0 = north, 90 = east).
# Their FormIDs are the first ones after the cell (see build_cell), so a
# scenario can name them: cell A80, spawns A81-A85, stations A86 onwards,
# then one station per Rift bay in level order.
STATIONS = {
    "ArcTestRange_Items": (12.0, 2.0, 90.0),
    "ArcTestRange_Hazards": (-18.0, 10.0, 270.0),
    "ArcTestRange_Fixtures": (-3.0, 19.0, 0.0),
    "ArcTestRange_ShipYard": (42.0, 22.0, 90.0),
    "ArcTestRange_Viewer": (-3.0, -7.0, 0.0),      # looks at ArcTestRange_Center from 10 m
    "ArcTestRange_Pads": (28.0, 36.0, 0.0),        # looks at the teleport pad row from 10 m
}
RIFT_STATION_BACK = 14.0   # a Rift station stands this far south of its bay, facing it

# Teleport pads: one load door per landing world in a row, each linked to a
# return door on that world. A load door is the one link that moves the player
# out of the hall: console `cow` and Papyrus MoveTo do nothing from here
# (bot runs exterior_reach / door_to_exterior, 2026-12-04).
PAD_DOOR = "ElvGen_ExSm_DoorFull01_Load"
PAD_PREFIX = "ArcTestRange_Pad"      # EditorID prefix of every pad door (hall side and world side)
PAD_ROW = (12.0, 46.0, 4.5)          # first door x, row y, pitch: clear floor north of the items, west of the yard
                                     # (the first spot, west at y 40, lay inside the hazards' reach: zero g, debris)
PAD_ARRIVE = 2.5                     # the player arrives this far south of a hall pad, facing it
PAD_WORLD_OFFSET = (-8.0, -4.0)      # a world's return door stands this far from its COC marker
WORLD_RE = re.compile(r"ArcWRLD(\w+)Landing$")

# Ship picker: a yard hull that has a whole ship in MadScience_Biometal.esm is an
# activator, not a static. Activating it takes the SHIP_FIELD pad and lands that
# ship there (Papyrus arc_shipterminal -> arc_shipfield.Spawn). The ship plugin
# is not a master of this one; the script looks the ship up by object ID.
SHIP_PLUGIN = "MadScience_Biometal.esm"
SHIP_FIELD = "Foldwake"              # landing world whose pad the picker uses
SHIP_SCRIPT = "arc_shipterminal"
FITOUT_DIR = HERE.parent / "assets" / "Transcendence" / "ship_fitout"   # ship_fitout.py output
SHIP_EDID_RE = re.compile(r"^Arc_GBFM_Biometal(?:(VoidShark|SpaceShark)Ship(?:_(\w+))?|Ship_(\w+))$")

SPAWNS = {
    "ArcTestRange_Center": (-3.0, 3.0),
    "ArcTestRange_Spawn1": (-12.0, -6.0),
    "ArcTestRange_Spawn2": (6.0, -6.0),
    "ArcTestRange_Spawn3": (6.0, 12.0),
    "ArcTestRange_Spawn4": (-12.0, 12.0),
}


def _asset(rel: str) -> Path | None:
    """An asset file, installed or staged."""
    for root in (sfpaths.DATA, sfpaths.STAGE):
        if (root / rel).is_file():
            return root / rel
    return None


def _mesh_bounds(nif: Path) -> tuple[float, ...] | None:
    """(xmin, ymin, zmin, xmax, ymax, zmax) over the external .mesh files a NIF names.

    A .mesh stores int16 positions scaled by one float; node transforms inside
    the NIF are not applied (the hull and Rift exports keep them at identity).
    """
    out: list[float] | None = None
    for a, b in set(re.findall(rb"([0-9a-f]{20})[^0-9a-f]([0-9a-f]{20})", nif.read_bytes())):
        path = _asset(f"geometries/{a.decode()}/{b.decode()}.mesh")
        if path is None:
            continue
        buf = path.read_bytes()
        off = 8 + 2 * struct.unpack_from("<I", buf, 4)[0]
        scale, _weights, count = struct.unpack_from("<fII", buf, off)
        pos = array.array("h")
        pos.frombytes(buf[off + 12:off + 12 + 6 * count])
        k = scale / 32767.0
        box = [min(pos[i::3]) * k for i in range(3)] + [max(pos[i::3]) * k for i in range(3)]
        out = box if out is None else [min(out[i], box[i]) for i in range(3)] + [max(out[i], box[i]) for i in range(3, 6)]
    return tuple(out) if out else None


def _rift_levels() -> list[dict]:
    """Exported Rift levels whose piece NIFs are all staged or installed."""
    out = []
    root = sfpaths.GAME_ROOT / "Build" / "RiftLevels"
    for manifest in sorted(root.glob("*/manifest.json")):
        doc = json.loads(manifest.read_text(encoding="utf-8"))
        if doc.get("hub"):   # hub cells (Veil Mire cave) are not Rift levels; they have their own cell
            continue
        pieces = [p for p in doc.get("pieces", []) if p.get("nif")]
        if pieces and all(_asset(p["nif"]) for p in pieces):
            out.append(doc)
    return out


def _children(path: Path, entry) -> dict[int, list]:
    """{group type: [Record]} of the cell-children GRUP that follows a CELL."""
    with path.open("rb") as fh:
        fh.seek(entry.offset + 4)
        size = struct.unpack("<I", fh.read(4))[0]
        fh.seek(entry.offset + 24 + size)
        head = fh.read(24)
        gsize, label, gtype = struct.unpack_from("<IIi", head, 4)
        if head[:4] != b"GRUP" or gtype != 6 or label != entry.form_id:
            raise SystemExit(f"{entry.edid}: no cell-children group after the CELL")
        body = fh.read(gsize - 24)
    out: dict[int, list] = {}
    off = 0
    while off < len(body):
        sz, _label, typ = struct.unpack_from("<IIi", body, off + 4)
        sub, o, recs = body[off + 24:off + sz], 0, []
        while o < len(sub):
            rec, o = _read_record(sub, o)
            recs.append(rec)
        out[typ] = recs
        off += sz
    return out


def _remap(rec, mapping: dict[int, int]) -> None:
    """Point aligned FormID fields at their clones (ref links, NVNM parent cell)."""
    for sub in rec.subs:
        if sub.tag == b"EDID" or len(sub.data) < 4:
            continue
        data = bytearray(sub.data)
        for off in range(0, len(data) - 3, 4):
            fid = struct.unpack_from("<I", data, off)[0]
            if fid in mapping:
                struct.pack_into("<I", data, off, mapping[fid])
        sub.data = bytes(data)
    rec.sync()


def _on_floor(x: float, y: float) -> bool:
    half = TILE / 2 - 0.5
    return HALL_X[0] - half <= x <= HALL_X[1] + half and HALL_Y[0] - half <= y <= HALL_Y[1] + half


def _grid(zone: tuple[float, float, int, float], n: int) -> tuple[float, float]:
    x0, y0, cols, step = zone
    x, y = x0 + (n % cols) * step, y0 + (n // cols) * step
    if not _on_floor(x, y):
        raise SystemExit(f"layout puts a ref at ({x:.1f}, {y:.1f}), which is off the floor")
    return x, y


def _hull_yard(boxes: list[tuple[float, ...]]) -> list[tuple[float, float]]:
    """Origin (x, y) for each hull so the footprints stand side by side without overlap."""
    x_edge, y0, gap = HULL_YARD
    y_edge, strip = y0, 0.0
    out: list[tuple[float, float]] = []
    for box in boxes:
        size_x, size_y = box[3] - box[0], box[4] - box[1]
        if y_edge > y0 and y_edge + size_y > HALL_Y[1]:
            x_edge, y_edge, strip = x_edge + strip + gap, y0, 0.0
        out.append((x_edge - box[0], y_edge - box[1]))
        y_edge += size_y + gap
        strip = max(strip, size_x)
    return out


def _steps(lo: float, hi: float, step: float) -> list[float]:
    return [lo + i * step for i in range(int((hi - lo) / step + 1e-6) + 1)]


def _moved(template, form_id: int, pos: tuple[float, float, float]):
    """A copy of a placed ref at another position (same base, flags and extras)."""
    rec = from_record(template, edid="", form_id=form_id)
    rec.subs[:] = [s for s in rec.subs if s.tag != b"EDID"]
    for sub in rec.subs:
        if sub.tag == b"DATA":
            sub.data = struct.pack("<3f", *pos) + sub.data[12:]
    rec.sync()
    return rec


def _in_block(form_id: int) -> bool:
    return form_id >> 24 == OWN >> 24 and ID_FIRST <= form_id & 0xFFF <= ID_LAST


def ship_forms() -> dict[str, int]:
    """{hull NIF stem: ship GBFM object ID} from the installed or staged ship plugin."""
    path = sfpaths.DATA / SHIP_PLUGIN
    if not path.is_file():
        path = sfpaths.STAGE / SHIP_PLUGIN
    out: dict[str, int] = {}
    if not path.is_file():
        return out
    for r in iter_records(path, {b"GBFM"}):
        m = SHIP_EDID_RE.match(r.editor_id)
        if m:
            hull = "sc" + (m.group(3) or (m.group(1) + (m.group(2) or "")))
            out[f"hull_{hull}"] = r.form_id & 0xFFF
    return out


def _vmad(script: str, ints: list[tuple[str, int]]) -> bytes:
    """One script, int properties (VMAD v6, object format 2; same layout as build.py build_vmad)."""
    def ws(t: str) -> bytes:
        raw = t.encode("utf-8")
        return struct.pack("<H", len(raw)) + raw
    body = struct.pack("<hhh", 6, 2, 1) + ws(script) + b"\x00" + struct.pack("<H", len(ints))
    for name, value in ints:
        body += ws(name) + bytes((3, 1)) + struct.pack("<i", value)
    return body


def _xtel(target: int, pos: tuple[float, float, float], facing: float) -> bytes:
    """XTEL of a load door: the door it leads to, then where the player arrives (position, rotation)."""
    return struct.pack("<I6f8x", target, *pos, 0.0, 0.0, facing)


def landing_worlds(plugin: Path) -> list[dict]:
    """The plugin's landing worlds with the spot a visitor can stand on (the world's COC marker)."""
    worlds: dict[str, dict] = {}
    spots: dict[str, tuple] = {}
    for r in iter_records(plugin, {b"WRLD", b"REFR"}):
        if r.signature == b"WRLD":
            m = WORLD_RE.match(r.editor_id)
            if m:
                worlds[m.group(1)] = {"stem": m.group(1), "world": r.form_id}
        elif r.editor_id.startswith("Arc_REFR_") and r.editor_id.endswith("COC"):
            data, loc = r.sub(b"DATA"), r.sub(b"XLCN")
            spots[r.editor_id[len("Arc_REFR_"):-3]] = (struct.unpack_from("<6f", data), struct.unpack("<I", loc)[0] if loc else 0)
    out = []
    for stem in sorted(worlds):
        if stem in spots:
            (x, y, z, _rx, _ry, rz), location = spots[stem]
            out.append(worlds[stem] | {"pos": (x, y, z), "facing": rz, "location": location})
    return out


def build_cell(plugin: Path, master: Path, with_hazards: bool = False) -> tuple[bytes, bytes, bytes, int, list[str], dict[int, bytes], bytes]:
    """(CELL record + children group, new STAT records, new ACTI records, record count, plan lines, {world: return door record}, new FURN records)."""
    entries = load_index(master)
    by_edid = {e.edid.lower(): e for e in entries if e.edid}
    by_fid = {e.form_id: e for e in entries}
    donor_entry = by_edid[DONOR_CELL.lower()]
    donor = read_record(master, donor_entry)
    kids = _children(master, donor_entry)
    if set(kids) - {8, 9}:
        raise SystemExit(f"unexpected child groups in {DONOR_CELL}: {sorted(kids)}")

    next_id = ID_FIRST

    def take() -> int:
        nonlocal next_id
        if next_id >= PAD_FIRST:
            raise SystemExit(f"test cell needs more than {PAD_FIRST - ID_FIRST} object IDs")
        next_id += 1
        return OWN | (next_id - 1)

    def base_edid(r) -> str:
        name = r.sub(b"NAME")
        e = by_fid.get(struct.unpack("<I", name)[0]) if name else None
        return e.edid.lower() if e else ""

    floor_tile = next(r for r in kids.get(9, []) if base_edid(r) == FLOOR_TILE.lower())
    light = next(r for r in kids.get(9, []) if base_edid(r) == LIGHT.lower())
    kept_p = list(kids.get(8, []))
    kept_t = [r for r in kids.get(9, []) if base_edid(r) not in DROPPED]

    cell_id = take()
    levels = _rift_levels()
    bx, by, per_row, pitch_x, pitch_y = RIFT_BAY
    stations = {edid: (x, y, 0.0) for edid, (x, y) in SPAWNS.items()} | STATIONS
    for n, level in enumerate(levels):
        frame = level["frame"]
        stations[f"ArcTestRange_Rift{level['stem']}"] = (
            bx + (n % per_row) * pitch_x + (frame["x"][1] - frame["x"][0]) / 2,
            by + (n // per_row) * pitch_y - RIFT_STATION_BACK,
            0.0,
        )
    station_ids = {edid: take() for edid in stations}   # fixed IDs: allocated before anything that varies
    mapping = {donor.form_id: cell_id}
    for r in kept_p + kept_t:
        mapping[r.form_id] = take()

    def clone(r):
        rec = from_record(r, edid=r.editor_id, form_id=mapping[r.form_id])
        if not r.sub(b"EDID"):
            rec.subs[:] = [s for s in rec.subs if s.tag != b"EDID"]
            rec.sync()
        _remap(rec, mapping)
        return rec

    persistent = [clone(r) for r in kept_p]
    temporary = [clone(r) for r in kept_t]
    cell = from_record(donor, edid=CELL_EDID, form_id=cell_id, full=CELL_FULL)
    plan = [f"CELL {cell_id:08X} {CELL_EDID}: {len(persistent)}+{len(temporary)} refs kept from {DONOR_CELL} "
            f"({sum(r.signature == b'NAVM' for r in temporary)} navmesh)"]

    bay_rows = -(-len(levels) // per_row)
    hall_y = (HALL_Y[0], max(HALL_Y[1], by + bay_rows * pitch_y - TILE)) if levels else HALL_Y
    if hall_y != HALL_Y:
        raise SystemExit(f"{len(levels)} Rift levels need the hall to reach y {hall_y[1]:.0f}; raise HALL_Y")

    floor_z = struct.unpack_from("<3f", floor_tile.sub(b"DATA"), 0)[2]
    slab = by_edid[BIG_FLOOR.lower()].form_id
    xs, ys = [], []
    for (lo, hi), out in ((HALL_X, xs), (HALL_Y, ys)):
        lo, hi = lo - TILE / 2, hi + TILE / 2                 # the hall's edges (old tile centres +- 3 m)
        n = math.ceil((hi - lo) / BIG_TILE - 1e-6)
        first = (lo + hi) / 2 - (n - 1) * BIG_TILE / 2        # slabs centred on the hall; the overhang splits evenly
        out.extend(first + i * BIG_TILE for i in range(n))
    for y in ys:
        for x in xs:
            temporary.append(refr("", take(), base=slab, pos=(x, y, floor_z)))
    light_z = struct.unpack_from("<3f", light.sub(b"DATA"), 0)[2]
    lights = 0
    for y in _steps(HALL_Y[0] + LIGHT_STEP / 2, HALL_Y[1], LIGHT_STEP):
        for x in _steps(HALL_X[0] + LIGHT_STEP / 2, HALL_X[1], LIGHT_STEP):
            temporary.append(_moved(light, take(), (x, y, light_z)))
            lights += 1
    plan.append(f"  floor: {len(xs)} x {len(ys)} {BIG_FLOOR} = {len(xs) * BIG_TILE:.0f} x {len(ys) * BIG_TILE:.0f} m, {lights} lights")

    marker = by_edid["xmarkerheading"].form_id
    for edid, (x, y, facing) in stations.items():
        if not _on_floor(x, y):
            raise SystemExit(f"station {edid} at ({x:.1f}, {y:.1f}) is off the floor")
        persistent.append(refr(edid, station_ids[edid], base=marker, pos=(x, y, 0.0),
                               rot=(0.0, 0.0, math.radians(facing)), persistent=True))
    plan.append("  stations (player.moveto <id>): "
                + ", ".join(f"{edid[len('ArcTestRange_'):]} {fid & 0xFFF:03X}" for edid, fid in station_ids.items()))

    door = by_edid[PAD_DOOR.lower()].form_id
    world_doors: dict[int, bytes] = {}
    worlds = landing_worlds(plugin)
    if PAD_FIRST + 2 * len(worlds) - 1 > ID_LAST:
        raise SystemExit(f"{len(worlds)} landing worlds need more pad IDs than {PAD_FIRST:03X}-{ID_LAST:03X}")
    x0, pad_y, pitch = PAD_ROW
    for n, w in enumerate(worlds):
        hall_id, world_id = OWN | (PAD_FIRST + 2 * n), OWN | (PAD_FIRST + 2 * n + 1)
        x = x0 + n * pitch
        if not _on_floor(x, pad_y):
            raise SystemExit(f"teleport pad {w['stem']} at ({x:.1f}, {pad_y:.1f}) is off the floor")
        wx, wy, wz = w["pos"]
        # hall door -> the world's COC spot; world door -> just south of the hall door, facing it
        persistent.append(refr(f"{PAD_PREFIX}{w['stem']}", hall_id, base=door, pos=(x, pad_y, 0.0), persistent=True,
                               teleport=_xtel(world_id, w["pos"], w["facing"])))
        back = refr(f"{PAD_PREFIX}{w['stem']}Return", world_id, base=door,
                    pos=(wx + PAD_WORLD_OFFSET[0], wy + PAD_WORLD_OFFSET[1], wz), persistent=True,
                    location=w["location"], teleport=_xtel(hall_id, (x, pad_y - PAD_ARRIVE, 0.2), 0.0))
        world_doors[w["world"]] = back.encode()
    field_pad = next((PAD_FIRST + 2 * n for n, w in enumerate(worlds) if w["stem"] == SHIP_FIELD), None)
    plan.append("  teleport pads (hall door / return door): "
                + ", ".join(f"{w['stem']} {PAD_FIRST + 2 * n:03X}/{PAD_FIRST + 2 * n + 1:03X}" for n, w in enumerate(worlds)))

    own: dict[bytes, list] = {}
    wanted = set(ITEM_SIGS) | set(FIXTURE_SIGS) | ({b"HAZD"} if with_hazards else set())
    for r in iter_records(plugin, wanted):
        if not _in_block(r.form_id):   # an earlier build's statics are not content
            own.setdefault(r.signature, []).append(r)

    n = 0
    for sig in ITEM_SIGS:
        n += -n % ITEM_ZONE[2]  # each type starts a new row
        rows = sorted(own.get(sig, []), key=lambda r: r.editor_id)
        for r in rows:
            x, y = _grid(ITEM_ZONE, n)
            temporary.append(refr("", take(), base=r.form_id, pos=(x, y, FLOOR_Z)))
            n += 1
        if rows:
            plan.append(f"  items {sig.decode()}: {len(rows)}")
    n = 0
    for sig in FIXTURE_SIGS:
        rows = sorted(own.get(sig, []), key=lambda r: r.editor_id)
        for r in rows:
            x, y = _grid(FIXTURE_ZONE, n)
            temporary.append(refr("", take(), base=r.form_id, pos=(x, y, 0.0)))
            n += 1
        if rows:
            plan.append(f"  fixtures {sig.decode()}: {len(rows)}")
    # Hazards are off by default (2026-12-07): the pulling ones dragged creatures
    # and companions out of the arena during tests.
    hazards = sorted(own.get(b"HAZD", []), key=lambda r: r.editor_id)
    for n, r in enumerate(hazards):
        x, y = _grid(HAZARD_ZONE, n)
        persistent.append(phzd("", take(), base=r.form_id, pos=(x, y, 0.0)))
    plan.append(f"  hazards: {len(hazards)}" if with_hazards else "  hazards: none (pass --with-hazards to place them)")

    statics: list = []
    activators: list = []
    furniture: list = []
    ships = ship_forms() if field_pad is not None else {}

    def showpiece(edid: str, model: str, full: str) -> int:
        fid = take()
        statics.append(stat(edid, fid, model=model, full=full))
        return fid

    # The staged hull wins over the installed one: the yard must fit the sizes
    # this build will install, not the ones it replaces.
    hull_names = sorted({p.name for root in (sfpaths.DATA, sfpaths.STAGE)
                         for p in (root / "Meshes" / "ArcaneConduit").glob(HULL_GLOB)})
    hulls = [sfpaths.resolve_data(f"Meshes/ArcaneConduit/{name}") for name in hull_names]
    unmeasured = []
    boxes = []
    for nif in hulls:
        box = _mesh_bounds(nif)
        if box is None:
            unmeasured.append(nif.stem)
        boxes.append(box or HULL_BOX_UNMEASURED)
    pickers = 0
    hull_at: dict[str, tuple[float, float, float]] = {}
    for nif, box, (x, y) in zip(hulls, boxes, _hull_yard(boxes)):
        hull_at[nif.stem[len("hull_"):]] = (x, y, -box[2] + 0.2)
        name = re.sub(r"(?<=[a-z])(?=[A-Z])", " ", nif.stem.replace("hull_sc", ""))
        if nif.stem in ships:
            fid = take()
            rec = acti(STAT_PREFIX + "Ship_" + nif.stem[len("hull_"):], fid, model="ArcaneConduit\\" + nif.name,
                       full=f"{name} (land this ship)")
            rec.subs.insert(1, Sub(b"VMAD", _vmad(SHIP_SCRIPT, [("ShipID", ships[nif.stem]), ("PadID", field_pad)])))
            rec.sync()
            activators.append(rec)
            persistent.append(refr("", take(), base=fid, pos=(x, y, -box[2] + 0.2), persistent=True))
            pickers += 1
            continue
        base = showpiece(STAT_PREFIX + nif.stem, "ArcaneConduit\\" + nif.name, name + " hull")
        temporary.append(refr("", take(), base=base, pos=(x, y, -box[2] + 0.2)))
    yard_east = max((x + box[3] for box, (x, _y) in zip(boxes, _hull_yard(boxes))), default=HULL_YARD[0])
    plan.append(f"  ship yard: {len(hulls)} hulls, x {HULL_YARD[0]:.0f}..{yard_east:.0f}"
                + (f" ({len(unmeasured)} unmeasured, hung at 3 m)" if unmeasured else "")
                + f"; {pickers} are ship pickers ({SHIP_FIELD} pad {field_pad or 0:03X})")

    for n, level in enumerate(levels):
        frame = level["frame"]
        ox = bx + (n % per_row) * pitch_x - frame["x"][0]
        oy = by + (n // per_row) * pitch_y - frame["y"][0]
        for piece in level["pieces"]:
            px, py, pz = piece["position"]
            x, y = ox + px, oy + py
            if not _on_floor(x, y):
                raise SystemExit(f"Rift level {level['stem']}: piece {piece['name']} at ({x:.1f}, {y:.1f}) is off the floor")
            model = piece["nif"].replace("/", "\\").split("\\", 1)[1]  # MODL is relative to Meshes
            base = showpiece(STAT_PREFIX + piece["name"], model, f"Rift {level['stem']}")
            temporary.append(refr("", take(), base=base, pos=(x, y, pz + 0.1)))
        plan.append(f"  Rift bay {level['stem']}: {len(level['pieces'])} pieces, entry pad at ({ox:.0f}, {oy:.0f})")

    # Fit-outs (ship_fitout.py): the user's interior props on each hull's own inner
    # floor, placed inside the yard specimen. Allocated last so the picker and
    # pad IDs above do not move.
    prop_base: dict[str, int] = {}
    for fit_path in sorted(FITOUT_DIR.glob("*.json")):
        fit = json.loads(fit_path.read_text())
        if fit["hull"] not in hull_at:
            continue
        hx, hy, hz = hull_at[fit["hull"]]
        for prop in fit["props"]:
            if prop["name"] not in prop_base:
                model = prop["nif"].replace("/", "\\").split("\\", 1)[1]
                label = prop["name"].replace("int_sc", "").replace("_", " ")
                kind = ship_usables.role(prop["name"])
                if kind:   # the player can use it: vanilla furniture behaviour, our mesh
                    fid = take()
                    template = read_record(master, by_edid[ship_usables.TEMPLATES[kind].lower()])
                    furniture.append(ship_usables.furn(
                        template, edid=STAT_PREFIX + "Use_" + prop["name"], form_id=fid, model=model,
                        bounds=ship_usables.mesh_bounds(sfpaths.resolve_data(prop["nif"])), kind=kind,
                        full=f"{ship_usables.LABELS[kind]} ({fit['hull'].replace('sc', '', 1)})",
                        zstring=zstring, from_record=from_record))
                    prop_base[prop["name"]] = fid
                else:
                    prop_base[prop["name"]] = showpiece(STAT_PREFIX + "Fit_" + prop["name"], model, label)
            px, py, pz = prop["pos"]
            temporary.append(refr("", take(), base=prop_base[prop["name"]], pos=(hx + px, hy + py, hz + pz),
                                  rot=(0.0, 0.0, math.radians(prop["yaw"]))))
        ex, ey, ez = fit["entry"]
        inside = take()
        persistent.append(refr(f"ArcTestRange_{fit['hull']}Inside", inside, base=marker,
                               pos=(hx + ex, hy + ey, hz + ez), rot=(0.0, 0.0, 0.0), persistent=True))
        plan.append(f"  fit-out {fit['hull']}: {len(fit['props'])} props inside the yard hull; "
                    f"player.moveto {inside & 0xFFF:03X} to stand inside")
    plan.append(f"  object IDs {ID_FIRST:03X}-{next_id - 1:03X} of the reserved {ID_FIRST:03X}-{ID_LAST:03X}")
    blob = cell.encode() + build_cell_children(cell_id, persistent=persistent, temporary=temporary)
    count = 1 + len(persistent) + len(temporary) + len(statics) + len(activators) + len(furniture) + len(world_doors)
    return (blob, b"".join(r.encode() for r in statics), b"".join(r.encode() for r in activators), count, plan,
            world_doors, b"".join(r.encode() for r in furniture))


def _groups(buf: bytes, off: int, end: int) -> list[tuple[bytes, bytes]]:
    """[(24-byte group header, body)] of consecutive GRUPs."""
    out = []
    while off < end:
        if buf[off:off + 4] != b"GRUP":
            raise SystemExit(f"expected a GRUP at {off:#x}")
        size = struct.unpack_from("<I", buf, off + 4)[0]
        out.append((buf[off:off + 24], buf[off + 24:off + size]))
        off += size
    return out


def _regroup(head: bytes, body: bytes) -> bytes:
    return head[:4] + struct.pack("<I", len(body) + 24) + head[8:] + body


def _edid(record: bytes) -> str:
    """EditorID of an uncompressed record whose first subrecord is EDID."""
    if record[24:28] != b"EDID":
        return ""
    n = struct.unpack_from("<H", record, 28)[0]
    return record[30:30 + n].split(b"\0", 1)[0].decode("latin1")


def _cells(body: bytes) -> list[tuple[bytes, int]]:
    """[(CELL record + its children group, record count)] of a sub-block body."""
    out, off = [], 0
    while off < len(body):
        size = struct.unpack_from("<I", body, off + 4)[0]
        end = off + 24 + size
        count = 1
        if body[end:end + 4] == b"GRUP":
            gsize = struct.unpack_from("<I", body, end + 4)[0]
            o = end + 24
            while o < end + gsize:  # persistent / temporary groups
                isz = struct.unpack_from("<I", body, o + 4)[0]
                p = o + 24
                while p < o + isz:
                    count += 1
                    p += 24 + struct.unpack_from("<I", body, p + 4)[0]
                o += isz
            end += gsize
        out.append((body[off:end], count))
        off = end
    return out


def _world_doors(body: bytes, doors: dict[int, bytes]) -> tuple[bytes, int, set[int]]:
    """A WRLD top group with each world's return door in its persistent cell. Returns (body, removed, worlds done)."""
    out, removed, done, off = [], 0, set(), 0
    while off < len(body):
        size = struct.unpack_from("<I", body, off + 4)[0]
        if body[off:off + 4] != b"GRUP":                       # a WRLD record
            out.append(body[off:off + 24 + size])
            off += 24 + size
            continue
        head, inner = body[off:off + 24], body[off + 24:off + size]
        off += size
        world, gtype = struct.unpack_from("<Ii", head, 8)
        if gtype != 1:
            out.append(_regroup(head, inner))
            continue
        parts, o = [], 0
        while o < len(inner):
            isz = struct.unpack_from("<I", inner, o + 4)[0]
            if inner[o:o + 4] != b"GRUP":                      # the persistent CELL
                parts.append(inner[o:o + 24 + isz])
                o += 24 + isz
                continue
            ghead, gbody = inner[o:o + 24], inner[o + 24:o + isz]
            o += isz
            if struct.unpack_from("<i", ghead, 12)[0] != 6 or done & {world}:
                parts.append(_regroup(ghead, gbody))
                continue
            kids = []
            for khead, kbody in _groups(gbody, 0, len(gbody)):
                if struct.unpack_from("<i", khead, 12)[0] != 8:
                    kids.append(_regroup(khead, kbody))
                    continue
                kept, q = [], 0
                while q < len(kbody):
                    end = q + 24 + struct.unpack_from("<I", kbody, q + 4)[0]
                    if _edid(kbody[q:end]).startswith(PAD_PREFIX):
                        removed += 1
                    else:
                        kept.append(kbody[q:end])
                    q = end
                if world in doors:
                    kept.append(doors[world])
                    done.add(world)
                kids.append(_regroup(khead, b"".join(kept)))
            parts.append(_regroup(ghead, b"".join(kids)))
        out.append(_regroup(head, b"".join(parts)))
    return b"".join(out), removed, done


def insert(buf: bytes, cell_blob: bytes, stat_blob: bytes, added: int, doors: dict[int, bytes],
           acti_blob: bytes = b"", furn_blob: bytes = b"") -> tuple[bytes, int]:
    """Put the cell, its statics and the worlds' return doors in, replacing an earlier build. Returns (file, record delta)."""
    cell_id = struct.unpack_from("<I", cell_blob, 12)[0]
    block_no, sub_no = interior_cell_block(cell_id)
    head_end = 24 + struct.unpack_from("<I", buf, 4)[0]
    removed = 0
    out = []
    seen = set()
    for top_head, top_body in _groups(buf, head_end, len(buf)):
        label = top_head[8:12]
        seen.add(label)
        if label in (b"STAT", b"ACTI", b"FURN"):
            kept, off = [], 0
            while off < len(top_body):
                end = off + 24 + struct.unpack_from("<I", top_body, off + 4)[0]
                if _edid(top_body[off:end]).startswith(STAT_PREFIX):
                    removed += 1
                else:
                    kept.append(top_body[off:end])
                off = end
            out.append(_regroup(top_head, b"".join(kept) + {b"STAT": stat_blob, b"ACTI": acti_blob, b"FURN": furn_blob}[label]))
            continue
        if label == b"WRLD":
            body, gone, done = _world_doors(top_body, doors)
            if done != set(doors):
                raise SystemExit(f"no persistent cell group found for world(s) {[hex(w) for w in set(doors) - done]}")
            removed += gone
            out.append(_regroup(top_head, body))
            continue
        if label != b"CELL":
            out.append(_regroup(top_head, top_body))
            continue
        blocks = []  # [label, header, [[label, header, [cell blobs]]]]
        for bh, bb in _groups(top_body, 0, len(top_body)):
            subs = []
            for sh, sb in _groups(bb, 0, len(bb)):
                kept = []
                for blob, count in _cells(sb):
                    if _edid(blob) == CELL_EDID:
                        removed += count
                    else:
                        kept.append(blob)
                subs.append([struct.unpack_from("<I", sh, 8)[0], sh, kept])
            blocks.append([struct.unpack_from("<I", bh, 8)[0], bh, subs])
        block = next((b for b in blocks if b[0] == block_no), None)
        if block is None:
            block = [block_no, build_group(block_no, b"", group_type=2)[:24], []]
            blocks.append(block)
        sub = next((s for s in block[2] if s[0] == sub_no), None)
        if sub is None:
            sub = [sub_no, build_group(sub_no, b"", group_type=3)[:24], []]
            block[2].append(sub)
        sub[2].append(cell_blob)
        body = b"".join(
            _regroup(bh, b"".join(_regroup(sh, b"".join(cells)) for _l, sh, cells in subs if cells))
            for _l, bh, subs in blocks
            if any(cells for _l2, _sh, cells in subs)
        )
        out.append(_regroup(top_head, body))
    if not {b"STAT", b"CELL"} <= seen or (acti_blob and b"ACTI" not in seen) or (furn_blob and b"FURN" not in seen):
        raise SystemExit("the plugin has no STAT, ACTI, FURN or CELL group to extend")

    head = bytearray(buf[:head_end])
    i = 24
    while i + 6 <= len(head):
        n = struct.unpack_from("<H", head, i + 4)[0]
        if bytes(head[i:i + 4]) == b"HEDR":
            count = struct.unpack_from("<I", head, i + 10)[0]
            struct.pack_into("<I", head, i + 10, count + added - removed)
            break
        i += 6 + n
    else:
        raise SystemExit("TES4 has no HEDR")
    return bytes(head) + b"".join(out), added - removed


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true", help="show what would be placed; write nothing")
    ap.add_argument("--stage", action="store_true", help="write the patched plugin to Build/Data")
    ap.add_argument("--with-hazards", action="store_true",
                    help="also place one hazard per HAZD west of the arena (off since 2026-12-07)")
    ap.add_argument("--source", type=Path, help=f"plugin to patch (default: the installed {PLUGIN})")
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    src = args.source or sfpaths.DATA / PLUGIN
    tes4 = read_tes4(src)
    if not tes4.small or [m.lower() for m in tes4.masters][:1] != [MASTER.lower()]:
        raise SystemExit(f"{src.name}: expected a small master whose first master is {MASTER}")
    buf = src.read_bytes()

    cell_blob, stat_blob, acti_blob, added, plan, doors, furn_blob = build_cell(src, sfpaths.DATA / MASTER, args.with_hazards)
    out, delta = insert(buf, cell_blob, stat_blob, added, doors, acti_blob, furn_blob)
    dest = sfpaths.STAGE / PLUGIN
    check = dest.with_suffix(".testcell.tmp")
    # Any ID in the reserved block that survives outside this build belongs to someone else.
    check.parent.mkdir(parents=True, exist_ok=True)
    check.write_bytes(out)
    try:
        ids = [r.form_id for r in iter_records(check)]
    finally:
        check.unlink()
    twice = sorted({i for i in ids if ids.count(i) > 1}) if len(ids) != len(set(ids)) else []
    if twice:
        raise SystemExit(f"FormIDs used twice (the reserved block is taken by other records): {[hex(i) for i in twice[:8]]}")
    print("\n".join(plan))
    print(f"{added} record(s) for the cell; file {len(out) - len(buf):+d} bytes, {delta:+d} records")
    if args.stage:
        dest.write_bytes(out)
        from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
        _pforge_finish(dest)
        print(f"staged {dest}\ninstall: python tools/install_build.py --only {PLUGIN} --allow-factory-esm --apply")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
