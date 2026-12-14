"""Put the Robo-Kitten's glow part inside its body models (Claude, 2026-12-11).

Bot test 2026-12-11: the smooth-body kitten was invisible in game. Its skin armor listed two addons for the same
race, the body (Arc_ARMA_RoboKittenBody*) and the separate glow part (Arc_ARMA_RoboKittenGlow, added 2026-12-10 by
kitten_mk_assets.py). With both listed the game drew only the glow part; a different biped slot for the glow addon
changed nothing; with the glow addon taken off the skin the body is drawn. A working multi-part creature (the
Dogs N Cats cat) is ONE model with several skinned shapes, so that is what this builds:

    1. every lit body model (the ones without _Stealth) gets the glow part's shape as a second BSGeometry with its
       own material, skin instance and bone data (copied from RoboKitten_Glow.nif), in the archive and loose;
    2. the glow addon is taken off every skin armor in the plugin (the ARMA record stays, unused).

    python ArcaneConduit/tools/kitten_glow_merge.py --base Build/RoboKitten-Packed --root Build/RoboKitten-GlowMerged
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
import sfpaths  # noqa: E402

BODY_DIR = "meshes/actors/robokitten/mesh/robokitten_body/"
GLOW_NIF = BODY_DIR + "robokitten_glow.nif"
GLOW_ARMA_EDID = b"Arc_ARMA_RoboKittenGlow\0"
PARTS = ("robokitten_thrust.nif",)   # extra part models in the body folder
SHAPE = ["NiNode", "BSGeometry", "BSXFlags", "BSLightingShaderProperty", "NiIntegerExtraData", "SkinAttach",
         "BSSkin::Instance", "BSSkin::BoneData"]


def i32(v: int) -> bytes:
    return struct.pack("<i", v)


def merge(body: bytes, glow: bytes) -> bytes:
    import nif_collision as nc

    dst, src = nc.NifFile(body), nc.NifFile(glow)
    # A fitted body may already carry the hidden equipment. Its original blocks stay first.
    if [t for t, _ in dst.blocks[:len(SHAPE)]] != SHAPE or "RoboKitten_Glow" in dst.strings:
        raise ValueError("Unexpected body layout or glow already merged")
    for nif in (src,):
        if [t for t, _ in nif.blocks] != SHAPE:
            raise ValueError(f"unexpected block layout: {[t for t, _ in nif.blocks]}")

    def named(block: bytes, name: str | None = None) -> bytearray:
        """The block with its leading name index pointing at the same string in dst."""
        text = name if name is not None else src.strings[struct.unpack_from("<i", block, 0)[0]]
        return bytearray(i32(dst.string(text)) + bytes(block[4:]))

    def push(kind: str, data) -> int:
        dst.blocks.append((kind, bytearray(data)))
        return len(dst.blocks) - 1

    shader = push("BSLightingShaderProperty", named(src.blocks[3][1]))
    mat_id = push("NiIntegerExtraData", named(src.blocks[4][1]))
    attach = push("SkinAttach", named(src.blocks[5][1]))
    data = push("BSSkin::BoneData", src.blocks[7][1])
    inst = bytearray(src.blocks[6][1])
    if struct.unpack_from("<i", inst, 4)[0] != 7:
        raise ValueError("skin instance does not name block 7 as its bone data")
    struct.pack_into("<i", inst, 4, data)
    inst = push("BSSkin::Instance", inst)
    geo = named(src.blocks[1][1], "RoboKitten_Glow")
    if struct.unpack_from("<ii", geo, 8) != (4, 5):
        raise ValueError("geometry extra-data refs are not (4, 5)")
    struct.pack_into("<ii", geo, 8, mat_id, attach)
    old = i32(6) + i32(3) + i32(-1)
    if bytes(geo).count(old) != 1:
        raise ValueError("geometry skin / shader refs not found once")
    geo = bytearray(bytes(geo).replace(old, i32(inst) + i32(shader) + i32(-1)))
    shape = push("BSGeometry", geo)
    root = nc.Node.parse(dst.blocks[0][1])
    root.children.append(shape)
    dst.blocks[0] = ("NiNode", root.encode())
    return dst.encode()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--base", type=Path, required=True)
    ap.add_argument("--root", type=Path, required=True)
    args = ap.parse_args()
    import ba2_pack
    import material_links as ml
    import nif_collision as nc
    import patch_record as pr
    import sfplugin

    base, mod = args.base.resolve() / "Mod", args.root.resolve() / "Mod"
    if mod.exists():
        shutil.rmtree(mod)
    shutil.copytree(base, mod)
    arc = next(p for p in mod.iterdir() if p.name.lower().endswith("- main.ba2"))
    entries = ba2_pack.read(arc)
    bank = {k.lower().replace("\\", "/"): v for k, v in entries}
    glow = bank[GLOW_NIF]
    out, done = [], []
    for name, blob in entries:
        key = name.lower().replace("\\", "/")
        # part models that live beside the body (the thrust cones, 2026-12-12) are not bodies: kitten_part_merge.py
        if (key.startswith(BODY_DIR) and key.endswith(".nif") and key != GLOW_NIF and "_stealth" not in key
                and not key.endswith(PARTS)):
            blob = merge(blob, glow)
            nif = nc.NifFile(blob)
            ids = {struct.unpack_from("<I", b, 4)[0] for t, b in nif.blocks if t == "NiIntegerExtraData"}
            if ids != {ml.material_id(s) for s in ml.Nif(blob).materials()}:
                raise ValueError(f"{key}: material ids do not match the material paths")
            loose = mod / key
            if loose.is_file():
                loose.write_bytes(blob)
            done.append(Path(key).name)
        out.append((name, blob))
    ba2_pack.write(out, arc)
    print(f"glow shape added to: {', '.join(done)}; archive check: {ba2_pack.check(arc) or 'ok'}")

    plugin = next(p for p in mod.iterdir() if p.name.lower() == "arcaneconduit_robokitten.esm")
    glow_id = {}

    def find(sig: bytes, form_id: int, body: bytes):
        if sig == b"ARMA" and GLOW_ARMA_EDID in body:
            glow_id["id"] = form_id
        return None

    pr.rewrite(plugin.read_bytes(), find)

    def edit(sig: bytes, _form_id: int, body: bytes):
        if sig != b"ARMO" or "id" not in glow_id:
            return None
        keep, dropped = [], 0
        for tag, s, e in pr._subs(body):
            if tag == b"MODL" and e - s == 10 and struct.unpack_from("<I", body, s + 6)[0] == glow_id["id"]:
                if keep and keep[-1][0] == b"INDX":
                    keep.pop()
                dropped += 1
                continue
            keep.append((tag, s, e))
        return (b"".join(body[s:e] for _t, s, e in keep), ["glow addon off the skin"]) if dropped else None

    data, changed = pr.rewrite(plugin.read_bytes(), edit)
    plugin.write_bytes(data)
    ok = all(s.startswith("[walked") for s in sfplugin.validate_plugin(plugin))
    print(f"plugin: glow addon removed from {len(changed)} skin(s); validate {'ok' if ok else 'FAILED'}")
    return 0 if done and ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
