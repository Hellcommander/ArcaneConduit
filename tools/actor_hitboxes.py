r"""Give a creature skeleton per-bone hit bodies shaped like its own mesh.

Vanilla creature skeletons (Critter, QuadrupedA-C, ...) carry one keyframed sphere on COM
(layer 8, collisionFilterInfo 0x208) plus the CharacterController capsule. That sphere is the
only thing a shot can hit, so a big creature's limbs, wings and tails are see-through to
projectiles. Human skeletons instead have one keyframed body per bone (bhkRagdollSystem, 20
bodies): each body sits at its bone node through a bhkNPCollisionObject, with its shape given in
that bone's local space (body position 0, orientation identity).

This tool does the same for a custom rig, without a ragdoll:

  1. read the creature's body NIF(s): bone names (SkinAttach), skin->bone transforms
     (BSSkin::BoneData) and the skinned .mesh (positions + bone weights);
  2. give every vertex to its heaviest bone and build one convex hull per bone, in that bone's
     space, from the vertices it owns (a bone with too few is skipped);
  3. write all hulls as keyframed bodies of one bhkPhysicsSystem (motion type, layer, motion
     properties and material copied from the skeleton's own COM body; types from the base-game
     collision template), and hang a bhkNPCollisionObject on each bone node.

  4. size the movement capsules (CharacterController, CharacterBumper, AlwaysOnCharacterBumper) from the
     same mesh: upright over the top-down footprint, radius = circle of the footprint's area, floor to top
     of the mesh, bumpers at vanilla's ratios. Copied donor capsules (a quadruped's lying bumper scaled up)
     made 7.8 m invisible walls on the Elin golem (user report 2026-12-14). --keep-movement skips this.

The COM sphere stays as it is.

    python ArcaneConduit/tools/actor_hitboxes.py --skeleton <skeleton.nif> --body <body.nif> [--body ...] \
        --meshes <folder or BA2 holding geometries\...> --out <new skeleton.nif> [--report]

Rigs shared by several bodies get the hulls of every --body given (each bone's hull covers all of them).
Untested in game until the bot/hand check: whether creature hits register on these bodies.
"""
from __future__ import annotations

import argparse
import json
import re
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import nif_collision as nc  # noqa: E402
import ba2_pack  # noqa: E402

TYPE_TEMPLATE = "meshes/setdressing/datapad01.nif"   # base-game dynamic body: convex shape + motion + mass types
MIN_VERTS = 12          # fewer vertices than this on a bone: no body of its own
SKIP_NODES = {"COM", "CharacterController", "CharacterBumper", "AlwaysOnCharacterBumper"}


# --------------------------------------------------------------------------- body NIF

def _blocks(nif: nc.NifFile, kind: str) -> list[bytes]:
    return [bytes(b) for t, b in nif.blocks if t == kind]


def _skin_names(b: bytes) -> list[str]:
    _name, count = struct.unpack_from("<iI", b, 0)
    out, p = [], 8
    for _ in range(count):
        (n,) = struct.unpack_from("<I", b, p)
        out.append(b[p + 4:p + 4 + n].decode("latin1"))
        p += 4 + n
    return out


def _bone_xf(b: bytes) -> list[tuple[np.ndarray, np.ndarray, float]]:
    (n,) = struct.unpack_from("<I", b, 0)
    out = []
    for i in range(n):
        o = 4 + i * 68 + 16                                # NiBound (centre, radius) first
        rot = np.array(struct.unpack_from("<9f", b, o), float).reshape(3, 3)
        tr = np.array(struct.unpack_from("<3f", b, o + 36), float)
        (sc,) = struct.unpack_from("<f", b, o + 48)
        out.append((rot, tr, sc))
    return out


def skin_bones(nif: nc.NifFile, shape: int = 0) -> list[str]:
    raw = _blocks(nif, "SkinAttach")
    if not raw:
        raise nc.CollisionError("body NIF has no SkinAttach (not skinned?)")
    return _skin_names(raw[shape])


