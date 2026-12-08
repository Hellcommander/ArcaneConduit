"""Assemble Conduit parts the way the engine would, without launching the game.

Starfield does not morph one mesh. It parents each OMOD NIF onto CPA snaps
(P-* on the parent, C-* origin on the child). This bench places proxy
volumes at those snaps (and at Conduit_* bone seats for the intended
assembled look), then scores the combo against conduit_parts.json.

    python gunkit_bench.py serve        # HTTP + Three.js AI mesh viewer (recommended)
    python gunkit_bench.py              # refresh HTML only
    python gunkit_bench.py dump         # print kit JSON
    python gunkit_bench.py combo --rods pulse --barrel narrow_lance --focus gate

Viewer loads TRELLIS GLBs when present; stub slots stay colored proxy blocks.
Serve from the Starfield root so SFMAG/dist/jobs/... paths resolve.
"""
from __future__ import annotations

import argparse
import json
import sys
import webbrowser
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parents[1]
BONES = ROOT / "SFMAG" / "dist" / "jobs" / "weap_conduit" / "rig" / "bones.json"
PARTS = TOOLS / "conduit_parts.json"
HTML = TOOLS / "gunkit_bench.html"
JOBS = ROOT / "SFMAG" / "dist" / "jobs"
MESHES = ROOT / "Data" / "Meshes" / "ArcaneConduit"

# Mirror SFMAG/tools/blender/_conduit_rig.py attach_piece_cpa.
_CHILD_ORIGIN = {
    "C-Spine",
    "C-Barrel",
    "C-Grip",
    "C-Cell",
    "C-Mag",
    "C-Weave",
    "C-Rods",
    "C-Focus",
}
_CPA_BONE_FALLBACK = {
    "C-Barrel": "Conduit_Barrel",
    "C-Grip": "Conduit_Grip",
    "C-Cell": "Conduit_Cell",
    "C-Mag": "Conduit_Mag",
    "C-Weave": "Conduit_Weave",
    "C-Rods": "Conduit_RodRing",
    "C-Focus": "Conduit_Focus",
}
# Intended mount faces — P-* should sit on these bones, not all on Conduit_Spine.
_INTENDED_SOCKET_BONE = {
    "P-Barrel": "Conduit_Barrel",
    "P-Grip": "Conduit_Grip",
    "P-Cell": "Conduit_Cell",
    "P-Mag": "Conduit_Mag",
    "P-Weave": "Conduit_Weave",
    "P-Rods": "Conduit_RodRing",
    "P-Focus": "Conduit_Focus",
    "C-Spine": "WEAPON",
}

# Stub cube scales from blender sgb_cli.cmd_export_conduit_weapon --stub.
STUB_SIZE = {
    "spine": (0.08, 0.35, 0.08),
    "barrel": (0.07, 0.50, 0.07),
    "grip": (0.05, 0.06, 0.12),
    "cell": (0.04, 0.05, 0.09),
    "mag": (0.05, 0.08, 0.06),
    "weave": (0.12, 0.16, 0.02),
    "rods": (0.08, 0.08, 0.04),
    "focus": (0.05, 0.05, 0.05),
}

SLOT_COLOR = {
    "spine": (0.38, 0.42, 0.48),
    "barrel": (0.42, 0.62, 0.88),
    "grip": (0.22, 0.62, 0.48),
    "cell": (0.82, 0.64, 0.18),
    "mag": (0.55, 0.42, 0.72),
    "weave": (0.28, 0.72, 0.76),
    "rods": (0.72, 0.78, 0.86),
    "focus": (0.90, 0.90, 0.94),
}

ROD_COLOR = {
    "aether": (0.55, 0.78, 1.00),
    "instability": (0.90, 0.28, 0.32),
    "material": (0.86, 0.52, 0.18),
    "pulse": (0.95, 0.78, 0.22),
    "conduit": (0.70, 0.74, 0.80),
    "silence": (0.55, 0.58, 0.62),
    "harvest": (0.82, 0.58, 0.22),
    "braid": (0.62, 0.42, 0.88),
}

SPINE_COLOR = {
    "weave_bay": (0.38, 0.42, 0.48),
    "open_socket": (0.55, 0.48, 0.62),
    "lattice_mk2": (0.32, 0.52, 0.58),
    "lattice_mk3": (0.28, 0.55, 0.62),
    "lattice_mk4": (0.24, 0.58, 0.66),
    "lattice_mk5": (0.20, 0.62, 0.70),
    "heat_channel": (0.72, 0.42, 0.28),
    "rigid_keel": (0.48, 0.50, 0.54),
    "twin_bay": (0.36, 0.48, 0.62),
    "hush_rail": (0.42, 0.44, 0.50),
}

