"""Give the Thornquill Rat the QuadrupedC body plan and the vanilla quill shot.

The rat's clips are now the vanilla QuadrupedC ones retargeted onto its rig
(SFMAG/tools/blender/_thornquill_rat_retarget.py) and its root graph renames the
QuadrupedC folder (thornquill_rat_assets.py), so its race moves from the Rat
Swarm (SwimmerA) layout to the vanilla QuadrupedCRace one, and it gets the
vanilla quill weapon:

* Arc_Race_ThornquillRat: every subrecord of vanilla QuadrupedCRace (00261647)
  (attack list, movement types, equip slots, unarmed weapon ...), keeping our
  identity, skin, keywords, size data (DAT2), body part data (GNAM) and model /
  animation paths. The equip slots keep vanilla order: the clip's WeaponFire
  payload 5 is slot index 5, CreatureRangedMouth1. Their ZNAM attach nodes name
  QuadrupedC bones; they are renamed to ours (ZNAM_BONES). SGNM/SAPT/SRAF/STKD
  graph links are dropped: anim_textdata.py adds ours from the re-keyed data.
* Arc_NPC_ThornquillRat: carries CreatureRangedAttack_Mouth1_Quill (00064984)
  and AmmoCreatureQuill (00064980), as vanilla ranged creatures do (CNTO).
  The shot spawns at the ProjectileNode thornquill_rat_assets.py puts in
  skeleton.nif. Projectile: vanilla Creature_Quill_Projectile (quill particles,
  50 m/s, 30 m).
* Arc_CSTY_ThornquillRat: the values of vanilla cs_CCT_PrimaryRanged (0028124F),
  the style vanilla ranged creatures use: it keeps its distance and shoots.
* Xeno Master: see xeno_master_lists.py (all xenos, the layout Xeno Master reads).

New EditorIDs: none. Reads the installed plugin, writes staging.

    python ArcaneConduit/tools/upgrade_thornquill_rat_ranged.py --plan
    python ArcaneConduit/tools/upgrade_thornquill_rat_ranged.py --stage [--source P]

Order: stage + install the rat's loose files (thornquill_rat_assets.py), then
this, then `anim_textdata.py --stage --source Build/Data/ArcaneConduit.esm`,
then install the esm (--allow-factory-esm) and "ArcaneConduit - Main.ba2".
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

sys.path.insert(0, str(HERE))
from plugin_doc import PluginDocument  # noqa: E402
from sfplugin import Sub, iter_records, parse_subs, validate_plugin  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
RACE_EDID = "Arc_Race_ThornquillRat"
NPC_EDID = "Arc_NPC_ThornquillRat"
CSTY_EDID = "Arc_CSTY_ThornquillRat"

V_RACE = 0x00261647        # QuadrupedCRace
V_CSTY = 0x0028124F        # cs_CCT_PrimaryRanged
V_WEAP = 0x00064984        # CreatureRangedAttack_Mouth1_Quill
V_AMMO = 0x00064980        # AmmoCreatureQuill
AMMO_COUNT = 50

# Race subrecords that stay ours (identity, skin, keywords, size, hit data, files).
KEEP_RACE = (b"EDID", b"FULL", b"DESC", b"WNAM", b"KSIZ", b"KWDA", b"GNAM", b"DAT2", b"ANAM", b"NAM5", b"NAM6", b"DNAM")
DROP_RACE = (b"SGNM", b"SAPT", b"SRAF", b"STKD")
# Equip-slot attach nodes: QuadrupedC bone -> rat bone.
ZNAM_BONES = {"C_Spine5": "Spine_03", "C_Tail1": "Tail_01"}


def vanilla(form_id: int, sig: bytes) -> list[Sub]:
    for r in iter_records(sfpaths.DATA / "Starfield.esm", {sig}):
        if r.form_id == form_id:
            return parse_subs(r.payload)
    raise SystemExit(f"{sig.decode()} {form_id:08X} not in Starfield.esm")


def zstr(data: bytes) -> str:
    return data.split(b"\0", 1)[0].decode("latin1")


def race_subs(ours: list[Sub], donor: list[Sub]) -> tuple[list[Sub], list[str]]:
    own: dict[bytes, list[bytes]] = {}
    for s in ours:
        own.setdefault(s.tag, []).append(s.data)
    out, notes, used = [], [], {}
    for s in donor:
        if s.tag in DROP_RACE:
            continue
        if s.tag in KEEP_RACE:
            i = used.get(s.tag, 0)
            used[s.tag] = i + 1
            if i < len(own.get(s.tag, [])):
                out.append(Sub(s.tag, own[s.tag][i]))
            continue
        if s.tag == b"ZNAM":
            bone = zstr(s.data)
            new = ZNAM_BONES.get(bone)
            if new is None:
                raise SystemExit(f"race ZNAM names {bone!r}: add it to ZNAM_BONES")
            out.append(Sub(b"ZNAM", new.encode("latin1") + b"\0"))
            notes.append(f"ZNAM {bone} -> {new}")
            continue
        out.append(Sub(s.tag, s.data))
    # Ours that the donor has no slot for (FULL: vanilla races carry none) go after EDID.
    for tag in KEEP_RACE:
        extra = own.get(tag, [])[used.get(tag, 0):]
        if extra:
            at = 1 if tag in (b"FULL", b"DESC") else len(out)
            for d in reversed(extra):
                out.insert(at, Sub(tag, d))
            notes.append(f"{tag.decode()} kept (donor has none)")
    return out, notes


def npc_subs(ours: list[Sub]) -> tuple[list[Sub], list[str]]:
    items = [(i, s) for i, s in enumerate(ours) if s.tag == b"CNTO"]
    have = {struct.unpack_from("<I", s.data, 0)[0] for _i, s in items}
    add = [f for f in (V_WEAP, V_AMMO) if f not in have]
    if not add:
        return ours, []
    out = [s for s in ours if s.tag not in (b"COCT", b"CNTO")]
    cnto = [s for _i, s in items] + [Sub(b"CNTO", struct.pack("<Ii", f, 1 if f == V_WEAP else AMMO_COUNT)) for f in add]
    # Vanilla order: ... PRPS, COCT, CNTO..., AIDT ...
    at = next(i for i, s in enumerate(out) if s.tag == b"AIDT")
    out[at:at] = [Sub(b"COCT", struct.pack("<I", len(cnto)))] + cnto
    return out, [f"CNTO {f:08X}" for f in add]


def csty_subs(ours: list[Sub], donor: list[Sub]) -> list[Sub]:
    return [Sub(b"EDID", next(s.data for s in ours if s.tag == b"EDID"))] + [Sub(s.tag, s.data) for s in donor if s.tag != b"EDID"]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    ap.add_argument("--source", type=Path, default=sfpaths.DATA / PLUGIN, help="plugin to read (default: installed)")
    ap.add_argument("--out", type=Path, default=sfpaths.STAGE / PLUGIN, help="where --stage writes (default: staging)")
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    doc = PluginDocument.load(args.source)
    if [m.lower() for m in doc.tes4.masters][:1] != ["starfield.esm"]:
        print(f"{args.source}: Starfield.esm must be master 0 (vanilla form IDs are used as is)", file=sys.stderr)
        return 1
    live = doc.by_edid()
    missing = [e for e in (RACE_EDID, NPC_EDID, CSTY_EDID) if e not in live]
    if missing:
        print(f"{args.source}: missing {missing}; run inject_thornquill_rat.py first", file=sys.stderr)
        return 1
    race, npc, style = live[RACE_EDID], live[NPC_EDID], live[CSTY_EDID]

    if any(s.tag == b"QNAM" for s in race.subs):
        print(f"{RACE_EDID}: already has equip slots (QNAM): already upgraded")
        new_race, race_notes = None, []
    else:
        new_race, race_notes = race_subs(race.subs, vanilla(V_RACE, b"RACE"))
    new_npc, npc_notes = npc_subs(npc.subs)
    new_csty = csty_subs(style.subs, vanilla(V_CSTY, b"CSTY"))
    csty_changed = [(s.tag, s.data) for s in new_csty] != [(s.tag, s.data) for s in style.subs]

    print(f"{RACE_EDID}: " + ("QuadrupedCRace layout, " + ", ".join(race_notes) if new_race else "unchanged"))
    print(f"{NPC_EDID}: " + (", ".join(npc_notes) or "unchanged"))
    print(f"{CSTY_EDID}: " + ("cs_CCT_PrimaryRanged values" if csty_changed else "unchanged"))
    if not args.stage or not (new_race or npc_notes or csty_changed):
        return 0

    if new_race:
        race.subs[:] = new_race
        race.sync()
    if npc_notes:
        npc.subs[:] = new_npc
        npc.sync()
    if csty_changed:
        style.subs[:] = new_csty
        style.sync()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    dest = doc.save(args.out)
    from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
    _pforge_finish(dest)
    problems = validate_plugin(dest)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"validate FAIL {summary}")
        for p in problems[:20]:
            print(f"  - {p}")
        return 1
    print(f"validate OK {summary}\nstaged {dest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
