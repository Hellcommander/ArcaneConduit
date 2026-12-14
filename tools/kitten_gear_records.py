"""Add the Robo-Kitten's equipment records to a kitten set's plugin (Claude, 2026-12-11).

User (2026-12-11): "upgradable equipment for the [kitten] making use of omod system of the game and this mods
enchantment system to help content scale"; "claw equipment would make sense too that takes melee weapon mods";
"we could also just rescale mods on them to the cat ... no as in weakening it"; "after all it is a stealth based
small kitten companion with metal claws". Design: ArcaneConduit/docs/ROBO_KITTEN.md "Kitten equipment". This
writes only records; the numbers are KittenGear/mods.txt (kitten_gear_mods.py), the logic arc_kittengear.psc and
the brain (RoboKitten.cpp).

The items carry the GAME'S OWN attach points, so the existing object mods go on them unchanged:
  Claws    WEAP  ap_melee_blade, ap_melee_handle, ap_weapon_melee_StatUpgrade   (the CombatKnife blade / handle /
                 tuning mods; vanilla melee weapons share one template set) + our module point
  Collar   ARMO  ap_armor_Quality, Slot01, Slot02, Slot04 (helmet mods)          + module
  Barding  ARMO  ap_armor_Quality, Slot01-04 (spacesuit mods)                    + module
  Paws     ARMO  ap_armor_Quality (spacesuit quality)                            + module
  Pack     ARMO  ap_armor_Quality, Slot01, Slot02 (backpack mods)                + module
No vanilla mod-association keyword (ma_*) is put on the items: vanilla workbenches therefore offer nothing for them
and mods are fitted only at the Kitten Dock, which keeps the dock's ledger the one truth about what is fitted.

    1 KYWD  Arc_ap_KittenGear_Module   attach point (type 2) for our own kitten-only modules
    1 KYWD  Arc_ma_KittenGear          mod association (type 5): on the items, the target of our modules
    1 WEAP  Arc_WEAP_KittenGear_Claws  one-handed melee record, no model, never engine-equipped on the kitten
    4 ARMO  Arc_ARMO_KittenGear_{Collar,Barding,Paws,Pack}   for Arc_Race_RoboKitten, no model, playable
   10 OMOD  Arc_OMOD_KittenGear_Module_<Slot>_<1|2>          two kitten-only modules per item

Additive and idempotent: records are added by EditorID, an existing EditorID is left as it is, nothing else in the
plugin changes (the installed plugin has drifted from build_robokitten_plugin.py, so it is never regenerated).

    python ArcaneConduit/tools/kitten_gear_records.py --root Build/RoboKitten-<set>       # <root>/Mod/<plugin>
    python ArcaneConduit/tools/kitten_gear_records.py --plugin <path to the esm>          # in place
    add --check to list what would be added and change nothing.
The first change keeps the untouched file beside it as <plugin>.before_gear. Refuses Data/ and Build/Data/.
"""
from __future__ import annotations

import argparse
import shutil
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(HERE), str(ROOT)]
import sfpaths  # noqa: E402
import sfplugin  # noqa: E402
from plugin_doc import PluginDocument, inject_factory_records  # noqa: E402
from sfform import (OMOD_ADD, OMOD_FLOAT, OMOD_FORMID_FLOAT, OMOD_MULADD, OMOD_WEAPON, WEAPON_ONEHAND_DAGGER,  # noqa: E402
                    armo, armor_part, kywd, omod, pack_omod_property, weap)

PLUGIN = "ArcaneConduit_RoboKitten.esm"
RACE_EDID = "Arc_Race_RoboKitten"
KYWD_ATTACH_POINT, KYWD_MOD_ASSOC = 2, 5          # as ap_armor_Quality / ma_* in Starfield.esm
EQUP_EITHER_HAND = 0x00013F44
# Vanilla melee keywords (Starfield.esm), as on CombatKnife.
KYWD_WEAPON_MELEE_1H, KYWD_DISPLAY_MELEE, KYWD_WEAPON_DISPLAY_MELEE = 0x0004A0A4, 0x00244895, 0x002811D0
DT_ENERGY, DT_EM = 0x00060A81, 0x00023190

