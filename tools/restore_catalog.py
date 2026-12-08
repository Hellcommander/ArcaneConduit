"""Put the lost catalog spells and hazards back into the plugin.

ArcaneConduit.ini's [Spells] catalog names 934 spells and 500 hazards. The
plugin of 2026-09-06 (Data\\ArcaneConduit.esm.pre-living-hazd) has all of
them; a factory rebuild between 9/06 and 9/09 dropped 614 spells and 440
hazards, and the CK-maintained plugin has gone without them since. Their
record layout is unchanged (the 399 that survived are tag-for-tag the same in
both files), so the lost records are copied back as they are.

What is copied: every catalog spell and hazard the plugin lacks, plus any
record of the old file they point at that the plugin also lacks (23
keywords). What they point at that the plugin still has (12 effects, 59
keywords) is linked by EditorID, not copied. New EditorIDs only, appended in
place; a second run adds nothing. Reads the installed plugin, writes staging.

Where they go (user, 2026-12-05: "move what can be moved safely into a small
master"): all 1,077 do not fit below the test cell's ID block. A lost hazard
points at no record of the mod, nothing points at it by FormID, and the DLL
finds hazards by EditorID (SFCF::Forms::ByEditorID on the catalog row), so the
hazards go into their own small master, MadScience_CatalogHazards.esm, with
Starfield.esm as its only master and no DLL change. The spells stay in
ArcaneConduit.esm: they point straight at its effects and keywords. A hazard
that fails the test stays in the main plugin too. --all-in-main keeps
everything in one file (then IDs also come from the top of the test cell's
block, 0xFFF downward).

    python restore_catalog.py --plan
    python restore_catalog.py --stage
    python tools/install_build.py --only ArcaneConduit.esm --only MadScience_CatalogHazards.esm --allow-factory-esm --apply --enable
"""
from __future__ import annotations

import argparse
import collections
import copy
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

sys.path.insert(0, str(HERE))
from plugin_doc import PluginDocument, inject_factory_records  # noqa: E402
from sfplugin import validate_plugin  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
HAZARDS = "MadScience_CatalogHazards.esm"
OLD = sfpaths.DATA / "ArcaneConduit.esm.pre-living-hazd"
INI = sfpaths.DATA / "SFSE" / "Plugins" / "ArcaneConduit.ini"
BLOCK_FIRST, PAD_FIRST, PAD_USED_TO = 0xA80, 0xFC0, 0xFCF
CATALOG_ROW = re.compile(r"^[^;=\n]+=(Arc_Spell_\w+)\|[^|]*\|(\w*)\|", re.M)


def _sig(rec) -> str:
    return rec.sig if isinstance(rec.sig, str) else rec.sig.decode()