def bone_data(nif: nc.NifFile, shape: int = 0) -> list[tuple[np.ndarray, np.ndarray, float]]:
    """Per bone: (rotation 3x3, translation, scale) of the skin -> bone transform."""
    return _bone_xf(_blocks(nif, "BSSkin::BoneData")[shape])


def shapes(nif: nc.NifFile) -> list[tuple[list[str], list, str]]:
    """Every skinned shape: (bone names, skin->bone transforms, LOD0 .mesh path), in block order.

    A multi-material body has one BSGeometry per material, each with its own SkinAttach and BoneData
    (export order); they are paired by position and checked for equal counts."""
    names = [_skin_names(b) for b in _blocks(nif, "SkinAttach")]
    xfs = [_bone_xf(b) for b in _blocks(nif, "BSSkin::BoneData")]
    paths = mesh_paths(nif)
    if not (len(names) == len(xfs) == len(paths)):
        raise nc.CollisionError(f"shape count mismatch: {len(names)} SkinAttach, {len(xfs)} BoneData, {len(paths)} meshes")
    for n, x in zip(names, xfs):
        if len(n) != len(x):
            raise nc.CollisionError("SkinAttach and BoneData bone counts differ")
    return list(zip(names, xfs, paths))


def mesh_paths(nif: nc.NifFile) -> list[str]:
    out = []
    for kind, body in nif.blocks:
        if kind == "BSGeometry":
            m = re.search(rb"([0-9a-f]{20})[^0-9a-f]([0-9a-f]{20})", bytes(body))
            if m:
                out.append(f"geometries\\{m.group(1).decode()}\\{m.group(2).decode()}.mesh")
    return out


def read_skinned_mesh(buf: bytes) -> tuple[np.ndarray, np.ndarray]:
    """(positions (n,3), dominant bone index per vertex) of a Starfield .mesh."""
    (nidx,) = struct.unpack_from("<I", buf, 4)
    off = 8 + 2 * nidx
    scale, wpv, count = struct.unpack_from("<fII", buf, off)
    off += 12
    pos = np.frombuffer(buf, "<i2", 3 * count, off).astype(np.float64).reshape(-1, 3) * (scale / 32767.0)
    off += 6 * count
    for per in (4, 4, 4, 4, 4):                            # uv1, uv2, colours, normals, tangents
        (k,) = struct.unpack_from("<I", buf, off)
        off += 4 + per * k
    (nw,) = struct.unpack_from("<I", buf, off)
    off += 4
    if wpv == 0 or nw != wpv * count:
        raise nc.CollisionError(f"mesh has no usable weights (wpv {wpv}, {nw} entries)")
    w = np.frombuffer(buf, "<u2", 2 * nw, off).reshape(count, wpv, 2)
    dom = w[:, :, 0][np.arange(count), np.argmax(w[:, :, 1], axis=1)]
    return pos, dom.astype(int)


class Assets:
    """Geometry lookup: a loose folder (Data-like) or a BA2."""

    def __init__(self, where: list[Path]):
        self.loose: list[Path] = []
        self.packed: dict[str, bytes] = {}
        for p in where:
            if p.suffix.lower() == ".ba2":
                for n, d in ba2_pack.read(p):
                    self.packed[n.replace("/", "\\").lower()] = d
            else:
                self.loose.append(p)

    def get(self, rel: str) -> bytes:
        k = rel.replace("/", "\\").lower()
        if k in self.packed:
            return self.packed[k]
        for root in self.loose:
            f = root / rel.replace("\\", "/")
            if f.is_file():
                return f.read_bytes()
        raise nc.CollisionError(f"{rel} not found")


