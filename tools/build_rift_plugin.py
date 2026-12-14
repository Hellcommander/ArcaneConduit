"""ArcaneConduit_Rift.esm: the Infinite Rift and its way in, the Veil Mire cave (medium master).

Medium master since 2026-12-11 (user: "lets make the inf dungeon a medium
plugin"): FD prefix, 16-bit object IDs 0x800-0xFFFF. The blocks below 0x1000
keep the IDs they had as a small master; 0x1000-0xFFFF is free for the later
stages (recycled sectors, portal registry, factions, more levels and hubs).

The Rift's entrance is in the Veil Mire cave under Veil Nursery (user, 2026-12-06).
Everything lives in this companion plugin; ArcaneConduit.esm gets no new
records (it is a small master with ~145 free IDs). Like every companion it has
Starfield.esm as its only master and is tied to ArcaneConduit.esm only
indirectly, by EditorID, through the bind file the DLL applies:

    SFSE/Plugins/ArcaneConduit/RiftBind.json
      surface   the cave-mouth activator the DLL places beside the player on
                Veil Nursery (planet EditorID), leading down into the cave
      cave      arrival marker / cell / entrance; the Veil descent's cave
                marker (VmBridge GetVeilMireCaveMarker) resolves to "arrive"
      relocate  ArcaneConduit.esm refs of the old (geometry-less) ArcCELLVeilMire
                -> marker in the new cave; RiftDungeon moves each one once
      levels    one entry per Rift level cell: spawn / gate / return / beacon /
                bloom / encounter pads; RiftDungeon picks one per floor

Fixed ID blocks (same scheme as the test hall and the planet props, so a
re-run never moves an ID):

    0x800-0x87F  shared: keyword, rewards, reward list, activator bases
    0x840-0x84F  cave shell: vanilla rock tunnel refs in the cave cell
    0x880-0x8BF  hub: the Veil Mire cave (cell, markers, entrance, pieces)
    0x8C0 + n*0x40  Rift level n, n = index in rift_levels.json "levels"
                 +0 CELL  +1 spawn  +2 gate  +3 gate portal  +4 return
                 +5 beacon  +6 bloom  +7..+0xB pads  +0x10.. piece STAT/REFR pairs
                 +0x38..+0x3F lights (QASmoke defaultLight04; the hub too)
    0xD80 + n*0x10  ore veins of level n (8 each)
    0xEB0 + h*0x70  Rift hub h (hand-built rest stop, never re-laid):
                 +0 CELL  +1 arrive  +2 gate  +3 gate portal  +4 way back
                 +5 safe  +6..+0xB furniture  +0xC..+0xF faction slots
                 +0x10..+0x11 portal slots  +0x12..+0x67 pieces  +0x68..+0x6F lights

Geometry comes from rift_level_build.py (Build/RiftLevels/<Stem>/manifest.json);
a level or hub is only included when all its piece NIFs are staged or installed.

    python build_rift_plugin.py --plan
    python build_rift_plugin.py --stage

Stages Build/Data/ArcaneConduit_Rift.esm and the bind file. Nothing goes into Data/.
"""
from __future__ import annotations

import argparse
import json
import math
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402
from sfform import KYWD_NONE, acti, cell, flst, kywd, misc, refr, stat  # noqa: E402
from sfplugin import Sub, build_group, build_tes4, local_form_id, pack_interiors, validate_plugin  # noqa: E402

PLUGIN = "ArcaneConduit_Rift.esm"
OUT = sfpaths.STAGE / PLUGIN
BIND = sfpaths.STAGE / "SFSE" / "Plugins" / "ArcaneConduit" / "RiftBind.json"
MASTERS = ["Starfield.esm"]
LEVELS_JSON = HERE / "rift_levels.json"
WORK = sfpaths.GAME_ROOT / "Build" / "RiftLevels"

MAX_OBJECT = 0xFFFF        # medium master: 16-bit object IDs (FD prefix)
SHARED = 0x800
HUB = 0x880
LEVEL0 = 0x8C0
LEVEL_BLOCK = 0x40
PIECES_AT = 0x10           # piece STAT/REFR pairs start here inside a block
HUB_PIECES_AT = 0x12       # the hub has 13 relocation markers (0x05-0x11) before its pieces
HUB_SLOTS_AT = 0x05

# Vanilla Starfield.esm forms (master 0, plain IDs)
XMARKER_HEADING = 0x00000034
XMARKER = 0x0000003B
PORTAL_VISUAL = 0x00250064     # LC165Distortion_4x8x4: Effects\Artifacts\ArtifactPortalAnomaly_8.nif, no script
CONSOLE_MODEL = "Furniture\\StarbornPuzzle\\Mesh\\StarbornPuzzle.nif"   # solid, activatable
CACHE_MODEL = "Items\\Artifacts\\Artifact01.nif"

# ArcaneConduit.esm refs of the old ArcCELLVeilMire -> (slot name, where in the cave).
# Positions are cave metres (entry pad = origin); "@name" = that manifest anchor's floor.
RELOCATE = [
    ("Arc_REFR_MyconidraLog", "Log", (2.2, 1.6, 0.0)),
    ("Arc_REFR_RyujinContract", "Contract", (2.2, 2.2, 0.0)),
    ("Arc_REFR_RyujinTransmit", "Transmit", (2.6, -1.8, 0.0)),
    ("Arc_REFR_RyujinPurge", "Purge", (2.0, -2.4, 0.0)),
    ("Arc_REFR_VeilReturn", "VeilReturn", (-1.8, -2.0, 0.0)),
    ("Arc_REFR_MyconidraEgg", "Egg", "@bloom"),
    ("Arc_ACHR_Myconidra01", "Myconidra01", "@pad_3"),
    ("Arc_ACHR_Hydromeycel01", "Hydromeycel01", "@pad_0"),
    ("Arc_ACHR_IronShell01", "IronShell01", "@pad_2"),
    ("Arc_ACHR_IronShell02", "IronShell02", "@pad_4"),
    ("Arc_ACHR_SporeFlier01", "SporeFlier01", "@feature_mist+2"),
    ("Arc_ACHR_SporeFlier02", "SporeFlier02", "@pad_1+2"),
    ("Arc_ACHR_SporeFlier03", "SporeFlier03", "@feature_teeth+2"),
]


def _fid(obj: int) -> int:
    if not 0x800 <= obj <= MAX_OBJECT:
        raise SystemExit(f"object id {obj:#x} is outside the medium-master range")
    return local_form_id(len(MASTERS), obj, medium=True)


