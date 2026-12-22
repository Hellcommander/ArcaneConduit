"""Author one Small-master biometal plugin (hulls + shark habs + interior props + ships).

Writes the staged copy only: sfpaths.STAGE / MadScience_Biometal.esm
(Build/Data). tools/install_build.py copies it into Data and, with --enable,
lists it in Plugins.txt; this builder never touches Data or Plugins.txt.

TES4 Small+Master. Masters: Starfield.esm only - ArcaneConduit is a small
master and cannot appear in MAST. DLL bind is EditorID (`Biometal` /
VoidShark / SpaceShark), not KW_BiometalHull FormIDs.

Object IDs pack from 0x001 in typed blocks so later families can fill gaps
without reminting ships or habs (12-bit small window 0x001-0xFFF).

Habs (ID_HAB) are clones of vanilla Stroud hab GBFMs. A hab with interior
props also gets its own interior pack-in: the vanilla `_Int` PKIN and its
storage CELL are cloned with every child ref (links between refs remapped,
same as XEditAssist/tools/build_ship_weapons.py does for its cockpit), the
clutter under each prop is dropped, the hero-prop STATs are placed, and the
hab's SpaceshipLinkedInterior FormLink points at the clone. The exterior
FormLink stays vanilla. Walkable space is still the vanilla room.

Hero-prop STATs come from SFMAG/tools/batch_void_shark_interiors.py (staged
NIFs under Meshes/ArcaneConduit/Interiors). A prop whose NIF is not staged
or installed is skipped, and so are its placements.

    python ArcaneConduit/tools/build_biometal_plugin.py
    python ArcaneConduit/tools/build_biometal_plugin.py --dry-run
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import json
import math
import struct
import sys
from dataclasses import dataclass, field
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
TOOLS = ROOT / "ArcaneConduit" / "tools"
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

if str(sfpaths.SFMAG_TOOLS) not in sys.path:
    sys.path.append(str(sfpaths.SFMAG_TOOLS))
from hull_sizes import size_m as _hull_m  # noqa: E402  (metres; one table for every hull export)
from biometal_names import BIOMETAL_ESM, LEGACY_ESPS, REGISTRY_DIR, LEGACY_REGISTRY_DIR  # noqa: E402
from index import load_index, read_record  # noqa: E402
from sfform import book, from_record, refr, stat  # noqa: E402
from sfplugin import (  # noqa: E402
    Sub,
    _read_record,
    build_group,
    build_tes4,
    local_form_id,
    pack_interiors,
    validate_plugin,
    zstring,
)

REGISTRY = ROOT / "ArcaneConduit" / "Assets" / "Transcendence" / "ship_registry.json"
TX = ROOT / "ArcaneConduit" / "Assets" / "Transcendence"
OUT = sfpaths.STAGE / BIOMETAL_ESM
MASTER = sfpaths.DATA / "Starfield.esm"

MASTERS = ["Starfield.esm"]

# Typed 12-bit blocks. Leave unused IDs in each block for later lines.
ID_VOID_HULL = 0x001   # 0x001-0x03F
ID_SPACE_HULL = 0x040  # 0x040-0x07F
ID_RESERVED = 0x080    # 0x080-0x0FF dragon / manta / ...
ID_HAB = 0x100         # 0x100-0x13F  (void 0x100-0x102, space 0x103-0x105)
ID_SHIP = 0x140        # 0x140-0x17F
ID_MISC = 0x180        # 0x180-0x1FF books
ID_INT_STAT = 0x200    # 0x200-0x23F interior hero-prop STATs
ID_INT_PACKIN = 0x240  # 0x240-0x27F interior PKIN + CELL pairs
ID_INT_REF = 0x280     # 0x280-0x9FF cloned + placed interior refs
# Organic modules (2026-12-05): real ship-builder modules whose exterior art is
# organic. Each clones a vanilla module + its exterior pack-in and swaps the
# mechanical art for a biometal mesh (see ORGANIC_MODULES).
ID_ORG_MODULE = 0xA00  # 0xA00-0xA3F module GBFMs
ID_ORG_STAT = 0xA40    # 0xA40-0xA7F exterior art STATs
ID_ORG_PACKIN = 0xA80  # 0xA80-0xABF exterior PKIN + CELL pairs
ID_ORG_REF = 0xAC0     # 0xAC0-0xBFF exterior pack-in refs
ID_ORG_SHIP = 0xC00    # 0xC00-0xC3F ships built from organic modules
# 0xC40-0xFFF stays free.
BLOCK_END = {
    "void": 0x040,
    "space": 0x080,
    "hab": 0x140,
    "ship": 0x180,
    "misc": 0x200,
    "int_stat": 0x240,
    "int_packin": 0x280,
    "int_ref": 0xA00,
    "org_module": 0xA40,
    "org_stat": 0xA80,
    "org_packin": 0xAC0,
    "org_ref": 0xC00,
    "org_ship": 0xC40,
}

VOID_SHARK_MODULES: dict[str, tuple[str, str]] = {
    "scVoidShark": ("scVoidShark", "Void Shark Hunter Hull"),
    "scVoidSharkWraith": ("scVoidSharkWraith", "Void Shark Wraith Hull"),
    "scVoidSharkOracle": ("scVoidSharkOracle", "Void Shark Oracle Hull"),
    "scVoidSharkSegment": ("scVoidSharkSegment", "Void Shark Segment"),
    "scVoidSharkTail": ("scVoidSharkTail", "Void Shark Tail"),
    "scVoidSharkDrone": ("scVoidSharkDrone", "Void Shark Brood Drone"),
}

SPACE_SHARK_MODULES: dict[str, tuple[str, str]] = {
    "scSpaceSharkScout": ("scSpaceSharkScout", "Space Shark Scout Hull"),
    "scSpaceShark": ("scSpaceShark", "Space Shark Hunter Hull"),
    "scSpaceSharkApex": ("scSpaceSharkApex", "Space Shark Apex Hull"),
    "scSpaceSharkSegment": ("scSpaceSharkSegment", "Space Shark Segment"),
    "scSpaceSharkTail": ("scSpaceSharkTail", "Space Shark Tail"),
    "scSpaceSharkDrone": ("scSpaceSharkDrone", "Space Shark Brood Drone"),
}

# Every other hull family, in the reserved block 0x080-0x0FF. Each entry has a
# fixed object ID (start + list index) so a hull whose NIF is missing on one
# build does not shift the IDs of the ones after it. Append only; never
# reorder. Tuple: (job id, display name, is_head). A head gets a prefab ship.
OTHER_MODULES: tuple[tuple[str, str, bool], ...] = (
    ("scBiometalDragon", "Biometal Dragon Head", True),
    ("scBiometalDragonSegment", "Biometal Dragon Segment", False),
    ("scBiometalDragonTail", "Biometal Dragon Tail", False),
    ("scBiometalDragonDrone", "Biometal Dragon Drone", False),
    ("scSpaceWhale", "Space Whale Head", True),
    ("scSpaceWhaleSegment", "Space Whale Segment", False),
    ("scSpaceWhaleFluke", "Space Whale Fluke", False),
    ("scSpaceWhaleDrone", "Space Whale Calf Drone", False),
    ("scLeviathanBase", "Leviathan Head", True),
    ("scLeviathanSegment", "Leviathan Segment", False),
    ("scCeratotitan", "Ceratotitan Hull", True),
    ("scHornRam", "Horn Ram Hull", True),
    ("scHornScythe", "Horn Scythe Hull", True),
    ("scHornDrone", "Horn Drone", False),
    ("scSpaceManta", "Space Manta Hull", True),
    ("scSpaceMantaScout", "Space Manta Scout Hull", True),
    ("scSpaceMantaGuardian", "Space Manta Guardian Hull", True),
    ("scSpaceMantaRift", "Space Manta Rift Hull", True),
    ("scSpaceMantaWing", "Space Manta Wing", False),
    ("scSpaceMantaTail", "Space Manta Tail", False),
    ("scSpaceMantaDrone", "Space Manta Drone", False),
    ("scFaunaViper", "Viper Fauna Hull", True),
    ("scFaunaAssault", "Assault Fauna Hull", True),
    ("scFaunaStealth", "Stealth Fauna Hull", True),
    ("scFaunaCourser", "Courser Fauna Hull", True),
    ("scFaunaArchitect", "Architect Fauna Hull", True),
    ("scFaunaEngineer", "Engineer Fauna Hull", True),
    ("scFaunaFirefly", "Firefly Fauna Hull", True),
    ("scFaunaResearch", "Research Fauna Hull", True),
    ("scFaunaStandard", "Standard Fauna Hull", True),
    ("scFaunaHullbreaker", "Hullbreaker Fauna Hull", True),
    ("scFaunaSpectre", "Spectre Fauna Hull", True),
    ("scFaunaSentinel", "Sentinel Fauna Hull", True),
    ("scFaunaCarrier", "Carrier Fauna Hull", True),
    ("scFaunaBattery", "Battery Fauna Hull", True),
)
ID_OTHER_SHIP = 0x146

# --------------------------------------------------------------------------
# Organic ships (2026-12-05). The creature hull IS the ship: one body module
# carries the hull mesh as its exterior; every working module the engine needs
# (cockpit, habs, bay, reactor, grav drive, engines, landers, docker, ...) is a
# clone of a vanilla module whose exterior keeps only its invisible function
# (markers, doors, triggers, docking furniture, engine flame FX) - no mechanical
# art. Interiors come from the family's own interior kit. Layouts are per ship,
# designed from the creature's anatomy (cockpit in the head, rooms in the body,
# engines at the tail). Ship forward is +Y, decks 3.5 m, grid 8 m x 4 m.
# --------------------------------------------------------------------------

@dataclass(frozen=True)
class OrgModule:
    key: str                      # our EditorID suffix: Arc_GBFM_Org_<ship>_<key>
    donor: str                    # vanilla module whose function this keeps
    pos: tuple[float, float, float]
    rot_deg: tuple[float, float, float] = (0.0, 0.0, 0.0)


@dataclass(frozen=True)
class OrgShip:
    tag: str                      # Dragon
    edid: str                     # ship GBFM EditorID (must contain "Biometal")
    full: str
    hull_stem: str                # Meshes/ArcaneConduit/<stem>.nif, the whole exterior
    body_pos: tuple[float, float, float]     # body module position in the layout
    hull_offset: tuple[float, float, float]  # hull mesh position inside the body module's pack-in
    modules: tuple[OrgModule, ...]
    hull_yaw_deg: float = 0.0


BODY_DONOR = "SMS_Struct_Stroud_Cap05_ForeTop_A"  # a struct module: no interior, only the hull art
ORG_SHIPS: tuple[OrgShip, ...] = (
    OrgShip(
        "Dragon", "Arc_GBFM_BiometalShip_Dragon", "Biometal Dragon",
        "hull_scBiometalDragon", (0.0, 24.61, 0.85), (0.0, -36.61, -0.85),
        (
            OrgModule("Cockpit", "SMS_Cockpit_Stroud_Kon-Tiki_B-310", (0.0, 4.61, 2.6)),
            OrgModule("HabHeart", "SMS_Hab_Stroud_LivingSpace_2L1W1H_A", (0.0, 8.61, 0.85)),
            OrgModule("HabBrood", "SMS_Hab_Stroud_BerthingAll_2L1W1H_A", (0.0, 8.61, -2.65)),
            OrgModule("HabHold", "SMS_Hab_Stroud_Storage_1L1W1H_B", (0.0, -3.39, -2.65)),
            OrgModule("Bay", "SMS_Bay_Stroud_Stability_Pro_Port", (-8.0, 4.61, -2.65)),
            OrgModule("Reactor", "SMA_Reactor_AmunDunn_340T_Stellarator_lvl10", (0.0, -3.39, 0.85)),
            OrgModule("Grav", "SMA_GravDrive_Reladyne_R-2000_Alpha_lvl12", (0.0, -3.39, 4.35)),
            OrgModule("Shield", "SMA_Shields_Sextant_Deflector_SG-30_Port_lvl18", (-8.0, -3.39, 4.35)),
            OrgModule("Docker", "SMS_Docker_Deimos_100DP_Slim_Btm", (0.0, -3.39, -4.4)),
            OrgModule("Fuel", "SMS_FuelTank_Ballistic_500T", (0.0, 20.61, -2.65)),
            OrgModule("SpineTop", "SMS_Struct_Stroud_EngMount_Top_A", (0.0, -11.39, 0.85)),
            OrgModule("SpineBtm", "SMS_Struct_Stroud_EngMount_Btm_A", (0.0, -11.39, -2.65)),
            OrgModule("TailEngTop", "SMA_Engine_Reladyne_White_Dwarf_3000_lvl22", (0.0, -27.39, 0.85)),
            OrgModule("TailEngBtm", "SMA_Engine_Reladyne_White_Dwarf_3000_lvl22", (0.0, -27.39, -2.65)),
            OrgModule("LegFrontPort", "SMS_Lander_Stroud_Accu-lander_11_Port", (-8.0, 12.61, -2.65)),
            OrgModule("LegHindPort", "SMS_Lander_Stroud_Accu-lander_11_Port", (-8.0, -3.39, -2.65)),
            OrgModule("LegFrontStbd", "SMS_Lander_Stroud_Accu-lander_11_Stbd", (8.0, 12.61, -2.65)),
            OrgModule("LegHindStbd", "SMS_Lander_Stroud_Accu-lander_11_Stbd", (8.0, -3.39, -2.65)),
        ),
    ),
)

# Exterior pack-in refs that are mechanical art, by base EditorID prefix; all
# else (markers, doors, triggers, docking furniture, collision helpers, engine
# flame / trail FX) is kept. Linked-to refs are always kept.
ORG_ART_PREFIXES = ("SMOD_Cockpit", "SMOD_Hab", "SMOD_Struct", "SMOD_Reactor", "SMOD_Grav", "SMOD_Shield",
                    "SMOD_Fuel", "SMOD_Eng_", "SMOD_Lander", "SMOD_Plug", "SMOD_Thrust", "EMOD_",
                    "ShipsExtLight", "ShipNavThruster", "GravMagnet", "proj_Decal", "LGT_")

# Narcissus donor keeps cockpit/cargo/engine; shark prefabs swap its three hab
# slots onto cloned Stroud hab GBFMs (FormLinks -> pack-in CELLs stay walkable).
# Do NOT call set_gbfm_model on habs - that strips SpaceshipLinkedInterior.
# Never put an exterior hull GBFM in a hab slot.
DONOR = "Personal_A_Stroud_Narcissus01_Template"
STRUCT_DONOR = "SMS_Struct_Stroud_Cap05_ForeTop_A"
BUO4_STRUCT_FORE = 288  # Cap05 ForeTop - living head
BUO4_HAB_BERTHING = 180
BUO4_HAB_LIVING = 216
BUO4_HAB_STORAGE = 468

HAB_LIVING = "SMS_Hab_Stroud_LivingSpace_2L1W1H_A"
HAB_BERTHING = "SMS_Hab_Stroud_BerthingAll_2L1W1H_A"
HAB_STORAGE = "SMS_Hab_Stroud_Storage_1L1W1H_B"

KW_LINKED_INTERIOR = 0x000055E9  # SpaceshipLinkedInterior (FLKW before the FLFM it names)


# --------------------------------------------------------------------------
# Interior hero props
# --------------------------------------------------------------------------

@dataclass(frozen=True)
class PropDef:
    edid: str
    stem: str      # Meshes/ArcaneConduit/Interiors/<stem>.nif
    full: str
    size_m: float  # widest axis (export-fx --diameter)
    anchor: str    # base: origin on the floor; center: origin at the middle


MESH_DIR = "ArcaneConduit\\Interiors"

INTERIOR_PROPS: tuple[PropDef, ...] = (
    PropDef("Arc_STAT_Int_VoidShark_HeartCore", "int_scVoidShark_heart_core", "Aether Heart", 2.0, "center"),
    PropDef("Arc_STAT_Int_VoidShark_BroodNode", "int_scVoidShark_brood_node", "Brood Node", 1.4, "center"),
    PropDef("Arc_STAT_Int_SpaceShark_HeartOrgan", "int_scSpaceShark_heart_organ", "Shark Heart", 2.2, "base"),
    PropDef("Arc_STAT_Int_SpaceShark_BroodCluster", "int_scSpaceShark_brood_cluster", "Egg Cluster", 1.5, "base"),
    PropDef("Arc_STAT_Int_SpaceShark_PilotOrgan", "int_scSpaceShark_pilot_organ", "Pilot Organ", 1.4, "base"),
    PropDef("Arc_STAT_Int_SpaceShark_WallRib", "int_scSpaceShark_wall_rib", "", 2.3, "base"),
    PropDef("Arc_STAT_Int_SpaceShark_CeilingVein", "int_scSpaceShark_ceiling_vein", "", 2.4, "center"),
    PropDef("Arc_STAT_Int_SpaceShark_GillPad", "int_scSpaceShark_gill_pad", "", 1.8, "center"),
)

# Stroud 1H hab pack-in frame (measured from the vanilla cells): metres,
# floor at z=-1.2, ceiling at z=+1.32 (wall pieces are 2.52 m tall), the
# room runs along Y. Props never go on walls whose inner face is unknown:
# floor props sit in measured free floor, flat props hang from the ceiling.
FLOOR_Z = -1.2
CEIL_Z = 1.32


@dataclass(frozen=True)
class Place:
    stem: str
    pos: tuple[float, float, float]
    rot_deg: tuple[float, float, float] = (0.0, 0.0, 0.0)
    scale: float | None = None
    base_fid: int = 0  # vanilla base from a ModBot layout (stem is then its EditorID)


# Optional in-game tuned placements: ModBot placement editor layouts
# (SFCoreFixes/tools/modbot/README.md, "Placement editor"). A layout named after
# the hab tag in snake case (VoidSharkHeart -> voidshark_heart.json) with
# `anchor cell` REPLACES that hab's default places below. Its items' `base` is a
# prop STAT EditorID (Arc_STAT_Int_*), a prop stem (int_sc*), or a vanilla
# EditorID; `local.pos` is metres in the cell frame, `local.angle` degrees.
LAYOUT_DIR = sfpaths.SFCF_TOOLS / "modbot" / "layouts"


def _layout_name(tag: str) -> str:
    for fam in ("VoidShark", "SpaceShark"):
        if tag.startswith(fam):
            rest = tag[len(fam):]
            return f"{fam.lower()}_{rest.lower()}" if rest else fam.lower()
    return tag.lower()


@dataclass(frozen=True)
class HabKit:
    donor: str          # vanilla hab GBFM
    edid: str           # our hab GBFM
    full: str
    desc: str
    places: tuple[Place, ...] = ()
    # (xmin, ymin, xmax, ymax): small clutter refs whose origin is inside is dropped.
    clear: tuple[tuple[float, float, float, float], ...] = ()
    tag: str = field(default="")  # EditorID stem for the cloned PKIN/CELL


# These three temporary refs belong to the aft shelf. Reuse their IDs and
# wall links so ship-builder substitutions remove the whole set together.
AFT_FIXTURES = {
    # donor ref: (expected base, replacement, x, y, yaw in radians)
    0x145749: (0x6AEC6, 0x28B37E, 1.15, -1.96, 0.0),  # industrial toilet
    0x145740: (0x6CC9F, 0xCC45B, 1.15, -1.96, 0.0),   # ship toilet seat
    0x14574F: (0x6CC9F, 0x27D679, 1.58, -2.00, math.pi),  # roll
}
AFT_HAB = "Arc_GBFM_Hab_Biometal_Aft"

HAB_KITS: tuple[HabKit, ...] = (
    # ---- Void Shark (0x100-0x102: FormIDs kept from the first build) ----
    HabKit(
        HAB_LIVING, "Arc_GBFM_Hab_VoidShark_Heart", "Void Shark Heart Chamber",
        "Aether Heart living cavity (2L). Stroud living space with the Aether Heart "
        "hung where the mess table was (Interiors/scVoidShark_interior_heart.png).",
        places=(Place("int_scVoidShark_heart_core", (0.0, 0.0, 0.05)),),
        clear=((-1.4, -1.7, 1.4, 1.8),),
        tag="VoidSharkHeart",
    ),
    HabKit(
        HAB_BERTHING, "Arc_GBFM_Hab_VoidShark_Brood", "Void Shark Brood Berth",
        "Brood / egg berthing (2L). Stroud berths with a Brood node grown into the "
        "ceiling (Interiors/scVoidShark_interior_brood.png).",
        places=(Place("int_scVoidShark_brood_node", (0.0, -1.0, CEIL_Z - 0.12), (90.0, 0.0, 0.0)),),
        tag="VoidSharkBrood",
    ),
    HabKit(
        HAB_STORAGE, "Arc_GBFM_Hab_VoidShark_Gill", "Void Shark Gill Storage",
        "Aft storage with a compact toilet. Twin bunks in the Brood Berth.",
        tag="VoidSharkGill",
    ),
    # ---- Space Shark (0x103-0x105) ----
    HabKit(
        HAB_LIVING, "Arc_GBFM_Hab_SpaceShark_Heart", "Space Shark Heart Chamber",
        "Living space (2L) around the shark's caged heart (Interiors/scSpaceShark_interior_heart.png).",
        places=(
            Place("int_scSpaceShark_heart_organ", (0.0, 0.1, FLOOR_Z)),
            Place("int_scSpaceShark_wall_rib", (-1.75, 2.35, FLOOR_Z)),  # arch spans Y: lies along the port wall
            Place("int_scSpaceShark_wall_rib", (1.75, -2.35, FLOOR_Z), (0.0, 0.0, 180.0)),
            Place("int_scSpaceShark_ceiling_vein", (0.0, -2.1, CEIL_Z - 0.22)),  # 2.4 m along Y, room axis
        ),
        clear=((-1.4, -1.7, 1.4, 1.8), (-2.05, 2.0, -1.45, 2.7), (1.45, -2.7, 2.05, -2.0)),
        tag="SpaceSharkHeart",
    ),
    HabKit(
        HAB_BERTHING, "Arc_GBFM_Hab_SpaceShark_Brood", "Space Shark Brood Berth",
        "Berthing (2L) with an egg cluster and a gill vent overhead (Interiors/scSpaceShark_interior_brood.png).",
        places=(
            Place("int_scSpaceShark_brood_cluster", (0.95, -2.9, FLOOR_Z)),
            Place("int_scSpaceShark_gill_pad", (0.0, 0.3, CEIL_Z - 0.12), (90.0, 0.0, 0.0), 0.8),  # 0.8 m deep: underside ~2.07 m
            Place("int_scSpaceShark_ceiling_vein", (0.0, 3.4, CEIL_Z - 0.22)),
        ),
        clear=((0.1, -3.7, 1.8, -2.1),),
        tag="SpaceSharkBrood",
    ),
    HabKit(
        HAB_STORAGE, "Arc_GBFM_Hab_SpaceShark_Nexus", "Space Shark Sensory Nexus",
        "Aft storage with a pilot-bond organ and toilet. Twin bunks in the Brood Berth.",
        places=(
            Place("int_scSpaceShark_pilot_organ", (-1.05, 0.5, FLOOR_Z), (0.0, 0.0, 90.0)),
            Place("int_scSpaceShark_wall_rib", (1.6, 0.5, FLOOR_Z), (0.0, 0.0, 180.0), 0.95),
        ),
        clear=((-1.9, -0.4, -0.2, 1.4), (1.2, 0.0, 2.0, 1.0)),
        tag="SpaceSharkNexus",
    ),
)

VOID_SHARK_HAB_PATCHES = (
    (BUO4_HAB_BERTHING, "Arc_GBFM_Hab_VoidShark_Brood"),
    (BUO4_HAB_LIVING, "Arc_GBFM_Hab_VoidShark_Heart"),
    (BUO4_HAB_STORAGE, "Arc_GBFM_Hab_VoidShark_Gill"),
)
SPACE_SHARK_HAB_PATCHES = (
    (BUO4_HAB_BERTHING, "Arc_GBFM_Hab_SpaceShark_Brood"),
    (BUO4_HAB_LIVING, "Arc_GBFM_Hab_SpaceShark_Heart"),
    (BUO4_HAB_STORAGE, "Arc_GBFM_Hab_SpaceShark_Nexus"),
)

Patches = tuple[tuple[int, str], ...]  # (BUO4 offset, hull/hab EditorID)

SHIPS: tuple[tuple[str, str, str, Patches], ...] = (
    (
        "Arc_GBFM_BiometalVoidSharkShip",
        "Void Shark Hatchling",
        "Flyable biometal void-predator. Heart + Brood + Gill hab kit; Cap05 head.",
        ((BUO4_STRUCT_FORE, "Arc_GBFM_scVoidShark"),) + VOID_SHARK_HAB_PATCHES,
    ),
    (
        "Arc_GBFM_BiometalSpaceSharkShip",
        "Space Shark Hatchling",
        "Flyable biometal predator. Heart + Brood + Nexus hab kit; Cap05 head.",
        ((BUO4_STRUCT_FORE, "Arc_GBFM_scSpaceShark"),) + SPACE_SHARK_HAB_PATCHES,
    ),
    (
        "Arc_GBFM_BiometalVoidSharkShip_Wraith",
        "Void Shark Wraith (prefab)",
        f"{_hull_m('scVoidSharkWraith'):g} m Wraith head + Void Shark Heart/Brood/Gill habs.",
        ((BUO4_STRUCT_FORE, "Arc_GBFM_scVoidSharkWraith"),) + VOID_SHARK_HAB_PATCHES,
    ),
    (
        "Arc_GBFM_BiometalVoidSharkShip_Oracle",
        "Void Shark Oracle (prefab)",
        f"{_hull_m('scVoidSharkOracle'):g} m Oracle head + Void Shark Heart/Brood/Gill habs.",
        ((BUO4_STRUCT_FORE, "Arc_GBFM_scVoidSharkOracle"),) + VOID_SHARK_HAB_PATCHES,
    ),
    (
        "Arc_GBFM_BiometalSpaceSharkShip_Scout",
        "Space Shark Scout (prefab)",
        f"{_hull_m('scSpaceSharkScout'):g} m Scout head on Stroud Cap05 fore-top + Space Shark Heart/Brood/Nexus habs.",
        ((BUO4_STRUCT_FORE, "Arc_GBFM_scSpaceSharkScout"),) + SPACE_SHARK_HAB_PATCHES,
    ),
    (
        "Arc_GBFM_BiometalSpaceSharkShip_Apex",
        "Space Shark Apex (prefab)",
        f"{_hull_m('scSpaceSharkApex'):g} m Apex head on Stroud Cap05 fore-top + Space Shark Heart/Brood/Nexus habs.",
        ((BUO4_STRUCT_FORE, "Arc_GBFM_scSpaceSharkApex"),) + SPACE_SHARK_HAB_PATCHES,
    ),
)

SMOKE_BOOK = (
    "Arc_Book_BiometalSmoke",
    "Biometal Smoke Test Guide",
    (
        "MadScience biometal hull smoke test (in space).\r\n\r\n"
        "Biometal ships bond with a pilot (incomplete organism + Mesh intent).\r\n"
        "Living ships are edited via mutagens (tissue rewrite), not bolted parts.\r\n\r\n"
        "1) swp_shipweaponbridge.DbgRunBiometalSmoke(\"voidShark\")\r\n\r\n"
        "2) Void shark: Veil + 5 plates. Space shark: 5 plates, no Veil.\r\n\r\n"
        "3) swp_shipweaponbridge.DbgApplyMutagen(0) - Mesh Liquid Iron onset.\r\n\r\n"
        "4) Prefabs in MadScience_Biometal.esm (Wraith/Oracle/Scout/Apex).\r\n"
        "   Void Shark: Heart Chamber + Brood Berth + Gill Storage habs.\r\n"
        "   Space Shark: Heart Chamber + Brood Berth + Sensory Nexus habs.\r\n"
        "   Heart / Brood / Nexus interiors carry the hero organ props.\r\n"
        "   Hull cosmetics go on struct slots - never a hab slot.\r\n\r\n"
        "Form IDs: python ArcaneConduit/tools/print_biometal_forms.py\r\n"
        "Checklist: SFCoreFixes/docs/SMOKE-TEST-Biometal.md"
    ),
)

# Base types that may be dropped from under a prop. Structure, doors, lights,
# markers, sounds, acoustic spaces, terminals and nested pack-ins always stay.
DROPPABLE = {"MISC", "LVLI", "MSTT", "FURN", "ALCH", "BOOK", "STAT", "CONT"}
KEEP_PREFIXES = ("ShpGenInt", "StsGenInt", "ShpStroudInt", "ShipMarker", "PrefabPackin", "OutpostGroup", "Ship_",
                 "ShipDamage", "LP_")
KEEP_WORDS = ("light", "marker", "door", "ladder")
DROP_MAX_SPAN = 2.0  # m; never drop anything wider than this


def _fid(object_id: int) -> int:
    return local_form_id(len(MASTERS), object_id, small=True)


def _u32(value: int) -> bytes:
    return struct.pack("<I", value)


def _nif_path(relative: str) -> str:
    return relative.replace("/", "\\")


def _load_registry() -> dict:
    return json.loads(REGISTRY.read_text(encoding="utf-8"))


class Source:
    """Starfield.esm lookups."""

    def __init__(self) -> None:
        self.entries = load_index(MASTER)
        self.by_edid = {e.edid.lower(): e for e in self.entries if e.edid}
        self.by_fid = {e.form_id: e for e in self.entries}
        self._obnd: dict[int, tuple[float, ...] | None] = {}

    def entry(self, edid: str):
        return self.by_edid.get(edid.lower())

    def record(self, edid: str):
        e = self.entry(edid)
        return read_record(MASTER, e) if e else None

    def record_fid(self, fid: int):
        e = self.by_fid.get(fid)
        return read_record(MASTER, e) if e else None

    def obnd(self, fid: int) -> tuple[float, ...] | None:
        if fid not in self._obnd:
            rec = self.record_fid(fid)
            raw = rec.sub(b"OBND") if rec else None
            self._obnd[fid] = struct.unpack("<6f", raw[:24]) if raw and len(raw) >= 24 else None
        return self._obnd[fid]

    def cell_children(self, cell_fid: int) -> dict[int, list]:
        """{group type: [Record]} from the type-6 GRUP that follows a CELL."""
        e = self.by_fid[cell_fid]
        with MASTER.open("rb") as fh:
            fh.seek(e.offset + 4)
            size = struct.unpack("<I", fh.read(4))[0]
            fh.seek(e.offset + 24 + size)
            head = fh.read(24)
            gsize, label, gtype = struct.unpack_from("<IIi", head, 4)
            if head[:4] != b"GRUP" or gtype != 6 or label != cell_fid:
                raise SystemExit(f"{e.edid}: no cell-children group after the CELL")
            body = fh.read(gsize - 24)
        out: dict[int, list] = {}
        off = 0
        while off < len(body):
            sz, _label, typ = struct.unpack_from("<IIi", body, off + 4)
            sub, o, recs = body[off + 24: off + sz], 0, []
            while o < len(sub):
                rec, o = _read_record(sub, o)
                recs.append(rec)
            out[typ] = recs
            off += sz
        return out


def _remap(rec, mapping: dict[int, int]) -> None:
    """Point aligned FormID fields at their clones (links between cloned refs)."""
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


def _blank_lstrings(rec) -> None:
    """Starfield.esm FULLs are 4-byte string-table IDs; this plugin is not
    localized, so a copied ID would read as a garbage inline string."""
    changed = False
    for sub in rec.subs:
        is_text = sub.data[-1:] == b"\x00" and all(32 <= c < 127 for c in sub.data[:-1])
        if sub.tag == b"FULL" and len(sub.data) == 4 and not is_text:
            sub.data = b"\x00"
            changed = True
    if changed:
        rec.sync()


def _aligned_ids(rec) -> set[int]:
    out: set[int] = set()
    for sub in rec.subs:
        if sub.tag in (b"EDID", b"DATA") or len(sub.data) < 4:
            continue
        for off in range(0, len(sub.data) - 3, 4):
            out.add(struct.unpack_from("<I", sub.data, off)[0])
    return out


def patch_buo4_form(payload: bytes, byte_offset: int, new_fid: int) -> bytes:
    pos = 0
    while pos >= 0:
        pos = payload.find(b"BUO4", pos)
        if pos < 0:
            break
        if pos + 6 > len(payload):
            break
        sz = struct.unpack_from("<H", payload, pos + 4)[0]
        if sz < 200 or pos + 6 + sz > len(payload):
            pos += 4
            continue
        start = pos + 6
        if byte_offset + 4 > sz:
            raise ValueError(f"BUO4 patch offset {byte_offset} out of range ({sz})")
        buf = bytearray(payload)
        struct.pack_into("<I", buf, start + byte_offset, new_fid)
        return bytes(buf)
    raise ValueError("BUO4 subrecord not found in donor payload")


def set_gbfm_model(rec, model: str) -> None:
    """Ship parts store art in pack-in FormLinks, not MODL. Drop those links
    and stamp TESModel_Component so the TRELLIS NIF is what snaps on."""
    out: list = []
    i = 0
    subs = rec.subs
    while i < len(subs):
        s = subs[i]
        if s.tag == b"BFCB" and b"BGSFormLinkData_Component" in s.data:
            i += 1
            while i < len(subs) and subs[i].tag != b"BFCE":
                i += 1
            if i < len(subs) and subs[i].tag == b"BFCE":
                i += 1
            continue
        out.append(s)
        i += 1
    rec._subs = out
    if not any(s.tag == b"MODL" for s in rec.subs):
        insert_at = next(i for i, s in enumerate(rec.subs) if s.tag == b"ANAM")
        rec.subs[insert_at:insert_at] = [
            Sub(b"BFCB", zstring("TESModel_Component")),
            Sub(b"MODL", zstring(model)),
            Sub(b"FLLD", struct.pack("<I", 1)),
            Sub(b"BFCE", b""),
        ]
    else:
        for s in rec.subs:
            if s.tag == b"MODL":
                s.data = zstring(model)
                break
    rec.sync()


def _linked_interior(rec) -> tuple[int, int] | None:
    """(index of the FLFM sub, vanilla interior PKIN FormID) on a hab GBFM."""
    subs = rec.subs
    for i, s in enumerate(subs):
        if s.tag == b"FLKW" and len(s.data) == 4 and struct.unpack("<I", s.data)[0] == KW_LINKED_INTERIOR:
            if i + 1 < len(subs) and subs[i + 1].tag == b"FLFM":
                return i + 1, struct.unpack("<I", subs[i + 1].data)[0]
    return None


def _add_hulls(
    records: list,
    ids: dict[str, int],
    meshes: dict,
    modules: dict[str, tuple[str, str]],
    start: int,
    limit: int,
    gbfm_map: dict[str, str],
    struct_src,
) -> int:
    obj = start
    for ship_id, (suffix, full) in modules.items():
        if obj >= limit:
            raise ValueError(f"hull block overflow at {ship_id} ({obj:#x} >= {limit:#x})")
        sf = meshes.get(ship_id)
        if not sf or "nif" not in sf:
            print(f"skip {ship_id}: no starfieldMeshes entry")
            continue
        nif = sfpaths.resolve_data(sf["nif"])
        if not nif.is_file():
            print(f"skip {ship_id}: missing {nif}")
            continue
        edid = f"Arc_GBFM_{suffix}"
        fid = _fid(obj)
        rec = from_record(struct_src, edid=edid, form_id=fid, full=full)
        set_gbfm_model(rec, _nif_path(sf["nif"]))
        records.append(rec)
        ids[edid] = fid
        gbfm_map[ship_id] = edid
        print(f"  GBFM  {fid:08X}  {edid}  <-  {STRUCT_DONOR}  {sf['nif']}")
        obj += 1
    return obj


def _prop_bounds(p: PropDef) -> tuple[float, ...]:
    """OBND from the staged mesh bounds the batch recorded, else from size/anchor."""
    side = TX / f"{p.stem.removeprefix('int_')}.json"
    try:
        dx, dy, dz = (float(v) for v in json.loads(side.read_text(encoding="utf-8"))["starfield"]["dimensionsM"])
    except (OSError, KeyError, ValueError, TypeError):
        dx = dy = dz = p.size_m
    if p.anchor == "base":
        return (-dx / 2, -dy / 2, 0.0, dx / 2, dy / 2, dz)
    return (-dx / 2, -dy / 2, -dz / 2, dx / 2, dy / 2, dz / 2)


def _add_props(records: list, ids: dict[str, int]) -> dict[str, int]:
    """STAT per staged hero prop. Returns stem -> FormID for those that exist."""
    out: dict[str, int] = {}
    obj = ID_INT_STAT
    for p in INTERIOR_PROPS:
        if obj >= BLOCK_END["int_stat"]:
            raise ValueError("interior STAT block overflow")
        fid = _fid(obj)
        obj += 1  # keep each prop's FormID stable whether or not it is staged
        rel = f"Meshes/ArcaneConduit/Interiors/{p.stem}.nif"
        if not sfpaths.resolve_data(rel).is_file():
            print(f"  skip  {p.edid}: {rel} not staged/installed (run batch_void_shark_interiors.py)")
            continue
        rec = stat(p.edid, fid, model=f"{MESH_DIR}\\{p.stem}.nif", full=p.full)
        rec.set_sub(b"OBND", struct.pack("<6f", *_prop_bounds(p)))
        records.append(rec)
        ids[p.edid] = fid
        out[p.stem] = fid
        print(f"  STAT  {fid:08X}  {p.edid}  {MESH_DIR}\\{p.stem}.nif")
    return out


def _layout_places(src: Source, kit: HabKit, stat_ids: dict[str, int]) -> list[Place] | None:
    """Places from a ModBot `anchor cell` layout for this hab, or None to use the defaults."""
    if not kit.tag:
        return None
    path = LAYOUT_DIR / f"{_layout_name(kit.tag)}.json"
    if not path.is_file():
        return None
    try:
        doc = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        print(f"  layout {path.name}: unreadable ({exc}); using defaults")
        return None
    kind = (doc.get("anchor") or {}).get("kind")
    if kind != "cell":
        print(f"  layout {path.name}: anchor '{kind}' is not 'cell' (pack-in frame unknown); using defaults")
        return None
    by_edid = {p.edid.lower(): p.stem for p in INTERIOR_PROPS}
    out: list[Place] = []
    for item in doc.get("items", []):
        base = str(item.get("base", ""))
        loc = item.get("local") or {}
        pos = tuple(float(v) for v in (loc.get("pos") or (0, 0, 0)))
        ang = tuple(float(v) for v in (loc.get("angle") or (0, 0, 0)))
        scale = loc.get("scale")
        scale = None if scale in (None, 1, 1.0) else float(scale)
        stem = by_edid.get(base.lower(), base)
        if stem in stat_ids:
            out.append(Place(stem, pos, ang, scale))
            continue
        e = src.entry(base)
        if e is None:
            print(f"  layout {path.name}: skip item {item.get('id')} (base {base!r} unknown or not staged)")
            continue
        out.append(Place(base, pos, ang, scale, base_fid=e.form_id))
    print(f"  layout {path.name}: {len(out)} places replace the {len(kit.places)} defaults")
    return out


def _clone_interior(
    src: Source,
    kit: HabKit,
    hab_rec,
    stat_ids: dict[str, int],
    take_packin,
    take_ref,
) -> tuple[list, tuple, int] | None:
    """Clone the hab's interior PKIN + CELL with the kit's props placed.

    Returns (flat records, (cell, persistent, temporary), new PKIN FormID).
    """
    places = _layout_places(src, kit, stat_ids)
    if places is None:
        places = [pl for pl in kit.places if pl.stem in stat_ids]
    if not places and kit.donor != HAB_STORAGE:
        return None
    link = _linked_interior(hab_rec)
    if link is None:
        raise SystemExit(f"{kit.donor}: no SpaceshipLinkedInterior FormLink")
    flfm_index, donor_pkin_fid = link
    donor_pkin = src.record_fid(donor_pkin_fid)
    donor_cell_fid = struct.unpack("<I", donor_pkin.sub(b"CNAM"))[0]
    donor_cell = src.record_fid(donor_cell_fid)
    kids = src.cell_children(donor_cell_fid)
    if set(kids) - {8, 9}:
        raise SystemExit(f"unexpected child groups in {donor_cell.editor_id}: {sorted(kids)}")
    persistent, temporary = kids.get(8, []), kids.get(9, [])

    # Drop small clutter under the props (never persistent or linked-to refs).
    linked: set[int] = set()
    for r in persistent + temporary:
        linked |= _aligned_ids(r)
    dropped: list[str] = []

    def keep(r) -> bool:
        data = r.sub(b"DATA")
        if not kit.clear or not data or len(data) < 12 or r.form_id in linked:
            return True
        x, y, _z = struct.unpack_from("<3f", data, 0)
        if not any(x0 <= x <= x1 and y0 <= y <= y1 for x0, y0, x1, y1 in kit.clear):
            return True
        base = struct.unpack("<I", r.sub(b"NAME"))[0]
        be = src.by_fid.get(base)
        if be is None or be.sig not in DROPPABLE or be.edid.startswith(KEEP_PREFIXES):
            return True
        if any(w in be.edid.lower() for w in KEEP_WORDS):
            return True
        ob = src.obnd(base)
        if ob and max(ob[3] - ob[0], ob[4] - ob[1]) > DROP_MAX_SPAN:
            return True
        dropped.append(be.edid)
        return False

    temporary = [r for r in temporary if keep(r)]

    cell_id = take_packin()
    pkin_id = take_packin()
    mapping = {donor_cell_fid: cell_id, donor_pkin_fid: pkin_id}
    for r in persistent + temporary:
        mapping[r.form_id] = take_ref()

    fixtures = AFT_FIXTURES if kit.donor == HAB_STORAGE else {}
    if fixtures.keys() - {r.form_id for r in temporary}:
        raise ValueError(f"{kit.tag}: missing aft shelf references")

    def clone_ref(r):
        rec = from_record(r, edid="", form_id=mapping[r.form_id])
        rec.subs[:] = [s for s in rec.subs if s.tag != b"EDID" or r.sub(b"EDID")]
        _blank_lstrings(rec)
        _remap(rec, mapping)
        if r.form_id in fixtures:
            old, new, x, y, yaw = fixtures[r.form_id]
            if r.sub(b"NAME") != _u32(old) or new not in src.by_fid:
                raise ValueError(f"Unexpected aft fixture {r.form_id:08X}")
            rec.set_sub(b"NAME", _u32(new))
            rec.set_sub(b"DATA", struct.pack("<6f", x, y, -1.25, 0, 0, yaw))
            rec.sync()
        return rec

    cell = from_record(donor_cell, edid=f"Arc_PackIn{kit.tag}IntStorageCell", form_id=cell_id)
    kept_p = [clone_ref(r) for r in persistent]
    kept_t = [clone_ref(r) for r in temporary]
    for pl in places:
        rx, ry, rz = (math.radians(a) for a in pl.rot_deg)
        base = stat_ids.get(pl.stem) or pl.base_fid
        kept_t.append(refr("", take_ref(), base=base, pos=pl.pos, rot=(rx, ry, rz), scale=pl.scale))

    pkin = from_record(donor_pkin, edid=f"Arc_ShipPI_SMOD_Hab_{kit.tag}_Int", form_id=pkin_id,
                       full=f"{kit.full} Interior")
    pkin.set_sub(b"CNAM", _u32(cell_id))
    _blank_lstrings(cell)

    hab_rec.subs[flfm_index].data = _u32(pkin_id)
    hab_rec.sync()
    print(
        f"  PKIN  {pkin_id:08X}  {pkin.editor_id}  ->  CELL {cell_id:08X}  "
        f"({len(kept_p)}+{len(kept_t)} refs, {len(places)} props, dropped {len(dropped)}: "
        f"{', '.join(sorted(set(dropped))) or '-'})"
    )
    return [pkin], (cell, kept_p, kept_t), pkin_id


def build(*, dry_run: bool = False, plugin_only: bool = False) -> int:
    if not REGISTRY.is_file():
        print(f"missing registry: {REGISTRY}")
        return 1
    if not MASTER.is_file():
        print(f"missing {MASTER}")
        return 1

    reg = _load_registry()
    meshes = reg.get("starfieldMeshes", {})
    if not meshes:
        print("ship_registry.json has no starfieldMeshes")
        return 1

    src = Source()
    struct_src = src.record(STRUCT_DONOR)
    if struct_src is None:
        print(f"struct donor missing: {STRUCT_DONOR}")
        return 1
    print(f"  struct donor  {src.entry(STRUCT_DONOR).form_id:08X}  {STRUCT_DONOR}  ({len(struct_src.payload)} bytes)")

    records: list = []
    cells: list[tuple] = []
    ids: dict[str, int] = {}
    gbfm_map: dict[str, str] = {}

    _add_hulls(records, ids, meshes, VOID_SHARK_MODULES, ID_VOID_HULL, BLOCK_END["void"], gbfm_map, struct_src)
    _add_hulls(records, ids, meshes, SPACE_SHARK_MODULES, ID_SPACE_HULL, BLOCK_END["space"], gbfm_map, struct_src)
    for i, (ship_id, full, _head) in enumerate(OTHER_MODULES):
        obj = ID_RESERVED + i
        if obj >= ID_HAB:
            raise SystemExit(f"other-hull block overflow at {ship_id}")
        sf = meshes.get(ship_id)
        if not sf or "nif" not in sf or not sfpaths.resolve_data(sf["nif"]).is_file():
            print(f"skip {ship_id}: no staged/installed NIF (ID {obj:#x} stays reserved)")
            continue
        edid = f"Arc_GBFM_{ship_id}"
        fid = _fid(obj)
        rec = from_record(struct_src, edid=edid, form_id=fid, full=full)
        set_gbfm_model(rec, _nif_path(sf["nif"]))
        records.append(rec)
        ids[edid] = fid
        gbfm_map[ship_id] = edid
        print(f"  GBFM  {fid:08X}  {edid}  <-  {STRUCT_DONOR}  {sf['nif']}")

    stat_ids = _add_props(records, ids)

    next_packin = ID_INT_PACKIN
    next_ref = ID_INT_REF

    def take_packin() -> int:
        nonlocal next_packin
        if next_packin >= BLOCK_END["int_packin"]:
            raise SystemExit("interior PKIN/CELL block overflow")
        fid = _fid(next_packin)
        next_packin += 1
        return fid

    def take_ref() -> int:
        nonlocal next_ref
        if next_ref >= BLOCK_END["int_ref"]:
            raise SystemExit("interior ref block overflow")
        fid = _fid(next_ref)
        next_ref += 1
        return fid

    # Allocate the new Gill interior last to preserve existing PKIN/CELL/REFR IDs.
    for index, kit in sorted(enumerate(HAB_KITS), key=lambda row: row[1].edid.endswith("_Gill")):
        hab_obj = ID_HAB + index
        if hab_obj >= BLOCK_END["hab"]:
            print("hab block overflow")
            return 1
        hab_src = src.record(kit.donor)
        if hab_src is None:
            print(f"hab donor missing: {kit.donor}")
            return 1
        fid = _fid(hab_obj)
        rec = from_record(hab_src, edid=kit.edid, form_id=fid, full=kit.full, desc=kit.desc)
        # Keep BGSFormLinkData_Component (SpaceshipLinkedExterior/Interior).
        interior = _clone_interior(src, kit, rec, stat_ids, take_packin, take_ref)
        records.append(rec)
        ids[kit.edid] = fid
        note = "FormLinks intact" if interior is None else f"interior -> {interior[2]:08X}"
        print(f"  HAB   {fid:08X}  {kit.edid}  <-  {kit.donor}  ({note})")
        if interior is not None:
            records.extend(interior[0])
            cells.append(interior[1])
    # Non-shark species share the Gill floor plan but have their own module name.
    hab_obj = ID_HAB + len(HAB_KITS)
    if hab_obj >= BLOCK_END["hab"]:
        raise ValueError("No hab slot for aft storage")
    gill = next(r for r in records if r.form_id == ids["Arc_GBFM_Hab_VoidShark_Gill"])
    ids[AFT_HAB] = _fid(hab_obj)
    records.append(from_record(gill, edid=AFT_HAB, form_id=ids[AFT_HAB],
                               full="Biometal Aft Storage",
                               desc="Aft storage with a toilet. Twin compact bunks in berthing."))
    hab_obj += 1
    if hab_obj < BLOCK_END["hab"]:
        print(f"  reserved  {_fid(hab_obj):08X}-{_fid(BLOCK_END['hab'] - 1):08X}  hab kit (other lines)")

    src_ship = src.record(DONOR)
    if src_ship is None:
        print(f"donor missing: {DONOR}")
        return 1
    print(f"  donor GBFM  {src.entry(DONOR).form_id:08X}  {DONOR}  ({len(src_ship.payload)} bytes)")

    obj = ID_SHIP
    for edid, full, desc, patches in SHIPS:
        if obj >= BLOCK_END["ship"]:
            print("ship block overflow")
            return 1
        fid = _fid(obj)
        rec = from_record(src_ship, edid=edid, form_id=fid, full=full, desc=desc)
        notes = []
        for off, target_edid in patches:
            target = ids.get(target_edid)
            if target is None:
                print(f"patch target missing: {target_edid}")
                return 1
            rec.payload = patch_buo4_form(rec.payload, off, target)
            rec._subs = None
            notes.append(f"+{off}->{target:08X}")
        extra = f"  (BUO4 {', '.join(notes)})" if notes else ""
        print(f"  GBFM  {fid:08X}  {edid}{extra}")
        records.append(rec)
        ids[edid] = fid
        obj += 1

    # One prefab per OTHER_MODULES head: the head on the Cap05 fore-top slot,
    # the existing twin berths and the shared aft facilities.
    # EditorIDs carry "Biometal": ShipWeaponPowers' IsBiometalHull matches it.
    heads = [(sid, full) for sid, full, head in OTHER_MODULES if head]
    if obj > ID_OTHER_SHIP:
        raise SystemExit("shark ships ran into the other-ship IDs")
    for i, (ship_id, full) in enumerate(heads):
        oid = ID_OTHER_SHIP + i
        if oid >= BLOCK_END["ship"]:
            raise SystemExit("ship block overflow")
        target = ids.get(f"Arc_GBFM_{ship_id}")
        if target is None:
            print(f"skip ship for {ship_id}: hull record missing")
            continue
        edid = f"Arc_GBFM_BiometalShip_{ship_id.removeprefix('sc')}"
        name = full.removesuffix(" Hull").removesuffix(" Head")
        fid = _fid(oid)
        rec = from_record(
            src_ship, edid=edid, form_id=fid, full=f"{name} (prefab)",
            desc=f"{_hull_m(ship_id):g} m {name} head on Stroud Cap05 fore-top; twin bunks and aft toilet.",
        )
        rec.payload = patch_buo4_form(rec.payload, BUO4_STRUCT_FORE, target)
        rec.payload = patch_buo4_form(rec.payload, BUO4_HAB_STORAGE, ids[AFT_HAB])
        rec._subs = None
        print(f"  GBFM  {fid:08X}  {edid}  (BUO4 +{BUO4_STRUCT_FORE}->{target:08X})")
        records.append(rec)
        ids[edid] = fid

    book_edid, full, text = SMOKE_BOOK
    book_fid = _fid(ID_MISC)
    records.append(book(book_edid, book_fid, full=full, text=text, value=0, weight=0.0))
    print(f"  BOOK  {book_fid:08X}  {book_edid}")

    records.sort(key=lambda r: r.form_id)
    next_id = max(next_ref, ID_MISC + 1)
    ref_total = sum(1 + len(p) + len(t) for _c, p, t in cells)
    total = len(records) + ref_total
    print(
        f"  interiors  {len(cells)} cells, {ref_total - len(cells)} refs, "
        f"ref IDs used {next_ref - ID_INT_REF:#x} of {BLOCK_END['int_ref'] - ID_INT_REF:#x}"
    )

    if dry_run:
        print(f"\n--dry-run: would write {total} records to {OUT} (small master)")
        return 0

    groups: dict[str, list] = {}
    for rec in records:
        groups.setdefault(rec.sig, []).append(rec)
    body = b""
    for sig in ["STAT", "GBFM", "PKIN", "BOOK"] + [s for s in groups if s not in ("STAT", "GBFM", "PKIN", "BOOK")]:
        if sig in groups:
            body += build_group(sig.encode("latin1"), b"".join(r.encode() for r in groups[sig]))
    if cells:
        body += build_group(b"CELL", pack_interiors(cells))
    tes4 = build_tes4(
        masters=MASTERS,
        record_count=total + 1,
        next_object_id=next_id,
        author="MadScience",
        description="MadScience biometal hulls, shark habs + interiors, flyable ships (small master)",
        is_esm=True,
        small=True,
        interior_cell_count=len(cells),
    )
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(tes4 + body)
    from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
    _pforge_finish(OUT)
    print(f"wrote {OUT}  ({OUT.stat().st_size:,} bytes, {total} records)  Small+Master  MAST={MASTERS}")

    problems = validate_plugin(OUT)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"VALIDATION FAILED {summary}")
        for p in problems:
            print(f"  - {p}")
        return 1
    print(f"validation OK  {summary}")

    if plugin_only:
        return 0

    for ship_id, edid in gbfm_map.items():
        if ship_id in meshes:
            meshes[ship_id]["gbfmEditorId"] = edid
        for ship in reg.get("ships", []):
            if ship.get("id") == ship_id and ship_id in meshes:
                ship.setdefault("starfieldMesh", meshes[ship_id])
                ship["starfieldMesh"]["gbfmEditorId"] = edid
    reg["gbfmModules"] = {sid: meshes[sid].get("gbfmEditorId", "") for sid in gbfm_map}
    REGISTRY.write_text(json.dumps(reg, indent=2) + "\n", encoding="utf-8")
    print(f"patched {REGISTRY.name} gbfmEditorId x{len(gbfm_map)}")
    for folder in (REGISTRY_DIR, LEGACY_REGISTRY_DIR):
        dest = sfpaths.STAGE_SFSE_PLUGINS / "MadScience" / folder / "ship_registry.json"
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(REGISTRY.read_bytes())
        print(f"staged {folder}/ship_registry.json")

    stale = [name for name in LEGACY_ESPS if (sfpaths.DATA / name).is_file()]
    if stale:
        print(f"note: retired plugins still in Data (not removed by this builder): {', '.join(stale)}")
    print("install: python tools/install_build.py  (then --apply --enable after review)")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--plugin-only", action="store_true", help="Skip registry writes")
    args = ap.parse_args()
    return build(dry_run=args.dry_run, plugin_only=args.plugin_only)


if __name__ == "__main__":
    raise SystemExit(main())
