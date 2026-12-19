r"""Per-spell bolt looks and flight for the Conduit's round (plain spells).

A plain spell rides the trigger pull's own round (LiveProjectile::CarryOnBolt).
Every spell is meant to look and fly differently, so this writes one row per
spell into SFSE/Plugins/ArcaneConduit_BoltLooks.ini (staged under Build; install
with tools/install_build.py):

    <Arc_Spell EditorID>=<mesh>|speed|scale|range|homing|pierce|bounce|wobble

mesh   model path under Meshes\ for the round (empty: keep the record's own)
speed  multiplier on the round's speed
scale  multiplier on the round's size
range  multiplier on the round's reach
homing turn rate toward a target (0 = flies straight)
pierce 1 = passes through the first body
bounce 1 = ricochets off walls
wobble 0..1 sideways weave (the plugin turns it into a sine on the heading)

The look comes from the spell's own asset first (proj_<stem>.nif, then its id
or name), then a hand-picked match for the core spells that have no asset of
their own, then its material. The flight comes from the spell's own numbers:
archetype sets the motion, life the reach, area and magnitude the size, and
its behaviours add pierce / bounce / homing. Nothing here is per school.

    python ArcaneConduit/tools/bolt_looks.py            # write the staged ini
    python ArcaneConduit/tools/bolt_looks.py --report   # also list spells without their own mesh
"""
from __future__ import annotations

import argparse
import json
import re
import sys
import zlib
from pathlib import Path

ROOT = next(p for p in Path(__file__).resolve().parents if (p / "sfpaths.py").is_file())
sys.path.insert(0, str(ROOT))
import sfpaths  # noqa: E402

CATALOG = ROOT / "ArcaneConduit" / "spells" / "catalog.json"
ARCHIVE = sfpaths.DATA / "ArcaneConduit - Main.ba2"
SPELLS_INI = sfpaths.DATA / "SFSE" / "Plugins" / "ArcaneConduit.ini"
OUT = sfpaths.STAGE_SFSE_PLUGINS / "ArcaneConduit_BoltLooks.ini"
MESH_DIR = "ArcaneConduit\\"

# Core spells with no asset of their own: the closest existing bolt mesh, by
# what the spell is (its description), never by school.
HAND = {
    "emberlance": "ember", "cinderburst": "fusion", "pyre brand": "flamelance",
    "heliospike": "lumenspike", "rimeshard": "rime", "glacial snare": "cryotooth",
    "rimeburst": "shardball", "hardlock": "mirrorshard", "absolute zero": "singularity",
    "arcbolt": "arc", "ion squall": "ion_lance", "stormfork": "voltspike",
    "linearc": "conductorstream", "singularity": "singularity", "foldwell": "grav",
    "tremorshear": "shear", "lockframe": "cograil", "lashwire": "hook",
    "manacle": "hostofchains", "kinetic dump": "mass", "stutterstep": "temporal_echo",
    "needleswarm": "starnail", "impact ram": "ferro", "photonic edge": "photon",
    "flashblind": "chromatic", "tracerflare": "neutrino", "whiteout": "phase_mist",
    "rotbrand": "rot", "unmake": "void", "miasma": "spore", "deathknell": "abyss",
    "darkwell": "entropy_crystal", "siphonlash": "siphon", "vortex": "exotic_capsule",
    "shearwind": "shear", "nullmass": "mass", "masshold": "grav",
    "lattice bolt": "synth", "zero-point surge": "essence", "decoherence pulse": "psi",
}

# Material read when the spell has neither its own asset nor a hand match.
MATERIAL = {
    "ember": "ember", "plasma": "arc", "gel": "vital", "iron": "ferro", "alloy": "cograil",
    "slime": "rot", "mist": "phase_mist", "prismatic_solvent": "chromatic", "tar": "abyss",
    "slush": "rime", "water": "living_bolt", "sludge": "siphon",
}