def bone_points(body: nc.NifFile, assets: Assets) -> dict[str, np.ndarray]:
    """Vertices of the body (every shape) in each bone's own space, grouped by dominant bone."""
    out: dict[str, list[np.ndarray]] = {}
    for names, xf, rel in shapes(body):
        pos, dom = read_skinned_mesh(assets.get(rel))
        if dom.size and dom.max() >= len(names):
            raise nc.CollisionError(f"{rel}: weights name bone {dom.max()} of {len(names)}")
        for bi, name in enumerate(names):
            sel = pos[dom == bi]
            if not len(sel):
                continue
            rot, tr, sc = xf[bi]
            local = (sel @ rot) * sc + tr                  # stored rows: checked to 0 mm against skeleton.nif
            out.setdefault(name, []).append(local)
    return {k: np.concatenate(v) for k, v in out.items()}


# --------------------------------------------------------------------------- Havok

def _item(tf: nc.Tagfile, name: str) -> tuple[int, int, int]:
    for ti, _fl, off, cnt in tf.items[1:]:
        if tf.type_name(ti) == name:
            return ti, off, cnt
    raise nc.CollisionError(f"no item {name}")


def _raw(tf: nc.Tagfile, name: str, count: int = 1) -> bytearray:
    ti, off, _ = _item(tf, name)
    size = tf.size_of(ti) * count
    out = bytearray(tf.blob[tf.data_start + off:tf.data_start + off + size])
    for at in tf.patch_offsets:
        if off <= at < off + size:
            out[at - off:at - off + 8] = bytes(8)
    return out


def com_donor(skel: nc.NifFile) -> nc.Tagfile:
    for t, b in skel.blocks:
        if t == "bhkNPCollisionObject":
            tgt, _fl, data, _bid = struct.unpack_from("<iHiI", b, 0)
            name = skel.strings[struct.unpack_from("<I", skel.blocks[tgt][1], 0)[0]]
            if name == "COM":
                blob = bytes(skel.blocks[data][1])
                return nc.Tagfile(blob[4:4 + struct.unpack_from("<I", blob, 0)[0]])
    raise nc.CollisionError("skeleton has no COM body to copy (run creature_collision.py first)")


_types: nc.Tagfile | None = None


def type_template() -> nc.Tagfile:
    """Tagfile whose TYPE section defines every type written here (read from the user's own archives)."""
    global _types
    if _types is None:
        for name in nc.TEMPLATE_ARCHIVES:
            archive = nc.sfpaths.DATA / name
            if not archive.is_file():
                continue
            for _i, path, offset, packed, unpacked in nc.ba2.iter_names(archive, (TYPE_TEMPLATE,)):
                if path.lower().replace("\\", "/") == TYPE_TEMPLATE:
                    nif = nc.NifFile(nc.ba2.extract_one(archive, offset, packed, unpacked))
                    b = next(bytes(x) for t, x in nif.blocks if t == "bhkPhysicsSystem")
                    _types = nc.Tagfile(b[4:4 + struct.unpack_from("<I", b, 0)[0]])
                    return _types
        raise nc.CollisionError(f"{TYPE_TEMPLATE} not found in {nc.TEMPLATE_ARCHIVES}")
    return _types


