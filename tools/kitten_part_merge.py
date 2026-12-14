"""Merge every shape of a Robo-Kitten part model into its lit body models (Claude, 2026-12-12).

kitten_glow_merge.py puts the one-shape glow part inside the body (a multi-part creature is ONE model with several
skinned shapes; a second armor addon is not drawn). This does the same for a part with any number of shapes, e.g.
the failsafe thrust cones (RoboKitten_Thrust.nif from SFMAG/tools/blender/_robo_kitten_thrust.py: shapes
RoboKitten_ThrustL / RoboKitten_ThrustR, hidden by default with NiAVObject flag 0x1; MadScience shows them while
the failsafe moves the kitten). Each shape keeps its own shader, material id, skin attach, skin instance and bone
data; its node flags are copied unchanged. Body models named *_stealth are left alone.

    python ArcaneConduit/tools/kitten_part_merge.py --base Build/RoboKitten-X --root Build/RoboKitten-Y \
        --part robokitten_thrust.nif
"""
from __future__ import annotations

import argparse
import shutil
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(HERE), str(ROOT / "SFMAG" / "tools"), str(ROOT)]

BODY_DIR = "meshes/actors/robokitten/mesh/robokitten_body/"
SKIP = ("robokitten_glow.nif",)


def i32(v: int) -> bytes:
    return struct.pack("<i", v)


def merge(body: bytes, part: bytes) -> tuple[bytes, list[str]]:
    import nif_collision as nc

    dst, src = nc.NifFile(body), nc.NifFile(part)
    kinds = [t for t, _ in src.blocks]
    skins = [i for i, t in enumerate(kinds) if t == "BSSkin::Instance"]
    shaders = [i for i, t in enumerate(kinds) if t == "BSLightingShaderProperty"]
    root_dst = nc.Node.parse(dst.blocks[0][1])
    root_src = nc.Node.parse(src.blocks[0][1])
    have = {dst.strings[struct.unpack_from("<i", b, 0)[0]] for t, b in dst.blocks if t == "BSGeometry"}

    def named(block: bytes) -> bytearray:
        text = src.strings[struct.unpack_from("<i", block, 0)[0]]
        return bytearray(i32(dst.string(text)) + bytes(block[4:]))

    def push(kind: str, data) -> int:
        dst.blocks.append((kind, bytearray(data)))
        return len(dst.blocks) - 1

    added = []
    for g in root_src.children:
        if kinds[g] != "BSGeometry":
            continue
        geo_src = src.blocks[g][1]
        name = src.strings[struct.unpack_from("<i", geo_src, 0)[0]]
        if name in have:
            raise ValueError(f"body already has a shape named {name}")
        mat_i, attach_i = struct.unpack_from("<ii", geo_src, 8)
        pairs = [(s, h) for s in skins for h in shaders if bytes(geo_src).count(i32(s) + i32(h) + i32(-1)) == 1]
        if len(pairs) != 1:
            raise ValueError(f"{name}: skin / shader refs not found once ({pairs})")
        skin_i, shader_i = pairs[0]
        bone_i = struct.unpack_from("<i", src.blocks[skin_i][1], 4)[0]
        shader = push("BSLightingShaderProperty", named(src.blocks[shader_i][1]))
        mat_id = push("NiIntegerExtraData", named(src.blocks[mat_i][1]))
        attach = push("SkinAttach", named(src.blocks[attach_i][1]))
        data = push("BSSkin::BoneData", src.blocks[bone_i][1])
        inst = bytearray(src.blocks[skin_i][1])
        struct.pack_into("<i", inst, 4, data)
        inst = push("BSSkin::Instance", inst)
        geo = named(geo_src)
        struct.pack_into("<ii", geo, 8, mat_id, attach)
        geo = bytearray(bytes(geo).replace(i32(skin_i) + i32(shader_i) + i32(-1), i32(inst) + i32(shader) + i32(-1)))
        root_dst.children.append(push("BSGeometry", geo))
        added.append(name)
    dst.blocks[0] = ("NiNode", root_dst.encode())
    return dst.encode(), added


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--base", type=Path, required=True)
    ap.add_argument("--root", type=Path, required=True)
    ap.add_argument("--part", required=True, help="part model file name in the body folder, e.g. robokitten_thrust.nif")
    args = ap.parse_args()
    import ba2_pack
    import material_links as ml
    import nif_collision as nc

    base, mod = args.base.resolve() / "Mod", args.root.resolve() / "Mod"
    if mod.exists():
        shutil.rmtree(mod)
    shutil.copytree(base, mod)
    arc = next(p for p in mod.iterdir() if p.name.lower().endswith("- main.ba2"))
    entries = ba2_pack.read(arc)
    bank = {k.lower().replace("\\", "/"): v for k, v in entries}
    part_key = BODY_DIR + args.part.lower()
    if part_key not in bank:
        print(f"{part_key} is not in {arc.name}", file=sys.stderr)
        return 1
    part = bank[part_key]
    out, done = [], []
    for name, blob in entries:
        key = name.lower().replace("\\", "/")
        if (key.startswith(BODY_DIR) and key.endswith(".nif") and key != part_key
                and not key.endswith(SKIP) and "_stealth" not in key):
            blob, added = merge(blob, part)
            nif = nc.NifFile(blob)
            ids = {struct.unpack_from("<I", b, 4)[0] for t, b in nif.blocks if t == "NiIntegerExtraData"}
            if ids != {ml.material_id(s) for s in ml.Nif(blob).materials()}:
                raise ValueError(f"{key}: material ids do not match the material paths")
            loose = mod / key
            if loose.is_file():
                loose.write_bytes(blob)
            done.append(f"{Path(key).name} (+{', '.join(added)})")
        out.append((name, blob))
    ba2_pack.write(out, arc)
    print(f"part {args.part} merged into: {'; '.join(done) or 'nothing'}; archive check: {ba2_pack.check(arc) or 'ok'}")
    return 0 if done else 1


if __name__ == "__main__":
    raise SystemExit(main())