SPINE_SCALE = {
    "weave_bay": (1.0, 1.0, 1.0),
    "open_socket": (1.06, 1.0, 1.06),
    "lattice_mk2": (1.12, 1.08, 1.12),
    "lattice_mk3": (1.16, 1.12, 1.16),
    "lattice_mk4": (1.2, 1.16, 1.2),
    "lattice_mk5": (1.24, 1.2, 1.24),
    "heat_channel": (1.0, 1.04, 1.0),
    "rigid_keel": (0.96, 1.0, 0.96),
    "twin_bay": (1.14, 1.06, 1.14),
    "hush_rail": (0.98, 1.02, 0.98),
}

BARREL_SCALE = {
    "standard": (1.0, 1.0, 1.0),
    "iris_ports": (1.08, 1.0, 1.08),
    "wide_chamber": (1.38, 0.96, 1.38),
    "hex_prism": (1.12, 1.0, 1.12),
    "narrow_lance": (0.62, 1.18, 0.62),
    "deep_well": (1.22, 0.92, 1.22),
    "echo_helix": (1.1, 1.08, 1.1),
    "ferro_rail": (1.05, 1.12, 1.05),
    "venturi_throat": (0.85, 1.15, 0.85),
}

# Catalog key in conduit_parts.json -> bench slot id.
CATALOG_SLOT = {
    "rods": "rods",
    "barrels": "barrel",
    "focus": "focus",
    "weave": "weave",
    "spine": "spine",
    "energy_cell": "cell",
    "grip": "grip",
    "mag": "mag",
}

PIECES = [
    {
        "slot": "spine",
        "label": "Spine",
        "cpa_child": "C-Spine",
        "cpa_parent": None,
        "bone": "Conduit_Spine",
        "omod": "ap_Arc_Conduit_Spine",
        "in_default_obts": True,
        "shape": "box",
        "catalog": "spine",
        "stock": {
            "id": "weave_bay",
            "use_catalog": "weave_bay",
        },
    },
    {
        "slot": "barrel",
        "label": "Barrel",
        "cpa_child": "C-Barrel",
        "cpa_parent": "P-Barrel",
        "bone": "Conduit_Barrel",
        "omod": "ap_Arc_Conduit_Barrel",
        "in_default_obts": True,
        "shape": "barrel",
        "catalog": "barrels",
        "stock": {
            "id": "standard",
            "name": "Crystal Channel (stock)",
            "mutates": "Base hex-lattice vents bleed byproduct forward-safe",
            "cost": "Always present — tell, not a buff",
            "forbids": [],
        },
    },
    {
        "slot": "grip",
        "label": "Grip",
        "cpa_child": "C-Grip",
        "cpa_parent": "P-Grip",
        "bone": "Conduit_Grip",
        "omod": "ap_Arc_Conduit_Grip",
        "in_default_obts": True,
        "shape": "grip",
        "catalog": "grip",
        "stock": {
            "id": "standard",
            "name": "Aether Grip (stock)",
            "mutates": "Pointing-finger trigger lever + fire plate",
            "cost": "Always present — thumbs too short to fire",
            "forbids": [],
        },
    },
    {
        "slot": "mag",
        "label": "Mag",
        "cpa_child": "C-Mag",
        "cpa_parent": "P-Mag",
        "bone": "Conduit_Mag",
        "omod": "ap_Arc_Conduit_Mag",
        "in_default_obts": True,
        "shape": "box",
        "catalog": "mag",
        "stock": {
            "id": "standard",
            "use_catalog": "standard",
        },
    },
    {
        "slot": "weave",
        "label": "Weave",
        "cpa_child": "C-Weave",
        "cpa_parent": "P-Weave",
        "bone": "Conduit_Weave",
        "omod": "ap_Arc_Conduit_Weave",
        "in_default_obts": True,
        "shape": "weave",
        "catalog": "weave",
        "stock": {
            "id": "mk1_plate",
            "use_catalog": "mk1_plate",
        },
    },
    {
        "slot": "cell",
        "label": "Cell",
        "cpa_child": "C-Cell",
        "cpa_parent": "P-Cell",
        "bone": "Conduit_Cell",
        "omod": "ap_Arc_Conduit_Cell",
        "in_default_obts": False,
        "shape": "cell",
        "catalog": "energy_cell",
        "optional": True,
        "stock": None,
    },
    {
        "slot": "rods",
        "label": "Rods",
        "cpa_child": "C-Rods",
        "cpa_parent": "P-Rods",
        "bone": "Conduit_RodRing",
        "omod": "ap_Arc_Conduit_Rods",
        "in_default_obts": False,
        "shape": "rods",
        "catalog": "rods",
        "optional": True,
        "stock": None,
    },
    {
        "slot": "focus",
        "label": "Focus",
        "cpa_child": "C-Focus",
        "cpa_parent": "P-Focus",
        "bone": "Conduit_Focus",
        "omod": "ap_Arc_Conduit_Focus",
        "in_default_obts": False,
        "shape": "focus",
        "catalog": "focus",
        "optional": True,
        "stock": None,
    },
]


