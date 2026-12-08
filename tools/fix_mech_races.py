"""Complete the two MagitechMech race records so the chassis can animate.

Arc_Race_MagitechMechShardwright and Arc_Race_MagitechMechBiped were written by
sfform's race(), which leaves out what a working creature race has (animation
folder, attacks, the 64 biped names, RBPC, PTOP/NTOP ...), and they named the
vanilla Creature_Root graph although the chassis has its own skeleton. This
gives each the subrecords of the live Arc_Race_Hydromeycel, keeping its own
identity, skin, keywords, skeleton and rig, and points it at
MagitechMech_Root.agx and Actors\\MagitechMech\\Animations. The two body
ARMA records get the layout of Arc_ARMA_RatSwarmBody the same way (as
inject_thornquill_rat.py does for new records).

Edits the records in place (patch_record.rewrite): nothing else moves, no IDs
are used. A second run changes nothing. Reads the installed plugin, writes to
staging.

    python ArcaneConduit/tools/fix_mech_races.py --plan
    python ArcaneConduit/tools/fix_mech_races.py --stage

Then `anim_textdata.py --stage --source <staged plugin>` adds SGNM/SAPT/SRAF and
packs the files (which must be installed first).
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

sys.path.insert(0, str(HERE))
import patch_record as pr  # noqa: E402
from sfplugin import validate_plugin  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
GRAPH = r"AnimTextData\Tables\Graphs\MagitechMech_Root.agx"
ANIMS = r"Actors\MagitechMech\Animations"
RACE_DONOR = "Arc_Race_Hydromeycel"
ARMA_DONOR = "Arc_ARMA_RatSwarmBody"
RACES = ("Arc_Race_MagitechMechShardwright", "Arc_Race_MagitechMechBiped")
ARMAS = ("Arc_ARMA_ShardwrightBody", "Arc_ARMA_BipedBody")
RACE_KEEP = (b"EDID", b"FULL", b"DESC", b"WNAM", b"KSIZ", b"KWDA", b"ANAM", b"NAM5")
RACE_SET = {b"NAM6": GRAPH.encode("latin1") + b"\0", b"DNAM": ANIMS.encode("latin1") + b"\0"}
# The donor's own graph links; anim_textdata.py writes ours.
RACE_DROP = (b"SGNM", b"SAPT", b"SRAF")
ARMA_KEEP = (b"EDID", b"RNAM", b"MOD2")


def edid_of(body: bytes) -> str:
    return next((body[s + 6:e].split(b"\0", 1)[0].decode("latin1") for t, s, e in pr._subs(body) if t == b"EDID"), "")


def graft(own: bytes, donor: bytes, keep: tuple[bytes, ...], put: dict[bytes, bytes], drop: tuple[bytes, ...]) -> bytes:
    """The donor's subrecords in the donor's order; `keep` tags take this record's
    own values (nth for nth), `put` tags take the given data, `drop` tags go."""
    mine: dict[bytes, list[bytes]] = {}
    for tag, s, e in pr._subs(own):
        mine.setdefault(tag, []).append(own[s:e])
    out: list[bytes] = []
    seen: dict[bytes, int] = {}
    for tag, s, e in pr._subs(donor):
        if tag in drop:
            continue
        if tag in put:
            out.append(pr._sub(tag, put[tag]))
        elif tag in keep:
            i = seen.get(tag, 0)
            seen[tag] = i + 1
            if i >= len(mine.get(tag, [])):
                raise SystemExit(f"{edid_of(own)}: donor has more {tag.decode()} than this record")
            out.append(mine[tag][i])
        else:
            out.append(donor[s:e])
    short = [t.decode() for t in keep if seen.get(t, 0) != len(mine.get(t, []))]
    if short:
        raise SystemExit(f"{edid_of(own)}: {short} does not line up with the donor")
    return b"".join(out)


def tags(body: bytes) -> list[bytes]:
    return [t for t, _s, _e in pr._subs(body)]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    ap.add_argument("--source", type=Path, default=sfpaths.DATA / PLUGIN, help="plugin to read (default: installed)")
    ap.add_argument("--out", type=Path, default=sfpaths.STAGE / PLUGIN, help="where --stage writes (default: staging)")
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    buf = args.source.read_bytes()
    bodies: dict[str, bytes] = {}

    def collect(sig: bytes, _fid: int, body: bytes):
        if sig in (b"RACE", b"ARMA"):
            bodies[edid_of(body)] = body
        return None

    pr.rewrite(buf, collect)
    missing = [e for e in (RACE_DONOR, ARMA_DONOR, *RACES, *ARMAS) if e not in bodies]
    if missing:
        print(f"{args.source}: not found (or compressed): {missing}", file=sys.stderr)
        return 1

    def edit(sig: bytes, _fid: int, body: bytes):
        edid = edid_of(body)
        if sig == b"RACE" and edid in RACES:
            new = graft(body, bodies[RACE_DONOR], RACE_KEEP, RACE_SET, RACE_DROP)
            # A record that already has the full layout keeps its SGNM/SAPT/SRAF.
            if tags(new) == [t for t in tags(body) if t not in RACE_DROP]:
                return None
            return new, [f"{len(tags(body))} -> {len(tags(new))} subrecords from {RACE_DONOR}", f"NAM6 {GRAPH}", f"DNAM {ANIMS}"]
        if sig == b"ARMA" and edid in ARMAS:
            new = graft(body, bodies[ARMA_DONOR], ARMA_KEEP, {}, ())
            return new, [f"{len(tags(body))} -> {len(tags(new))} subrecords from {ARMA_DONOR}"]
        return None

    out, changed = pr.rewrite(buf, edit)
    for edid, notes in changed:
        print(f"  {edid}: " + "; ".join(notes))
    if not changed:
        print("nothing to change")
        return 0
    if not args.stage:
        return 0
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(out)
    from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
    _pforge_finish(args.out)
    problems = validate_plugin(args.out)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"validate FAIL {summary}")
        for p in problems[:20]:
            print(f"  - {p}")
        return 1
    print(f"validate OK {summary}\nstaged {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