def hitbox_system(hulls: list[tuple[np.ndarray, list[list[int]]]], donor: nc.Tagfile) -> bytes:
    t = type_template()
    for name in ("hknpPhysicsSystemData::bodyCinfoWithAttachment", "hknpMotionProperties", "hknpMaterial",
                 "hknpRefMassDistribution"):
        if t.size_of(t.type(name)) != donor.size_of(_item(donor, name)[0]):
            raise nc.CollisionError(f"{name}: template and donor layouts differ")
    w = nc.TagWriter()
    t_sys = t.type("hknpPhysicsSystemData")
    t_body = t.type("hknpPhysicsSystemData::bodyCinfoWithAttachment")
    t_shape = t.type("hknpConvexShape")
    t_md = t.type("hknpRefMassDistribution")
    i_sys = w.add(t_sys, 0x10, t.item_bytes("hknpPhysicsSystemData"), 1)
    i_mat = w.add(t.type("hknpMaterial"), 0x20, _raw(donor, "hknpMaterial"), 1)
    i_mp = w.add(t.type("hknpMotionProperties"), 0x20, _raw(donor, "hknpMotionProperties"), 1)
    one = _raw(donor, "hknpPhysicsSystemData::bodyCinfoWithAttachment")
    size = len(one)
    donor_mass = struct.unpack_from("<f", one, t.field(t_body, "mass").offset)[0]
    bodies = bytearray()
    for verts, _faces in hulls:
        body = bytearray(one)
        struct.pack_into("<H", body, t.field(t_body, "materialId").offset, 0)
        struct.pack_into("<H", body, t.field(t_body, "motionPropertiesId").offset, 0)
        struct.pack_into("<4f", body, t.field(t_body, "position").offset, 0.0, 0.0, 0.0, 0.0)
        struct.pack_into("<4f", body, t.field(t_body, "orientation").offset, 0.0, 0.0, 0.0, 1.0)
        struct.pack_into("<f", body, t.field(t_body, "mass").offset, max(donor_mass / max(len(hulls), 1), 0.5))
        bodies += body
    i_body = w.add(t_body, 0x20, bytes(bodies), len(hulls))
    for name, target in (("materials", i_mat), ("motionProperties", i_mp), ("bodyCinfos", i_body)):
        f = t.field(t_sys, name)
        w.ptr(f.type, i_sys, f.offset, target)
    f_shape = t.field(t_body, "shape")
    f_md = t.field(t_body, "massDistribution")
    hull_f = t.field(t_shape, "hull")
    md_one = _raw(donor, "hknpRefMassDistribution")
    edge = lambda fe: struct.pack("<HBB", fe[0], fe[1], 0)
    for k, (verts, faces) in enumerate(hulls):
        links, edges = nc._links(faces, len(verts))
        centre = verts.mean(axis=0)
        planes = b""
        for fc in faces:
            a, b, c = verts[fc[0]], verts[fc[1]], verts[fc[2]]
            nrm = np.cross(b - a, c - a)
            nrm = nrm / (np.linalg.norm(nrm) or 1.0)
            if np.dot(nrm, centre - a) > 0:
                nrm = -nrm
            planes += struct.pack("<4f", *nrm, -float(np.dot(nrm, a)))
        shape = t.item_bytes("hknpConvexShape")
        struct.pack_into("<f", shape, t.field(t_shape, "convexRadius").offset, nc.CONVEX_RADIUS)
        i_shape = w.add(t_shape, 0x10, shape, 1)
        first, face_raw = 0, b""
        for fc in faces:
            face_raw += struct.pack("<HBB", first, len(fc), 127)
            first += len(fc)
        arrays = {
            "vertices": (b"".join(struct.pack("<3f", *v) for v in verts), len(verts)),
            "planes": (planes, len(faces)),
            "faces": (face_raw, len(faces)),
            "indices": (bytes(v for fc in faces for v in fc), first),
            "faceLinks": (b"".join(edge(x) for x in links), len(links)),
            "vertexEdges": (b"".join(edge(x) for x in edges), len(verts)),
        }
        for name, (raw, count) in arrays.items():
            f = t.field(hull_f.type, name)
            w.ptr(f.type, i_shape, hull_f.offset + f.offset, w.add(t.element(f.type), 0x20, raw, count))
        w.ptr(f_shape.type, i_body, k * size + f_shape.offset, i_shape)
        # mass distribution: centre and volume of this hull, box inertia
        md = bytearray(md_one)
        ext = np.ptp(verts, axis=0)
        vol = float(np.prod(np.maximum(ext, 0.01)))
        base = 32                                            # massDistribution inside hknpRefMassDistribution
        struct.pack_into("<4f", md, base, *centre, vol)
        struct.pack_into("<4f", md, base + 16, 0.0, 0.0, 0.0, 1.0)
        ix, iy, iz = ((ext[1] ** 2 + ext[2] ** 2) / 12, (ext[0] ** 2 + ext[2] ** 2) / 12, (ext[0] ** 2 + ext[1] ** 2) / 12)
        struct.pack_into("<3f", md, base + 32, ix, iy, iz)
        i_md = w.add(t_md, 0x10, bytes(md), 1)
        w.ptr(f_md.type, i_body, k * size + f_md.offset, i_md)
    return w.build(t.sdk, t.type_section)