def _v(p) -> tuple[float, float, float]:
    return (float(p[0]), float(p[1]), float(p[2]))


def _load_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def _heads(spec: dict) -> dict[str, tuple[float, float, float]]:
    return {b["name"]: _v(b.get("head") or (0, 0, 0)) for b in spec.get("bones") or []}


def cpa_translation(spec: dict, cpa: str) -> tuple[float, float, float]:
    """World translation authored onto a parent NIF for this CPA empty."""
    cpa_to_bone = dict(spec.get("connect_points") or {})
    cpa_to_bone.update(_CPA_BONE_FALLBACK)
    heads = _heads(spec)
    origin = heads.get("WEAPON", (0.0, 0.0, 0.0))
    if cpa in _CHILD_ORIGIN:
        return (0.0, 0.0, 0.0)
    bone = cpa_to_bone.get(cpa, "Conduit_Spine")
    hx, hy, hz = heads.get(bone, origin)
    return (hx - origin[0], hy - origin[1], hz - origin[2])


def intended_translation(spec: dict, cpa: str) -> tuple[float, float, float]:
    heads = _heads(spec)
    bone = _INTENDED_SOCKET_BONE.get(cpa)
    if not bone:
        return cpa_translation(spec, cpa)
    return heads.get(bone, (0.0, 0.0, 0.0))


def _glb_for(slot: str) -> str | None:
    names = {
        "spine": "weap_conduit",
        "barrel": "weap_conduit_barrel",
        "grip": "weap_conduit_grip",
        "cell": "weap_conduit_cell",
        "mag": "weap_conduit_mag",
        "weave": "weap_conduit_weave",
        "rods": "weap_conduit_rods",
        "focus": "weap_conduit_focus",
    }
    job = names.get(slot)
    if not job:
        return None
    for cand in (
        JOBS / job / "input" / "model.glb",
        JOBS / job / "prep" / "model_prep.glb",
        MESHES / f"{job}.glb",
    ):
        if cand.is_file():
            return str(cand.relative_to(ROOT)).replace("\\", "/")
    return None


def _nif_exists(slot: str) -> bool:
    names = {
        "spine": "weap_conduit.nif",
        "barrel": "weap_conduit_barrel.nif",
        "grip": "weap_conduit_grip.nif",
        "cell": "weap_conduit_cell.nif",
        "mag": "weap_conduit_mag.nif",
        "weave": "weap_conduit_weave.nif",
        "rods": "weap_conduit_rods.nif",
        "focus": "weap_conduit_focus.nif",
    }
    name = names.get(slot)
    return bool(name and (MESHES / name).is_file())


def _variant_visual(slot: str, item: dict) -> dict:
    vid = item["id"]
    color = list(SLOT_COLOR.get(slot, (0.6, 0.6, 0.6)))
    scale = [1.0, 1.0, 1.0]
    extras: list[str] = []
    if slot == "rods":
        color = list(ROD_COLOR.get(vid, color))
        extras.append("turbine")
    elif slot == "spine":
        color = list(SPINE_COLOR.get(vid, color))
        scale = list(SPINE_SCALE.get(vid, (1.0, 1.0, 1.0)))
        extras.append(vid)
    elif slot == "barrel":
        scale = list(BARREL_SCALE.get(vid, (1.0, 1.0, 1.0)))
        if vid == "iris_ports":
            extras.append("iris")
        elif vid == "hex_prism":
            extras.append("hex")
        elif vid == "deep_well":
            extras.append("well")
        elif vid == "narrow_lance":
            extras.append("lance")
        elif vid == "echo_helix":
            extras.append("echo")
        elif vid == "ferro_rail":
            extras.append("rail")
        elif vid == "venturi_throat":
            extras.append("venturi")
    elif slot == "focus":
        extras.append(vid)
    elif slot == "grip":
        extras.append(vid)
    elif slot == "mag":
        extras.append(vid)
        if vid == "dense_stack":
            scale = [1.15, 1.25, 1.1]
        elif vid == "purge_clip":
            scale = [0.9, 0.85, 0.95]
        elif vid == "wild_deck":
            color = [0.72, 0.32, 0.55]
    elif slot == "weave":
        extras.append(vid)
        if vid == "mk2_plate":
            scale = [1.08, 1.12, 1.0]
        elif vid == "filter_plate":
            color = [0.35, 0.78, 0.62]
        elif vid == "echo_plate":
            color = [0.45, 0.55, 0.88]
    elif slot == "cell":
        if vid == "deep_cell":
            scale = [1.25, 1.1, 1.35]
        elif vid == "bleed_cell":
            color = [0.72, 0.22, 0.28]
        elif vid == "shunt_cell":
            color = [0.78, 0.48, 0.22]
        elif vid == "crystal_stack":
            scale = [1.2, 1.35, 1.45]
        elif vid == "dry_cell":
            color = [0.55, 0.55, 0.58]
    return {"color": color, "scale": scale, "extras": extras}