def _vmad(script: str, ints: list[tuple[str, int]]) -> bytes:
    """One script with int properties (VMAD v6, object format 2)."""
    def ws(t: str) -> bytes:
        raw = t.encode("utf-8")
        return struct.pack("<H", len(raw)) + raw
    body = struct.pack("<hhh", 6, 2, 1) + ws(script) + b"\x00" + struct.pack("<H", len(ints))
    for name, value in ints:
        body += ws(name) + bytes((3, 1)) + struct.pack("<i", value)
    return body


def _scripted(rec, script: str, ints: list[tuple[str, int]]):
    rec.subs.insert(1, Sub(b"VMAD", _vmad(script, ints)))
    rec.sync()
    return rec


def _asset(rel: str) -> bool:
    return (sfpaths.STAGE / rel).is_file() or (sfpaths.DATA / rel).is_file()


def _manifest(stem: str) -> dict | None:
    path = WORK / stem / "manifest.json"
    if not path.is_file():
        return None
    doc = json.loads(path.read_text(encoding="utf-8"))
    pieces = [p for p in doc.get("pieces", []) if p.get("nif")]
    if not pieces or not all(_asset(p["nif"]) for p in pieces):
        return None
    return doc


def _anchor(man: dict, name: str, fallback=(0.0, 0.0, 0.0)) -> tuple[float, float, float]:
    a = (man.get("rift_code_anchors") or {}).get(name) or {}
    p = a.get("nearest_floor")
    return tuple(p) if p else fallback


def _where(man: dict, spec) -> tuple[float, float, float]:
    if not isinstance(spec, str):
        return spec
    name, _, lift = spec[1:].partition("+")
    x, y, z = _anchor(man, name, (4.0, 0.0, 0.0))
    return (x, y, z + (float(lift) if lift else 0.05))


def _yaw_to(src, dst) -> float:
    return math.atan2(dst[0] - src[0], dst[1] - src[1])   # Starfield yaw: 0 = +y, clockwise


def _pieces(man: dict, block: int, first: int, prefix: str, limit: int):
    statics, refs = [], []
    if len(man["pieces"]) * 2 > limit:
        raise SystemExit(f"{man['stem']}: {len(man['pieces'])} pieces do not fit the ID block")
    for i, p in enumerate(man["pieces"]):
        sid, rid = _fid(block + first + 2 * i), _fid(block + first + 2 * i + 1)
        model = p["nif"].replace("/", "\\").split("\\", 1)[1]     # MODL is relative to Meshes
        statics.append(stat(f"{prefix}{p['name']}", sid, model=model, full=man.get("name", man["stem"])))
        refs.append(refr("", rid, base=sid, pos=tuple(p["position"])))
    return statics, refs


# Lighting: the generic sfform.cell() interior lighting rendered the cave and
# the levels pure white in game (2026-12-06 bot run). The test hall looks
# right with the vanilla QA room's lighting and its defaultLight04 refs, so
# every cell here takes QASmoke's XCLL / LTMP / XCIM and a grid of those
# lights in the last IDs of its block.
LIGHT_DONOR_CELL = "QASmoke"          # light refs (defaultLight04)
# QASmoke's own cell lighting (a bright QA room) washed the open levels out to
# white (bot run 09:33): cell XCLL / LTMP / XCIM come from a vanilla cave.
CELL_LIGHT_DONOR = "OEAF006Cave"
LIGHT_DONOR = "defaultLight04"
LIGHTS_AT = 0x38            # 0x38-0x3F of each 0x40 block: 8 lights
LIGHT_GRID = (4, 2)         # columns x rows over the level frame
LIGHT_Z_MAX = 12.0


def _qa_lighting():
    """(XCLL blob, LTMP, XCIM) of CELL_LIGHT_DONOR + a QASmoke light ref template."""
    from build_test_cell import _children  # noqa: PLC0415
    from index import load_index, read_record  # noqa: PLC0415
    master = sfpaths.DATA / "Starfield.esm"
    entries = load_index(master)
    by_edid = {e.edid.lower(): e for e in entries if e.edid}
    by_fid = {e.form_id: e for e in entries}
    entry = by_edid[LIGHT_DONOR_CELL.lower()]
    donor = read_record(master, by_edid[CELL_LIGHT_DONOR.lower()])

    def u32(tag):
        d = donor.sub(tag)
        return struct.unpack("<I", d[:4])[0] if d else 0

    light = None
    for r in _children(master, entry).get(9, []):
        name = r.sub(b"NAME")
        e = by_fid.get(struct.unpack("<I", name)[0]) if name else None
        if e and e.edid and e.edid.lower() == LIGHT_DONOR.lower():
            light = r
            break
    if light is None:
        raise SystemExit(f"{LIGHT_DONOR_CELL} has no {LIGHT_DONOR} ref")
    return donor.sub(b"XCLL"), u32(b"LTMP"), u32(b"XCIM"), light


def _relight(rec, lighting, gravity: float):
    """Give a cell record QASmoke's lighting, keeping its own gravity."""
    from sfform import CELL_XCLL  # noqa: PLC0415
    xcll, ltmp, xcim, _light = lighting
    for sub in rec.subs:
        if sub.tag == b"XCLL":
            sub.data = CELL_XCLL.overlay(xcll, gravity_scale=gravity)
        elif sub.tag == b"XCIM" and xcim:
            sub.data = struct.pack("<I", xcim)
        elif sub.tag == b"LTMP":
            sub.data = struct.pack("<I", ltmp)
    if xcim and not rec.sub(b"XCIM"):
        at = next(i for i, s in enumerate(rec.subs) if s.tag == b"XILS") + 1
        rec.subs.insert(at, Sub(b"XCIM", struct.pack("<I", xcim)))
    rec.sync()
    return rec


def _lights(man: dict, block: int, lighting) -> list:
    from build_test_cell import _moved  # noqa: PLC0415
    light = lighting[3]
    fr = man.get("frame") or {"x": [-22.0, 58.0], "y": [-20.0, 28.0], "z": [-4, 13]}
    cols, rows = LIGHT_GRID
    z = min(float(fr["z"][1]) - 1.0, LIGHT_Z_MAX)
    out = []
    for j in range(rows):
        for i in range(cols):
            x = fr["x"][0] + (i + 0.5) * (fr["x"][1] - fr["x"][0]) / cols
            y = fr["y"][0] + (j + 0.5) * (fr["y"][1] - fr["y"][0]) / rows
            out.append(_moved(light, _fid(block + LIGHTS_AT + len(out)), (x, y, z)))
    return out