# --------------------------------------------------------------------------- skeleton

def node_index(skel: nc.NifFile) -> dict[str, int]:
    out = {}
    for i, (t, b) in enumerate(skel.blocks):
        if t == "NiNode":
            (s,) = struct.unpack_from("<I", b, 0)
            if 0 <= s < len(skel.strings):
                out.setdefault(skel.strings[s], i)
    return out


MOVEMENT = {"CharacterController": 1.0, "CharacterBumper": 0.86, "AlwaysOnCharacterBumper": 0.92}   # radius vs controller (vanilla QuadrupedC ratios)


def model_points(bodies: list[bytes], assets: Assets) -> np.ndarray:
    """Every LOD0 vertex of the bodies in model (skeleton) space."""
    out = []
    for raw in bodies:
        nif = nc.NifFile(raw)
        for _names, _xf, rel in shapes(nif):
            out.append(read_skinned_mesh(assets.get(rel))[0])
    return np.concatenate(out)


def movement_fit(points: np.ndarray) -> dict:
    """Upright capsule sized from the mesh: radius = circle of the same area as the top-down footprint."""
    from scipy.spatial import ConvexHull
    xy = points[:, :2]
    hull = ConvexHull(xy)
    poly = xy[hull.vertices]
    x, y = poly[:, 0], poly[:, 1]
    cross = x * np.roll(y, -1) - np.roll(x, -1) * y
    area = 0.5 * cross.sum()
    cx = float((x + np.roll(x, -1)) @ cross / (6 * area))
    cy = float((y + np.roll(y, -1)) @ cross / (6 * area))
    r = float(np.sqrt(abs(area) / np.pi))
    z0, z1 = float(points[:, 2].min()), float(points[:, 2].max())
    return {"centre": (cx, cy), "radius": r, "floor": z0, "top": z1, "footprint_m2": float(abs(area)),
            "width": float(np.ptp(x)), "depth": float(np.ptp(y))}


def fit_movement(skel: nc.NifFile, fit: dict) -> dict:
    """Resize the controller / bumper capsules in place to stand upright over the mesh footprint."""
    import creature_collision as cc
    world = cc._world(skel)
    edits: dict[int, bytearray] = {}
    report = {}
    for t, b in skel.blocks:
        if t != "bhkNPCollisionObject":
            continue
        tgt, _fl, data, bid = struct.unpack_from("<iHiI", b, 0)
        name = skel.strings[struct.unpack_from("<I", skel.blocks[tgt][1], 0)[0]]
        if name not in MOVEMENT:
            continue
        blk = edits.setdefault(data, bytearray(skel.blocks[data][1]))
        n = struct.unpack_from("<I", blk, 0)[0]
        tf = nc.Tagfile(bytes(blk[4:4 + n]))
        ds = 4 + tf.data_start
        bt = next(x for x in tf.items[1:] if tf.type_name(x[0]) == "hknpPhysicsSystemData::bodyCinfoWithAttachment")
        so = tf.field(bt[0], "shape").offset
        sp = struct.unpack_from("<Q", blk, ds + bt[2] + bid * tf.size_of(bt[0]) + so)[0]
        st, _f, soff, _c = tf.items[sp]
        if tf.type_name(st) != "hknpCapsuleShape":
            report[name] = "not a capsule, left alone"
            continue
        r = fit["radius"] * MOVEMENT[name]
        lo = fit["floor"] + r
        hi = max(fit["top"] - r, lo)
        cx, cy = fit["centre"]
        _i, t0, axes = world[name]
        local = [((np.array([cx, cy, z]) - t0) @ axes.T) for z in (hi, lo)]   # world = t + p @ axes
        old_r = struct.unpack_from("<f", blk, ds + soff + 32)[0]
        struct.pack_into("<f", blk, ds + soff + 32, r)
        old_pen = struct.unpack("<f", b"\0\0" + bytes(blk[ds + soff + 56:ds + soff + 58]))[0]
        blk[ds + soff + 56:ds + soff + 58] = struct.pack("<f", old_pen * r / old_r)[2:]
        h = tf.field(st, "hull")
        vf = tf.field(h.type, "vertices")
        vp = struct.unpack_from("<Q", blk, ds + soff + h.offset + vf.offset)[0]
        _vt, _vf, vo, vc = tf.items[vp]
        if vc != 2:
            raise nc.CollisionError(f"{name}: capsule has {vc} points")
        struct.pack_into("<6f", blk, ds + vo, *local[0], *local[1])
        report[name] = f"r {old_r:.3f} -> {r:.3f} m, upright z {lo - r:.2f}..{hi + r:.2f} at ({cx:.2f}, {cy:.2f})"
    for data, blk in edits.items():
        skel.blocks[data] = ("bhkPhysicsSystem", blk)
    return report