def _catalog_variants(catalog: dict, piece: dict) -> list[dict]:
    slot = piece["slot"]
    out: list[dict] = []
    if piece.get("optional"):
        out.append(
            {
                "id": "none",
                "name": "— unequipped —",
                "unequipped": True,
                "mutates": "Not in default OBTS. Seat at the workbench.",
                "cost": "",
                "forbids": [],
                "color": [0.2, 0.2, 0.24],
                "scale": [1.0, 1.0, 1.0],
                "extras": [],
            }
        )
    stock = piece.get("stock")
    cat_key = piece.get("catalog")
    items = list(catalog.get(cat_key) or []) if cat_key else []
    if stock:
        if stock.get("use_catalog"):
            hit = next((i for i in items if i["id"] == stock["use_catalog"]), None)
            if hit:
                merged = dict(hit)
                merged.update(_variant_visual(slot, merged))
                out.append(merged)
                items = [i for i in items if i["id"] != stock["use_catalog"]]
        else:
            merged = dict(stock)
            merged.update(_variant_visual(slot, merged))
            out.append(merged)
    for item in items:
        merged = dict(item)
        merged.update(_variant_visual(slot, merged))
        out.append(merged)
    if not out:
        out.append(
            {
                "id": "standard",
                "name": piece["label"],
                "mutates": "",
                "cost": "",
                "forbids": [],
                **_variant_visual(slot, {"id": "standard"}),
            }
        )
    return out