# ---- vanilla kit layout (user 2026-12-06: "there should be a hightech floor,
# reuse the game's floors and stairs for now") ---------------------------------
# The voxel level meshes never drew in game (white void, no collision), so each
# cell is built from vanilla pieces: a Science-kit tile deck, a straight
# blockout stair (measured: rises along +x from its corner, 1.15 m -> 5.12 m
# over 6 m) two wide, and a raised gate platform. Metres, entry at the origin.
SCI_FLOOR = 0x00050AFE          # SciIntSegSmMidFloor01: 4x4 m, centred, top at z 0
KIT_STAIRS = 0x0003A291         # BKit_Stairs4x4_01: x 0..6, y 0..2, z 0..5.12
TILE = 4.0
DECK_X = [-4.0 + TILE * i for i in range(10)]       # tiles cover x -6..34
DECK_Y = [-4.0, 0.0, 4.0]                           # y -6..6
STAIR_X = 34.0                                      # stairs x 34..40
STAIR_Y = [-2.0, 0.0]                               # two side by side: y -2..2
TOP_Z = 5.12
TOP_X = [42.0, 46.0]                                # platform x 40..48
KIT = {
    "entry": (0.0, 0.0, 0.0),
    "gate": (45.0, 0.0, TOP_Z),
    "beacon": (-3.0, 4.0, 0.0),
    "bloom": (30.0, 4.5, 0.0),
    "pads": [(10.0, -4.0, 0.0), (16.0, 4.0, 0.0), (22.0, -3.5, 0.0), (27.0, 3.0, 0.0), (31.0, -1.0, 0.0)],
    "frame": {"x": [-6.0, 48.0], "y": [-6.0, 6.0], "z": [-1, 10]},
}
# Cave relocation slots on the deck (the old voxel anchors are gone).
KIT_SLOTS = {
    "Log": (2.2, 1.6, 0.0), "Contract": (2.2, 2.2, 0.0), "Transmit": (2.6, -1.8, 0.0), "Purge": (2.0, -2.4, 0.0),
    "VeilReturn": (-1.8, -2.0, 0.0), "Egg": (30.0, 4.5, 0.0), "Myconidra01": (27.0, 3.0, 0.0),
    "Hydromeycel01": (10.0, -4.0, 0.0), "IronShell01": (22.0, -3.5, 0.0), "IronShell02": (31.0, -1.0, 0.0),
    "SporeFlier01": (14.0, 0.0, 2.0), "SporeFlier02": (18.0, -2.0, 2.0), "SporeFlier03": (24.0, 2.0, 2.0),
}


# The Veil Mire cave (user: "the entrance with the portal should be a cave with
# high tech floor etc leading to the entrance"): the deck runs down a vanilla
# bored rock tunnel. CaveMineSegBoreXLgFull01 is a round tube along local y
# (21.6 wide, 16 long, centre z 0, radius 10.8); End01 caps it (local y -0.5..8
# from its mouth). Yaw +90 deg turns local +y to world +x. The tube centre sits
# 9.0 m up, so its bottom is 1.8 m under the deck and its curve meets the deck
# edges (|y| = 6). Refs go in the shared block 0x840-0x84F (hub block is full).
BORE = 0x001ED800
BORE_END = 0x001ED7FC
BORE_Z = 9.0
BORE_X = [-2.0, 14.0, 30.0, 46.0]                    # x -10..54
CAVE_SHELL_AT = 0x40                                 # SHARED + 0x40..0x4F


def _cave_shell() -> list:
    half = math.pi / 2
    spots = [(BORE, (x, 0.0, BORE_Z), half) for x in BORE_X]
    spots += [(BORE_END, (BORE_X[0] - 8.0, 0.0, BORE_Z), -half), (BORE_END, (BORE_X[-1] + 8.0, 0.0, BORE_Z), half)]
    return [refr("", _fid(SHARED + CAVE_SHELL_AT + i), base=b, pos=pos, rot=(0.0, 0.0, yaw))
            for i, (b, pos, yaw) in enumerate(spots)]


def _kit_refs(block: int, first: int, last: int) -> list:
    """Deck tiles, stairs and platform tiles as temporary refs of vanilla bases."""
    spots = [(SCI_FLOOR, (x, y, 0.0), 0.0) for x in DECK_X for y in DECK_Y]
    spots += [(KIT_STAIRS, (STAIR_X, y, 0.0), 0.0) for y in STAIR_Y]
    spots += [(SCI_FLOOR, (x, y, TOP_Z), 0.0) for x in TOP_X for y in DECK_Y]
    if first + len(spots) > last:
        raise SystemExit(f"kit layout needs {len(spots)} IDs, block has {last - first}")
    return [refr("", _fid(block + first + i), base=base, pos=pos, rot=(0.0, 0.0, yaw))
            for i, (base, pos, yaw) in enumerate(spots)]


# ---- stage 1 (user 2026-12-10): levels generated out of map pieces ----------
# Each level cell owns a fixed POOL of persistent refs with EditorIDs: 36 floor
# tiles (+0x10..+0x33), 4 stair pieces (+0x34..+0x37), 8 lights (+0x38..+0x3F).
# RiftDungeon.cpp re-places the pool from the run seed for every floor
# (KitLayout): no ids are created at run time, the same refs are reused. The
# positions written here are the fallback layout (deck, stairs, gate platform);
# tiles 0-8 are the 3x3 arrival room around the origin and never move.
POOL_TILES = 36
POOL_STAIRS = 4
TILES_AT = 0x10
STAIRS_AT = 0x34
PARK = (0.0, 0.0, -400.0)       # spare stair pieces of the fallback layout


# Ore veins: 8 per level in a second block, 0xD80 + n*0x10 (the 0x40 level
# block is full). Parked far below until RiftDungeon.cpp places them.
VEIN_BASE_AT = 0x18
VEIN_MODEL = "Landscape\\Caves\\Mine\\Segment\\CaveMineSegWallSmScktBExt02.nif"   # 4 x 4.4 x 3 m rock
VEINS0 = 0xD80
VEIN_BLOCK = 0x10
POOL_VEINS = 8


def _level_veins(n: int, stem: str, base: int) -> tuple[list, list]:
    start = VEINS0 + n * VEIN_BLOCK
    if start + VEIN_BLOCK - 1 >= HUB0:
        raise SystemExit(f"level {n} ({stem}): vein block runs into the hub blocks")
    refs, names = [], []
    for i in range(POOL_VEINS):
        edid = f"Arc_REFR_RiftVein_{stem}_{i}"
        refs.append(refr(edid, _fid(start + i), base=base, pos=(4.0 * i, 0.0, -400.0), persistent=True))
        names.append(edid)
    return refs, names


