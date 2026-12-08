"""Give a custom creature skeleton the Havok bodies vanilla creatures have.

Every vanilla creature skeleton.nif (Critter, QuadrupedB, SwimmerA) carries, as far as
checked 2026-12-07, no per-bone ragdoll, only:

  * on `COM`: a dynamic sphere with mass (motion type 2, collisionFilterInfo 520):
    the body hits and physical pushes land on;
  * on `CharacterController` (and the bumpers on bigger rigs): a capsule (motion type 0,
    collisionFilterInfo 30) the actor stands and moves with.

The mod's custom rigs (Robo-Kitten, Thornquill Rat, ...) export with none of it. This tool
copies the Critter's two physics systems out of the base-game archive (never shipped as is:
the shapes are resized) and attaches them to the same-named nodes of a custom skeleton:

  * sphere radius, its volume (4/3 pi r^3) and inertia (0.6 r^2, as the Critter's) and
    maxAllowedPenetration scale with the new radius; the body mass is set;
  * the capsule is laid nose to tail along the body, resting on the floor; its two end
    points are written in CharacterController's own node space (node rotations included:
    each stored NiNode rotation row is a local axis in parent space).

    python creature_collision.py --skeleton <export skeleton.nif> --out <staged skeleton.nif> \\
        --sphere 0.08 --capsule-radius 0.07 --length 0.34 [--mass 4] [--center-y 0]

Sizes are in the skeleton's own (model) units; the NPC height scales them in game.
Run it on the Blender export after every re-export, before packing the archive.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import nif_collision as nc  # noqa: E402  (NifFile, Node, Tagfile, ba2, sfpaths)

DONOR = "meshes/actors/critter/characterassets/skeleton.nif"
DONOR_ARCHIVES = ("Starfield - Meshes01.ba2", "Starfield - Meshes02.ba2")


def _donor() -> nc.NifFile:
    for name in DONOR_ARCHIVES:
        arc = nc.sfpaths.DATA / name
        if not arc.is_file():
            continue
        for n in nc.ba2.iter_names(arc, ("meshes/actors/critter/",)):
            if n[1] == DONOR:
                return nc.NifFile(nc.ba2.extract_one(arc, n[2], n[3], n[4]))
    raise nc.CollisionError(f"{DONOR} not found in {DONOR_ARCHIVES}")


def _node_name(nif: nc.NifFile, body: bytes) -> str:
    return nif.strings[struct.unpack_from("<I", body, 0)[0]]


def _world(nif: nc.NifFile) -> dict[str, tuple[int, np.ndarray, np.ndarray]]:
    """name -> (block index, world translation, world axes as rows)."""
    nodes = {i: nc.Node.parse(b) for i, (t, b) in enumerate(nif.blocks) if t == "NiNode"}
    parent = {c: i for i, n in nodes.items() for c in n.children if c in nodes}
    out: dict[str, tuple[int, np.ndarray, np.ndarray]] = {}

    def solve(i: int) -> tuple[np.ndarray, np.ndarray]:
        m = nodes[i].middle
        t = np.array(struct.unpack_from("<3f", m, 8))
        r = np.array(struct.unpack_from("<9f", m, 20)).reshape(3, 3)
        if i not in parent:
            return t, r
        pt, pr = solve(parent[i])
        return pt + t @ pr, r @ pr

    for i in nodes:
        t, r = solve(i)
        out[_node_name(nif, nif.blocks[i][1])] = (i, t, r)
    return out


def _item(tf: nc.Tagfile, name: str) -> tuple[int, int]:
    for ti, _fl, off, cnt in tf.items[1:]:
        if tf.type_name(ti) == name:
            return tf.data_start + off, cnt
    raise nc.CollisionError(f"donor system has no {name}")


def _half(value: float) -> bytes:
    """hkHalf16: the top 16 bits of a float32."""
    return struct.pack("<f", value)[2:]


def _shape_common(blob: bytearray, tf: nc.Tagfile, shape: str, old_r: float, new_r: float) -> None:
    base, _ = _item(tf, shape)
    struct.pack_into("<f", blob, base + 32, new_r)                         # convexRadius
    old_pen = struct.unpack("<f", b"\0\0" + blob[base + 56:base + 58])[0]
    blob[base + 56:base + 58] = _half(old_pen * new_r / old_r)             # maxAllowedPenetration


def sphere_system(donor_blob: bytes, radius: float, mass: float) -> bytes:
    tf = nc.Tagfile(donor_blob)
    blob = bytearray(donor_blob)
    base, _ = _item(tf, "hknpSphereShape")
    old_r = struct.unpack_from("<f", blob, base + 32)[0]
    _shape_common(blob, tf, "hknpSphereShape", old_r, radius)
    k = radius / old_r
    md, _ = _item(tf, "hknpRefMassDistribution")
    vol = struct.unpack_from("<f", blob, md + 32 + 12)[0]
    struct.pack_into("<f", blob, md + 32 + 12, vol * k ** 3)
    inertia = struct.unpack_from("<3f", blob, md + 32 + 32)
    struct.pack_into("<3f", blob, md + 32 + 32, *(v * k * k for v in inertia))
    body, _ = _item(tf, "hknpPhysicsSystemData::bodyCinfoWithAttachment")
    bt = next(ti for ti, *_ in tf.items[1:] if tf.type_name(ti) == "hknpPhysicsSystemData::bodyCinfoWithAttachment")
    struct.pack_into("<f", blob, body + tf.field(bt, "mass").offset, mass)
    return bytes(blob)


def capsule_system(donor_blob: bytes, radius: float, a: np.ndarray, b: np.ndarray) -> bytes:
    tf = nc.Tagfile(donor_blob)
    blob = bytearray(donor_blob)
    base, _ = _item(tf, "hknpCapsuleShape")
    old_r = struct.unpack_from("<f", blob, base + 32)[0]
    _shape_common(blob, tf, "hknpCapsuleShape", old_r, radius)
    pts, cnt = _item(tf, "hkFloat3")
    if cnt != 2:
        raise nc.CollisionError(f"capsule has {cnt} points, expected 2")
    struct.pack_into("<6f", blob, pts, *a, *b)
    return bytes(blob)


def attach(nif: nc.NifFile, node_index: int, blob: bytes) -> None:
    node = nc.Node.parse(nif.blocks[node_index][1])
    if node.collision != -1:
        raise nc.CollisionError(f"{_node_name(nif, nif.blocks[node_index][1])} already has collision")
    coll = len(nif.blocks)
    nif.blocks.append(("bhkNPCollisionObject", bytearray(struct.pack("<iHii", node_index, 0x0080, coll + 1, 0))))
    nif.blocks.append(("bhkPhysicsSystem", bytearray(struct.pack("<I", len(blob)) + blob)))
    node.collision = coll
    nif.blocks[node_index] = ("NiNode", node.encode())


def build(skeleton: bytes, *, sphere: float, cap_r: float, length: float, mass: float, center_y: float,
          axis: str = "y") -> tuple[bytes, dict]:
    nif = nc.NifFile(skeleton)
    if any(t.startswith("bhk") for t, _ in nif.blocks):
        raise nc.CollisionError("skeleton already has Havok blocks (run on a fresh export)")
    donor = _donor()
    systems = {}
    for i, (t, b) in enumerate(donor.blocks):
        if t == "bhkPhysicsSystem":
            blob = bytes(b[4:])
            kind = "sphere" if b"hknpSphereShape" in blob else "capsule"
            systems[kind] = blob
    world = _world(nif)
    for need in ("COM", "CharacterController"):
        if need not in world:
            raise nc.CollisionError(f"skeleton has no {need} node")

    attach(nif, world["COM"][0], sphere_system(systems["sphere"], sphere, mass))

    i, t, r = world["CharacterController"]
    half = max(length * 0.5 - cap_r, 0.0)
    # Lay the capsule along the body's long axis: Y (forward) for most rigs, X for the rodent rigs, whose heads
    # point down -X (Thornquill Rat, Rat Swarm, Burrowback; 2026-12-07).
    k = 1 if axis == "y" else 0
    a_w = np.array([0.0, 0.0, cap_r])
    b_w = np.array([0.0, 0.0, cap_r])
    a_w[k], b_w[k] = center_y - half, center_y + half
    a_l, b_l = (a_w - t) @ r.T, (b_w - t) @ r.T          # world -> node space (r rows: node axes in world)
    attach(nif, i, capsule_system(systems["capsule"], cap_r, a_l, b_l))

    bsx = next((b for tt, b in nif.blocks if tt == "BSXFlags"), None)
    dbsx = next((b for tt, b in donor.blocks if tt == "BSXFlags"), None)
    if bsx is not None and dbsx is not None:
        struct.pack_into("<I", bsx, 4, struct.unpack_from("<I", bsx, 4)[0] | struct.unpack_from("<I", dbsx, 4)[0])
    info = {"com": [round(float(v), 4) for v in world["COM"][1]],
            "controller": [round(float(v), 4) for v in t],
            "capsule_world": [[round(float(v), 4) for v in a_w], [round(float(v), 4) for v in b_w]],
            "capsule_node": [[round(float(v), 4) for v in a_l], [round(float(v), 4) for v in b_l]],
            "bsx": hex(struct.unpack_from("<I", bsx, 4)[0]) if bsx is not None else None}
    return nif.encode(), info


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--skeleton", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--sphere", type=float, required=True, help="hit sphere radius on COM")
    ap.add_argument("--capsule-radius", type=float, required=True)
    ap.add_argument("--length", type=float, required=True, help="body length, nose to rump")
    ap.add_argument("--mass", type=float, default=4.0)
    ap.add_argument("--center-y", type=float, default=0.0, help="body centre along the long axis")
    ap.add_argument("--axis", choices=("y", "x"), default="y", help="the body's long axis in model space")
    args = ap.parse_args(argv)
    data, info = build(args.skeleton.read_bytes(), sphere=args.sphere, cap_r=args.capsule_radius,
                       length=args.length, mass=args.mass, center_y=args.center_y, axis=args.axis)
    # Read back: both systems must parse as tagfiles again.
    back = nc.NifFile(data)
    for t, b in back.blocks:
        if t == "bhkPhysicsSystem":
            nc.Tagfile(bytes(b[4:]))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(data)
    print(f"wrote {args.out} ({len(data)} bytes): {info}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