def build_kit(spec: dict | None = None, catalog: dict | None = None) -> dict:
    spec = spec or _load_json(BONES)
    catalog = catalog or _load_json(PARTS)
    heads = _heads(spec)
    tails = {b["name"]: _v(b.get("tail") or b.get("head") or (0, 0, 0)) for b in spec["bones"]}

    sockets = {}
    for cpa in (
        "C-Spine",
        "P-Barrel",
        "P-Grip",
        "P-Cell",
        "P-Mag",
        "P-Weave",
        "P-Rods",
        "P-Focus",
    ):
        sockets[cpa] = {
            "cpa": list(cpa_translation(spec, cpa)),
            "bone": list(intended_translation(spec, cpa)),
            "cpaBone": (spec.get("connect_points") or {}).get(cpa)
            or _CPA_BONE_FALLBACK.get(cpa),
            "intendedBone": _INTENDED_SOCKET_BONE.get(cpa),
        }

    pieces = []
    for piece in PIECES:
        slot = piece["slot"]
        parent = piece["cpa_parent"]
        bone = piece["bone"]
        head = list(heads.get(bone, (0.0, 0.0, 0.0)))
        tail = list(tails.get(bone, head))
        cpa_world = [0.0, 0.0, 0.0]
        if parent:
            cpa_world = sockets[parent]["cpa"]
        pieces.append(
            {
                "slot": slot,
                "label": piece["label"],
                "cpaChild": piece["cpa_child"],
                "cpaParent": parent,
                "bone": bone,
                "omod": piece["omod"],
                "inDefaultObts": piece["in_default_obts"],
                "optional": bool(piece.get("optional")),
                "shape": piece["shape"],
                "size": list(STUB_SIZE[slot]),
                "color": list(SLOT_COLOR[slot]),
                "boneHead": head,
                "boneTail": tail,
                "cpaWorld": cpa_world,
                "glb": _glb_for(slot),
                "nif": _nif_exists(slot),
                "variants": _catalog_variants(catalog, piece),
            }
        )

    rod_bones = [f"Conduit_Rod_{i:02d}" for i in range(1, 6)]
    return {
        "meta": {
            "title": "Conduit gunkit bench",
            "forward": spec.get("forward", "+Y"),
            "units": spec.get("units", "metres"),
            "rule": (catalog.get("meta") or {}).get("rule", ""),
            "heat": (catalog.get("meta") or {}).get("heat", ""),
            "bones": str(BONES.relative_to(ROOT)).replace("\\", "/"),
            "parts": str(PARTS.relative_to(ROOT)).replace("\\", "/"),
        },
        "sockets": sockets,
        "rodLayout": [list(heads[n]) for n in rod_bones if n in heads],
        "pieces": pieces,
        "payloads": [
            {"id": "bolt", "name": "Bolt / projectile"},
            {"id": "field", "name": "Field / area"},
            {"id": "creature", "name": "Creature / summon"},
            {"id": "liquid", "name": "Liquid / pool"},
            {"id": "storm", "name": "Storm"},
            {"id": "chaos", "name": "Chaos"},
        ],
        "presets": [
            {
                "id": "stock",
                "name": "Mk I stock (OBTS defaults)",
                "payload": "bolt",
                "materialMatch": True,
                "seated": {
                    "spine": "weave_bay",
                    "barrel": "standard",
                    "grip": "standard",
                    "mag": "standard",
                    "weave": "mk1_plate",
                    "cell": "none",
                    "rods": "none",
                    "focus": "none",
                },
            },
            {
                "id": "aether_gate",
                "name": "Aether + Gate Cap (throttled bore)",
                "payload": "bolt",
                "materialMatch": True,
                "seated": {
                    "spine": "weave_bay",
                    "barrel": "standard",
                    "grip": "standard",
                    "mag": "standard",
                    "weave": "mk1_plate",
                    "cell": "core_cell",
                    "rods": "aether",
                    "focus": "gate",
                },
            },
            {
                "id": "pulse_gate",
                "name": "Pulse + Gate (afterpulse timing breaks)",
                "payload": "field",
                "materialMatch": True,
                "seated": {
                    "spine": "weave_bay",
                    "barrel": "iris_ports",
                    "grip": "live_veins",
                    "mag": "standard",
                    "weave": "mk1_plate",
                    "cell": "core_cell",
                    "rods": "pulse",
                    "focus": "gate",
                },
            },
            {
                "id": "narrow_lance",
                "name": "Narrow Lance (small soft bolt)",
                "payload": "bolt",
                "materialMatch": True,
                "seated": {
                    "spine": "weave_bay",
                    "barrel": "narrow_lance",
                    "grip": "standard",
                    "mag": "standard",
                    "weave": "mk1_plate",
                    "cell": "core_cell",
                    "rods": "aether",
                    "focus": "check_valve",
                },
            },
            {
                "id": "illegal_liquid",
                "name": "Conduit rods + liquid (illegal)",
                "payload": "liquid",
                "materialMatch": True,
                "seated": {
                    "spine": "weave_bay",
                    "barrel": "deep_well",
                    "grip": "standard",
                    "mag": "standard",
                    "weave": "mk1_plate",
                    "cell": "core_cell",
                    "rods": "conduit",
                    "focus": "vent_flare",
                },
            },
            {
                "id": "hot_socket",
                "name": "Open Socket + Vent-Flare + Wide (hot mismatch)",
                "payload": "bolt",
                "materialMatch": False,
                "seated": {
                    "spine": "open_socket",
                    "barrel": "wide_chamber",
                    "grip": "tap_collar",
                    "mag": "standard",
                    "weave": "mk1_plate",
                    "cell": "bleed_cell",
                    "rods": "material",
                    "focus": "vent_flare",
                },
            },
            {
                "id": "mk2_aether",
                "name": "Mk II bay + Aether (dense stable)",
                "payload": "bolt",
                "materialMatch": True,
                "seated": {
                    "spine": "lattice_mk2",
                    "barrel": "standard",
                    "grip": "dampers",
                    "mag": "standard",
                    "weave": "mk1_plate",
                    "cell": "deep_cell",
                    "rods": "aether",
                    "focus": "baffle",
                },
            },
            {
                "id": "illegal_keel_pulse",
                "name": "Rigid Keel + Pulse (illegal)",
                "payload": "storm",
                "materialMatch": True,
                "seated": {
                    "spine": "rigid_keel",
                    "barrel": "iris_ports",
                    "grip": "standard",
                    "mag": "standard",
                    "weave": "mk1_plate",
                    "cell": "core_cell",
                    "rods": "pulse",
                    "focus": "null",
                },
            },
        ],
    }


def _variants_by_id(kit: dict, slot: str) -> dict[str, dict]:
    piece = next(p for p in kit["pieces"] if p["slot"] == slot)
    return {v["id"]: v for v in piece["variants"]}


