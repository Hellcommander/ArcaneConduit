"""Author the Magi-Tech Shifter Frame small master (form-shifting mech kit).

Writes the staged copy only: sfpaths.STAGE / MadScience_MagitechShifter.esm
plus its runtime overlay and seat sidecars under the staged SFSE/Plugins.
tools/install_build.py copies staged files into Data and lists the plugin;
this builder never touches Data or Plugins.txt.

TES4 Small+Master. Masters: Starfield.esm only — ArcaneConduit.esm is itself a small master and may not
appear in MAST. Every link to the Magi-Tech mod is indirect, by EditorID,
resolved at runtime by MadScience.dll (ARC::MagiTechMech):

    MagiTechMechs_Shifter.json  "requires": this plugin   (skip set if absent)
      sets[].keyword            KW_MagitechShifterMech     (defined here)
      forms[].npc / core        Arc_NPC_Shifter* / Arc_Misc_ShifterCore*  (here)
      abilities[].spell         Arc_Spell_*                (ArcaneConduit.esm)

Per-form profile read by the DLL: armorMult (hull damage scale),
essenceShield / shieldCost (hull damage paid in Essence), instabilityOnShift /
instabilityPerSecond, and per-ability instability. The set's instabilityMax
arms the backlash. "overload" is a built-in module with no SPEL.

Hulls are vanilla creature donors (self-skinned, non-robot: CreatureMount
skips ActorTypeRobot) re-tuned per role, same placeholder approach as the
ArcaneConduit Iron-Shell mechs until unique meshes exist.

    python ArcaneConduit/tools/build_shifter_plugin.py
    python ArcaneConduit/tools/build_shifter_plugin.py --dry-run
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
import struct
import sys

ROOT = sfpaths.GAME_ROOT
TOOLS = ROOT / "ArcaneConduit" / "tools"
sys.path.insert(0, str(TOOLS))

from index import load_index, read_record  # noqa: E402
from sfform import (  # noqa: E402
    ACBS,
    NPC_RESPAWN,
    NPC_UNIQUE,
    cobj,
    kywd,
    misc,
    npc_from_record,
)
from sfplugin import local_form_id, validate_plugin, write_flat_plugin  # noqa: E402

ESM_NAME = "MadScience_MagitechShifter.esm"
OUT = sfpaths.STAGE / ESM_NAME
MASTER = sfpaths.DATA / "Starfield.esm"
MASTERS = ["Starfield.esm"]
PLUGINS_DIR = sfpaths.STAGE_SFSE_PLUGINS
JSON_OUT = PLUGINS_DIR / "MadScience" / "MagiTechMechs_Shifter.json"
# Staged copy plus the CreatureMount source folder the MadScience build stages from.
FLP_DIRS = [
    PLUGINS_DIR / "MadScience" / "Segments",
    ROOT / "SFCoreFixes" / "plugins" / "CreatureMount" / "Segments",
]

KEYWORD = "KW_MagitechShifterMech"

# Vanilla (Starfield.esm) refs only.
WORKBENCH = 0x002CE1C0  # same bench as ArcaneConduit mech cores
RECIPE = [(0x0024576E, 3), (0x0024578A, 2), (0x00252074, 1), (0x00005DF5, 1)]
DROP_SUBS = {b"SNAM", b"CNTO", b"COCT", b"PRKZ", b"PRKR", b"INAM", b"CS3H", b"CS3S", b"CS3F", b"CS3E"}

# Object IDs: 0x800 keyword, then 0x810 + 3*slot -> NPC, core, recipe.
ID_KEYWORD = 0x800
ID_FORMS = 0x810

# role / donor EditorID in Starfield.esm / tuning / abilities (module, Arc_Spell EDID)
FORMS = [
    {
        "id": "bastion",
        "role": "combat",
        "name": "Shifter Bastion",
        "desc": "Siege form. Heavy plating, slow stride, flame and blade arrays.",
        "donor": "EncOctopedeA_Exocrawler_Large01Template",
        "hp": 1800,
        "level": 40,
        "speed": 160.0,
        "armorMult": 1.6,
        "passiveDrain": 0.0,
        "instabilityOnShift": 10.0,
        "abilities": [
            ("dragonBreath", "flameSpray", "Arc_Spell_DragonBreath", 12.0, 1.0, True),
            ("vortex", "gravWell", "Arc_Spell_Vortex", 18.0, 6.0, False),
            ("device", "droneLauncher", "Arc_Spell_Loiterbit", 20.0, 8.0, False),
        ],
    },
    {
        "id": "strider",
        "role": "traversal",
        "name": "Shifter Strider",
        "desc": "Pursuit form. Light frame, jet bursts and blink hops.",
        "donor": "EncAceles01Template",
        "hp": 900,
        "level": 36,
        "speed": 380.0,
        "armorMult": 0.7,
        "passiveDrain": 0.0,
        "instabilityOnShift": 10.0,
        "abilities": [
            ("boost", "jetBoost", "Arc_Spell_Packdash", 8.0, 1.5, False),
            ("shrinkwarp", "blinkHop", "Arc_Spell_Shrinkwarp", 12.0, 3.0, False),
            ("device", "payloadMine", "Arc_Spell_Tripcharge", 10.0, 4.0, False),
        ],
    },
    {
        "id": "arcanist",
        "role": "arcane",
        "name": "Shifter Arcanist",
        "desc": "Conduit form. Thin hull, void phasing and binding chains. Unstable: drains Essence while held.",
        "donor": "EncHopper01Template",
        "hp": 1100,
        "level": 38,
        "speed": 240.0,
        "armorMult": 0.85,
        "passiveDrain": 1.5,
        "instabilityOnShift": 25.0,
        "instabilityPerSecond": 2.0,
        "essenceShield": 0.5,
        "shieldCost": 0.25,
        "abilities": [
            ("shrinkwarp", "voidPhase", "Arc_Spell_Shrinkwarp", 10.0, 2.0, False, {"instability": 4.0}),
            ("hostOfChains", "bindingChains", "Arc_Spell_HostOfChains", 16.0, 3.0, False, {"instability": 4.0}),
            ("overload", "arcaneOverload", "", 20.0, 20.0, False, {"instability": 30.0, "duration": 8.0}),
        ],
    },
    {
        "id": "wright",
        "role": "utility",
        "name": "Shifter Wright",
        "desc": "Field-work form. Repair aura, tractor chains, drone assembly.",
        "donor": "EncOctopedeA_Exocrawler_Medium01Template",
        "hp": 1300,
        "level": 36,
        "speed": 200.0,
        "armorMult": 1.1,
        "passiveDrain": 0.0,
        "instabilityOnShift": 10.0,
        "abilities": [
            ("repair", "repairAura", "Arc_Spell_RepairSphere", 12.0, 2.0, False),
            ("hostOfChains", "tractorChains", "Arc_Spell_HostOfChains", 10.0, 2.0, False),
            ("device", "droneAssembly", "Arc_Spell_Loiterbit", 18.0, 8.0, False),
        ],
    },
]

SET = {
    "id": "shifter",
    "displayName": "Magi-Tech Shifter Frame",
    "manaCost": 18.0,
    "cooldown": 2.5,
    "instabilityMax": 100.0,
    "instabilityDecay": 5.0,
    "backlashHull": 0.15,
    "backlashLock": 4.0,
    "startingForms": ["bastion"],
}

PROFILE_KEYS = ("instabilityOnShift", "instabilityPerSecond", "essenceShield", "shieldCost")


def _fid(object_id: int) -> int:
    return local_form_id(len(MASTERS), object_id, small=True)


def _pascal(ident: str) -> str:
    return ident[:1].upper() + ident[1:]


def _clean_donor(rec) -> int:
    """Strip hostile factions, loot, perks and combat-style art refs; return unique ACBS flags."""
    rec._subs = [s for s in rec.subs if s.tag not in DROP_SUBS]
    rec.sync()
    acbs = ACBS.unpack(rec.sub(b"ACBS") or b"\x00" * 16)
    return (int(acbs.get("flags") or 0) | NPC_UNIQUE) & ~NPC_RESPAWN


def _write_flp(npc_edid: str, form: dict) -> None:
    doc = {
        "comment": f"Shifter Frame {form['role']} hull ({form['donor']} donor). Seat on COM until a unique mesh adds Seg_00.",
        "mount": {"node": "COM", "offsetZ": 0.43, "speed": round(form["speed"] / 70, 2)},
    }
    text = json.dumps(doc, indent=2) + "\n"
    for folder in FLP_DIRS:
        folder.mkdir(parents=True, exist_ok=True)
        (folder / f"{npc_edid}.flp.json").write_text(text, encoding="utf-8")


def build(*, dry_run: bool = False) -> int:
    if not MASTER.is_file():
        print(f"missing {MASTER}")
        return 1
    idx = load_index(MASTER)
    by_edid = {e.edid: e for e in idx if e.sig == "NPC_"}

    records = []
    kw_fid = _fid(ID_KEYWORD)
    records.append(
        kywd(KEYWORD, kw_fid, color=(120, 80, 255, 0), notes="Magi-Tech Shifter Frame hull (MadScience_MagitechShifter.esm)", full="Magi-Tech Shifter Frame")
    )
    print(f"  KYWD  {kw_fid:08X}  {KEYWORD}")

    runtime_forms = []
    for slot, form in enumerate(FORMS):
        donor_entry = by_edid.get(form["donor"])
        if donor_entry is None:
            print(f"donor missing in Starfield.esm: {form['donor']}")
            return 1
        donor = read_record(MASTER, donor_entry)
        key = _pascal(form["id"])
        npc_edid = f"Arc_NPC_Shifter{key}"
        core_edid = f"Arc_Misc_ShifterCore{key}"
        base = ID_FORMS + slot * 3
        npc_fid, core_fid, cobj_fid = _fid(base), _fid(base + 1), _fid(base + 2)

        npc = npc_from_record(donor, edid=npc_edid, form_id=npc_fid, full=form["name"])
        flags = _clean_donor(npc)
        # Keep only size keywords from the donor; predator/herd tags go.
        old_kw = npc.sub(b"KWDA") or b""
        keep = [v for v in struct.unpack(f"<{len(old_kw)//4}I", old_kw) if v == 0x00138EDD]
        npc = npc_from_record(
            npc,
            edid=npc_edid,
            form_id=npc_fid,
            keywords=keep + [kw_fid],
            acbs={"flags": flags, "level": form["level"], "calc_min": form["level"] - 8, "calc_max": form["level"] + 12},
            aidt={"aggression": 0, "confidence": 4, "assistance": 0},
            dnam={"health": form["hp"]},
        )
        records.append(npc)

        core = misc(core_edid, core_fid, full=f"{form['name']} Core", value=4000 + form["hp"] * 4, weight=4.5, keywords=[kw_fid])
        core.set_sub(b"DESC", form["desc"].encode("utf-8") + b"\x00")
        records.append(core)
        records.append(
            cobj(f"co_{core_edid}", cobj_fid, workbench=WORKBENCH, created=core_fid, components=RECIPE, desc=form["name"])
        )
        print(f"  NPC_  {npc_fid:08X}  {npc_edid}  <- {form['donor']}  ({form['role']})")
        print(f"  MISC  {core_fid:08X}  {core_edid}")
        print(f"  COBJ  {cobj_fid:08X}  co_{core_edid}")

        runtime_forms.append(
            {
                "id": form["id"],
                "slot": slot,
                "role": form["role"],
                "npc": npc_edid,
                "core": core_edid,
                "displayName": form["name"],
                "segmented": False,
                "speed": form["speed"],
                "armorMult": form["armorMult"],
                "passiveDrain": form["passiveDrain"],
                **{k: form[k] for k in PROFILE_KEYS if k in form},
                "abilities": [
                    {
                        "id": row[1],
                        "module": row[0],
                        "spell": row[2],
                        "manaCost": row[3],
                        "cooldown": row[4],
                        "hold": row[5],
                        **(row[6] if len(row) > 6 else {}),
                    }
                    for row in form["abilities"]
                ],
            }
        )

    if dry_run:
        print(f"\n--dry-run: would write {len(records)} records to {OUT}")
        return 0

    next_id = ID_FORMS + len(FORMS) * 3
    OUT.parent.mkdir(parents=True, exist_ok=True)
    size = write_flat_plugin(
        OUT,
        masters=MASTERS,
        records=records,
        author="Arendeth",
        description="Magi-Tech Shifter Frame: form-shifting mech hulls for Arcane Conduit (links by EditorID).",
        next_object_id=_fid(next_id),
        is_esm=True,
        small=True,
        group_order=["KYWD", "NPC_", "MISC", "COBJ"],
    )
    print(f"wrote {OUT}  ({size:,} bytes)  Small+Master  MAST={MASTERS}")

    problems = validate_plugin(OUT)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"VALIDATION FAILED {summary}")
        for p in problems:
            print(f"  - {p}")
        return 1
    print(f"validation OK  {summary}")

    runtime = {
        "comment": (
            "Shifter Frame set from MadScience_MagitechShifter.esm. Loaded by MadScience.dll "
            "as an overlay of MagiTechMechs.json; skipped when 'requires' is not in the load order. "
            "Spells are ArcaneConduit.esm EditorIDs (indirect reference)."
        ),
        "requires": ESM_NAME,
        "sets": [{**SET, "keyword": KEYWORD, "forms": runtime_forms}],
    }
    JSON_OUT.parent.mkdir(parents=True, exist_ok=True)
    JSON_OUT.write_text(json.dumps(runtime, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {JSON_OUT}")

    for form in runtime_forms:
        _write_flp(form["npc"], next(f for f in FORMS if f["id"] == form["id"]))
    print(f"wrote {len(runtime_forms)} FLP sidecars")

    print("staged only. Install and enable with:")
    print("  python tools/install_build.py --apply --enable")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dry-run", action="store_true")
    return build(dry_run=ap.parse_args().dry_run)


if __name__ == "__main__":
    raise SystemExit(main())
