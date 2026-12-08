"""Add the Thornquill Rat creature (race, skin, combat style, NPC) to the plugin.

New EditorIDs only, appended in place; nothing existing is touched and a second
run adds nothing. Reads the installed plugin and writes the result to staging.

    python ArcaneConduit/tools/inject_thornquill_rat.py --plan
    python ArcaneConduit/tools/inject_thornquill_rat.py --stage
    python ArcaneConduit/tools/inject_thornquill_rat.py --stage --source Build/Data/ArcaneConduit.esm

Then `anim_textdata.py --stage --source <the staged plugin>` packs the rig and
clips and gives the race its graph data (the files must be installed first).
"""
from __future__ import annotations

import argparse
import copy
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

sys.path.insert(0, str(HERE))
import patch_record as pr  # noqa: E402
from plugin_doc import PluginDocument, inject_factory_records  # noqa: E402
from sfform import ARMA_IS_SKIN, KYWD_NONE, arma, armo, creature, csty, kywd, race  # noqa: E402
from sfplugin import validate_plugin  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
SKELETON = r"Actors\ThornquillRat\CharacterAssets\skeleton.nif"
SKIN_NIF = r"Actors\ThornquillRat\Mesh\ThornquillRat_Body\ThornquillRat_Body.nif"
ANIMS = r"Actors\ThornquillRat\Animations"
GRAPH = r"AnimTextData\Tables\Graphs\ThornquillRat_Root.agx"
# Pointer only: hit locations, not deform bone names (same as the Rat Swarm).
QUADRUPED_B_BPTD = 0x002CCAA9
# The body is authored 0.34 m snout to rump; this makes it a metre-long rat.
HEIGHT = 2.8
RESERVED_FROM = 0xA80

NPC_EDID = "Arc_NPC_ThornquillRat"
RACE_EDID = "Arc_Race_ThornquillRat"
NEW_EDIDS = ("KW_ThornquillRatSpecies", "Arc_ARMA_ThornquillRatBody", "Arc_ARMO_Skin_ThornquillRat",
             RACE_EDID, "Arc_CSTY_ThornquillRat", NPC_EDID)


def factory_records(kw_system: int) -> list:
    n = [0x0101C000]
    recs = []

    def next_id() -> int:
        n[0] += 1
        return n[0]

    def add(r):
        recs.append(r)
        return r

    kw_species = add(kywd(
        "KW_ThornquillRatSpecies", next_id(), type=KYWD_NONE, full="Thornquill Rat",
        notes="Giant quilled rat overgrown with flowering vines. Own ThornquillRat skeleton / AnimGraph.",
        color=(90, 150, 60, 0),
    ))
    race_id = next_id()
    arma_rec = add(arma("Arc_ARMA_ThornquillRatBody", next_id(), race=race_id, model=SKIN_NIF, flags=ARMA_IS_SKIN))
    skin_rec = add(armo("Arc_ARMO_Skin_ThornquillRat", next_id(), race=race_id, full="Thornquill Hide",
                        addons=[(0, arma_rec.form_id)]))
    race_rec = add(race(
        RACE_EDID, race_id,
        full="Thornquill Rat",
        desc="Giant rat with banded, green-tipped quills and flowering vines grown through them.",
        skeleton=SKELETON, animations=ANIMS, anim_graph=GRAPH,
        skin=skin_rec.form_id, body_part_data=QUADRUPED_B_BPTD,
        keywords=[kw_species.form_id, kw_system],
        male_height=1.0, female_height=1.0,
        attacks=[
            {"event": "MeleeAttack_Bite01", "damage_mult": 1.0, "hit_cone": 50.0},
            {"event": "MeleeAttack01", "damage_mult": 0.8, "hit_cone": 55.0},
        ],
    ))
    style = add(csty("Arc_CSTY_ThornquillRat", next_id(),
                     general={"offensive": 1.2, "score_ranged": 0.05, "score_melee": 1.3}))
    add(creature(
        NPC_EDID, next_id(), race=race_rec.form_id, full="Thornquill Rat",
        level=10, calc_min=6, calc_max=30, xp_offset=14, health=90, action_points=60,
        height=HEIGHT, aggression=2, confidence=3, energy=70,
        keywords=[kw_species.form_id, kw_system], combat_style=style.form_id, respawn=True,
    ))
    return recs


