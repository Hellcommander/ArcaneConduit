"""Add the four Veil ambient creatures to the plugin: Mycohydra Strider,
Burrowback Ironfeeder, Fog Wisp Sporeling, Bone Garden Reclaimer.

Their factories (mycohydra.py, burrowback.py, fogwisp.py, bonegarden.py) only
ever ran inside build.py, whose output is not the installed plugin. So the
DLL's Mycohydra / FogWisp / BoneGarden / Burrowback modules, the rigs,
animations, bodies and textures were all in place with no race, NPC, keyword
or form list to hang on (MadScience.log: "species keyword ... missing").

New EditorIDs only, appended in place; nothing existing is touched and a second
run adds nothing. Reads the installed plugin and writes the result to staging.
Same route as inject_thornquill_rat.py: the factory records are completed from
the live Rat Swarm race, body part and NPC, because the factories write less
than a working creature needs.

    python inject_veil_fauna.py --plan
    python inject_veil_fauna.py --stage
    python anim_textdata.py --stage --source <staged plugin>     # packs rigs and clips, links the graphs
    python tools/install_build.py --only ArcaneConduit.esm --only "ArcaneConduit - Main.ba2" --allow-factory-esm --apply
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
import bonegarden  # noqa: E402
import burrowback  # noqa: E402
import fogwisp  # noqa: E402
import mycohydra  # noqa: E402
import patch_record as pr  # noqa: E402
from myconidra import MIRE_CELL_EDID  # noqa: E402
from plugin_doc import PluginDocument, inject_factory_records  # noqa: E402
from sfplugin import validate_plugin  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
RESERVED_FROM = 0xA80          # 0xA80-0xFFF belong to the test cell (build_test_cell.py)
FIRST_ID = 0x100               # leave the lowest holes alone
FACTORIES = (mycohydra, burrowback, fogwisp, bonegarden)
NEEDS = {"loc_veil": "Arc_Lctn_VeilNursery", "kw_system": "KW_ChaosAnchorage",
         "kw_poor": "KW_VeilNutrientPoor", "kw_hybrid": "KW_VeilHybridKingdoms"}
DONORS = {b"RACE": "Arc_Race_RatSwarm", b"ARMA": "Arc_ARMA_RatSwarmBody", b"NPC_": "Arc_NPC_RatSwarm"}
KEEP = {
    b"RACE": (b"EDID", b"FULL", b"DESC", b"WNAM", b"KSIZ", b"KWDA", b"ANAM", b"NAM5", b"NAM6", b"DNAM"),
    b"ARMA": (b"EDID", b"RNAM", b"MOD2"),
    b"NPC_": (b"EDID", b"ACBS", b"RNAM", b"AIDT", b"KSIZ", b"KWDA", b"FULL", b"DNAM", b"ZNAM", b"NAM5", b"NAM6", b"NAM4", b"MWGT"),
}
# SGNM/SAPT/SRAF are the donor's graph links (anim_textdata.py writes ours); ECOR/DPLT come back through add_creature_ai.
DROP = {b"RACE": (b"SGNM", b"SAPT", b"SRAF"), b"ARMA": (), b"NPC_": (b"ECOR", b"DPLT")}
# Runs of subrecords taken whole from the new record: each creature has its own number of attacks.
BLOCKS = {b"RACE": (b"ATKD", b"ATKE")}
# Subrecords the donor does not have: (tag, donor tag to sit next to, before?)
EXTRA = {b"NPC_": ((b"INAM", b"RNAM", True), (b"SPLO", b"RNAM", False))}


def _sig(rec) -> bytes:
    return rec.sig if isinstance(rec.sig, bytes) else rec.sig.encode()


def graft(rec, donor) -> None:
    """Give `rec` the donor's layout, keeping its own values for the KEEP tags, its own attack block and extras."""
    sig = _sig(rec)
    keep, drop, blocks = KEEP[sig], DROP[sig], BLOCKS.get(sig, ())
    own: dict[bytes, list[bytes]] = {}
    for s in rec.subs:
        own.setdefault(s.tag, []).append(s.data)
    own_block = [copy.deepcopy(s) for s in rec.subs if s.tag in blocks]
    extras = {tag: [copy.deepcopy(s) for s in rec.subs if s.tag == tag] for tag, _a, _b in EXTRA.get(sig, ())}

    subs, seen, placed = [], {}, False
    for s in donor.subs:
        if s.tag in drop:
            continue
        if s.tag in blocks:
            if not placed:
                subs.extend(own_block)
                placed = True
            continue
        s = copy.deepcopy(s)
        if s.tag in keep:
            i = seen.get(s.tag, 0)
            seen[s.tag] = i + 1
            if i >= len(own.get(s.tag, [])):
                raise SystemExit(f"{rec.editor_id}: donor has more {s.tag.decode()} than the new record")
            s.data = own[s.tag][i]
        subs.append(s)
    missing = [t.decode() for t in keep if seen.get(t, 0) != len(own.get(t, []))]
    if missing:
        raise SystemExit(f"{rec.editor_id}: {missing} does not line up with {donor.editor_id}")
    for tag, anchor, before in EXTRA.get(sig, ()):
        if not extras[tag]:
            continue
        at = next(i for i, s in enumerate(subs) if s.tag == anchor)
        subs[at if before else at + 1:at if before else at + 1] = extras[tag]
    rec.subs[:] = subs
    rec.sync()