def _collision_objects(skel: nc.NifFile):
    """(block index, bone name, physics-system block, body id) for every bhkNPCollisionObject."""
    for i, (t, b) in enumerate(skel.blocks):
        if t == "bhkNPCollisionObject":
            tgt, _fl, data, bid = struct.unpack_from("<iHiI", b, 0)
            yield i, skel.strings[struct.unpack_from("<I", skel.blocks[tgt][1], 0)[0]], tgt, data, bid


def strip_hitboxes(skeleton: bytes) -> bytes:
    """Undo build(): drop the per-bone hit system (always the last blocks build() appended)."""
    skel = nc.NifFile(skeleton)
    hits = [(i, tgt, data) for i, name, tgt, data, _b in _collision_objects(skel) if name not in SKIP_NODES]
    if not hits:
        return skeleton
    first = min(d for _i, _t, d in hits)
    tail = set(range(first, len(skel.blocks)))
    if {first, *(i for i, _t, _d in hits)} != tail:
        raise nc.CollisionError("hit bodies are not the trailing blocks; not stripping")
    for _i, tgt, _d in hits:
        node = nc.Node.parse(skel.blocks[tgt][1])
        node.collision = -1
        skel.blocks[tgt] = ("NiNode", node.encode())
    del skel.blocks[first:]
    return skel.encode()


# Ghost / wisp summons (user rule 2026-12-14): hittable, but no movement collision.
# L_CRITTER (Starfield.esm COLL, index 50) collides only with projectiles, cone projectiles, spells, spell
# explosions and weapons: the same layer vanilla critters are shot on. L_BIPED (8), the default, also hits
# the character controller, so keyframed bones would shove the player.
GHOST_LAYER = 50
LAYER_MASK = 0x7F
GHOST_RADIUS = 0.05   # m. The engine needs a controller to stand on ground; this thin one blocks and shoves nothing.


def ghost(skeleton: bytes) -> tuple[bytes, dict]:
    """Hit bodies and COM onto L_CRITTER; controller and bumper capsules shrunk to a thin core."""
    skel = nc.NifFile(skeleton)
    edits: dict[int, bytearray] = {}
    report: dict[str, str] = {}
    for _i, name, _tgt, data, bid in _collision_objects(skel):
        blk = edits.setdefault(data, bytearray(skel.blocks[data][1]))
        n = struct.unpack_from("<I", blk, 0)[0]
        tf = nc.Tagfile(bytes(blk[4:4 + n]))
        ds = 4 + tf.data_start
        bt = next(x for x in tf.items[1:] if tf.type_name(x[0]) == "hknpPhysicsSystemData::bodyCinfoWithAttachment")
        base = ds + bt[2] + bid * tf.size_of(bt[0])
        if name in MOVEMENT:
            sp = struct.unpack_from("<Q", blk, base + tf.field(bt[0], "shape").offset)[0]
            st, _f, soff, _c = tf.items[sp]
            if tf.type_name(st) != "hknpCapsuleShape":
                report[name] = "not a capsule, left alone"
                continue
            old_r = struct.unpack_from("<f", blk, ds + soff + 32)[0]
            struct.pack_into("<f", blk, ds + soff + 32, GHOST_RADIUS)
            old_pen = struct.unpack("<f", b"\0\0" + bytes(blk[ds + soff + 56:ds + soff + 58]))[0]
            blk[ds + soff + 56:ds + soff + 58] = struct.pack("<f", old_pen * GHOST_RADIUS / old_r)[2:]
            report[name] = f"r {old_r:.3f} -> {GHOST_RADIUS} m"
        else:
            fo = base + tf.field(bt[0], "collisionFilterInfo").offset
            cfi = struct.unpack_from("<I", blk, fo)[0]
            struct.pack_into("<I", blk, fo, (cfi & ~LAYER_MASK) | GHOST_LAYER)
            report[name] = f"filter {cfi:#x} -> {(cfi & ~LAYER_MASK) | GHOST_LAYER:#x}"
    for data, blk in edits.items():
        skel.blocks[data] = ("bhkPhysicsSystem", blk)
    return skel.encode(), report