def graft(rec, donor, keep: tuple[bytes, ...], drop: tuple[bytes, ...] = ()) -> None:
    """Give `rec` the donor's subrecords, keeping its own values for `keep` tags.

    The record factories write less than a working creature needs (the race has
    no bone-name table, RBPC or PTOP/NTOP; the body part has no MNAM/BSMP), so
    the live Rat Swarm records are the template and only what differs is ours.
    The nth `keep` tag of the donor takes the nth value of that tag in `rec`.
    """
    own: dict[bytes, list[bytes]] = {}
    for s in rec.subs:
        own.setdefault(s.tag, []).append(s.data)
    subs = [copy.deepcopy(s) for s in donor.subs if s.tag not in drop]
    seen: dict[bytes, int] = {}
    for s in subs:
        if s.tag in keep:
            i = seen.get(s.tag, 0)
            seen[s.tag] = i + 1
            if i >= len(own.get(s.tag, [])):
                raise SystemExit(f"{rec.editor_id}: donor has more {s.tag.decode()} than the new record")
            s.data = own[s.tag][i]
    missing = [t.decode() for t in keep if seen.get(t, 0) != len(own.get(t, []))]
    if missing:
        raise SystemExit(f"{rec.editor_id}: {missing} does not line up with {donor.editor_id}")
    rec.subs[:] = subs
    rec.sync()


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
    if "KW_ChaosAnchorage" not in live:
        print(f"{args.source}: KW_ChaosAnchorage not found", file=sys.stderr)
        return 1
    missing = [e for e in NEW_EDIDS if e not in live]
    print(f"{args.source}: {len(live)} EditorIDs, next object {doc.next_object_id():#x}")
    print("to add: " + (", ".join(missing) or "nothing (already present)"))
    if not args.stage or not missing:
        return 0

    # Object IDs from RESERVED_FROM up belong to the test cell (build_test_cell.py),
    # which sits far above the header's next-ID. Allocate from the header's value,
    # not from the highest ID in the file, and keep the header below the block.
    def next_free() -> int:
        used = doc.object_ids()
        obj = max(doc.tes4.next_object_id & 0xFFFFFF, 1)
        while obj in used:
            obj += 1
        return obj

    doc.next_object_id = next_free
    if next_free() + len(missing) > RESERVED_FROM:
        print(f"no room below {RESERVED_FROM:#x}: next free object ID is {next_free():#x}", file=sys.stderr)
        return 1

    recs = {r.editor_id: r for r in factory_records(live["KW_ChaosAnchorage"].form_id)}
    donors = ("Arc_Race_RatSwarm", "Arc_ARMA_RatSwarmBody", "Arc_NPC_RatSwarm")
    if any(d not in live for d in donors):
        print(f"{args.source}: needs {donors} as templates", file=sys.stderr)
        return 1
    # SGNM/SAPT/SRAF are the donor's own graph links; anim_textdata.py writes ours.
    graft(recs[RACE_EDID], live["Arc_Race_RatSwarm"],
          keep=(b"EDID", b"FULL", b"DESC", b"WNAM", b"KSIZ", b"KWDA", b"ANAM", b"NAM5", b"NAM6", b"DNAM", b"ATKD", b"ATKE"),
          drop=(b"SGNM", b"SAPT", b"SRAF"))
    graft(recs["Arc_ARMA_ThornquillRatBody"], live["Arc_ARMA_RatSwarmBody"], keep=(b"EDID", b"RNAM", b"MOD2"))
    graft(recs[NPC_EDID], live["Arc_NPC_RatSwarm"],
          keep=(b"EDID", b"ACBS", b"RNAM", b"AIDT", b"KSIZ", b"KWDA", b"FULL", b"DNAM", b"ZNAM", b"NAM5", b"NAM6", b"NAM4", b"MWGT"),
          drop=(b"ECOR", b"DPLT"))

    added, _refs = inject_factory_records(doc, list(recs.values()))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    dest = doc.save(args.out)

    # Every vanilla creature has a combat package list and a default package list.
    def ai(sig: bytes, _fid: int, body: bytes):
        if sig != b"NPC_":
            return None
        edid = next((body[s + 6:e].split(b"\0", 1)[0] for t, s, e in pr._subs(body) if t == b"EDID"), b"")
        return pr.add_creature_ai(body, None) if edid == NPC_EDID.encode() else None

    out, changed = pr.rewrite(dest.read_bytes(), ai)
    dest.write_bytes(out)
    from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
    _pforge_finish(dest)
    for edid, notes in changed:
        print(f"  {edid}: + " + ", ".join(notes))

    ids = {e: r.form_id for e, r in PluginDocument.load(dest).by_edid().items() if e in NEW_EDIDS}
    print(f"added {added} record(s): " + ", ".join(f"{e}={i:08X}" for e, i in ids.items()))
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
