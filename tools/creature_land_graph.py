"""Move custom creatures off the vanilla swimmer graph onto a land donor (2026-12-07).

These races ran Creature_Wrapping_SwimmerA.agx (SwimmerA clips retargeted onto their rigs) and so had no
ground locomotion: the engine path never moved them. Each one is put on the vanilla graph of a land body like
its own, as the Thornquill Rat already is:

    RatSwarm, Burrowback   <- QuadrupedC (Creature_NonStrafing.agx)   clips: _thornquill_rat_retarget.py
    Mycohydra, BoneGarden  <- HexapodA   (Creature_Strafing.agx)      clips: ... --profile hexapod

Per creature this stages, under Build/Data:
    Meshes/Actors/<X>/Animations/**     the retargeted clips (+ the donor's .afx), the whole folder
    Meshes/AnimTextData/Tables/Graphs/<X>_Root.agx
                                        vanilla Creature_Root.agx with the donor's folder renamed to the creature's
Then: install those, move the creature's old swimmer clips out of Data (--retire-old), and run
anim_textdata.py --stage (it finds the donor from the renamed root, re-keys the donor's animation data and
writes the race SGNM/SAPT/SRAF of the donor's graph).

    python ArcaneConduit/tools/creature_land_graph.py [--only RatSwarm,Burrowback] [--retire-old]
"""
from __future__ import annotations

import argparse
import shutil
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path.insert(0, str(ROOT))
import sfpaths  # noqa: E402

sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
import ba2  # noqa: E402

JOBS = sfpaths.SFMAG_TOOLS.parent / "dist" / "jobs"
CREATURES = {
    # actor: (donor animation folder, retarget output)
    "RatSwarm": ("Actors\\QuadrupedC\\Animations", JOBS / "ratswarm" / "sgb_export_quadc"),
    "Burrowback": ("Actors\\QuadrupedC\\Animations", JOBS / "burrowback" / "sgb_export_quadc"),
    "Mycohydra": ("Actors\\HexapodA\\Animations", JOBS / "mycohydra" / "sgb_export_hexa"),
    "BoneGarden": ("Actors\\HexapodA\\Animations", JOBS / "bonegarden" / "sgb_export_hexa"),
}
VANILLA_ROOT = "meshes/animtextdata/tables/graphs/creature_root.agx"


def vanilla_root() -> bytes:
    arc = sfpaths.DATA / "Starfield - Animations.ba2"
    for _i, name, off, packed, unpacked in ba2.iter_names(arc, (VANILLA_ROOT,)):
        if name == VANILLA_ROOT:
            return ba2.extract_one(arc, off, packed, unpacked)
    raise SystemExit(f"{VANILLA_ROOT} not in {arc}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", default="")
    ap.add_argument("--retire-old", action="store_true",
                    help="move Data/Meshes/Actors/<X>/Animations (the swimmer clips) to Backup/ before installing")
    args = ap.parse_args()
    only = {s.strip().lower() for s in args.only.split(",") if s.strip()}
    van = vanilla_root()
    stage = sfpaths.GAME_ROOT / "Build" / "Data"
    stamp = time.strftime("%Y%m%d-%H%M%S")
    for actor, (donor, src) in CREATURES.items():
        if only and actor.lower() not in only:
            continue
        clips = src / "Meshes" / "Actors" / actor / "Animations"
        n = len(list(clips.rglob("*.af"))) if clips.is_dir() else 0
        if n == 0:
            print(f"{actor}: no retargeted clips in {clips}; skipped", file=sys.stderr)
            continue
        if van.count(donor.encode()) != 2:
            print(f"{actor}: vanilla Creature_Root names {donor} {van.count(donor.encode())} times, expected 2", file=sys.stderr)
            return 1
        graph = van.replace(donor.encode(), f"Actors\\{actor}\\Animations".encode()).replace(b"Creature_Root", f"{actor}_Root".encode())
        gdest = stage / "Meshes" / "AnimTextData" / "Tables" / "Graphs" / f"{actor}_Root.agx"
        gdest.parent.mkdir(parents=True, exist_ok=True)
        gdest.write_bytes(graph)
        adest = stage / "Meshes" / "Actors" / actor / "Animations"
        if adest.exists():
            shutil.rmtree(adest)
        shutil.copytree(clips, adest)
        print(f"{actor}: {n} clips from {donor.split(chr(92))[1]} -> {adest}; root {gdest.name}")
        if args.retire_old:
            old = sfpaths.DATA / "Meshes" / "Actors" / actor / "Animations"
            if old.is_dir():
                to = sfpaths.GAME_ROOT / "Backup" / f"swimmer-clips-{stamp}" / actor / "Animations"
                to.parent.mkdir(parents=True, exist_ok=True)
                shutil.move(str(old), str(to))
                print(f"  old clips moved to {to}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
