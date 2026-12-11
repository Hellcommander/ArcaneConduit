"""Add the Robo-Kitten's tail vision sensor nodes to its skeleton.nif (design: docs/ROBO_KITTEN.md, "Tail vision sensors").

The sensors are plain NiNodes (with the sgoKeep marker the other skeleton nodes carry) parented under the tail
bones, so they follow the animated tail without being rig bones: the rig and every animation clip stay exactly as
they are (adding rig bones would need all kitten clips re-exported). Each sensor also gets a P- connect point, the
convention Astra's attachment sockets use, so equipment (tail armor, sensor lights) can snap to it.

    Sensor_Tail_01..03  under Tail_01..03, wide short-range ring (raised slightly off the segment)
    Sensor_TailTip      under Mount_TailTip (the tip socket), the narrow long-range "eye"; +Y is the view axis

Reads the installed Data skeleton.nif, writes Build/Data/... (install with tools/install_build.py, then repack the
kitten archive with anim_textdata.py; a loose skeleton.nif is never read by the game).

    python -B ArcaneConduit/tools/kitten_tail_sensors.py [--plan]
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(HERE), str(ROOT / "SFMAG" / "tools"), str(ROOT)]
import sfpaths  # noqa: E402
import nif_collision as nc  # noqa: E402
import creature_scaffold as cs  # noqa: E402

REL = Path("Meshes/Actors/RoboKitten/CharacterAssets/skeleton.nif")
# name, parent node, local offset in metres (parent space)
SENSORS = [
    ("Sensor_Tail_01", "Tail_01", (0.0, 0.0, 0.012)),
    ("Sensor_Tail_02", "Tail_02", (0.0, 0.0, 0.010)),
    ("Sensor_Tail_03", "Tail_03", (0.0, 0.0, 0.008)),
    ("Sensor_TailTip", "Mount_TailTip", (0.0, 0.010, 0.0)),
]


def add_sensors(data: bytes) -> tuple[bytes, list[str]]:
    nif = nc.NifFile(data)
    nodes = cs._names(nif)
    keep = nif.string("sgoKeep")
    added = []
    for name, parent, offset in SENSORS:
        if name in nodes:
            continue
        if parent not in nodes:
            raise SystemExit(f"skeleton has no {parent} node for {name}")
        ex = len(nif.blocks)
        nif.blocks.append(("NiStringExtraData", bytearray(struct.pack("<II", keep, keep))))
        idx = len(nif.blocks)
        node = nc.Node(struct.pack("<I", nif.string(name)), [ex], nc.IDENTITY_NODE, -1, [])
        nif.blocks.append(("NiNode", node.encode()))
        cs._set_transform(nif, idx, np.array(offset, dtype=float), np.eye(3))
        pi = nodes[parent]
        p = nc.Node.parse(nif.blocks[pi][1])
        p.children.append(idx)
        nif.blocks[pi] = ("NiNode", p.encode())
        nodes[name] = idx
        added.append(name)
    if added:
        cp = next((i for i, (k, _b) in enumerate(nif.blocks) if k == "BSConnectPoint::Parents"), None)
        if cp is None:
            raise SystemExit("skeleton has no BSConnectPoint::Parents block (run the scaffold/equipment build first)")
        blob = bytearray(nif.blocks[cp][1])
        count = struct.unpack_from("<I", blob, 4)[0]
        struct.pack_into("<I", blob, 4, count + len(added))
        for name in added:
            for s in (name, "P-" + name):
                b = s.encode()
                blob += struct.pack("<I", len(b)) + b
            blob += struct.pack("<8f", 1, 0, 0, 0, 0, 0, 0, 1)
        nif.blocks[cp] = ("BSConnectPoint::Parents", blob)
    out = nif.encode()
    # verify: re-parse, every sensor is a child of its parent, Havok blocks untouched
    check = nc.NifFile(out)
    names = cs._names(check)
    for name, parent, _o in SENSORS:
        assert names[name] in nc.Node.parse(check.blocks[names[parent]][1]).children, name
    src = nc.NifFile(data)
    for i, (k, b) in enumerate(src.blocks):
        if k.startswith("bhk"):
            assert check.blocks[i] == (k, b), k
    return out, added


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    args = ap.parse_args(argv)
    src = sfpaths.DATA / REL
    out, added = add_sensors(src.read_bytes())
    print(f"{src}: adding {added or 'nothing (sensors already present)'}")
    if args.plan or not added:
        return 0
    dst = sfpaths.STAGE / REL
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_bytes(out)
    print(f"staged {dst}")
    print("next: python tools/install_build.py --only Meshes/Actors/RoboKitten/CharacterAssets/skeleton.nif --apply, "
          "then repack the kitten archive (anim_textdata.py --stage --source Data/ArcaneConduit_RoboKitten.esm "
          "--archive \"ArcaneConduit_RoboKitten - Main.ba2\" --no-models)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