def build(skeleton: bytes, bodies: list[bytes], assets: Assets, fit_moves: bool = True) -> tuple[bytes, dict]:
    skel = nc.NifFile(skeleton)
    donor = com_donor(skel)
    nodes = node_index(skel)
    pts: dict[str, list[np.ndarray]] = {}
    for raw in bodies:
        for bone, p in bone_points(nc.NifFile(raw), assets).items():
            pts.setdefault(bone, []).append(p)
    hulls, owners, report = [], [], {}
    for bone in sorted(pts):
        p = np.concatenate(pts[bone])
        if bone in SKIP_NODES or bone not in nodes:
            report[bone] = f"skipped ({'reserved' if bone in SKIP_NODES else 'no node'})"
            continue
        if len(p) < MIN_VERTS:
            report[bone] = f"skipped ({len(p)} vertices)"
            continue
        hf = nc.hull_faces(p)
        if hf is None:
            report[bone] = "skipped (flat)"
            continue
        node = nc.Node.parse(skel.blocks[nodes[bone]][1])
        if node.collision != -1:
            report[bone] = "skipped (node already has collision)"
            continue
        hulls.append(hf)
        owners.append(bone)
        ext = np.ptp(hf[0], axis=0)
        report[bone] = f"{len(p)} verts -> hull {len(hf[0])} verts, {len(hf[1])} faces, size {np.round(ext, 3).tolist()} m"
    if not hulls:
        raise nc.CollisionError("no bone got a hull")
    blob = hitbox_system(hulls, donor)
    data = len(skel.blocks)
    skel.blocks.append(("bhkPhysicsSystem", bytearray(struct.pack("<I", len(blob)) + blob)))
    for k, bone in enumerate(owners):
        ni = nodes[bone]
        node = nc.Node.parse(skel.blocks[ni][1])
        coll = len(skel.blocks)
        skel.blocks.append(("bhkNPCollisionObject", bytearray(struct.pack("<iHiI", ni, 0x0080, data, k))))
        node.collision = coll
        skel.blocks[ni] = ("NiNode", node.encode())
    out = {"bodies": len(owners), "bones": report}
    if fit_moves:
        fit = movement_fit(model_points(bodies, assets))
        out["mesh"] = {k: (round(v, 3) if isinstance(v, float) else [round(x, 3) for x in v]) for k, v in fit.items()}
        out["movement"] = fit_movement(skel, fit)
    return skel.encode(), out


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--skeleton", type=Path, required=True)
    ap.add_argument("--body", type=Path, action="append", required=True)
    ap.add_argument("--meshes", type=Path, action="append", required=True, help="Data-like folder or BA2 with the .mesh files")
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--keep-movement", action="store_true", help="leave the controller/bumper capsules as they are")
    args = ap.parse_args(argv)
    out, rep = build(args.skeleton.read_bytes(), [b.read_bytes() for b in args.body], Assets(args.meshes),
                     fit_moves=not args.keep_movement)
    nc.NifFile(out)                                         # round-trip check
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(out)
    print(json.dumps(rep, indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