def _level_pool(block: int, stem: str, lighting) -> tuple[list, dict]:
    from build_test_cell import _moved  # noqa: PLC0415
    from sfform import FLAG_PERSISTENT  # noqa: PLC0415
    spots = [(x, y, 0.0) for x in DECK_X for y in DECK_Y] + [(x, y, TOP_Z) for x in TOP_X for y in DECK_Y]
    assert len(spots) == POOL_TILES and STAIRS_AT == TILES_AT + POOL_TILES and LIGHTS_AT == STAIRS_AT + POOL_STAIRS
    names = {"tiles": [], "stairs": [], "lights": []}
    refs = []
    for i, pos in enumerate(spots):
        edid = f"Arc_REFR_RiftTile_{stem}_{i:02d}"
        refs.append(refr(edid, _fid(block + TILES_AT + i), base=SCI_FLOOR, pos=pos, persistent=True))
        names["tiles"].append(edid)
    stair_spots = [(STAIR_X, y, 0.0) for y in STAIR_Y] + [PARK, PARK]
    for i, pos in enumerate(stair_spots):
        edid = f"Arc_REFR_RiftStair_{stem}_{i}"
        refs.append(refr(edid, _fid(block + STAIRS_AT + i), base=KIT_STAIRS, pos=pos, persistent=True))
        names["stairs"].append(edid)
    for i, light in enumerate(_lights({"frame": KIT["frame"]}, block, lighting)):
        edid = f"Arc_REFR_RiftLight_{stem}_{i}"
        light.subs.insert(0, Sub(b"EDID", edid.encode() + bytes(1)))
        light.flags |= FLAG_PERSISTENT
        light.sync()
        refs.append(light)
        names["lights"].append(edid)
    return refs, names


# ---- stage 4 (user 2026-12-11: "custom create the hubs") ---------------------
# Hand-built rest stops between floors. A hub never resets and is never
# re-laid: every piece is a plain placed ref at a fixed position. The DLL sends
# the player to hub (floor / hub_every - 1) % len(HUBS) after every hub_every-th
# floor. Each hub has a player safe, workbenches and a bed, plus named empty
# markers for later stages: 4 faction slots (stage 5) and 2 portal slots
# (stage 3: where other mods' portals are moved to).
HUB0 = 0xEB0
HUB_BLOCK = 0x70
HUB_END = 0xFFF             # the first 3 hubs keep their small-master IDs; more go in a new block >= 0x1000
HUB_EVERY = 5
HUB_FURN_AT = 0x06          # +6..+0xB
HUB_FACTION_AT = 0x0C       # +0xC..+0xF
HUB_PORTAL_AT = 0x10        # +0x10..+0x11
HUB_PIECE_AT = 0x12         # +0x12..+0x67
HUB_LIGHT_AT = 0x68         # +0x68..+0x6F
ROCK = 0x002AA954           # CaveMineSegWallSmScktBExt02 (STAT): rock chunk 4 x 4.4 x 3 m
SAFE = 0x00266E84           # Storage_Safe_Tall_Player
FURN = {
    "bed": 0x001FA770,          # Bed_Single01
    "weapon": 0x002B6A63,       # WorkbenchWeapon
    "armor": 0x002B6A62,        # WorkbenchArmor
    "industrial": 0x001F50AD,   # WorkbenchIndustrial
    "research": 0x0001A21B,     # WorkbenchResearch
    "chem": 0x002B6A61,         # WorkbenchChem
    "food": 0x002B6A65,         # WorkbenchFood
}
Z1 = TOP_Z                  # one stair flight up
Z2 = 2 * TOP_Z


def _rect(x0: float, y0: float, nx: int, ny: int, z: float) -> list:
    """Tile centres of an nx x ny block whose first tile centre is (x0, y0)."""
    return [(x0 + TILE * i, y0 + TILE * j, z) for i in range(nx) for j in range(ny)]


HUBS = [
    {   # open plaza with two wings and a raised gate dais
        "stem": "LanternDeck", "name": "Lantern Deck",
        "tiles": _rect(-8, -8, 5, 5, 0.0) + _rect(18, -4, 3, 3, Z1) + _rect(-4, 12, 3, 2, 0.0) + _rect(-4, -16, 3, 2, 0.0),
        "stairs": [(10.0, -2.0, 0.0), (10.0, 0.0, 0.0)],
        "gate": (23.0, 0.0, Z1), "exit": (-2.0, -6.0, 0.0), "safe": (4.0, -16.0, 0.0),
        "furniture": [("bed", (0.0, -16.0, 0.0)), ("weapon", (-4.0, 16.0, 0.0)), ("armor", (0.0, 16.0, 0.0)),
                      ("industrial", (4.0, 16.0, 0.0))],
        "factions": [(-8.0, 8.0, 0.0), (8.0, 8.0, 0.0), (-8.0, -8.0, 0.0), (8.0, -8.0, 0.0)],
        "portals": [(-8.0, 0.0, 0.0), (0.0, 8.0, 0.0)],
        "lights": [(-4, -4, 6), (4, 4, 6), (-4, 4, 6), (4, -4, 6), (0, 14, 5), (0, -14, 5), (22, 0, 10), (13, 0, 8)],
    },
    {   # long hall inside a bored rock tunnel, workshop gallery over the middle
        "stem": "UnderdeckVault", "name": "Underdeck Vault",
        "tiles": _rect(-4, -4, 14, 3, 0.0) + _rect(26, -4, 3, 3, Z1),
        "stairs": [(18.0, -2.0, 0.0), (18.0, 0.0, 0.0)],
        "tunnel": True,
        "rocks": [(48.0, 4.0, 0.0), (48.0, -4.0, 0.0)],
        "gate": (46.0, 0.0, 0.0), "exit": (-2.0, -3.0, 0.0), "safe": (34.0, -4.0, Z1),
        "furniture": [("bed", (-4.0, 4.0, 0.0)), ("research", (26.0, 4.0, Z1)), ("chem", (30.0, 4.0, Z1)),
                      ("food", (34.0, 4.0, Z1))],
        "factions": [(8.0, -4.0, 0.0), (8.0, 4.0, 0.0), (14.0, -4.0, 0.0), (14.0, 4.0, 0.0)],
        "portals": [(40.0, -4.0, 0.0), (40.0, 4.0, 0.0)],
        "lights": [(0, 0, 5), (10, 0, 5), (21, 0, 7), (30, 0, 9.5), (30, -4, 3.5), (40, 0, 5), (47, 0, 5), (30, 4, 3.5)],
    },
    {   # three terraces climbing to the gate
        "stem": "SpireTerraces", "name": "Spire Terraces",
        "tiles": _rect(-4, -4, 3, 3, 0.0) + _rect(14, -4, 4, 3, Z1) + _rect(36, -8, 3, 5, Z2),
        "stairs": [(6.0, -2.0, 0.0), (6.0, 0.0, 0.0), (28.0, -2.0, Z1), (28.0, 0.0, Z1)],
        "gate": (42.0, 0.0, Z2), "exit": (-3.0, -3.0, 0.0), "safe": (4.0, 4.0, 0.0),
        "furniture": [("bed", (-4.0, 4.0, 0.0)), ("weapon", (16.0, 4.0, Z1)), ("armor", (20.0, 4.0, Z1)),
                      ("research", (24.0, 4.0, Z1)), ("chem", (16.0, -4.0, Z1))],
        "factions": [(36.0, -8.0, Z2), (36.0, 8.0, Z2), (44.0, -8.0, Z2), (44.0, 8.0, Z2)],
        "portals": [(20.0, -4.0, Z1), (24.0, -4.0, Z1)],
        "lights": [(0, 0, 5), (9, 0, 7), (16, 0, 10), (24, 0, 10), (31, 0, 13), (40, -6, 15), (40, 6, 15), (44, 0, 15)],
    },
]


