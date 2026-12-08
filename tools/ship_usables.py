"""Turn the user's biometal interior props into furniture the player can use.

Starfield keeps furniture entry points in the FURN record, not in the NIF
(vanilla ShipBed.nif / pilotseat.nif carry no marker blocks): SNAM holds the
marker offset, facing and entry points, XMRK the animation marker model, and
the keywords pick the behaviour (sit, sleep, which crafting menu). So a usable
organic prop is a clone of the matching vanilla template with our mesh in
MODL, our bounds in OBND and the marker moved to the prop's front edge.
Visible art stays ours; vanilla supplies only behaviour.

Roles come from the prop stem (int_<hull>_<room>_<name>):
    seat      throne / bridge_seat / use_pilot_seat      -> _Template_Chair_NoDesk01
    bed       bunk / cocoon_bed / use_crew_bed           -> _Template_Bed_Single01
    research  use_research_station                       -> WorkbenchResearch
    industrial use_industrial_bench                      -> WorkbenchIndustrial
    pharma    use_pharma_bench                           -> WorkbenchChem
    galley    use_galley                                 -> WorkbenchFood
    weapon    use_weapon_bench                           -> WorkbenchWeapon
    armor     use_armor_bench                            -> WorkbenchArmor
Prop meshes face -y (TRELLIS front); the user stands or sits on that side.
"""
from __future__ import annotations

import math
import re
import struct
from pathlib import Path

ROLE_RULES = [
    (re.compile(r"(throne|bridge_seat|use_pilot_seat)$"), "seat"),
    (re.compile(r"(bunk_pod|cocoon_bed|use_crew_bed)$"), "bed"),
    (re.compile(r"use_research_station$"), "research"),
    (re.compile(r"use_industrial_bench$"), "industrial"),
    (re.compile(r"use_pharma_bench$"), "pharma"),
    (re.compile(r"use_galley$"), "galley"),
    (re.compile(r"use_weapon_bench$"), "weapon"),
    (re.compile(r"use_armor_bench$"), "armor"),
]

TEMPLATES = {
    "seat": "_Template_Chair_NoDesk01",
    "bed": "_Template_Bed_Single01",
    "research": "WorkbenchResearch",
    "industrial": "WorkbenchIndustrial",
    "pharma": "WorkbenchChem",
    "galley": "WorkbenchFood",
    "weapon": "WorkbenchWeapon",
    "armor": "WorkbenchArmor",
}
WORKBENCHES = {"research", "industrial", "pharma", "galley", "weapon", "armor"}
EXIT_SCRIPT = "arc_shipfurniture"   # ArcaneConduit/Papyrus/Source/arc_shipfurniture.psc
STAND_OFF = 0.2      # a worker stands this far in front of the bench's front edge
# The bed template lies along x (ShipBed is 2 m in x) with SNAM facing pi; our
# bunks are long in y with the hood (head) at +y: turn the marker a quarter.
BED_FACING = math.pi / 2

LABELS = {"seat": "Seat", "bed": "Bed", "research": "Research Lab", "industrial": "Industrial Workbench",
          "pharma": "Pharmaceutical Lab", "galley": "Galley", "weapon": "Weapon Workbench",
          "armor": "Spacesuit Workbench"}


def role(stem: str) -> str | None:
    for rx, r in ROLE_RULES:
        if rx.search(stem):
            return r
    return None


def _sub(rec, tag: bytes):
    return next((s for s in rec.subs if s.tag == tag), None)


def furn(template, *, edid: str, form_id: int, model: str, bounds: tuple[float, ...], kind: str,
         full: str, zstring, from_record):
    """Clone `template` (a vanilla FURN Record) as our usable prop."""
    rec = from_record(template, edid=edid, form_id=form_id, full=full)
    _sub(rec, b"MODL").data = zstring(model)
    mnx, mny, mnz, mxx, mxy, mxz = bounds
    ob = _sub(rec, b"OBND")
    if ob is not None:
        ob.data = struct.pack("<6f", mnx, mny, mnz, mxx, mxy, mxz)
    for s in rec.subs:
        if s.tag != b"SNAM" or len(s.data) < 16:
            continue
        x, y, z, rz = struct.unpack_from("<4f", s.data)
        if kind in WORKBENCHES:
            x, y = (mnx + mxx) / 2, mny - STAND_OFF
        elif kind == "bed":
            x, y, rz = (mnx + mxx) / 2, (mny + mxy) / 2, BED_FACING
        elif kind == "seat":
            # Markers face +y (the workbench templates face the worker at -y toward the
            # bench). Our seats face -y (TRELLIS front), so the sitter is turned half a
            # turn; in game 2026-12-05 the template's rot 0 sat the player facing the
            # dragon throne's backrest.
            x, y, rz = (mnx + mxx) / 2, -y, rz + math.pi
        s.data = struct.pack("<4f", x, y, z, rz) + s.data[16:]
    # arc_shipfurniture: on getting up, stand the player in front of the prop. The
    # hollows have no navmesh, so the engine's own exit can drop them on the nearest
    # navmesh far outside the ship (in game 2026-12-05). A template that already
    # runs a script (WorkbenchResearch) keeps its own and goes without.
    if not any(s.tag == b"VMAD" for s in rec.subs):
        stand_off = max(0.6, -mny + 0.45)
        rec.subs.insert(1, type(rec.subs[0])(b"VMAD", exit_vmad(stand_off)))
    rec.sync()
    return rec


def exit_vmad(stand_off: float) -> bytes:
    """VMAD v6 / object format 2: arc_shipfurniture with its float StandOff."""
    def ws(t: str) -> bytes:
        raw = t.encode("utf-8")
        return struct.pack("<H", len(raw)) + raw
    body = struct.pack("<hhh", 6, 2, 1) + ws(EXIT_SCRIPT) + bytes(1) + struct.pack("<H", 1)   # status 0 = local
    body += ws("StandOff") + bytes((4, 1)) + struct.pack("<f", stand_off)   # 4 = float, 1 = filled
    return body


def mesh_bounds(nif_path: Path) -> tuple[float, ...]:
    import nif_collision as nc
    tris, _ = nc.nif_triangles(nc.NifFile(nif_path.read_bytes()), render=True)
    p = tris.reshape(-1, 3)
    mn, mx = p.min(0), p.max(0)
    return tuple(float(v) for v in (*mn, *mx))