def _refs(rec, local: set[int]) -> set[int]:
    """Old-plugin records this record points at (aligned uint32 in each subrecord, as the remapper reads them)."""
    out = set()
    for sub in rec.subs:
        data = sub.data
        for (value,) in struct.iter_unpack("<I", data[:len(data) & ~3]):
            if value in local and value != rec.form_id:
                out.add(value)
    return out


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    ap.add_argument("--source", type=Path, default=sfpaths.DATA / PLUGIN, help="plugin to read (default: installed)")
    ap.add_argument("--old", type=Path, default=OLD, help="plugin that still has the catalog records")
    ap.add_argument("--all-in-main", action="store_true", help="keep the hazards in the main plugin as well")
    ap.add_argument("--out", type=Path, default=sfpaths.STAGE / PLUGIN, help="where --stage writes (default: staging)")
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    doc = PluginDocument.load(Path(args.source))
    old = PluginDocument.load(Path(args.old))
    live, was = doc.by_edid(), old.by_edid()
    by_id = {r.form_id: r for r in was.values()}
    local = set(by_id)

    rows = CATALOG_ROW.findall(INI.read_text(encoding="utf-8", errors="replace"))
    named = {e for spell, hazard in rows for e in (spell, hazard) if e}
    lost = sorted(e for e in named if e not in live)
    gone = [e for e in lost if e not in was]
    print(f"catalog: {len(named)} names, {len(named) - len(lost)} in the plugin, {len(lost)} lost"
          + (f", {len(gone)} of them not in {args.old.name} either: {gone[:6]}" if gone else ""))

    bring: dict[int, object] = {}
    links: dict[int, object] = {}
    todo = [was[e].form_id for e in lost if e in was]
    while todo:
        fid = todo.pop()
        if fid in bring or fid in links:
            continue
        rec = by_id[fid]
        if rec.editor_id in live:
            links[fid] = rec
            continue
        bring[fid] = rec
        todo.extend(_refs(rec, local))
    print(f"to add: {len(bring)} record(s) " + str(dict(collections.Counter(_sig(r) for r in bring.values()))))
    print(f"linked to records the plugin has: {len(links)} " + str(dict(collections.Counter(_sig(r) for r in links.values()))))

    # Hazards that stand alone can live in a plugin of their own.
    pointed_at = {t for r in (*bring.values(), *(r for r in was.values() if r.editor_id in live)) for t in _refs(r, local)}
    moved = {} if args.all_in_main else {f: r for f, r in bring.items()
                                          if _sig(r) == "HAZD" and not _refs(r, local) and f not in pointed_at}
    for f in moved:
        del bring[f]
    if moved:
        print(f"moved to {HAZARDS}: {len(moved)} hazard(s); staying in {PLUGIN}: {len(bring)} "
              + str(dict(collections.Counter(_sig(r) for r in bring.values()))))

    used = doc.object_ids()
    below = [i for i in range(1, BLOCK_FIRST) if i not in used]
    in_block = [i for i in range(0xFFF, PAD_USED_TO, -1) if i not in used] + [i for i in range(PAD_FIRST - 1, BLOCK_FIRST - 1, -1) if i not in used]
    need_block = max(0, len(bring) - len(below))
    print(f"object IDs: {len(below)} free below {BLOCK_FIRST:#x}; {need_block} taken from the top of the test cell's block "
          f"({len(in_block)} free there, {len(in_block) - need_block} left)")
    if len(bring) > len(below) + len(in_block):
        print("not enough free object IDs", file=sys.stderr)
        return 1
    if not args.stage or not (bring or moved):
        return 0

    if moved:
        sys.path.insert(0, str(sfpaths.GAME_ROOT / "XEditAssist" / "tools"))
        from arcane_factories import write_plugin
        from sfplugin import local_form_id

        hazards = []
        for n, rec in enumerate(sorted(moved.values(), key=lambda r: r.editor_id)):
            rec = copy.deepcopy(rec)
            rec.form_id = local_form_id(1, 0x800 + n, small=True)
            rec.sync()
            hazards.append(rec)
        side = args.out.parent / HAZARDS
        side.parent.mkdir(parents=True, exist_ok=True)
        write_plugin(side, ["Starfield.esm"], hazards, author="ArcaneConduit",
                     description="Catalog spell hazards of Arcane Conduit. Found by EditorID; needs no master but the game.",
                     next_id=0x800 + len(hazards), is_esm=True, small=True, group_order=("HAZD",))
        bad = validate_plugin(side)
        head = bad.pop(0) if bad and bad[0].startswith("[") else ""
        print(f"staged {side} ({len(hazards)} hazards) validate {'FAIL' if bad else 'OK'} {head}")
        if bad:
            for p in bad[:20]:
                print(f"  - {p}")
            return 1
    pool = iter(below + in_block)
    doc.next_object_id = lambda: next(pool)
    # Copy order: what is pointed at first (keywords), then hazards, then spells.
    order = {"KYWD": 0, "HAZD": 1, "SPEL": 2}
    records = [copy.deepcopy(r) for r in links.values()]
    records += [copy.deepcopy(r) for r in sorted(bring.values(), key=lambda r: (order.get(_sig(r), 1), r.editor_id))]
    added, _refs_added = inject_factory_records(doc, records)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    dest = doc.save(args.out)
    from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
    _pforge_finish(dest)

    after = PluginDocument.load(dest)
    now = after.by_edid()
    side_names = {r.editor_id for r in moved.values()}
    still = [e for e in lost if e not in now and e not in side_names]
    # Every pointer of a restored record must land on a record of the new file or on the base game.
    ids = {r.form_id for r in now.values()}
    prefix = after.local_prefix()
    dangling = 0
    for rec in bring.values():
        for sub in now[rec.editor_id].subs:
            for (value,) in struct.iter_unpack("<I", sub.data[:len(sub.data) & ~3]):
                if value >> 24 == prefix and value not in ids and sub.tag in (b"KWDA", b"EFID", b"DNAM", b"PTCL"):
                    dangling += 1
    print(f"added {added} record(s); catalog names still absent: {len(still)}; pointers to nothing: {dangling}")
    problems = validate_plugin(dest)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems or still or dangling:
        print(f"validate FAIL {summary}")
        for p in problems[:20]:
            print(f"  - {p}")
        return 1
    print(f"validate OK {summary}\nstaged {dest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
