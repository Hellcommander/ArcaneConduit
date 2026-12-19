"""Give a creature skeleton a FlyOffset node, so the DLL can lift its body (creature flight).

Creature flight (2026-12-15, user design): flyers keep walking the ground below them (navmesh AI and
character controller unchanged). Only the visible body rises, by a height the DLL writes into a
non-animated node between the skeleton root and its first bone:

    <rig root>  ->  FlyOffset  ->  Root -> COM -> ...

Animation drives Root and everything under it by name, so a node above Root is never overwritten.
The node is appended as a new block, so no existing block index shifts. Idempotent.

    python fly_offset.py --plan FogWisp            # show the root and what would change
    python fly_offset.py --stage FogWisp           # patch Build/Data/Meshes/Actors/FogWisp/CharacterAssets/skeleton.nif

The source is the installed loose pack source (Data/Meshes/Actors/<X>/CharacterAssets/skeleton.nif) unless
Build already holds one. After staging: install that skeleton loose (it is the pack source; loose skeletons
do not load in game), re-pack with `anim_textdata.py --stage`, and install the archive.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

sys.path.insert(0, str(HERE))
from nif_collision import IDENTITY_NODE, NifFile, Node  # noqa: E402

NODE = "FlyOffset"
FIRST_BONE = "Root"


def name_of(nif: NifFile, body: bytes) -> str:
    (i,) = struct.unpack_from("<i", body, 0)
    return nif.strings[i] if 0 <= i < len(nif.strings) else ""


def find(nif: NifFile, name: str) -> int | None:
    return next((i for i, (t, b) in enumerate(nif.blocks) if t == "NiNode" and name_of(nif, b) == name), None)


def insert(nif: NifFile) -> str:
    if nif.blocks[0][0] != "NiNode":
        raise SystemExit("first block is not a NiNode")
    if find(nif, NODE) is not None:
        return "already has FlyOffset"
    root = Node.parse(nif.blocks[0][1])
    bone = find(nif, FIRST_BONE)
    if bone is None or bone not in root.children:
        raise SystemExit(f"no '{FIRST_BONE}' bone directly under the rig root ({name_of(nif, nif.blocks[0][1])})")
    node = len(nif.blocks)
    name = struct.pack("<I", nif.string(NODE))
    # name | no extra data | identity middle | no collision | one child: Root
    nif.blocks.append(("NiNode", bytearray(name + struct.pack("<I", 0) + IDENTITY_NODE[:60]
                                           + struct.pack("<iI", -1, 1) + struct.pack("<i", bone))))
    root.children = [node if c == bone else c for c in root.children]
    nif.blocks[0] = ("NiNode", root.encode())
    return f"inserted FlyOffset (block {node}) above '{FIRST_BONE}' (block {bone})"


def paths(folder: str) -> tuple[Path, Path]:
    rel = Path("Meshes") / "Actors" / folder / "CharacterAssets" / "skeleton.nif"
    staged = sfpaths.STAGE / rel
    installed = sfpaths.DATA / rel
    return (staged if staged.is_file() else installed), staged


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("folders", nargs="+", help="Actors\\<X> folder names, e.g. FogWisp")
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--plan", action="store_true")
    mode.add_argument("--stage", action="store_true")
    args = ap.parse_args(argv)
    for folder in args.folders:
        src, dst = paths(folder)
        if not src.is_file():
            print(f"{folder}: no skeleton at {src}")
            continue
        nif = NifFile(src.read_bytes())
        result = insert(nif)
        data = nif.encode()
        # Round-trip check: the patched file parses and the node sits where it should.
        check = NifFile(data)
        fly = find(check, NODE)
        ok = fly is not None and fly in Node.parse(check.blocks[0][1]).children
        print(f"{folder}: {result}; {'verified' if ok else 'CHECK FAILED'} ({src})")
        if args.stage and ok and result.startswith("inserted"):
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.write_bytes(data)
            print(f"  staged {dst}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
