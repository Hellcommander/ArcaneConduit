"""Run creature_collision.py on every ArcaneConduit custom creature skeleton that has no Havok bodies.

2026-12-07: all nine custom skeletons in "ArcaneConduit - Main.ba2" shipped with no physics system (no character
controller capsule, no COM hit sphere); only the Robo-Kitten's had one. Without a controller the engine cannot move
the actor: PathToReference builds a path and then waits forever (Thornquill Rat, pathing_probe_lodge_calm).

Sizes are model units, read off each skeleton's bone spans (creature_collision_batch --plan prints them).
The rodent rigs face -X, so their capsule lies along X.

    python creature_collision_batch.py            # stage Build/Data/Meshes/Actors/<X>/CharacterAssets/skeleton.nif
then install those loose, re-pack with anim_textdata.py --stage, install the archive.
"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

sys.path.insert(0, str(HERE))
import creature_collision as cc  # noqa: E402

# folder: (sphere r, capsule r, length, mass, centre along axis, axis)
SIZES = {
    "ThornquillRat": (0.08, 0.06, 0.40, 3.0, -0.035, "x"),
    "RatSwarm": (0.08, 0.06, 0.40, 3.0, -0.03, "x"),
    "Burrowback": (1.0, 0.8, 4.0, 400.0, -0.4, "x"),
    "Mycohydra": (0.35, 0.3, 1.4, 60.0, 0.06, "y"),
    "BoneGarden": (0.35, 0.3, 0.9, 60.0, 0.16, "y"),
    "FogWisp": (0.35, 0.3, 0.9, 20.0, -0.23, "y"),
    "Hydromeycel": (0.6, 0.5, 1.4, 150.0, -0.15, "y"),
    "Myconidra": (0.5, 0.4, 1.6, 150.0, 1.0, "y"),
    "MagitechMech": (0.7, 0.5, 1.2, 300.0, -0.4, "y"),
}


def main() -> int:
    bad = 0
    for folder, (sphere, cap_r, length, mass, centre, axis) in SIZES.items():
        rel = Path("Meshes", "Actors", folder, "CharacterAssets", "skeleton.nif")
        src = sfpaths.DATA / rel
        if not src.is_file():
            print(f"{folder}: no loose {rel}")
            bad += 1
            continue
        try:
            data, info = cc.build(src.read_bytes(), sphere=sphere, cap_r=cap_r, length=length, mass=mass,
                                  center_y=centre, axis=axis)
        except Exception as e:  # noqa: BLE001
            print(f"{folder}: {e}")
            bad += 1
            continue
        back = cc.nc.NifFile(data)
        for t, b in back.blocks:
            if t == "bhkPhysicsSystem":
                cc.nc.Tagfile(bytes(b[4:]))
        out = sfpaths.STAGE / rel
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(data)
        print(f"{folder}: staged {out} ({len(data)} bytes) capsule {info['capsule_world']}")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
