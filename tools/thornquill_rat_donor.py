"""Extract the vanilla QuadrupedC rig and clips the Thornquill Rat is retargeted from.

Writes <SFMAG job>/thornquill_rat/donor_quadrupedc/{animations,characterassets,mesh/quadrupedc_varmit}
from "Starfield - Animations.ba2" and "Starfield - Meshes01.ba2". Read by
SFMAG/tools/blender/_thornquill_rat_retarget.py. Nothing in Data or staging is touched.

    python ArcaneConduit/tools/thornquill_rat_donor.py
"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
import ba2  # noqa: E402

PREFIX = "meshes/actors/quadrupedc/"
WANT = ("animations/", "characterassets/", "mesh/quadrupedc_varmit/")
OUT = sfpaths.SFMAG_TOOLS.parent / "dist" / "jobs" / "thornquill_rat" / "donor_quadrupedc"


def main() -> int:
    n = 0
    for arcname in ("Starfield - Animations.ba2", "Starfield - Meshes01.ba2"):
        arc = sfpaths.DATA / arcname
        for _i, name, off, packed, unpacked in ba2.iter_names(arc, (PREFIX,)):
            rel = name[len(PREFIX):]
            if rel.startswith(WANT):
                dest = OUT / rel
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(ba2.extract_one(arc, off, packed, unpacked))
                n += 1
    print(f"extracted {n} file(s) -> {OUT}")
    return 0 if n else 1


if __name__ == "__main__":
    raise SystemExit(main())
