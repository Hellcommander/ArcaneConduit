"""Stage "ArcaneConduit - Textures.ba2" from the mod's loose textures.

The game does not use this mod's loose DDS files: with them loose, every
model rendered as bare mirror chrome; with the same files in the plugin's
texture archive the materials show (checked in game 2026-12-04, ship yard of
ArcCELLTestRange). Loose NIFs behave the same way and go into
"ArcaneConduit - Main.ba2" (anim_textdata.py). The .mat files stay loose:
packing them changed nothing.

The loose files under Data\\Textures stay where they are: they are the
source this archive is built from. A new or changed texture shows in game
only after this is run again and installed.

    python pack_textures.py --plan
    python pack_textures.py --stage
    python pack_textures.py --stage --archive "ArcaneConduit_RoboKitten - Textures.ba2" --root RoboKitten

A companion plugin's archive passes its own --archive and --root folders.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

ARCHIVE = "ArcaneConduit - Textures.ba2"
# Folders under Data\Textures that belong to ArcaneConduit.esm. Actors holds the
# mod's creature bodies only (the base game ships no loose textures).
ROOTS = ("ArcaneConduit", "Actors", "CombatShields")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true", help="count the files; write nothing")
    ap.add_argument("--stage", action="store_true", help="build the archive in Build/Data")
    ap.add_argument("--archive", default=ARCHIVE, help=f"archive name (default {ARCHIVE!r})")
    ap.add_argument("--root", action="append", default=[], help="folder under Data/Textures (repeatable; default: %s)" % ", ".join(ROOTS))
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    folders = [sfpaths.DATA / "Textures" / r for r in (args.root or ROOTS) if (sfpaths.DATA / "Textures" / r).is_dir()]
    total = 0
    for folder in folders:
        files = [f for f in folder.rglob("*.dds") if f.is_file()]
        size = sum(f.stat().st_size for f in files)
        total += size
        print(f"  Textures\\{folder.name}: {len(files)} file(s), {size / 2**20:.0f} MiB")
    if not total:
        raise SystemExit("no loose textures found")
    if not args.stage:
        return 0

    archive2 = sfpaths.GAME_ROOT / "Tools" / "Archive2" / "Archive2.exe"
    dest = sfpaths.STAGE / args.archive
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.unlink(missing_ok=True)
    # Archive2 wants absolute paths (a relative one fails with "Invalid URI").
    done = subprocess.run(
        [str(archive2), ",".join(str(f) for f in folders), f"-c={dest}", f"-r={sfpaths.DATA}", "-f=DDS"],
        capture_output=True, text=True, check=False)
    if not dest.is_file():
        raise SystemExit(f"Archive2 failed ({done.returncode}): {done.stdout[-800:]}{done.stderr[-800:]}")
    print(f"staged {dest} ({dest.stat().st_size / 2**20:.0f} MiB)")
    print(f"install (game closed): python tools/install_build.py --only \"{args.archive}\" --apply")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
