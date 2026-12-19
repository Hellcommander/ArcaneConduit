"""ArcaneConduit_Brewing.esm: blank brew slots for Arcane Brewing (small master).

See ArcaneConduit/docs/BREWING.md. The DLL (Brewing.cpp) rewrites a slot's
name and effects at runtime when the player brews, and re-applies the recipe
from the per-save sidecar on load. This plugin only provides:

    MGEF  Arc_MGEF_Brew_Null          hidden do-nothing effect for unused slots
    MGEF  Arc_MGEF_Brew_<Trait>       one per arcane trait in Brewing.json, a
                                      visible script-archetype effect so the item
                                      card reads right; the DLL applies the effect
    ALCH  Arc_Brew_Potion_00..NN      medicine-flagged blanks, 4 effects each
    ALCH  Arc_Brew_Poison_00..NN      poison-flagged blanks, 4 effects each

Starfield.esm is the only master. Engine effects from Lost Art of Alchemy
(poisons.esm) are bound at runtime by EditorID, never baked here.

    python build_brewing_plugin.py --plan
    python build_brewing_plugin.py --stage

Stages Build/Data/ArcaneConduit_Brewing.esm and
Build/Data/SFSE/Plugins/ArcaneConduit/Brewing.json. Nothing goes into Data/.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402
from sfform import (  # noqa: E402
    ALCH_ENIT,
    ALCH_MEDICINE,
    ALCH_POISON,
    ARCH_SCRIPT,
    CAST_FIRE_FORGET,
    DELIVER_SELF,
    MGEF_DETRIMENTAL,
    MGEF_HIDE_IN_UI,
    MGEF_HOSTILE,
    MGEF_NO_AREA,
    MGEF_NO_DURATION,
    MGEF_NO_MAGNITUDE,
    Form,
    _add_effect,
    from_record,
    mgef,
)
from index import load_index, read_record  # noqa: E402
from sfplugin import Sub, build_group, build_tes4, local_form_id, validate_plugin  # noqa: E402

DONOR = "Aid_Craft_SnakeOil"   # crafted aid item: bottle model, aid keywords, drink sounds

PLUGIN = "ArcaneConduit_Brewing.esm"
OUT = sfpaths.STAGE / PLUGIN
CATALOG = sfpaths.GAME_ROOT / "ArcaneConduit" / "assets" / "Brewing.json"
CATALOG_OUT = sfpaths.STAGE / "SFSE" / "Plugins" / "ArcaneConduit" / "Brewing.json"
MASTERS = ["Starfield.esm"]
POTION_SLOTS = 48
POISON_SLOTS = 16
EFFECTS_PER_SLOT = 4

# Object ID layout (small master, 0x800..0xFFF).
MGEF_BASE = 0x800        # 0x800 null, 0x801.. arcane traits (max 0x7F)
# Released object IDs, append only. Never sort the catalog to allocate them:
# adding a name between existing names would silently reassign saved forms.
ARCANE_TRAIT_IDS = {
    "BurnOxygen": 0x801,
    "FortifyEssence": 0x802,
    "HeatSurge": 0x803,
    "Overcast": 0x804,
    "QuickenEssence": 0x805,
    "RegenEssence": 0x806,
    "RestoreEssence": 0x807,
    "StallEssence": 0x808,
    "VentHeat": 0x809,
    "StabilizeCorruption": 0x80A,
}
POTION_BASE = 0x900      # 0x900..0x93F
POISON_BASE = 0x980      # 0x980..0x9BF
EXTRA_TES4 = ("ARCANE BREWING: runtime-rewritten brew slots. The DLL owns their names and effects.")


def _fid(obj: int) -> int:
    return local_form_id(len(MASTERS), obj, small=True)


def null_effects(null_fid: int) -> list:
    """EFFECTS_PER_SLOT (EFID, EFIT, EFIF, MUID) blocks of the null effect."""
    f = Form("ALCH", 0, edid="tmp")
    for i in range(EFFECTS_PER_SLOT):
        _add_effect(f, null_fid, magnitude=0.0, duration=0, index=i + 1)
    rec = f.build()
    return [Sub(s.tag, s.data) for s in rec.subs if s.tag in (b"EFID", b"EFIT", b"EFIF", b"MUID")]


def blank(donor, edid: str, form_id: int, *, full: str, flags: int, null_fid: int):
    """Clone of the donor aid item (model, keywords, sounds) with null effects.

    Everything up to the donor's first EFID is kept except the record-level
    DNAM (a localized string ID from Starfield.esm). ENIT keeps its Wwise
    consume-sound block; value/flags/addiction are overwritten.
    """
    rec = from_record(donor, edid=edid, form_id=form_id, full=full, desc="")
    head = []
    for s in rec.subs:
        if s.tag == b"EFID":
            break
        if s.tag == b"DNAM":
            continue
        if s.tag == b"ENIT":
            s = Sub(b"ENIT", ALCH_ENIT.overlay(s.data, value=1, flags=flags, addiction=0, addiction_chance=0.0))
        head.append(s)
    rec._subs = head + null_effects(null_fid)
    rec.sync() if hasattr(rec, "sync") else None
    return rec


def check_editor_ids(catalog: dict) -> list[str]:
    """Names the catalog expects in poisons.esm / ArcaneConduit.esm that are not there."""
    # XEditAssist has its own sfplugin.py (with the reader); load it by path so
    # it does not shadow this folder's writer.
    import importlib.util  # noqa: PLC0415
    spec = importlib.util.spec_from_file_location(
        "xedit_sfplugin", sfpaths.GAME_ROOT / "XEditAssist" / "tools" / "sfplugin.py")
    reader = importlib.util.module_from_spec(spec)
    sys.modules["xedit_sfplugin"] = reader  # dataclasses look the module up
    spec.loader.exec_module(reader)
    build_fid_index = reader.build_fid_index

    def edids(name: str) -> set[str] | None:
        p = sfpaths.DATA / name
        if not p.is_file():
            return None
        return {r.editor_id for r in build_fid_index(p.read_bytes()).values() if r.editor_id}

    known = {"poisons.esm": edids("poisons.esm"), "ArcaneConduit.esm": edids("ArcaneConduit.esm")}
    missing: list[str] = []
    for tid, t in catalog["traits"].items():
        for key in ("mgef", "contact", "ranged"):
            name = t.get(key)
            have = known.get(t.get("requires", ""))
            if name and have is not None and name not in have:
                missing.append(f"trait {tid}.{key}: {name} not in {t['requires']}")
    for r in catalog["reagents"]:
        plugin = r.get("requires", "ArcaneConduit.esm")
        have = known.get(plugin)
        if have is not None and r["edid"] not in have:
            missing.append(f"reagent {r['edid']} not in {plugin}")
        for tid in r["traits"]:
            if tid not in catalog["traits"]:
                missing.append(f"reagent {r['edid']}: unknown trait {tid}")
    return missing


def expand_families(catalog: dict) -> int:
    """Replace each Lost Art of Alchemy `_Natural` IRES reagent with its carryable MISC parts.

    The player never holds an IRES; LAoA's MISC items (OrgRareHallucinogen_Leaf,
    _Gland, ...) point at it through CVPA. Every part gets the family's traits,
    rotated by part index so each part reveals a different first trait.
    """
    import importlib.util  # noqa: PLC0415
    import struct  # noqa: PLC0415
    p = sfpaths.DATA / "poisons.esm"
    if not p.is_file():
        return 0
    spec = importlib.util.spec_from_file_location(
        "xedit_sfplugin", sfpaths.GAME_ROOT / "XEditAssist" / "tools" / "sfplugin.py")
    reader = sys.modules.get("xedit_sfplugin")
    if reader is None:
        reader = importlib.util.module_from_spec(spec)
        sys.modules["xedit_sfplugin"] = reader
        spec.loader.exec_module(reader)
    idx = reader.build_fid_index(p.read_bytes())
    ires = {r.form_id: r.editor_id for r in idx.values() if r.signature == "IRES"}
    parts: dict[str, list[str]] = {}
    for r in idx.values():
        if r.signature != "MISC" or not r.editor_id:
            continue
        for tag, body in reader.iter_subrecords(reader.record_payload(r)):
            if tag != b"CVPA":
                continue
            for i in range(0, len(body) - 3, 4):
                fam = ires.get(struct.unpack_from("<I", body, i)[0])
                if fam:
                    parts.setdefault(fam, []).append(r.editor_id)
    out, added = [], 0
    for reagent in catalog["reagents"]:
        fam = parts.get(reagent["edid"]) if reagent["edid"].endswith("_Natural") else None
        if not fam:
            # A family with no carryable parts, or a bare IRES, cannot be held.
            if reagent["edid"].endswith("_Natural") or reagent["edid"].startswith("Arc_IRES_"):
                print(f"  dropped {reagent['edid']}: not a carryable item")
                continue
            out.append(reagent)
            continue
        for k, edid in enumerate(sorted(set(fam))):
            traits = reagent["traits"][k % len(reagent["traits"]):] + reagent["traits"][:k % len(reagent["traits"])]
            out.append({**reagent, "edid": edid, "family": reagent["edid"], "traits": traits})
            added += 1
    catalog["reagents"] = out
    return added


def build(stage: bool) -> int:
    catalog = json.loads(CATALOG.read_text(encoding="utf-8"))
    problems = check_editor_ids(catalog)
    parts = expand_families(catalog)
    print(f"  {parts} Lost Art of Alchemy ingredient parts expanded from their resource families")
    for p in problems:
        print(f"  CATALOG: {p}")

    records = []
    null_fid = _fid(MGEF_BASE)
    records.append(mgef(
        "Arc_MGEF_Brew_Null", null_fid, full="", desc="",
        archetype=ARCH_SCRIPT, cast_type=CAST_FIRE_FORGET, delivery=DELIVER_SELF,
        flags=MGEF_HIDE_IN_UI | MGEF_NO_MAGNITUDE | MGEF_NO_DURATION | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))
    arcane = {tid for tid, t in catalog["traits"].items() if t.get("arcane")}
    if arcane != ARCANE_TRAIT_IDS.keys():
        raise SystemExit("arcane trait IDs must match the append-only ARCANE_TRAIT_IDS registry")
    if (len(set(ARCANE_TRAIT_IDS.values())) != len(ARCANE_TRAIT_IDS)
            or any(not MGEF_BASE < obj <= MGEF_BASE + 0x7F for obj in ARCANE_TRAIT_IDS.values())):
        raise SystemExit("duplicate or out-of-range arcane trait object ID")
    arcane = list(ARCANE_TRAIT_IDS)
    for tid in arcane:
        t = catalog["traits"][tid]
        flags = MGEF_NO_AREA
        if t["kind"] == "poison":
            flags |= MGEF_HOSTILE | MGEF_DETRIMENTAL
        if not t.get("dur"):
            flags |= MGEF_NO_DURATION
        desc = t.get("desc") or (f"{t['name']} <mag>." if t.get("mag") else f"{t['name']}.")
        records.append(mgef(
            f"Arc_MGEF_Brew_{tid}", _fid(ARCANE_TRAIT_IDS[tid]), full=t["name"], desc=desc,
            archetype=ARCH_SCRIPT, cast_type=CAST_FIRE_FORGET, delivery=DELIVER_SELF,
            flags=flags, dual_cast_scale=1.0,
        ))
    master = sfpaths.DATA / "Starfield.esm"
    entry = next((e for e in load_index(master) if e.sig == "ALCH" and e.edid == DONOR), None)
    if entry is None:
        raise SystemExit(f"donor {DONOR} not in Starfield.esm")
    donor = read_record(master, entry)
    for i in range(POTION_SLOTS):
        records.append(blank(donor, f"Arc_Brew_Potion_{i:02d}", _fid(POTION_BASE + i),
                             full="Unbrewed Draught", flags=ALCH_MEDICINE, null_fid=null_fid))
    for i in range(POISON_SLOTS):
        records.append(blank(donor, f"Arc_Brew_Poison_{i:02d}", _fid(POISON_BASE + i),
                             full="Unbrewed Venom", flags=ALCH_POISON, null_fid=null_fid))

    print(f"{len(arcane) + 1} MGEF, {POTION_SLOTS} potion slots, {POISON_SLOTS} poison slots, "
          f"{len(catalog['traits'])} traits, {len(catalog['reagents'])} reagents")
    if not stage:
        return 0

    body = b""
    for sig in ("MGEF", "ALCH"):
        recs = sorted((r for r in records if r.sig == sig), key=lambda r: r.form_id)
        body += build_group(sig.encode(), b"".join(r.encode() for r in recs))
    tes4 = build_tes4(masters=MASTERS, record_count=len(records), next_object_id=POISON_BASE + POISON_SLOTS,
                      author="ArcaneConduit", description=EXTRA_TES4, is_esm=True, small=True)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(tes4 + body)
    from pforge_gate import finish as _pforge_finish  # noqa: PLC0415
    _pforge_finish(OUT)
    issues = validate_plugin(OUT)
    summary = issues.pop(0) if issues and issues[0].startswith("[") else ""
    if issues:
        print(f"VALIDATION FAILED {summary}")
        for p in issues:
            print(f"  - {p}")
        return 1
    out_catalog = dict(catalog)
    out_catalog["plugin"] = PLUGIN
    out_catalog["slots"] = {"potion": [f"Arc_Brew_Potion_{i:02d}" for i in range(POTION_SLOTS)],
                            "poison": [f"Arc_Brew_Poison_{i:02d}" for i in range(POISON_SLOTS)],
                            "null": "Arc_MGEF_Brew_Null",
                            "arcane_mgef": {tid: f"Arc_MGEF_Brew_{tid}" for tid in arcane}}
    CATALOG_OUT.parent.mkdir(parents=True, exist_ok=True)
    bomb_index = CATALOG.parent / "Brewing" / "BombIndex.json"
    bomb_out = CATALOG_OUT.parent / "Brewing" / bomb_index.name
    bomb_out.parent.mkdir(parents=True, exist_ok=True)
    bomb_out.write_bytes(bomb_index.read_bytes())
    CATALOG_OUT.write_text(json.dumps(out_catalog, indent=1), encoding="utf-8")
    print(f"staged {OUT} ({OUT.stat().st_size:,} bytes) and {CATALOG_OUT}")
    print(f"install: python tools/install_build.py --only {PLUGIN} "
          f"--only SFSE/Plugins/ArcaneConduit/Brewing.json --only SFSE/Plugins/ArcaneConduit/Brewing/BombIndex.json --apply --enable")
    return 0 if not problems else 2


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    a = ap.parse_args(argv)
    return build(a.stage)


if __name__ == "__main__":
    raise SystemExit(main())
