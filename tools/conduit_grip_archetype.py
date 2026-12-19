"""The Arcane Conduit's own grip archetype: keyword AnimArcConduit on top of AnimGripHeavy.

How Starfield picks a weapon's clips (1.16.244, solved 2026-12-14):

* Each race has a table, Meshes\\AnimTextData\\GeneratedSubgraphData\\<race EditorID>.txt
  (Role, Perspective, Actor Keyword(s), Target Keyword(s), Behavior Path, Animation Path(s)).
  The race loader (FUN_140efca50, called from TESRace load FUN_140d33ae0) parses it, resolves the
  keywords by EditorID and registers each row (FUN_14030de10). The last column is the folder stack,
  deepest first.
* Per (graph, stack) the game reads four files named
      (BSCRC32(lower '|'.join(stack)) << 32) | BSCRC32(lower graph path)
  in AnimationFileData, AnimationOffsets, AnimationStanceData and DynamicIdleData (key builder
  FUN_1422adad0). Checked against all 1711 vanilla rows: every one matches.
* Offsets tables must also be listed in AnimationOffsets\\PersistantSubgraphInfoAndOffsetData.txt;
  anim_textdata.py writes that registry from every keyed offsets file in the archive tree.

So the Conduit gets the Microgun's arrangement (AnimGripHeavy + its own archetype keyword):
every vanilla AnimMicrogun row of HumanRace is mirrored with `microgun` -> `arcconduit`. Our rows go
into our own file, ArcConduit_HumanRace.txt, never into a replaced humanrace.txt: the MadScience
plugin (GripArchetype.cpp) hands that file to the race loader once the data has loaded.

Each new stack's four index files start as copies of the plain AnimGripHeavy row's files (same
perspective, actor keywords and graph), re-keyed: until the Conduit has clips of its own in
gun\\gripheavy\\arcconduit\\, it holds and fires exactly like a plain heavy weapon.

    python conduit_grip_archetype.py --plan        # rows, keys and donors
    python conduit_grip_archetype.py --check       # the key formula against every vanilla row

anim_textdata.py --stage calls stage_into() to pack the files into "ArcaneConduit - Main.ba2".
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import anim_textdata as at  # noqa: E402

KEYWORD = "AnimArcConduit"
FOLDER = "arcconduit"
DONOR_KEYWORD, DONOR_FOLDER = "AnimMicrogun", "microgun"
GRIP = "AnimGripHeavy"
RACE_TABLE = "humanrace.txt"
OWN_TABLE = "ArcConduit_HumanRace.txt"           # GripArchetype.cpp loads this path
TABLE_DIR = at.ATD + "generatedsubgraphdata/"
KEYED_ALL = {"animationfiledata": "AnimationFileData", "animationoffsets": "AnimationOffsets",
             "animationstancedata": "AnimationStanceData", "dynamicidledata": "DynamicIdleData"}


def _rows(van: at.Vanilla, race: str = RACE_TABLE) -> list[list[str]]:
    text = van.read(TABLE_DIR + race).decode("latin1")
    return [ln.rstrip("\r").split("\t") for ln in text.split("\n")[1:] if ln.count("\t") >= 5]


def _stack(cell: str) -> list[str]:
    return [p.strip() for p in cell.split(",") if p.strip()]


def key(stack: list[str], graph: str) -> int:
    return at.data_key("|".join(stack), graph)


def _kw(cell: str) -> frozenset[str]:
    return frozenset(k.strip() for k in cell.split(",") if k.strip())


def plan(van: at.Vanilla) -> list[dict]:
    """One entry per mirrored row: the new row text, its key, and the donor key it is copied from."""
    rows = _rows(van)
    plain = {(r[1], _kw(r[2]), r[4].lower()): r for r in rows
             if r[0] == "Weapon" and _kw(r[3]) == {GRIP}}
    out = []
    for r in rows:
        if r[0] != "Weapon" or _kw(r[3]) != {GRIP, DONOR_KEYWORD}:
            continue
        actor = _kw(r[2])
        donor = plain.get((r[1], actor, r[4].lower())) or plain.get((r[1], actor - {"Female"}, r[4].lower()))
        if donor is None:
            raise SystemExit(f"no plain {GRIP} row for {r[1]} {sorted(actor)} {r[4]}")
        stack = [p.replace(f"\\{DONOR_FOLDER}", f"\\{FOLDER}") for p in _stack(r[5])]
        if stack == _stack(r[5]):
            raise SystemExit(f"{DONOR_FOLDER} folder not in {r[5]}")
        target = ", ".join(sorted([GRIP, KEYWORD]))
        out.append(dict(row="\t".join([r[0], r[1], r[2], target, r[4], ", ".join(stack)]),
                        key=key(stack, r[4]), donor=key(_stack(donor[5]), donor[4]),
                        persp=r[1], actor=r[2], graph=r[4]))
    if not out:
        raise SystemExit(f"no {DONOR_KEYWORD} rows in {RACE_TABLE}")
    return out


def stage_into(src_tree: Path, van: at.Vanilla | None = None) -> list[str]:
    """Write our row table and the re-keyed index files under src_tree (the Main archive tree)."""
    van = van or at.Vanilla()
    entries = plan(van)
    atd = src_tree / "Meshes" / "AnimTextData"
    table = atd / "GeneratedSubgraphData" / OWN_TABLE
    table.parent.mkdir(parents=True, exist_ok=True)
    table.write_bytes(at.SUBGRAPH_HEADER + "".join(e["row"] + "\r\n" for e in entries).encode("latin1"))
    notes = [f"{OWN_TABLE}: {len(entries)} row(s)"]
    for e in entries:
        for low, out_dir in KEYED_ALL.items():
            name = f"{at.ATD}{low}/{e['donor']}.txt"
            if name not in van.names:
                if low == "animationstancedata":
                    continue        # not every vanilla set has one
                raise SystemExit(f"donor file missing: {name}")
            blob = van.read(name)
            if low == "animationfiledata":
                lines = blob.split(b"\n")
                if lines[2].strip() != str(e["donor"]).encode():
                    raise SystemExit(f"{name}: line 3 is not its key")
                lines[2] = str(e["key"]).encode()
                blob = b"\n".join(lines)
            dest = atd / out_dir / f"{e['key']}.txt"
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(blob)
    return notes


def check(van: at.Vanilla) -> int:
    pre = at.ATD + "animationfiledata/"
    keys = {int(n[len(pre):-4]) for n in van.names if n.startswith(pre) and n[len(pre):-4].isdigit()}
    total = hit = 0
    for n in van.names:
        if n.startswith(TABLE_DIR) and n.endswith(".txt"):
            for r in _rows(van, n[len(TABLE_DIR):]):
                total += 1
                hit += key(_stack(r[5]), r[4]) in keys
    print(f"{hit}/{total} vanilla rows have an index file under the formula")
    return 0 if hit == total else 1


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args(argv)
    van = at.Vanilla()
    if args.check:
        return check(van)
    for e in plan(van):
        print(f"{e['persp']} {e['actor'] or '-':40s} {e['graph'].rsplit(chr(92), 1)[-1]:36s} {e['key']} <- {e['donor']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