def evaluate(
    kit: dict,
    seated: dict[str, str],
    *,
    payload: str = "bolt",
    material_match: bool = True,
) -> dict:
    """Score a seated combo. Illegal = a forbid fired. Heat is mag-shot ticks."""
    parts: dict[str, dict] = {}
    for slot, vid in seated.items():
        if not vid or vid == "none":
            continue
        found = _variants_by_id(kit, slot).get(vid)
        if found:
            parts[slot] = found

    illegal: list[str] = []
    notes: list[str] = []
    heat = 1.0
    projectile_size = 1.0
    projectile_damage = 1.0
    projectile_health = 1.0
    projectile_pierce = 1.0
    projectile_range = 1.0

    seated_ids = {p["id"] for p in parts.values()}
    payload_ids = {p["id"] for p in kit["payloads"]}
    for p in parts.values():
        for forbid in p.get("forbids") or []:
            if forbid in payload_ids:
                if forbid == payload:
                    illegal.append(f"{p['name']} cannot fire {payload} weaves")
            elif forbid in seated_ids:
                other = next(x["name"] for x in parts.values() if x["id"] == forbid)
                illegal.append(f"{p['name']} forbids {other}")
        if p.get("projectile_size") is not None:
            projectile_size *= float(p["projectile_size"])
        if p.get("projectile_damage") is not None:
            projectile_damage *= float(p["projectile_damage"])
        if p.get("projectile_health") is not None:
            projectile_health *= float(p["projectile_health"])
        if p.get("projectile_pierce") is not None:
            projectile_pierce *= float(p["projectile_pierce"])
        if p.get("projectile_range") is not None:
            projectile_range *= float(p["projectile_range"])

    rods = parts.get("rods")
    barrel = parts.get("barrel")
    focus = parts.get("focus")
    spine = parts.get("spine")
    grip = parts.get("grip")
    cell = parts.get("cell")
    mag = parts.get("mag")
    weave = parts.get("weave")

    if rods and rods["id"] == "pulse":
        heat += 1.0
        notes.append("Pulse: mechanical afterpulse — second heat tick (not a second spell)")
    if rods and rods["id"] == "conduit":
        notes.append(
            f"Conduit Rods: pierce ×{projectile_pierce:.2f}, range ×{projectile_range:.2f} (added to grid weave)"
        )
    if rods and rods["id"] == "harvest":
        notes.append("Harvest: cell siphon on hit; sear if crumb returns to an empty cell")
    if rods and rods["id"] == "braid":
        heat += 0.5 if material_match else 1.0
        notes.append("Braid: dual mag-feed channels — mismatch heat unless mag covers both")
    if rods and rods["id"] == "silence":
        notes.append("Silence: quiet turbine; Pulse afterpulse feeds poorly")
    if barrel and barrel["id"] == "iris_ports":
        heat += 1.0
        notes.append("Iris Ports: extra byproduct heat dump per shot")
    if barrel and barrel["id"] == "wide_chamber":
        heat += 1.0
        notes.append(
            f"Wide Chamber: size ×{projectile_size:.2f}, "
            f"health ×{projectile_health:.2f}; longer charge, +heat"
        )
    if barrel and barrel["id"] == "hex_prism":
        heat += 0.5
        notes.append(
            f"Hex Prism: shell facets — health ×{projectile_health:.2f}; heat for full shell "
            "(no extra projectiles)"
        )
    if barrel and barrel["id"] == "narrow_lance":
        notes.append(
            f"Narrow Lance: size ×{projectile_size:.2f}, "
            f"damage ×{projectile_damage:.2f}"
        )
    if barrel and barrel["id"] == "deep_well":
        heat += 0.5
        notes.append("Deep Well: pre-charge buffer; early-fire lockup; holding cooks heat")
    if barrel and barrel["id"] == "echo_helix":
        heat += 1.0
        notes.append("Echo Helix: delayed second heat tick (no second weave); bore lock if early re-fire")
    if barrel and barrel["id"] == "ferro_rail":
        notes.append(
            f"Ferro Rail: pierce ×{projectile_pierce:.2f}, health ×{projectile_health:.2f}"
        )
    if barrel and barrel["id"] == "venturi_throat":
        notes.append(
            f"Venturi Throat: range ×{projectile_range:.2f}, health ×{projectile_health:.2f}"
        )
    if focus and focus["id"] == "gate":
        notes.append("Gate Cap: bore open window throttled; slower RPM feel")
        if rods and rods["id"] == "pulse":
            notes.append("Gate+Pulse: afterpulse timing breaks")
        if grip and grip["id"] == "index_latch":
            notes.append("Gate+Index Latch: stacked hold — molasses cadence")
    if focus and focus["id"] == "mirror":
        if barrel and barrel["id"] == "iris_ports":
            heat += 1.0
            notes.append("Mirror+Iris: recycle + open ports = +heat")
        else:
            notes.append("Mirror Cap: byproduct recycle; lockup chance")
    if focus and focus["id"] == "null":
        notes.append("Null Cap: damps gun muzzle tell (not the weave)")
        if spine and spine["id"] == "hush_rail":
            notes.append("Null+Hush Rail: very quiet; heat still lingers")
    if focus and focus["id"] == "check_valve":
        notes.append("Check-Valve Cap: blocks reverse byproduct")
        if barrel and barrel["id"] == "iris_ports":
            heat += 0.5
            notes.append("Check-Valve+Iris: dump lags — +heat")
    if focus and focus["id"] == "vent_flare":
        heat += 1.0
        notes.append("Vent-Flare Cap: louder forward dump; +heat; brighter tell")
    if focus and focus["id"] == "heat_cap":
        notes.append("Heat-Sink Cap: muzzle heat into wrap (sear while hot)")
        if spine and spine["id"] == "heat_channel":
            notes.append("Heat-Sink+Heat-Channel: fighting over heat path")
    if focus and focus["id"] == "baffle":
        notes.append("Baffle Cap: muffled byproduct path; slight charge delay")
    if spine and spine["id"] == "open_socket":
        heat *= 1.5
        notes.append("Open Socket: heat multiplier on every mag shot")
    if spine and spine["id"] == "lattice_mk2":
        heat += 1.0
        notes.append("Mk II Lattice Bay: heavier spin-up, +heat per mag shot")
    if spine and spine["id"] == "lattice_mk3":
        heat += 1.25
        notes.append("Mk III Lattice Bay: denser bay heat tax")
    if spine and spine["id"] == "lattice_mk4":
        heat += 1.5
        notes.append("Mk IV Lattice Bay: long spin-up, +heat")
    if spine and spine["id"] == "lattice_mk5":
        heat += 1.75
        notes.append("Mk V Lattice Bay: maximum bay heat tax")
    if spine and spine["id"] == "heat_channel":
        notes.append("Heat-Channel Spine: routes byproduct into the cell bay")
        if cell and cell["id"] == "bleed_cell":
            notes.append("Heat-Channel + Bleed Cell: sear while held")
    if spine and spine["id"] == "rigid_keel":
        notes.append("Rigid Keel: locks rod spin — fewer jams")
    if spine and spine["id"] == "twin_bay":
        heat += 1.0
        notes.append("Twin Bay: dual compile path; +heat, heavier spin-up")
    if spine and spine["id"] == "hush_rail":
        heat += 0.5
        notes.append("Hush Rail: muffles vent tell; heat lingers (+heat)")
        if barrel and barrel["id"] == "iris_ports":
            notes.append("Hush Rail + Iris Ports: loud dump fights the hush")
    if rods and rods["id"] == "material" and not material_match:
        heat += 1.0
        notes.append("Material rods + off-material mag: mismatch heat tax")
    if mag and mag["id"] == "wild_deck":
        heat += 1.0
        notes.append("Wild Deck: mismatch heat every shot")
    if mag and mag["id"] == "dense_stack":
        heat += 0.5
        notes.append("Dense Stack: +heat if you dump the whole cassette")
    if mag and mag["id"] == "purge_clip":
        notes.append("Purge Clip: vents heat on reload; smaller effective mag")
    if mag and mag["id"] == "school_match" and not material_match:
        heat += 1.0
        notes.append("School-Match + off-school: hard starve / mismatch tax")
    if weave and weave["id"] == "filter_plate":
        notes.append("Filter Plate: strips mismatch heat; magnitude tax")
    if weave and weave["id"] == "echo_plate":
        heat += 1.0
        notes.append("Echo Plate: cached re-fire; +heat")
    if weave and weave["id"] == "lattice_shunt":
        if spine and spine["id"] == "open_socket":
            notes.append("Lattice Shunt + Open Socket: spare nodes feed the collar")
        else:
            notes.append("Lattice Shunt: idle without Open Socket")
    if weave and weave.get("corruption"):
        heat += float(weave.get("heat_add") or 0.0)
        inst = float(weave.get("instability_add") or 0.0)
        notes.append(
            f"Corruption [{weave['corruption']}]: whole-spell warp; "
            f"instability +{inst:.0%}; heat +{float(weave.get('heat_add') or 0):.2f}"
        )
        if weave.get("tier") == "mk2":
            notes.append("Mk II corrupted plate: denser warp — needs lattice depth")
    if cell and cell["id"] == "bleed_cell" and grip and grip["id"] == "live_veins":
        notes.append("Bleed Cell + Live Veins: sear while held")
    if cell and cell["id"] == "shunt_cell":
        heat += 1.0
        notes.append("Shunt Cell: excess dumps as wrap heat")
    if cell and cell["id"] == "crystal_stack":
        notes.append("Crystal Stack: second charge still bills heat; long spin-up")
    if cell and cell["id"] == "dry_cell":
        notes.append("Dry Cell: empty means click — no caster tap")
    if "cell" not in parts:
        if grip and grip["id"] == "tap_collar":
            notes.append("Empty cell: Tap Collar stamina/essence spike")
        elif grip and grip["id"] != "dry_cell":
            notes.append("Empty cell: grip taps the caster harder")
    if grip and grip["id"] == "dampers":
        notes.append("Dampers: lower RPM, cannot overcharge from the caster")
    if grip and grip["id"] == "needle_plate":
        notes.append("Needle Plate: user drain every shot")
    if grip and grip["id"] == "brace_ring":
        notes.append("Brace Ring: fewer lockups; slower aim settle")
    if grip and grip["id"] == "insulator":
        notes.append("Insulator: blocks sear path; slower Aether draw")
    if grip and grip["id"] == "index_latch":
        notes.append("Index Latch: hold-to-release; Pulse timing breaks")

    costs = [p.get("cost") or "" for p in parts.values() if p.get("cost")]
    ships = not illegal and bool(costs)
    return {
        "ok": not illegal,
        "ships": ships,
        "illegal": illegal,
        "notes": notes,
        "heat": round(heat, 2),
        "projectile_size": round(projectile_size, 3),
        "projectile_damage": round(projectile_damage, 3),
        "projectile_health": round(projectile_health, 3),
        "projectile_pierce": round(projectile_pierce, 3),
        "projectile_range": round(projectile_range, 3),
        "payload": payload,
        "seated": {s: p["name"] for s, p in parts.items()},
    }


