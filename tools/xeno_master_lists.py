"""Built-in Xeno Master support for every xeno in ArcaneConduit.esm.

Xeno Master (G231_XenoMaster.esm, optional: nothing here masters it) finds a
modded creature through two parallel FormLists that MadScience.dll fills at load
(ARC::XenoMaster::Inject): aaXM_FL_CustomModdedCreaturesKeyWords gets the species
keyword and aaXM_FL_CustomModdedCreaturesFormlists, at the same index, our
per-species list. Read from Xeno Master's own capture code (aaxmmainscript
XC_TryToFillSlot, disassembled 2026-12-07) the per-species list is:

    0  the species keyword (the lookup checks that the list contains it)
    1  ARMO   skin (LoadUpLooks)
    2  FLST   of WEAP the pet keeps (LoadUpWeapons; only those in its inventory)
    3  FLST   of SPEL (LoadUpSpells; only those it has)
    4  FLST   of PERK (LoadUpPerks)
    5  FLST   [ranged WEAP, its AMMO] (LoadUpRanged / LoadUpCustomAmmo; needs both)
    6  MESG   species info, read unless the creature has aaXMCustom_NoCustomSpeciesInfo
    7  KYWD   skin sound, read unless the creature has aaXMCustom_NoCustomSkinSound

The lists built before this put [reserved list, species keyword, NPC] in slots
0..2, so Xeno Master read the keyword as the skin. This rewrites every
Arc_FLST_XM_<X> to the layout above (empty lists = the species' own empty
...Reserved list), adds lists for the xenos that had none (Rat Swarm, Thornquill
Rat), gives the Thornquill Rat its quill shot as a pet ranged attack, and tags the
Thornquill Rat as a critter: Xeno Master treats creatures with the vanilla
keyword CCT_Instance_Name_Critter (00216F33, its KW_CCTName_Critter) as tiny ones
(the capture device skips the weaken / EM-disable requirement for them).
The "no species info / no skin sound" keywords go on the creature at runtime
(the DLL), since Xeno Master tests the creature, not the list.

    python ArcaneConduit/tools/xeno_master_lists.py --plan
    python ArcaneConduit/tools/xeno_master_lists.py --stage [--source P]

Reads the installed plugin (or --source), writes staging.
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
from plugin_doc import PluginDocument, inject_factory_records  # noqa: E402
from sfform import flst  # noqa: E402
from sfplugin import Sub, validate_plugin  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
RESERVED_FROM = 0xA80  # object IDs from here up belong to the test cell (build_test_cell.py)

# Species without a list yet: (tag, species keyword, NPC, display name).
NEW_SPECIES = (
    ("RatSwarm", "KW_RatSwarmSpecies", "Arc_NPC_RatSwarm", "XM Rat Swarm"),
    ("ThornquillRat", "KW_ThornquillRatSpecies", "Arc_NPC_ThornquillRat", "XM Thornquill Rat"),
)
# Pet ranged attacks: tag -> (WEAP, AMMO) form IDs (vanilla quill shot for the rat).
RANGED = {"ThornquillRat": (0x00064984, 0x00064980)}
# Tiny creatures (Xeno Master critters): NPC EditorIDs.
CRITTERS = ("Arc_NPC_ThornquillRat",)
KW_CRITTER = 0x00216F33  # CCT_Instance_Name_Critter


def u32(data: bytes) -> int:
    return struct.unpack_from("<I", data, 0)[0]


def first(rec, tag: bytes) -> bytes | None:
    return next((s.data for s in rec.subs if s.tag == tag), None)


def add_keyword(rec, kw: int) -> bool:
    """Add kw to a record's KSIZ/KWDA (creating them after FULL/EDID if absent)."""
    kwda = next((s for s in rec.subs if s.tag == b"KWDA"), None)
    if kwda is not None:
        ids = list(struct.unpack_from(f"<{len(kwda.data) // 4}I", kwda.data))
        if kw in ids:
            return False
        ids.append(kw)
        kwda.data = struct.pack(f"<{len(ids)}I", *ids)
        ksiz = next(s for s in rec.subs if s.tag == b"KSIZ")
        ksiz.data = struct.pack("<I", len(ids))
    else:
        at = next((i + 1 for i, s in enumerate(rec.subs) if s.tag == b"AIDT"), len(rec.subs))
        rec.subs[at:at] = [Sub(b"KSIZ", struct.pack("<I", 1)), Sub(b"KWDA", struct.pack("<I", kw))]
    rec.sync()
    return True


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
    live = doc.by_edid()
    by_id = {r.form_id: r for r in live.values()}

    # 1. New records: lists for species that have none, and ranged lists.
    new = []
    n = [0x0101C100]

    def fid() -> int:
        n[0] += 1
        return n[0]

    for tag, kw, npc, full in NEW_SPECIES:
        if f"Arc_FLST_XM_{tag}" in live:
            continue
        if kw not in live or npc not in live:
            print(f"{tag}: {kw} or {npc} missing, skipped")
            continue
        new.append(flst(f"Arc_FLST_XM_{tag}Reserved", fid(), full=f"{full} Slot Reserved"))
        new.append(flst(f"Arc_FLST_XM_{tag}", fid(), live[kw].form_id, live[npc].form_id, full=full))
    for tag, (weap, ammo) in RANGED.items():
        if f"Arc_FLST_XM_{tag}Ranged" not in live:
            new.append(flst(f"Arc_FLST_XM_{tag}Ranged", fid(), weap, ammo, full=f"XM {tag} Ranged"))
    print("new records: " + (", ".join(r.editor_id for r in new) or "none"))
    if args.stage and new:
        def next_free() -> int:
            used = doc.object_ids()
            obj = max(doc.tes4.next_object_id & 0xFFFFFF, 1)
            while obj in used:
                obj += 1
            return obj

        doc.next_object_id = next_free
        if next_free() + len(new) > RESERVED_FROM:
            print(f"no room below {RESERVED_FROM:#x}: next free object ID is {next_free():#x}", file=sys.stderr)
            return 1
        added, _refs = inject_factory_records(doc, new)
        print(f"  added {added}")
        live = doc.by_edid()
        by_id = {r.form_id: r for r in live.values()}

    # 2. Rewrite every species list to Xeno Master's layout.
    changed = 0
    for edid, rec in sorted(live.items()):
        if not edid.startswith("Arc_FLST_XM_") or edid.endswith(("Reserved", "Ranged")):
            continue
        tag = edid[len("Arc_FLST_XM_"):]
        entries = [u32(s.data) for s in rec.subs if s.tag == b"LNAM"]
        kw = next((f for f in entries if f in by_id and by_id[f].signature == b"KYWD"), None)
        npc = next((by_id[f] for f in entries if f in by_id and by_id[f].signature == b"NPC_"), None)
        empty = live.get(f"Arc_FLST_XM_{tag}Reserved") or live.get("Arc_FLST_XM_SlotReserved")
        if npc is None and len(entries) >= 6 and entries[0] == kw and entries[1] in by_id                 and by_id[entries[1]].signature == b"ARMO":
            continue  # already in Xeno Master's layout
        if kw is None or npc is None or empty is None:
            if args.stage or args.plan:
                print(f"{edid}: no species keyword / NPC / empty list found in {[hex(e) for e in entries]}; left alone")
            continue
        skin = first(npc, b"WNAM")
        if skin is None:
            race = by_id.get(u32(first(npc, b"RNAM"))) if first(npc, b"RNAM") else None
            skin = first(race, b"WNAM") if race is not None else None
        if skin is None:
            print(f"{edid}: {npc.editor_id} has no skin (NPC or race WNAM); left alone")
            continue
        ranged = live.get(f"Arc_FLST_XM_{tag}Ranged")
        want = [kw, u32(skin), empty.form_id, empty.form_id, empty.form_id, (ranged or empty).form_id]
        if entries == want:
            continue
        print(f"{edid}: {[hex(e) for e in entries]} -> [species kw, skin, -, -, -, {'ranged' if ranged else '-'}]")
        rec.subs[:] = [s for s in rec.subs if s.tag not in (b"LNAM", b"ANAM")]
        rec.subs.extend(Sub(b"LNAM", struct.pack("<I", f)) for f in want)
        rec.sync()
        changed += 1

    # 3. Tiny creatures.
    tagged = []
    for npc in CRITTERS:
        if npc in live and args.stage and add_keyword(live[npc], KW_CRITTER):
            tagged.append(npc)
        elif npc in live and not args.stage and KW_CRITTER not in struct.unpack_from(
                f"<{len(first(live[npc], b'KWDA') or b'') // 4}I", first(live[npc], b"KWDA") or b""):
            tagged.append(npc)
    print("critter keyword: " + (", ".join(tagged) or "present"))

    if not args.stage or not (new or changed or tagged):
        return 0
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