# Motion per archetype: speed, homing, wobble, pierce.
MOTION = {
    "contact": (1.35, 0.00, 0.00, 0), "arc": (1.80, 0.55, 0.15, 0), "em": (2.10, 0.20, 0.00, 0),
    "dazzle": (2.30, 0.00, 0.05, 0), "decay": (0.70, 0.15, 0.25, 0), "slow": (0.55, 0.00, 0.10, 0),
    "phase": (1.10, 0.00, 0.35, 1), "float": (0.45, 0.35, 0.45, 0), "fortify": (1.00, 0.00, 0.00, 0),
    "boost": (1.60, 0.00, 0.00, 0), "mend": (0.80, 0.60, 0.20, 0), "wielder": (1.00, 0.00, 0.00, 0),
    "rad": (0.90, 0.00, 0.30, 0),
}


def archive_meshes() -> set[str]:
    data = ARCHIVE.read_bytes()
    return {m.group(1).decode("latin1").lower()
            for m in re.finditer(rb"meshes/arcaneconduit/proj_([\w]+)\.nif", data, re.I)}


def spell_editor_ids(*, by_id=False) -> dict[str, str]:
    """Display name -> Arc_Spell EditorID, from the compiled [Spells] block."""
    out: dict[str, str] = {}
    inside = False
    for raw in SPELLS_INI.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.strip()
        if line.startswith("["):
            inside = line == "[Spells]"
            continue
        if inside and line and line[0] not in ";#" and "=" in line:
            name, rest = line.split("=", 1)
            edid = rest.split("|", 1)[0].strip()
            if edid:
                out[edid if by_id else name.strip().lower()] = edid
    return out


def norm(s: str) -> str:
    return re.sub(r"[^a-z0-9]+", "_", s.lower()).strip("_")


def pick_mesh(spell: dict, meshes: set[str]) -> tuple[str, str]:
    """(mesh key, where it came from)."""
    for key in (spell.get("stem"), spell.get("id"), spell.get("name")):
        if key and norm(key) in meshes:
            return norm(key), "own"
    hand = HAND.get(spell["name"].lower())
    if hand and hand in meshes:
        return hand, "hand"
    mat = MATERIAL.get(spell.get("material") or "")
    if mat and mat in meshes:
        return mat, "material"
    return "", "none"


def flight(spell: dict) -> tuple[float, float, float, float, int, int, float]:
    speed, homing, wobble, pierce = MOTION.get(spell["archetype"], (1.0, 0.0, 0.0, 0))
    beh = set(spell.get("behaviors") or [])
    if beh & {"pierce", "piercing"}:
        pierce = 1
    bounce = 1 if "bounce" in beh else 0
    if "seeking" in beh or "homing" in beh:
        homing = max(homing, 0.6)
    mag = float(spell.get("magnitude") or 0)
    area = float(spell.get("area") or 0)
    life = float(spell.get("life") or 3.5)
    scale = 0.75 + min(1.0, mag / 60.0) * 0.5 + min(1.0, area / 600.0) * 0.6
    reach = max(0.4, min(2.5, life / 3.5))
    # A small per-spell signature so two spells of one archetype never fly alike.
    h = zlib.crc32(spell["id"].encode()) / 0xFFFFFFFF
    speed *= 0.9 + 0.2 * h
    wobble = min(1.0, wobble + 0.1 * ((h * 7) % 1.0))
    return speed, scale, reach, homing, pierce, bounce, wobble


# The complete rune archive has single-piece models. Route the six staged
# spells to their named, multipart models when the matching sidecar exists.
STAGED = {
    "NeutrinoBurst": "neutrino", "Tracerflare": "neutrino",
    "ExoticCapsule": "exotic_capsule", "Vortex": "exotic_capsule",
    "TemporalEcho": "temporal_echo", "Stutterstep": "temporal_echo",
}
# The two later summons use the same VFX donors as their authored hazard rows.
VISUAL_DONORS = {"ElinSummonGraniteGolem": "ElinSummonStoneWarrior",
                  "ElinSummonLightningChargedDragonfly": "ElinSummonStormWisp"}


D2_ROUTES = json.loads((ROOT / "ArcaneConduit/assets/ArendethD2Native/routes.json").read_bytes())