# Vanilla attach points per item, looked up by EditorID in Starfield.esm at run time.
VANILLA_AP = {
    "Claws": ("ap_melee_blade", "ap_melee_handle", "ap_weapon_melee_StatUpgrade"),
    "Collar": ("ap_armor_Quality", "ap_armor_Slot01", "ap_armor_Slot02", "ap_armor_Slot04"),
    "Barding": ("ap_armor_Quality", "ap_armor_Slot01", "ap_armor_Slot02", "ap_armor_Slot03", "ap_armor_Slot04"),
    "Paws": ("ap_armor_Quality",),
    "Pack": ("ap_armor_Quality", "ap_armor_Slot01", "ap_armor_Slot02"),
}
# key, name, description (with the skeleton bone a future model hangs on), armor rating, biped bit
ARMOR = (
    ("Collar", "Kitten Collar", "A sensor collar for a Robo-Kitten. Takes helmet mods. Future model bone: Clothing_Collar.", 2, 40),
    ("Barding", "Kitten Barding", "Thin segmented back plating for a Robo-Kitten; clear of every joint. Takes spacesuit "
     "mods. Future model bone: Armor_Spine.", 6, 41),
    ("Paws", "Kitten Paw Guards", "Paw and lower-limb guards for a Robo-Kitten; clear of every joint. Future model bones: "
     "the four lower-leg bones (a future Mount_Paw_*).", 3, 42),
    ("Pack", "Kitten Pack", "A flat utility pack for a Robo-Kitten's back: cargo and power, never a weapon. Takes "
     "backpack mods. Future model bone: Mount_BackCargo.", 1, 43),
)
CLAWS_DESC = ("Metal claw sheaths for a Robo-Kitten. Take melee weapon mods (blade, handle, tuning). The kitten never "
              "holds them as a weapon: every swipe it lands carries what is fitted, weakened for its size. Future model "
              "bones: the two forepaws (a future Mount_Paw_FL / _FR).")
# slot, code, name, description. The numbers live in the brain (RoboKitten.cpp GearOfMod) and are weakened there.
MODULES = (
    ("Claws", 1, "Serrated Edge", "Claw laceration: bleeding damage over a few seconds."),
    ("Claws", 2, "Whisper Edge", "Harder strikes on targets that have not noticed the kitten."),
    ("Collar", 1, "Capacitor", "The tail reserve refills faster on the dock."),
    ("Collar", 2, "Repair Nanites", "Slow self-repair."),
    ("Barding", 1, "Reactive Plating", "Sheds energy weapon fire."),
    ("Barding", 2, "Insulated Lining", "Sheds electromagnetic damage."),
    ("Paws", 1, "Sprint Servos", "Faster on its feet."),
    ("Paws", 2, "Silent Pads", "No paw taps."),
    ("Pack", 1, "Cargo Panniers", "Carries more in its chassis compartment."),
    ("Pack", 2, "Field Charger", "Holds more stored charge."),
)


def vanilla_keywords() -> dict[str, int]:
    want = {e for aps in VANILLA_AP.values() for e in aps}
    found = {}
    for rec in sfplugin.iter_records(sfpaths.STARFIELD_ESM, {b"KYWD"}):
        if rec.editor_id in want:
            found[rec.editor_id] = rec.form_id
    missing = want - set(found)
    if missing:
        raise SystemExit(f"Starfield.esm lacks attach point(s): {sorted(missing)}")
    return found


def _appr(rec, ids: list[int], after: tuple[bytes, ...]) -> None:
    """Insert APPR (attach parents) after the last of `after` present, as vanilla orders it."""
    subs = rec.subs
    at = max(i for i, s in enumerate(subs) if s.tag in after) + 1
    subs.insert(at, type(subs[0])(b"APPR", b"".join(struct.pack("<I", i) for i in ids)))
    rec.sync()