def factory_records(ids: dict[str, int]) -> tuple[list, dict[str, list]]:
    """(records, {creature: placed refs}) with throwaway FormIDs; the injector maps them onto the plugin."""
    n = [0x0101D000]

    def next_id() -> int:
        n[0] += 1
        return n[0]

    recs: list = []
    refs: dict[str, list] = {}
    for mod in FACTORIES:
        _npc, achrs = mod.emit(lambda r: (recs.append(r), r)[1], next_id, **ids)
        refs[mod.__name__] = achrs
    return recs, refs


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    ap.add_argument("--source", type=Path, default=sfpaths.DATA / PLUGIN, help="plugin to read (default: installed)")
    ap.add_argument("--out", type=Path, default=sfpaths.STAGE / PLUGIN, help="where --stage writes (default: staging)")
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    doc = PluginDocument.load(Path(args.source))
    live = doc.by_edid()
    absent = [e for e in (*NEEDS.values(), *DONORS.values()) if e not in live]
    if absent:
        print(f"{args.source}: needs {absent}", file=sys.stderr)
        return 1
    recs, refs = factory_records({k: live[e].form_id for k, e in NEEDS.items()})
    new = [r for r in recs if r.editor_id not in live]
    place = MIRE_CELL_EDID in live
    new_refs = [a for achrs in refs.values() for a in achrs if a.editor_id not in live] if place else []
    used = doc.object_ids()
    free = [i for i in range(FIRST_ID, RESERVED_FROM) if i not in used]
    print(f"{args.source}: {len(live)} EditorIDs, {len(free)} free object IDs in {FIRST_ID:#x}-{RESERVED_FROM - 1:#x}")
    print(f"to add: {len(new)} record(s)" + (f" + {len(new_refs)} placed creature(s) in {MIRE_CELL_EDID}" if place
                                             else f"; {MIRE_CELL_EDID} is not in the plugin, so none are placed in the world"))
    for r in new:
        print(f"  {_sig(r).decode()} {r.editor_id}")
    if not args.stage or not new:
        return 0
    if len(new) + len(new_refs) > len(free):
        print("not enough free object IDs", file=sys.stderr)
        return 1

    # The header's next-ID sits in the test cell's block; take the holes below it instead and put the header back after.
    header_next = doc.tes4.next_object_id
    pool = iter(free)
    doc.next_object_id = lambda: next(pool)

    for r in new:
        if _sig(r) in DONORS:
            graft(r, live[DONORS[_sig(r)]])
    cell_refs = [(MIRE_CELL_EDID, new_refs, [])] if new_refs else None
    added, placed = inject_factory_records(doc, recs, cell_refs=cell_refs)
    doc.tes4.next_object_id = header_next
    args.out.parent.mkdir(parents=True, exist_ok=True)
    dest = doc.save(args.out)

    npcs = {r.editor_id.encode() for r in new if _sig(r) == b"NPC_"}

    # Every vanilla creature has a combat package list and a default package list.
    def ai(sig: bytes, _fid: int, body: bytes):
        if sig != b"NPC_":
            return None
        edid = next((body[s + 6:e].split(b"\0", 1)[0] for t, s, e in pr._subs(body) if t == b"EDID"), b"")
        return pr.add_creature_ai(body, None) if edid in npcs else None

    out, changed = pr.rewrite(dest.read_bytes(), ai)
    dest.write_bytes(out)
    from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
    _pforge_finish(dest)
    for edid, notes in changed:
        print(f"  {edid}: + " + ", ".join(notes))

    after = PluginDocument.load(dest).by_edid()
    print(f"added {added} record(s), {placed} placed ref(s): "
          + ", ".join(f"{e.decode()}={after[e.decode()].form_id:08X}" for e in sorted(npcs)))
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