def default_seated(kit: dict) -> dict[str, str]:
    out = {}
    for p in kit["pieces"]:
        out[p["slot"]] = p["variants"][0]["id"]
    return out


def write_html(kit: dict, dest: Path = HTML) -> Path:
    if not dest.is_file():
        raise FileNotFoundError(f"viewer missing: {dest}")
    text = dest.read_text(encoding="utf-8")
    open_tag = '<script type="application/json" id="kit-data">'
    start = text.find(open_tag)
    if start < 0:
        raise RuntimeError(f"kit-data island missing in {dest}")
    end = text.find("</script>", start)
    if end < 0:
        raise RuntimeError(f"kit-data island unclosed in {dest}")
    blob = json.dumps(kit, indent=2, ensure_ascii=False)
    dest.write_text(
        text[:start] + open_tag + "\n" + blob + "\n" + text[end:],
        encoding="utf-8",
    )
    return dest


def cmd_build(open_browser: bool) -> int:
    kit = build_kit()
    path = write_html(kit)
    print(f"wrote {path}")
    print(f"  pieces {len(kit['pieces'])}  presets {len(kit['presets'])}")
    stacked = [
        name
        for name, sock in kit["sockets"].items()
        if name.startswith("P-")
        and sock["cpa"] == kit["sockets"].get("P-Barrel", {}).get("cpa")
        and name != "P-Barrel"
    ]
    if stacked:
        print(
            "  CPA warning: "
            + ", ".join(stacked)
            + " share P-Barrel's authored translation (toggle Bone seats in the viewer)"
        )
    if open_browser:
        webbrowser.open(path.as_uri())
    return 0