def _on_tile(hub: dict, pos, margin: float = 0.0) -> bool:
    half = TILE / 2 - margin
    return any(abs(pos[0] - t[0]) <= half and abs(pos[1] - t[1]) <= half and abs(pos[2] - t[2]) < 0.3
               for t in hub["tiles"])


def hub_problems(hub: dict) -> list[str]:
    """Rule check of a hand-built hub: nothing floats, stairs join two decks, the gate is reachable."""
    out = []
    g = hub["gate"]
    spots = {"arrive": (0.0, 0.0, 0.0), "gate": g, "gate console": (g[0] - 2.0, g[1], g[2]),
             "gate ring": (g[0] + 1.5, g[1], g[2]), "exit": hub["exit"], "safe": hub["safe"]}
    spots.update({f"furniture {k}": p for k, p in hub["furniture"]})
    spots.update({f"faction slot {i}": p for i, p in enumerate(hub["factions"])})
    spots.update({f"portal slot {i}": p for i, p in enumerate(hub["portals"])})
    spots.update({f"rock {i}": p for i, p in enumerate(hub.get("rocks", []))})
    for name, p in spots.items():
        if not _on_tile(hub, p):
            out.append(f"{name} at {p} is not on a tile")
    taken: dict = {}
    for name, p in spots.items():
        key = (round(p[0], 1), round(p[1], 1), round(p[2], 1))
        if key in taken:
            out.append(f"{name} and {taken[key]} share {p}")
        taken[key] = name
    if len(set(hub["tiles"])) != len(hub["tiles"]):
        out.append("duplicate tiles")
    for x, y, z in hub["stairs"]:
        if not _on_tile(hub, (x - 0.5, y + 1.0, z)):
            out.append(f"stair at {(x, y, z)}: no deck at its foot")
        if not _on_tile(hub, (x + 6.5, y + 1.0, z + TOP_Z)):
            out.append(f"stair at {(x, y, z)}: no deck at its top")
    # reachability: tiles joined edge to edge at one height, or by a stair
    tiles = hub["tiles"]
    link = {i: set() for i in range(len(tiles))}

    def at(p):
        return next((i for i, t in enumerate(tiles) if abs(p[0] - t[0]) <= 2 and abs(p[1] - t[1]) <= 2 and abs(p[2] - t[2]) < 0.3), None)

    for i, a in enumerate(tiles):
        for j, b in enumerate(tiles):
            if i < j and abs(a[2] - b[2]) < 0.3 and abs(a[0] - b[0]) + abs(a[1] - b[1]) == TILE:
                link[i].add(j)
                link[j].add(i)
    for x, y, z in hub["stairs"]:
        a, b = at((x - 0.5, y + 1.0, z)), at((x + 6.5, y + 1.0, z + TOP_Z))
        if a is not None and b is not None:
            link[a].add(b)
            link[b].add(a)
    seen, todo = set(), [at((0.0, 0.0, 0.0))]
    while todo:
        i = todo.pop()
        if i is None or i in seen:
            continue
        seen.add(i)
        todo += list(link[i])
    if len(seen) != len(tiles):
        out.append(f"{len(tiles) - len(seen)} tile(s) cannot be reached from the arrival point")
    pieces = len(tiles) + len(hub["stairs"]) + len(hub.get("rocks", [])) + (len(BORE_X) + 2 if hub.get("tunnel") else 0)
    if pieces > HUB_LIGHT_AT - HUB_PIECE_AT:
        out.append(f"{pieces} pieces do not fit the block ({HUB_LIGHT_AT - HUB_PIECE_AT})")
    if len(hub["furniture"]) > HUB_FACTION_AT - HUB_FURN_AT or len(hub["factions"]) != 4 or len(hub["portals"]) != 2 \
            or len(hub["lights"]) != 8:
        out.append("furniture / slot / light counts do not match the block")
    return out