def build(race: int, vkw: dict[str, int]) -> list:
    fid = iter(range(0x00F00400, 0x00F00500))     # factory ids; the injector gives each new record a free id
    ap = kywd("Arc_ap_KittenGear_Module", next(fid), type=KYWD_ATTACH_POINT, full="Kitten module",
              notes="Robo-Kitten equipment: kitten-only module attach point (kitten_gear_records.py).")
    ma = kywd("Arc_ma_KittenGear", next(fid), type=KYWD_MOD_ASSOC,
              notes="On Robo-Kitten equipment; the target of the kitten-only modules.")
    recs = [ap, ma]
    claws = weap("Arc_WEAP_KittenGear_Claws", next(fid), full="Kitten Claws", desc=CLAWS_DESC,
                 keywords=[KYWD_WEAPON_MELEE_1H, KYWD_DISPLAY_MELEE, KYWD_WEAPON_DISPLAY_MELEE, ma.form_id],
                 equip_type=EQUP_EITHER_HAND, weapon_type=WEAPON_ONEHAND_DAGGER, weight=0.3, value=300, damage=6.0)
    _appr(claws, [vkw[e] for e in VANILLA_AP["Claws"]] + [ap.form_id], (b"KWDA", b"DESC"))
    recs.append(claws)
    for key, name, desc, rating, bit in ARMOR:
        item = armo(f"Arc_ARMO_KittenGear_{key}", next(fid), race=race, full=name, desc=desc, flags=0,
                    keywords=[ma.form_id], value=250, weight=0.4, armor_rating=rating,
                    bo64=struct.pack("<Q", 1 << bit))
        _appr(item, [vkw[e] for e in VANILLA_AP[key]] + [ap.form_id], (b"KWDA",))
        recs.append(item)
    for slot, code, name, desc in MODULES:
        # One placeholder property (value +10 %) so the mod is not empty; what it does on the kitten is the brain's.
        common = dict(full=name, desc=desc, attach_point=ap.form_id, target_keywords=[ma.form_id])
        edid = f"Arc_OMOD_KittenGear_Module_{slot}_{code}"
        if slot == "Claws":
            recs.append(omod(edid, next(fid), instance=OMOD_WEAPON,
                             properties=[pack_omod_property("GVAL", 0.10, vtype=OMOD_FLOAT, function=OMOD_MULADD)], **common))
            continue
        props = [pack_omod_property("AVAL", 0.10, vtype=OMOD_FLOAT, function=OMOD_MULADD)]
        if (slot, code) == ("Barding", 1):
            props.append(pack_omod_property("ADMG", DT_ENERGY, vtype=OMOD_FORMID_FLOAT, function=OMOD_ADD, value2=20.0))
        elif (slot, code) == ("Barding", 2):
            props.append(pack_omod_property("ADMG", DT_EM, vtype=OMOD_FORMID_FLOAT, function=OMOD_ADD, value2=20.0))
        recs.append(armor_part(edid, next(fid), properties=props, **common))
    return recs


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    where = ap.add_mutually_exclusive_group(required=True)
    where.add_argument("--root", type=Path, help="a kitten set: the folder that holds Mod/")
    where.add_argument("--plugin", type=Path, help="the plugin file itself")
    ap.add_argument("--check", action="store_true", help="list what would be added; change nothing")
    args = ap.parse_args(argv)
    if args.root:
        mod = args.root.resolve() / "Mod"
        path = next((p for p in mod.iterdir() if p.name.lower() == PLUGIN.lower()), None) if mod.is_dir() else None
    else:
        path = args.plugin.resolve()
    if path is None or not path.is_file():
        print(f"no {PLUGIN} there", file=sys.stderr)
        return 1
    data, stage = sfpaths.DATA.resolve(), sfpaths.STAGE.resolve()
    if path.parent in (data, stage):
        print(f"refusing to edit {path}: add the records to a kitten set and install the set", file=sys.stderr)
        return 1
    tes4 = sfplugin.read_tes4(path)
    masters = [m.lower() for m in getattr(tes4, "masters", [])]
    if masters and masters[0] != "starfield.esm":
        print(f"{path.name}: first master is {masters[0]}, not Starfield.esm; vanilla ids would point elsewhere", file=sys.stderr)
        return 1
    doc = PluginDocument.load(path)
    live = doc.by_edid()
    if RACE_EDID not in live:
        print(f"{path.name}: {RACE_EDID} missing", file=sys.stderr)
        return 1
    recs = build(live[RACE_EDID].form_id, vanilla_keywords())
    new = [r.editor_id for r in recs if r.editor_id not in live]
    print(f"plugin       {path}")
    print(f"masters      {masters}")
    print(f"records      {len(recs)} in the gear set, {len(new)} not in the plugin yet")
    if args.check or not new:
        for edid in new:
            print("  +", edid)
        return 0
    keep = path.with_name(path.name + ".before_gear")
    if not keep.exists():
        shutil.copyfile(path, keep)
    factory = {r.editor_id: r.form_id for r in recs}
    added, _ = inject_factory_records(doc, recs)
    # The injector rewrites only 4-byte-aligned FormIDs. A weapon OMOD's attach point sits unaligned in its DATA
    # (after the instance-type name), so it kept its factory id: patch every leftover factory id byte-exactly.
    swap = {struct.pack("<I", factory[r.editor_id]): struct.pack("<I", r.form_id) for r in recs}
    for r in recs:
        for sub in r.subs:
            for old_id, new_id in swap.items():
                if old_id != new_id and old_id in sub.data:
                    sub.data = sub.data.replace(old_id, new_id)
        r.sync()
    try:
        doc.save(path)
    except Exception as exc:          # the PluginForge gate (pforge.gate.GateError) refuses the whole plugin
        shutil.move(path, path.with_name(path.name + ".gate_failed"))
        shutil.copyfile(keep, path)
        print(f"PluginForge refused the result; it is kept as {path.name}.gate_failed and {path.name} is back to "
              f"the untouched copy.\n{exc}", file=sys.stderr)
        return 3
    live = PluginDocument.load(path).by_edid()
    stale = [e for e in factory if any(struct.pack("<I", f) in live[e].payload for f in factory.values())]
    if stale:
        print(f"factory ids left in {stale}", file=sys.stderr)
        return 2
    notes = sfplugin.validate_plugin(path)
    ok = all(s.startswith("[walked") for s in notes)
    print(f"added        {added} record(s); validate: {'ok' if ok else notes}")
    for r in recs:
        print(f"  {live[r.editor_id].form_id:08X} {r.signature.decode()} {r.editor_id}")
    return 0 if ok else 2


if __name__ == "__main__":
    raise SystemExit(main())
