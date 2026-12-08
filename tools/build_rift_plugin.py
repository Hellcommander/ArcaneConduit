"""ArcaneConduit_Rift.esm: the Infinite Rift and its way in, the Veil Mire cave (small master).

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
    return local_form_id(len(MASTERS), obj, small=True)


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
        if block + LEVEL_BLOCK - 1 > 0xFFF:
            raise SystemExit(f"level {n} ({level['stem']}) is past the small-master ID range")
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
        temp = _kit_refs(block, PIECES_AT, LIGHTS_AT) + _lights(lm, block, lighting)
        cells.append((c, persist, temp))
        bind["levels"].append({
            "stem": stem, "name": level["name"], "theme": level.get("theme", ""), "cell": cedid,
            "gravity": level.get("gravity") or 1.0, "spawn": names["Spawn"], "gate": names["Gate"],
            "exit": names["Return"], "beacon": names["Beacon"], "bloom": names["Bloom"], "portal": names["GatePortal"], "pads": pads,
        })
        plan.append(f"  level {n:2d} {stem:<14} {c.form_id:08X}: vanilla kit deck+stairs+platform, gate {gp}")
    if not bind["levels"]:
        raise SystemExit("no Rift level is exported yet")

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
    last = max(r.form_id & 0xFFF for r in records + [c for c, _p, _t in cells] + [x for _c, p, t in cells for x in (*p, *t)])
    tes4 = build_tes4(masters=MASTERS, record_count=total + 1, next_object_id=last + 1, author="ArcaneConduit",
                      description="Infinite Rift: level cells and the Veil Mire cave entrance (small master)",
                      is_esm=True, small=True, interior_cell_count=len(cells))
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
    a = ap.parse_args(argv)
    if not (a.plan or a.stage):
        ap.error("pick --plan or --stage")
    return build(a.stage)


if __name__ == "__main__":
    raise SystemExit(main())