def _hub_cell(h: int, hub: dict, bases: dict, lighting) -> tuple:
    """(cell, persistent refs, temp refs, bind entry) of one hand-built hub."""
    from build_test_cell import _moved  # noqa: PLC0415
    block = HUB0 + h * HUB_BLOCK
    if block + HUB_BLOCK - 1 > HUB_END:
        raise SystemExit(f"hub {h} ({hub['stem']}) is past the hub ID range (0xEB0-{HUB_END:#x})")
    bad = hub_problems(hub)
    if bad:
        raise SystemExit(f"hub {hub['stem']}: " + "; ".join(bad))
    stem = hub["stem"]
    cedid = f"Arc_CELL_RiftHub_{stem}"
    c = _relight(cell(cedid, _fid(block), full=f"Infinite Rift - {hub['name']}", gravity_scale=1.0), lighting, 1.0)
    g = hub["gate"]
    names = {k: f"Arc_REFR_RiftHub{k}_{stem}" for k in ("Arrive", "Gate", "GatePortal", "Exit", "Safe")}
    ex = hub["exit"]
    persist = [
        refr(names["Arrive"], _fid(block + 1), base=XMARKER_HEADING, pos=(0.0, 0.0, 0.1),
             rot=(0.0, 0.0, _yaw_to((0, 0), g)), persistent=True),
        refr(names["Gate"], _fid(block + 2), base=bases["Arc_ACTI_RiftGate"], pos=(g[0] - 2.0, g[1], g[2]),
             rot=(0.0, 0.0, _yaw_to(g, (0, 0))), persistent=True),
        refr(names["GatePortal"], _fid(block + 3), base=PORTAL_VISUAL, pos=(g[0] + 1.5, g[1], g[2] + 0.2), persistent=True),
        refr(names["Exit"], _fid(block + 4), base=bases["Arc_ACTI_RiftReturn"], pos=ex,
             rot=(0.0, 0.0, _yaw_to(ex, g)), persistent=True),
        refr(names["Safe"], _fid(block + 5), base=SAFE, pos=hub["safe"], persistent=True),
    ]
    factions, portals = [], []
    for i, pos in enumerate(hub["factions"]):
        edid = f"Arc_REFR_RiftHubFaction_{stem}_{i}"
        persist.append(refr(edid, _fid(block + HUB_FACTION_AT + i), base=XMARKER_HEADING, pos=pos,
                            rot=(0.0, 0.0, _yaw_to(pos, (0, 0))), persistent=True))
        factions.append(edid)
    for i, pos in enumerate(hub["portals"]):
        edid = f"Arc_REFR_RiftHubPortal_{stem}_{i}"
        persist.append(refr(edid, _fid(block + HUB_PORTAL_AT + i), base=XMARKER_HEADING, pos=pos,
                            rot=(0.0, 0.0, _yaw_to(pos, (0, 0))), persistent=True))
        portals.append(edid)
    temp = [refr("", _fid(block + HUB_FURN_AT + i), base=FURN[kind], pos=pos) for i, (kind, pos) in enumerate(hub["furniture"])]
    spots = [(SCI_FLOOR, t, 0.0) for t in hub["tiles"]] + [(KIT_STAIRS, s, 0.0) for s in hub["stairs"]]
    spots += [(ROCK, r, 0.0) for r in hub.get("rocks", [])]
    if hub.get("tunnel"):
        half = math.pi / 2
        spots += [(BORE, (x, 0.0, BORE_Z), half) for x in BORE_X]
        spots += [(BORE_END, (BORE_X[0] - 8.0, 0.0, BORE_Z), -half), (BORE_END, (BORE_X[-1] + 8.0, 0.0, BORE_Z), half)]
    temp += [refr("", _fid(block + HUB_PIECE_AT + i), base=b, pos=pos, rot=(0.0, 0.0, yaw)) for i, (b, pos, yaw) in enumerate(spots)]
    temp += [_moved(lighting[3], _fid(block + HUB_LIGHT_AT + i), tuple(float(v) for v in pos)) for i, pos in enumerate(hub["lights"])]
    entry = {"stem": stem, "name": hub["name"], "cell": cedid, "arrive": names["Arrive"], "gate": names["Gate"],
             "portal": names["GatePortal"], "exit": names["Exit"], "safe": names["Safe"],
             "faction_slots": factions, "portal_slots": portals}
    return c, persist, temp, entry


def draw_hubs(out: Path) -> None:
    """Top-down sheet of the hubs (deck height by shade)."""
    from PIL import Image, ImageDraw  # noqa: PLC0415
    sc, pad, w, hgt = 12, 30, 860, 470
    im = Image.new("RGB", (w, hgt * len(HUBS)), (18, 18, 24))
    d = ImageDraw.Draw(im)
    shade = {0.0: (70, 110, 150), Z1: (110, 160, 200), Z2: (160, 205, 235)}
    for n, hub in enumerate(HUBS):
        ox, oy = pad + 14 * sc, n * hgt + hgt // 2

        def px(x, y):
            return ox + x * sc, oy - y * sc

        d.text((10, n * hgt + 8), f"hub {n + 1}: {hub['name']}  (after floor {HUB_EVERY * (n + 1)}, then every {HUB_EVERY * len(HUBS)})",
               fill=(230, 230, 230))
        if hub.get("tunnel"):
            d.rectangle([px(BORE_X[0] - 8, 10.8), px(BORE_X[-1] + 8, -10.8)], outline=(120, 90, 60), width=3)
        for x, y, z in sorted(hub["tiles"], key=lambda t: t[2]):
            d.rectangle([px(x - 2, y + 2), px(x + 2, y - 2)], fill=shade[z], outline=(20, 30, 40))
        for x, y, z in hub["stairs"]:
            d.rectangle([px(x, y + 2), px(x + 6, y)], fill=(215, 190, 90), outline=(40, 40, 20))
        for x, y, z in hub.get("rocks", []):
            d.rectangle([px(x - 1.6, y + 1.6), px(x + 1.6, y - 1.6)], fill=(120, 90, 60))

        def dot(p, col, label):
            x, y = px(p[0], p[1])
            d.ellipse([x - 5, y - 5, x + 5, y + 5], fill=col)
            d.text((x + 7, y - 6), label, fill=(240, 240, 240))

        g = hub["gate"]
        dot((0, 0), (90, 230, 120), "arrive")
        dot((g[0] + 1.5, g[1]), (200, 90, 240), "gate ring")
        dot(hub["exit"], (240, 120, 90), "way back")
        dot(hub["safe"], (240, 220, 90), "safe")
        for kind, p in hub["furniture"]:
            dot(p, (250, 250, 250), kind)
        for i, p in enumerate(hub["factions"]):
            dot(p, (90, 160, 250), f"f{i}")
        for i, p in enumerate(hub["portals"]):
            dot(p, (160, 110, 250), f"p{i}")
    out.parent.mkdir(parents=True, exist_ok=True)
    im.save(out)