def staged_model(spell_id: str, fallback: str) -> str:
    if spell_id in D2_ROUTES:
        stem = "d2_fx_" + D2_ROUTES[spell_id]
        model = MESH_DIR + "ArendethD2\\" + stem + ".nif"
    elif spell_id in STAGED:
        stem = "proj_" + STAGED[spell_id]
        model = MESH_DIR + stem + ".nif"
    else:
        return fallback
    sidecar = sfpaths.DATA / "SFSE/Plugins/MadScience/Segments" / (stem + ".flp.json")
    nif = sfpaths.DATA / "Meshes" / model
    if not nif.is_file() or not sidecar.is_file():
        return fallback
    nodes = [row.get("node", "") for row in json.loads(sidecar.read_text(encoding="utf-8-sig"))["segments"]]
    blob = nif.read_bytes()
    if len(set(nodes)) < 2 or not all(n and n != "*" and n.encode() in blob for n in nodes):
        return fallback
    return model


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--report", action="store_true", help="list spells without a mesh of their own")
    ap.add_argument("--visuals", type=Path, help="SpellVisuals jobs.json for a complete custom set")
    ap.add_argument("--output", type=Path, default=OUT)
    args = ap.parse_args()

    raw = json.loads(CATALOG.read_text(encoding="utf-8"))
    spells = raw["spells"] if isinstance(raw, dict) and "spells" in raw else (list(raw.values()) if isinstance(raw, dict) else raw)
    spells = list(spells.values()) if isinstance(spells, dict) else spells
    meshes = set() if args.visuals else archive_meshes()
    edids = spell_editor_ids(by_id=True)
    visuals, installed = {}, {}
    if args.visuals:
        visuals = {j["id"]: j["tag"] for j in json.loads(args.visuals.read_text()) if not j.get("hazard")}
        for spell in spells:
            key = spell["id"]
            if key not in visuals and key in VISUAL_DONORS:
                visuals[key] = visuals[VISUAL_DONORS[key]]
        current = SPELLS_INI.with_name(OUT.name)
        if current.exists():
            for line in current.read_text(encoding="utf-8-sig").splitlines():
                key, _, value = line.partition("=")
                if key.startswith("Arc_Spell_") and value.count("|") == 7:
                    installed.setdefault(key, value.split("|", 1)[1])

    rows, origin, missing_edid = [], {"own": 0, "hand": 0, "material": 0, "none": 0}, 0
    borrowed = []
    for sp in spells:
        edid = edids.get("Arc_Spell_" + sp["id"])
        if not edid:
            missing_edid += 1
            continue
        mesh, src = (visuals[sp["id"]], "own") if args.visuals else pick_mesh(sp, meshes)
        origin[src] += 1
        if src != "own":
            borrowed.append((sp["name"], src, mesh))
        speed, scale, reach, homing, pierce, bounce, wobble = flight(sp)
        path = f"{MESH_DIR}proj_{mesh}.nif" if mesh else ""
        if args.visuals:
            path = fr"ArcaneConduit\Runes\{mesh}.nif"
        path = staged_model(sp["id"], path)
        values = installed.get(edid, f"{speed:.2f}|{scale:.2f}|{reach:.2f}|{homing:.2f}|{pierce}|{bounce}|{wobble:.2f}")
        rows.append(f"{edid}={path}|{values}")

    if args.visuals and (missing_edid or len(rows) != len(visuals)):
        raise ValueError("Spell catalog and visual manifest disagree")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(
        "; Generated by ArcaneConduit/tools/bolt_looks.py from spells/catalog.json. Do not hand-edit.\n"
        "; <Arc_Spell EditorID>=<mesh>|speed|scale|range|homing|pierce|bounce|wobble\n"
        "[Bolts]\n" + "\n".join(sorted(rows)) + "\n",
        encoding="utf-8", newline="\n")
    print(f"[bolt_looks] {args.output}: {len(rows)} spells; mesh from own asset {origin['own']}, "
          f"hand match {origin['hand']}, material {origin['material']}, none {origin['none']}; "
          f"{missing_edid} catalog spells not in [Spells]")
    if args.report:
        for name, src, mesh in sorted(borrowed):
            print(f"  {name}: {src} -> {mesh or '(record default)'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