def cmd_dump() -> int:
    json.dump(build_kit(), sys.stdout, indent=2)
    sys.stdout.write("\n")
    return 0


def cmd_combo(args: argparse.Namespace) -> int:
    kit = build_kit()
    seated = default_seated(kit)
    for slot in (
        "spine",
        "barrel",
        "grip",
        "mag",
        "weave",
        "cell",
        "rods",
        "focus",
    ):
        val = getattr(args, slot, None)
        if val:
            seated[slot] = val
    verdict = evaluate(
        kit,
        seated,
        payload=args.payload,
        material_match=not args.mismatch,
    )
    print(json.dumps(verdict, indent=2))
    return 0 if verdict["ok"] else 2


def cmd_serve(port: int) -> int:
    kit = build_kit()
    write_html(kit)
    # Serve Starfield root so kit GLB paths (SFMAG/dist/jobs/...) resolve.
    class _Handler(SimpleHTTPRequestHandler):
        def __init__(self, *a, **k):
            super().__init__(*a, directory=str(ROOT), **k)

        def log_message(self, fmt: str, *args) -> None:
            sys.stderr.write("%s\n" % (fmt % args))

    httpd = ThreadingHTTPServer(("127.0.0.1", port), _Handler)
    url = f"http://127.0.0.1:{port}/ArcaneConduit/tools/{HTML.name}"
    mesh_n = sum(1 for p in kit["pieces"] if p.get("glb"))
    proxy_n = sum(1 for p in kit["pieces"] if not p.get("glb"))
    print(f"gunkit bench {url}")
    print(f"  GLB pieces: {mesh_n}  proxy-only: {proxy_n}")
    print("  CLI: dump | combo --rods pulse --barrel narrow_lance | serve")
    webbrowser.open(url)
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\nstopped")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--no-open", action="store_true", help="do not open a browser")
    sub = ap.add_subparsers(dest="command")
    sub.add_parser("build", help="refresh HTML (default)")
    sub.add_parser("dump", help="print kit JSON")
    p_combo = sub.add_parser("combo", help="score a seated combo")
    for slot in (
        "spine",
        "barrel",
        "grip",
        "mag",
        "weave",
        "cell",
        "rods",
        "focus",
    ):
        p_combo.add_argument(f"--{slot}", default=None)
    p_combo.add_argument("--payload", default="bolt")
    p_combo.add_argument("--mismatch", action="store_true", help="off-material mag")
    p_serve = sub.add_parser("serve", help="HTTP server + open")
    p_serve.add_argument("--port", type=int, default=8765)
    args = ap.parse_args()
    cmd = args.command or "build"
    if cmd == "build":
        return cmd_build(open_browser=not getattr(args, "no_open", False))
    if cmd == "dump":
        return cmd_dump()
    if cmd == "combo":
        return cmd_combo(args)
    if cmd == "serve":
        return cmd_serve(args.port)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