def build(stage: bool) -> int:
    lighting = _qa_lighting()
    doc = json.loads(LEVELS_JSON.read_text(encoding="utf-8"))
    records: list = []
    cells: list = []
    plan: list[str] = []
    bind: dict = {"plugin": PLUGIN, "cave": {}, "surface": {}, "relocate": {}, "levels": []}

    # ---- shared 0x800 ------------------------------------------------------
    kw = kywd("KW_InfiniteRift", _fid(SHARED + 0x00), type=KYWD_NONE, full="Infinite Rift",
              notes="Cells of the Infinite Rift (ArcaneConduit_Rift.esm).", color=(120, 40, 200, 0))
    rewards = [
        ("Arc_Misc_RiftSensorKernel", "Sensor Buff Kernel", 120, 0.1),
        ("Arc_Misc_ScaleLauncherMod", "Scale Launcher Mod", 180, 0.25),
        ("Arc_Misc_SynapticFilament", "Synaptic Filament", 220, 0.08),
        ("Arc_Misc_RiftSeedstock", "Rift Seedstock", 350, 0.15),
        ("Arc_Misc_BiometalBroodEgg", "Biometal Brood Egg", 500, 0.4),
    ]
    reward_recs = [misc(e, _fid(SHARED + 0x01 + i), full=n, value=v, weight=w) for i, (e, n, v, w) in enumerate(rewards)]
    records += [kw, *reward_recs,
                flst("Arc_FLST_RiftRewards", _fid(SHARED + 0x06), *[r.form_id for r in reward_recs], full="Infinite Rift Rewards")]
    # arc_riftdungeon modes: 0 enter, 1 next floor, 2 back to the floor-1 spawn, 3 leave to the cave,
    # 4 song beacon (regen), 5 bloom cache
    bases = {}
    for off, (edid, full, mode, model) in enumerate([
        ("Arc_ACTI_RiftEntrance", "Infinite Rift", 0, CONSOLE_MODEL),
        ("Arc_ACTI_RiftGate", "Rift Gate - Next Floor", 1, CONSOLE_MODEL),
        ("Arc_ACTI_RiftReturn", "Rift Anchor - Back to the Cave Mouth", 2, CONSOLE_MODEL),
        ("Arc_ACTI_RiftExit", "Rift Lane - Leave the Rift", 3, CONSOLE_MODEL),
        ("Arc_ACTI_SongBeacon", "Song Beacon - Reshape Floor", 4, CACHE_MODEL),
        ("Arc_ACTI_RiftBloomChest", "Bloom Cache", 5, CACHE_MODEL),
    ]):
        rec = _scripted(acti(edid, _fid(SHARED + 0x10 + off), full=full, model=model, color=(140, 50, 220, 0)),
                        "arc_riftdungeon", [("Mode", mode)])
        bases[edid] = rec.form_id
        records.append(rec)
    surface = _scripted(acti("Arc_ACTI_VeilMireSurface", _fid(SHARED + 0x16), full="Climb to the Surface",
                             model=CONSOLE_MODEL, color=(60, 160, 120, 0)), "arc_veildescent", [("Mode", 1)])
    mouth = _scripted(acti("Arc_ACTI_VeilMireMouth", _fid(SHARED + 0x17), full="Veil Mire Cave",
                           model=CONSOLE_MODEL, color=(60, 160, 120, 0)), "arc_veildescent", [("Mode", 2)])
    records += [surface, mouth]
    # Stage 2 (user 2026-12-10: "destructible walls and floors that hold
    # resources"): a rock wall chunk that fills one 4 m tile. Using it breaks
    # it (arc_riftvein disables the ref); RiftDungeon.cpp pays the ore.
    vein = _scripted(acti("Arc_ACTI_RiftVein", _fid(SHARED + VEIN_BASE_AT), full="Ore Vein", model=VEIN_MODEL,
                          color=(200, 150, 60, 0)), "arc_riftvein", [])
    records.append(vein)

    # ---- hub 0x880: the Veil Mire cave ------------------------------------
    hub_def = next((h for h in doc.get("hubs", []) if h["stem"] == "VeilMire"), None)
    man = _manifest("VeilMire") if hub_def else None
    if man is None:
        raise SystemExit("Veil Mire cave not exported: rift_level_build.py --level VeilMire")
    cave_edid = "Arc_CELL_VeilMireCave"
    cave = _relight(cell(cave_edid, _fid(HUB + 0x00), full="Veil Mire", gravity_scale=float(hub_def.get("gravity", 1.0))),
                    lighting, float(hub_def.get("gravity", 1.0)))
    man = dict(man, frame=KIT["frame"])
    gate = KIT["gate"]
    persist = [
        refr("Arc_REFR_RiftMireArrive", _fid(HUB + 0x01), base=XMARKER_HEADING, pos=(0.0, 0.0, 0.1),
             rot=(0.0, 0.0, _yaw_to((0, 0), gate)), persistent=True),
        refr("Arc_REFR_RiftEntrance", _fid(HUB + 0x02), base=bases["Arc_ACTI_RiftEntrance"],
             pos=(gate[0] - 2.5, gate[1], gate[2]), rot=(0.0, 0.0, _yaw_to(gate, (0, 0))), persistent=True),
        refr("Arc_REFR_RiftEntrancePortal", _fid(HUB + 0x03), base=PORTAL_VISUAL, pos=(gate[0] + 1.0, gate[1], gate[2] + 0.2),
             persistent=True),
        refr("Arc_REFR_VeilMireSurface", _fid(HUB + 0x04), base=surface.form_id, pos=(-2.2, 1.8, 0.0),
             rot=(0.0, 0.0, _yaw_to((-2.2, 1.8), gate)), persistent=True),
    ]
    for i, (src, slot, spec) in enumerate(RELOCATE):
        if HUB_SLOTS_AT + i >= HUB_PIECES_AT:
            raise SystemExit("too many relocation slots for the hub block")
        edid = f"Arc_REFR_VeilMireSlot_{slot}"
        persist.append(refr(edid, _fid(HUB + HUB_SLOTS_AT + i), base=XMARKER, pos=KIT_SLOTS[slot], persistent=True))
        bind["relocate"][src] = edid
    temp = _kit_refs(HUB, HUB_PIECES_AT, LIGHTS_AT) + _cave_shell() + _lights(man, HUB, lighting)
    cells.append((cave, persist, temp))
    bind["cave"] = {"cell": cave_edid, "arrive": "Arc_REFR_RiftMireArrive", "entrance": "Arc_REFR_RiftEntrance",
                    "portal": "Arc_REFR_RiftEntrancePortal",
                    "old_cell": hub_def.get("cell", "ArcCELLVeilMire")}
    # The way down from the planet: the DLL places the mouth beside the player
    # on arrival at Veil Nursery (a temporary ref; the landing worlds belong to
    # ArcaneConduit.esm, so this plugin cannot place it there itself).
    bind["surface"] = {"planet": "Arc_Pndt_VeilNursery", "mouth": "Arc_ACTI_VeilMireMouth", "offset": [6.0, 0.0, 0.0]}
    plan.append(f"  cave {cave_edid} {cave.form_id:08X}: vanilla kit deck+stairs+platform, entrance at {gate}, "
                f"{len(RELOCATE)} relocation slot(s)")

    # ---- levels 0x8C0 + n*0x40 ----------------------------------------------
    for n, level in enumerate(doc["levels"]):
        block = LEVEL0 + n * LEVEL_BLOCK
        if block + LEVEL_BLOCK - 1 >= VEINS0:
            raise SystemExit(f"level {n} ({level['stem']}) runs into the vein blocks")
        lm = _manifest(level["stem"])
        if lm is None:
            continue
        stem = level["stem"]
        cedid = level.get("cell") or f"Arc_CELL_RiftLevel_{stem}"
        c = _relight(cell(cedid, _fid(block), full=f"Infinite Rift - {level['name']}", gravity_scale=float(level.get("gravity") or 1.0)),
                     lighting, float(level.get("gravity") or 1.0))
        lm = dict(lm, frame=KIT["frame"])
        gp = KIT["gate"]
        entry = KIT["entry"]
        names = {k: f"Arc_REFR_Rift{k}_{stem}" for k in ("Spawn", "Gate", "GatePortal", "Return", "Beacon", "Bloom")}
        beacon = KIT["beacon"]
        bloom = KIT["bloom"]
        persist = [
            refr(names["Spawn"], _fid(block + 1), base=XMARKER_HEADING, pos=(entry[0], entry[1], entry[2] + 0.1),
                 rot=(0.0, 0.0, _yaw_to(entry, gp)), persistent=True),
            refr(names["Gate"], _fid(block + 2), base=bases["Arc_ACTI_RiftGate"], pos=(gp[0] - 2.0, gp[1], gp[2]),
                 rot=(0.0, 0.0, _yaw_to(gp, entry)), persistent=True),
            refr(names["GatePortal"], _fid(block + 3), base=PORTAL_VISUAL, pos=(gp[0] + 1.0, gp[1], gp[2] + 0.2), persistent=True),
            refr(names["Return"], _fid(block + 4), base=bases["Arc_ACTI_RiftExit"], pos=(entry[0] - 2.2, entry[1] - 1.8, entry[2]),
                 rot=(0.0, 0.0, _yaw_to((entry[0] - 2.2, entry[1] - 1.8), gp)), persistent=True),
            refr(names["Beacon"], _fid(block + 5), base=bases["Arc_ACTI_SongBeacon"], pos=beacon, persistent=True),
            refr(names["Bloom"], _fid(block + 6), base=bases["Arc_ACTI_RiftBloomChest"], pos=bloom, persistent=True),
        ]
        pads = []
        for i in range(5):
            edid = f"Arc_REFR_RiftPad_{stem}_{i}"
            persist.append(refr(edid, _fid(block + 7 + i), base=XMARKER, pos=KIT["pads"][i], persistent=True))
            pads.append(edid)
        pool, pool_names = _level_pool(block, stem, lighting)
        persist += pool
        vein_refs, pool_names["veins"] = _level_veins(n, stem, vein.form_id)
        persist += vein_refs
        temp = []
        cells.append((c, persist, temp))
        bind["levels"].append({
            "stem": stem, "name": level["name"], "theme": level.get("theme", ""), "cell": cedid,
            "gravity": level.get("gravity") or 1.0, "spawn": names["Spawn"], "gate": names["Gate"],
            "exit": names["Return"], "beacon": names["Beacon"], "bloom": names["Bloom"], "portal": names["GatePortal"], "pads": pads,
            "gate_portal_visual": names["GatePortal"], **pool_names,
        })
        plan.append(f"  level {n:2d} {stem:<14} {c.form_id:08X}: vanilla kit deck+stairs+platform, gate {gp}")
    if not bind["levels"]:
        raise SystemExit("no Rift level is exported yet")

    # ---- hubs 0xEB0 + h*0x70 ------------------------------------------------
    bind["hubs"] = []
    bind["hub_every"] = HUB_EVERY
    for h, hub in enumerate(HUBS):
        c, persist, temp, entry = _hub_cell(h, hub, bases, lighting)
        cells.append((c, persist, temp))
        bind["hubs"].append(entry)
        plan.append(f"  hub {h} {hub['stem']:<16} {c.form_id:08X}: {len(hub['tiles'])} tiles, {len(hub['stairs'])} stairs, "
                    f"{len(hub['furniture'])} furniture, gate {hub['gate']}")

    total = len(records) + sum(1 + len(p) + len(t) for _c, p, t in cells)
    print("\n".join(plan))
    print(f"{len(bind['levels'])} level(s), {total} records")
    if not stage:
        return 0

    groups: dict[str, list] = {}
    for rec in records:
        groups.setdefault(rec.sig, []).append(rec)
    body = b""
    for sig in ("KYWD", "MISC", "FLST", "STAT", "ACTI"):
        if sig in groups:
            body += build_group(sig.encode(), b"".join(r.encode() for r in sorted(groups[sig], key=lambda r: r.form_id)))
    body += build_group(b"CELL", pack_interiors(cells))
    last = max(r.form_id & MAX_OBJECT for r in records + [c for c, _p, _t in cells] + [x for _c, p, t in cells for x in (*p, *t)])
    tes4 = build_tes4(masters=MASTERS, record_count=total + 1, next_object_id=last + 1, author="ArcaneConduit",
                      description="Infinite Rift: level cells and the Veil Mire cave entrance (medium master)",
                      is_esm=True, medium=True, interior_cell_count=len(cells))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(tes4 + body)
    from pforge_gate import finish as _pforge_finish  # noqa: PLC0415
    _pforge_finish(OUT)
    problems = validate_plugin(OUT)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"VALIDATION FAILED {summary}")
        for p in problems:
            print(f"  - {p}")
        return 1
    BIND.parent.mkdir(parents=True, exist_ok=True)
    BIND.write_text(json.dumps(bind, indent=1), encoding="utf-8")
    print(f"staged {OUT} ({OUT.stat().st_size:,} bytes) and {BIND}")
    print(f"install: python tools/install_build.py --only {PLUGIN} --only SFSE/Plugins/ArcaneConduit/RiftBind.json --apply --enable")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    ap.add_argument("--hubs-png", action="store_true", help="draw the hand-built hubs to Build/RiftLevels/hub_layouts.png")
    a = ap.parse_args(argv)
    if a.hubs_png:
        for hub in HUBS:
            for line in hub_problems(hub):
                print(f"{hub['stem']}: {line}")
        draw_hubs(WORK / "hub_layouts.png")
        print(WORK / "hub_layouts.png")
        return 0
    if not (a.plan or a.stage):
        ap.error("pick --plan or --stage")
    return build(a.stage)


if __name__ == "__main__":
    raise SystemExit(main())
