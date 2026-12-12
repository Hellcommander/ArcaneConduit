"""TRELLIS dock gear for the robo kitten: fits the family meshes made by
ArcaneConduit/tools/kitten_gear_trellis.py (local SD 3.5 concept -> TRELLIS) onto every RKG part.

Called from _robo_kitten_gear.py when every family has its <family>.glb; the box placeholders stay the
fallback (--boxes). Per family, once (cached in JOB/gear/trellis/): import the GLB, turn it into the
canonical frame (CANON), weld + decimate to a game budget, Smart-UV it and bake colour, roughness and a
tangent normal map from the full TRELLIS mesh, so the low mesh keeps the detail. Per part: one instance per
placement, pushed outside the body surface, weighted from the body (rings, shells) or to one bone
(devices, tail tips, talons), UVs moved into the part's own atlas cell (tinted finishes share a mesh).

Claw rule (user, 2026-12-12): no gear under the pads or in front of / around the claws. Talons are sheaths
that share the claw tip and lie on top of the claw; toe badges sit on the toe top behind the claw root; all
other paw gear is a cuff on the lower leg above the paw. check() enforces it and fails the build.

Canonical frames (unit size, centred):
  ring    hole axis +Z, front (clasp) +Y        shell  outer side +Z, front +Y
  mount   base (attach side) -Z, front +Y       tip    socket -Y, point +Y
  talon   base -Y, tip +Y, concave side -Z      knuckle top +Z, towards the claw tip +Y
"""
from __future__ import annotations

import json
import math
import os
import sys
from pathlib import Path

import bpy
import bmesh
import numpy as np
from mathutils import Euler, Matrix, Vector
from mathutils.bvhtree import BVHTree

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(ROOT / "ArcaneConduit/tools"), str(ROOT / "SFMAG/tools/blender")]   # _robo_kitten (local)
from kitten_gear_trellis import FAMILY, RETIRED, OUT as CONCEPTS  # noqa: E402
CONCEPTS = Path(os.environ.get("KITTEN_GEAR_GLB_DIR") or CONCEPTS)   # dry runs point this at stand-ins

FAM_OF = {i: fam for fam, (_, parts, _) in FAMILY.items() for i in parts}
FAM_OF.update({i: "belly" for i in RETIRED})   # stub mesh only, never visible
KIND = {i: kind for fam, (_, parts, kind) in FAMILY.items() for i in parts}
KIND.update({i: "retired" for i in RETIRED})
KIND.update({86: "shell", 97: "shell", 83: "shell", 90: "mount", 91: "mount", 92: "mount", 93: "mount",
             82: "shell", 24: "shell", 25: "shell", 26: "shell"})   # visor/optics wrap the face
# Per GLB, how to turn the import into its canonical frame, set from the review renders (front view:
# camera on -Y, X right, Z up). Either Euler degrees, or the canonical X, Y, Z axes in import coordinates.
CANON: dict[str, tuple] = {
    # Lies in XZ: socket lower left, tip upper right, inside of the curve facing up-left.
    "talon": ((0, 1, 0), (1, 0, 1), (1, 0, -1)),
    # Closed plated shell, front towards -Y: turn its front to the claw tip.
    "knuckle": (0, 0, 180),
    # Rings: hole axis to +Z. Bracer lies flat already, light on -Y. Servo, collar: hole faces the camera,
    # collar clasp at the bottom becomes the front. Soft band: hole along X.
    "paw_bracer": (0, 0, 180),
    "paw_servo": ((1, 0, 0), (0, 0, -1), (0, 1, 0)),
    "collar": ((1, 0, 0), (0, 0, -1), (0, 1, 0)),
    "paw_soft": ((0, 0, -1), (0, 1, 0), (1, 0, 0)),
    "dress_collar": (0, 0, 135),            # brass tag to the front
    # Shells TRELLIS stood upright, outer face to -Y: outer face up (+Z), their top towards the head (+Y).
    "barding": ((1, 0, 0), (0, 0, 1), (0, -1, 0)),
    "jacket": ((1, 0, 0), (0, 0, 1), (0, -1, 0)),
    "belly": ((-1, 0, 0), (0, 0, 1), (0, 1, 0)),     # inner side faced -Y
    "backpack": ((1, 0, 0), (0, 0, 1), (0, -1, 0)),  # upright, straps on +Y: straps down, top to the head
    "visor": ((1, 0, 0), (0, 0, 1), (0, -1, 0)),     # lens faced -Y: lens outward, strap up the head
    "tail_cuff": ((1, 0, 0), (0, 0, -1), (0, 1, 0)), # hole faced the camera
    # Tail tips: the working end to +Y (away from the tail), the socket to -Y.
    "tail_blade": ((-1, 0, 0), (0, 0, 1), (0, 1, 0)),  # stood upright, hook at the top
    "tail_laser": (0, 0, 180),
    "tail_flamer": (0, 0, 180),
    "tail_siphon": (0, 0, 180),
}
# Rings whose hole TRELLIS closed (the table under the concept): faces nearer the axis than this
# (unit size, outer radius 0.5) are removed before baking.
HOLE = {
    "paw_bracer": 0.40,
}
TRIS = {"talon": 260, "knuckle": 200, "tip": 1200, "ring": 900, "shell": 1200, "mount": 900}
# Hollow TRELLIS pieces (inner walls) tear into slivers below a few thousand triangles; they are single
# instances, so they get their own budget.
FAM_TRIS = {"backpack": 6000, "tail_laser": 4000, "tail_siphon": 4000, "tail_blade": 4000}
GRID, ATLAS = 10, 4096
PAD = 0.03
MM = 0.001
FLOOR = 0.014                              # lowest point of any non-claw gear (m)

# Paw cuffs: (bottom, top) height above the ground in mm, extra radial margin in mm (stacked cuffs nest).
# Front claws reach up to ~30 mm at the toe front; the cuffs sit on the lower leg behind and above them.
PAW_BANDS = {9: (27, 42, 0.0), 11: (27, 41, 1.5), 72: (25, 47, 3.0), 51: (27, 40, 4.5), 52: (27, 40, 6.0),
             10: (44, 58, 0.0), 21: (44, 58, 1.5), 22: (44, 58, 3.0), 23: (44, 58, 4.5), 96: (58, 72, 0.0)}
LEG_BONES = ("Leg_FL_02", "Leg_FR_02", "Leg_BL_02", "Leg_BR_02")
FRONT_PAWS = ("Leg_FL_03", "Leg_FR_03")
# Claw sheaths share a tip; selectable layers nest outward (index * 6 % thicker), climbing talons are longer.
TALON_LAYER = {0: 0, 1: 0, 2: 0, 18: 1, 19: 1, 20: 1, 35: 2, 36: 2, 37: 2, 38: 2, 39: 2, 40: 2, 48: 3, 49: 3}
TALON_LENGTH = {49: 1.18}
# Toe badges: position along the toe (mm behind the claw root, mm above it).
KNUCKLE_AT = {**{i: (3.0, 2.5) for i in range(41, 47)}, 47: (10.0, 2.0), 50: (6.0, 3.5)}
# Extra outward margin (mm) where two selectable parts share a place.
NEST = {7: 2.0, 8: 0.5, 16: 1.0, 17: 2.0, 63: 2.5, 65: 1.0, 66: 2.0, 67: 3.0, 68: 4.0, 25: 1.5, 26: 0.0,
        **{75 + j: 0.6 * j for j in range(7)}}
MERGE = {12, 13, 69, 74, 82, 85}      # one instance over all of the part's boxes
OUT_DIR = {69: (0, 0, 1), 85: (0, 0, -1), 82: (0, 1, 0), 12: (0, 0, 1), 13: (0, 0, 1),
           74: (0, 0, 1)}                  # outward side of whole-body pieces
SHELL_REF = {73: "Head", 84: "Head"}       # ears: outward from the head, not from the ear itself
BOX = {69: ((-62, -20, 70), (62, 75, 198))}   # jacket: chest to the top of the back (mm)
HANG = {13}
TIP_SPAN = {"tail_blade": (0.05, 1.00), "tail_laser": (0.05, 0.85), "tail_flamer": (0.05, 0.85),
            "tail_siphon": (0.05, 0.90)}
# Finishes that share a family mesh: multiply the baked colour (linear-ish RGB).
TINT = {1: (1.0, .78, .68), 2: (.38, .40, .46), 18: (.88, .92, 1.0), 19: (1.0, .86, .58), 20: (.62, 1.0, 1.05),
        35: (.86, .89, .93), 36: (.62, .88, .45), 37: (.32, .32, .34), 38: (.82, 1.0, .42), 39: (1.05, 1.05, 1.05),
        40: (.55, .95, .62), 48: (1.0, .58, .48), 49: (.72, .66, .60),
        41: (.9, .9, .92), 42: (.55, .55, .6), 43: (.7, .85, 1.05), 44: (1.0, .8, .6), 45: (1.05, 1.05, 1.0),
        46: (.45, .45, .5), 47: (.6, 1.0, 1.05), 50: (.55, 1.05, .8), 90: (.9, .9, .9), 91: (1.0, .85, .6),
        92: (.7, .9, 1.05), 93: (1.05, .9, .4),
        15: (.88, .92, 1.0), 16: (1.0, .86, .58), 17: (.62, 1.0, 1.05),
        64: (1.0, .86, .62), 65: (.32, .34, .40), 66: (.76, .76, .70), 67: (.76, .62, 1.1), 68: (.62, .76, 1.0),
        75: (.42, .44, .50), 76: (.86, .86, .92), 77: (1.0, 1.0, .97), 78: (.62, .82, 1.1), 79: (.52, .62, .56),
        80: (.80, .62, 1.1), 81: (.52, 1.0, 1.1),
        21: (.88, .92, 1.0), 22: (1.0, .86, .58), 23: (.62, 1.0, 1.05), 51: (.55, .62, .72), 52: (.6, .85, .55),
        24: (.88, .92, 1.0), 25: (1.0, .86, .58), 26: (.62, 1.0, 1.05), 27: (.88, .92, 1.0), 28: (1.0, .86, .58),
        29: (.62, 1.0, 1.05), 7: (.75, .85, 1.0), 8: (.5, .5, .55), 4: (.6, 1.0, 1.05), 5: (1.0, .6, .6),
        84: (.55, .55, .6), 86: (.8, .8, .82), 97: (.7, .72, .78), 63: (.6, .62, .7)}


def available() -> bool:
    return all((CONCEPTS / f"{fam}.glb").is_file() for fam in FAMILY)


# --------------------------------------------------------------------------- family meshes

def _link(obj):
    if obj.name not in bpy.context.scene.collection.objects:
        bpy.context.scene.collection.objects.link(obj)


def _import_glb(path: Path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(path))
    new = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in new if o.type == "MESH"]
    assert meshes, path
    for o in meshes:
        o.data.transform(o.matrix_world)
    for o in new:
        if o.type != "MESH":
            bpy.data.objects.remove(o)
    for o in meshes:
        o.parent = None
        o.matrix_world = Matrix.Identity(4)
    if len(meshes) > 1:
        with bpy.context.temp_override(active_object=meshes[0], selected_editable_objects=meshes,
                                       selected_objects=meshes):
            bpy.ops.object.join()
    return meshes[0]


def _coords(me) -> np.ndarray:
    co = np.empty(len(me.vertices) * 3, dtype=np.float64)
    me.vertices.foreach_get("co", co)
    return co.reshape(-1, 3)


def _normalize(obj, rot):
    me = obj.data
    if rot and isinstance(rot[0], (tuple, list)):
        # Axis mapping: the canonical X, Y, Z axes written in the imported mesh's coordinates.
        me.transform(Matrix([Vector(a).normalized() for a in rot]).to_4x4())
    elif rot:
        me.transform(Euler([math.radians(a) for a in rot]).to_matrix().to_4x4())
    co = _coords(me)
    lo, hi = co.min(0), co.max(0)
    s = 1.0 / float(max(hi - lo))
    me.transform(Matrix.Diagonal((s, s, s, 1.0)) @ Matrix.Translation(-Vector((lo + hi) / 2)))


def _apply(obj, kind, **opts):
    mod = obj.modifiers.new(kind.lower(), kind)
    for k, v in opts.items():
        setattr(mod, k, v)
    with bpy.context.temp_override(object=obj, active_object=obj):
        bpy.ops.object.modifier_apply(modifier=mod.name)


def _tris(obj) -> int:
    return sum(len(p.vertices) - 2 for p in obj.data.polygons)


def _drop_specks(obj, keep: float = 0.01):
    """Remove loose islands with under `keep` of the faces (remesh crumbs the decimator cannot shrink)."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    seen, islands = set(), []
    for f in bm.faces:
        if f.index in seen:
            continue
        stack, isl = [f], []
        seen.add(f.index)
        while stack:
            g = stack.pop()
            isl.append(g)
            for e in g.edges:
                for h in e.link_faces:
                    if h.index not in seen:
                        seen.add(h.index)
                        stack.append(h)
        islands.append(isl)
    total = len(bm.faces)
    drop = [f for isl in islands if len(isl) < keep * total for f in isl]
    bmesh.ops.delete(bm, geom=drop, context="FACES")
    bm.to_mesh(obj.data)
    bm.free()


def _decimate(obj, tris: int):
    """TRELLIS topology (non-manifold slivers, UV-split twins) stops the collapse decimator early, so the low
    copy is voxel-remeshed into clean skins first, crumbs dropped; a coarser voxel if it still cannot reach the
    budget. The bake still reads the full TRELLIS mesh."""
    src = obj.data.copy()
    for voxel in (0.004, 0.008, 0.016, 0.03, 0.06):   # coarser voxels close tunnels collapse cannot remove
        obj.data = src.copy()
        _apply(obj, "REMESH", mode="VOXEL", voxel_size=voxel, adaptivity=0.0)
        _drop_specks(obj)
        # One collapse pass can stall well above its ratio; repeat while it still makes progress.
        for _ in range(8):
            before = _tris(obj)
            if before <= tris:
                break
            _apply(obj, "DECIMATE", ratio=tris / before, use_collapse_triangulate=True)
            if _tris(obj) > 0.95 * before:
                break
        if _tris(obj) <= tris * 1.3:
            break
    bpy.data.meshes.remove(src)
    assert _tris(obj) <= tris * 1.3, f"{obj.name}: decimated to {_tris(obj)} triangles, budget {tris}"
def prepare_family(fam: str, cache: Path):
    """Low mesh in the canonical frame with CleanUV, plus cache/<fam>_{color,rough,normal}.png."""
    from _robo_kitten import bake_clean_atlas
    glb = CONCEPTS / f"{fam}.glb"
    kind = FAMILY[fam][2]
    budget = FAM_TRIS.get(fam, TRIS[kind])
    stamp = f"{glb.stat().st_mtime_ns}:{CANON.get(fam)}:{budget}:{HOLE.get(fam)}:v4"
    lib, meta = cache / f"{fam}.blend", cache / f"{fam}.json"
    name = f"TRG_{fam}"
    if lib.is_file() and meta.is_file() and json.loads(meta.read_text()).get("stamp") == stamp:
        with bpy.data.libraries.load(str(lib), link=False) as (src, dst):
            dst.objects = [name]
        return dst.objects[0]
    cache.mkdir(parents=True, exist_ok=True)
    hi = _import_glb(glb)
    _normalize(hi, CANON.get(fam))
    if fam in HOLE:
        bm = bmesh.new()
        bm.from_mesh(hi.data)
        inner = [f for f in bm.faces if math.hypot(*f.calc_center_median().xy) < HOLE[fam]]
        bmesh.ops.delete(bm, geom=inner, context="FACES")
        bm.to_mesh(hi.data)
        bm.free()
    lo = hi.copy()
    lo.data = hi.data.copy()
    lo.name = name
    _link(lo)
    _decimate(lo, budget)
    bake_clean_atlas(lo, cache, fam, size=1024, source=hi, normal=True, cage=0.02, ray=0.06)
    lo.data.materials.clear()
    for p in lo.data.polygons:
        p.use_smooth = True
    bpy.data.libraries.write(str(lib), {lo}, fake_user=True)
    meta.write_text(json.dumps({"stamp": stamp, "tris": len(lo.data.polygons)}))
    return lo


# --------------------------------------------------------------------------- body queries

class Body:
    def __init__(self, body, job: Path):
        self.obj = body
        me = body.data
        self.co = _coords(me)
        self.bvh = BVHTree.FromPolygons([Vector(c) for c in self.co], [tuple(p.vertices) for p in me.polygons])
        self.polys = [tuple(p.vertices) for p in me.polygons]
        self.groups = [g.name for g in body.vertex_groups]
        self.W = np.zeros((len(me.vertices), len(self.groups)), dtype=np.float32)
        for v in me.vertices:
            for g in v.groups:
                self.W[v.index, g.group] = g.weight
        self.dominant = np.array([self.groups[i] for i in self.W.argmax(1)])
        self.job = job
        self._lum = None
        self._claws = {}

    def centroid(self, bone, fallback):
        m = self.dominant == bone
        return Vector(self.co[m].mean(0)) if m.any() else Vector(fallback)

    def lum(self):
        if self._lum is None:
            me = self.obj.data
            img = bpy.data.images.load(str(self.job / "input/textures_baked/RoboKitten_Body_color.png"))
            w, h = img.size
            px = np.array(img.pixels[:], dtype=np.float32).reshape(h, w, img.channels)[..., :3].mean(2)
            uv = np.empty(len(me.loops) * 2)
            me.uv_layers["CleanUV"].data.foreach_get("uv", uv)
            uv = uv.reshape(-1, 2)
            vi = np.empty(len(me.loops), dtype=np.int64)
            me.loops.foreach_get("vertex_index", vi)
            samp = px[np.clip((uv[:, 1] * h).astype(int), 0, h - 1), np.clip((uv[:, 0] * w).astype(int), 0, w - 1)]
            lum = np.zeros(len(me.vertices))
            cnt = np.zeros(len(me.vertices))
            np.add.at(lum, vi, samp)
            np.add.at(cnt, vi, 1)
            self._lum = lum / np.maximum(cnt, 1)
        return self._lum

    def outside(self, pts: np.ndarray, offset: float) -> np.ndarray:
        """Push points that are inside the body (or closer than offset) out along the surface normal."""
        out = pts.copy()
        for i, p in enumerate(pts):
            loc, nrm, _, _ = self.bvh.find_nearest(Vector(p))
            if loc is None:
                continue
            d = (Vector(p) - loc).dot(nrm)
            if d < offset:
                out[i] = loc + nrm * offset
        return out

    def weights(self, pts: np.ndarray, allowed=None):
        """Body skin weights at each point (nearest face, inverse-distance over its corners), top 4, only from
        `allowed` bones (a cuff must not pick up the next leg, a collar the ears)."""
        mask = None if allowed is None else np.array([g in allowed for g in self.groups])
        res = []
        for p in pts:
            loc, _, f, _ = self.bvh.find_nearest(Vector(p))
            ids = self.polys[f]
            d = np.linalg.norm(self.co[list(ids)] - np.array(loc), axis=1) + 1e-5
            w = (self.W[list(ids)] / d[:, None]).sum(0)
            if mask is not None:
                w = w * mask
                if w.sum() <= 1e-6:
                    w = mask.astype(np.float32) * (self.W[list(ids)].sum(0) + 1e-3)
            top = np.argsort(w)[-4:]
            top = top[w[top] > 1e-4]
            tw = w[top] / w[top].sum()
            res.append({self.groups[g]: float(x) for g, x in zip(top, tw)})
        return res

    def claws(self, paw: str):
        """[(root, tip, width)] for each claw of a front paw, from the light claw texture: connected light
        patches low on the paw, one tip (lowest point) per patch, duplicate tips (UV-split twins) merged."""
        if paw in self._claws:
            return self._claws[paw]
        lum = self.lum()
        idx = np.nonzero((self.dominant == paw) & (self.co[:, 2] < 0.032))[0]
        bright = set(idx[lum[idx] >= np.percentile(lum[idx], 80)].tolist())
        me = self.obj.data
        ev = np.empty(len(me.edges) * 2, dtype=np.int64)
        me.edges.foreach_get("vertices", ev)
        nbr = {}
        for a, b in ev.reshape(-1, 2):
            if a in bright and b in bright:
                nbr.setdefault(a, []).append(b)
                nbr.setdefault(b, []).append(a)
        bone = self.obj.find_armature().data.bones[paw]
        fwd = bone.tail_local - bone.head_local
        fwd.z = 0
        fwd.normalize()
        side = np.array(fwd.cross(Vector((0, 0, 1))))
        seen, tips = set(), []
        # Patches can bridge two claws through the toe between them; also take every light vertex that is
        # the lowest one within 4 mm sideways (a claw tip) when light verts rise 8 mm above it (a claw).
        B = self.co[list(bright)]
        lat, fw = B @ side, B @ np.array(fwd)
        for k, p in enumerate(B):
            near = (np.abs(lat - lat[k]) < 0.004) & (np.abs(fw - fw[k]) < 0.02)
            if p[2] <= B[near, 2].min() + 1e-6 and B[near, 2].max() - p[2] >= 0.008:
                tips.append(p)
        for s0 in bright:
            if s0 in seen:
                continue
            comp, stack = [], [s0]
            seen.add(s0)
            while stack:
                v = stack.pop()
                comp.append(v)
                for n in nbr.get(v, ()):
                    if n not in seen:
                        seen.add(n)
                        stack.append(n)
            P = self.co[comp]
            if len(comp) >= 6 and np.ptp(P[:, 2]) >= 0.008:
                tips.append(P[np.argmin(P[:, 2])])
        tips.sort(key=lambda t: t[2])
        merged = []
        for t in tips:
            if all(abs((t - m) @ side) > 0.006 for m in merged):
                merged.append(t)
        pts = self.co[list(bright)]
        out = []
        for t in sorted(merged, key=lambda t: t @ side):
            d = pts - t
            m = (np.abs(d @ side) < 0.005) & (np.linalg.norm(d, axis=1) < 0.03) & (d[:, 2] > -1e-4)
            P = pts[m]
            root = P[np.argmax(P[:, 2])]
            width = float(np.clip(np.ptp(P @ side), 0.004, 0.009))
            if root[2] - t[2] > 0.008:
                out.append((Vector(root), Vector(t), width))
        assert 2 <= len(out) <= 5, (paw, out)
        self._claws[paw] = (out, fwd)
        print(f"claws {paw}:", [(tuple(round(c * 1000) for c in r), tuple(round(c * 1000) for c in t)) for r, t, _ in out])
        return out, fwd


# --------------------------------------------------------------------------- placements

def _frame(z: Vector, y_hint: Vector) -> Matrix:
    z = z.normalized()
    y = y_hint - z * y_hint.dot(z)
    if y.length < 0.2:
        y = Vector((0, 0, 1)) - z * z.z
    y.normalize()
    x = y.cross(z)
    return Matrix((x, y, z)).transposed()


def _place(rot: Matrix, size, centre: Vector) -> Matrix:
    return Matrix.Translation(centre) @ rot.to_4x4() @ Matrix.Diagonal((*size, 1.0))


def _clusters(part):
    """Boxes of one part grouped by bone and by touching AABBs (gap <= 10 mm)."""
    co = np.array(part.vertices)
    bone_boxes = {}
    for bone, s, n in part.boxes:
        bone_boxes.setdefault(bone, []).append((s, n))
    out = []
    for bone, boxes in bone_boxes.items():
        items = [(co[s:s + n].min(0), co[s:s + n].max(0)) for s, n in boxes]
        groups = []
        for lo, hi in items:
            hit = [g for g in groups if any(np.all(lo <= h2 + 0.010) and np.all(l2 <= hi + 0.010) for l2, h2 in g)]
            merged = [(lo, hi)]
            for g in hit:
                merged += g
                groups.remove(g)
            groups.append(merged)
        for g in groups:
            out.append((bone, np.min([l for l, _ in g], 0), np.max([h for _, h in g], 0)))
    return out


def placements(i: int, part, body: Body, arm, lo_dims, lo_half_inner=None):
    """[(matrix, wrap_offset or None, rigid bone or None)] for part i."""
    kind = KIND[i]
    fam = FAM_OF[i]
    bones = arm.data.bones
    nest = NEST.get(i, 0.0) * MM
    res = []
    if kind == "retired":   # keeps the shape slot: a 1 mm speck inside the chest, rigid to Spine_02
        c = bones["Spine_02"].head_local
        return [(_place(Matrix.Identity(3), (0.001, 0.001, 0.001), c), None, "Spine_02")]
    if i in PAW_BANDS:
        z0, z1, margin = PAW_BANDS[i]
        for b in LEG_BONES:
            h, t = bones[b].head_local, bones[b].tail_local
            axis = (h - t).normalized()   # up the leg
            zc = (z0 + z1) / 2 * MM
            # Centre on the leg's own vertices at that height: some leg bones run outside their mesh.
            leg = np.isin(body.dominant, [b[:-2] + n for n in ("01", "02", "03")])
            # Only skin near the lower-leg bone line: the leg groups also cover shoulder bulk and the paw.
            hv, tv = np.array(h), np.array(t)
            seg = tv - hv
            u = np.clip((body.co - hv) @ seg / (seg @ seg), -0.6, 1.0)
            dist = np.linalg.norm(body.co - (hv + u[:, None] * seg), axis=1)
            zt = z0 + 0.6 * (z1 - z0)
            band = (body.co[:, 2] > zt * MM) & (body.co[:, 2] < z1 * MM)
            for reach in (0.03, 0.045, 0.06, 1.0):   # some leg bones run outside their mesh
                if (leg & band & (dist < reach)).sum() >= 12:
                    break
            leg &= dist < reach
            # Axis from the leg's own skin around the band (some leg bones point elsewhere than their mesh).
            near = body.co[leg & (body.co[:, 2] > (z0 - 8) * MM) & (body.co[:, 2] < (z1 + 8) * MM)]
            if len(near) > 20:
                d = np.linalg.svd(near - near.mean(0), full_matrices=False)[2][0]
                d = Vector(d if d[2] > 0 else -d)
                if d.z > 0.5:   # only a mostly upright limb; a flat cloud means the slab cut the paw
                    axis = d.normalized()
            zt = z0 + 0.6 * (z1 - z0)
            m = leg & (body.co[:, 2] > zt * MM) & (body.co[:, 2] < z1 * MM)
            P = body.co[m]
            c = Vector(((P[:, 0].min() + P[:, 0].max()) / 2, (P[:, 1].min() + P[:, 1].max()) / 2, zc))
            # Measure the leg in the cuff's upper half: the lower half may reach the toe tops in front.
            res.append(_ring(body, c, axis, (z1 - z0) * MM, 0.035, margin * MM + nest, Vector((0, 1, 0)),
                             probe=0.25, only=leg) + ({b[:-2] + n for n in ("01", "02", "03")},))
        return res
    if kind == "talon":
        layer = TALON_LAYER[i]
        for paw in FRONT_PAWS:
            claws, fwd = body.claws(paw)
            for root, tip, width in claws:
                L = (tip - root).length * TALON_LENGTH.get(i, 1.05)
                y = (tip - root).normalized()
                k = 1.0 + 0.07 * layer
                size = (width * 1.6 * k, L, width * 1.4 * k)
                zf = (fwd - y * fwd.dot(y)).normalized()        # Z: convex side faces forward
                x = y.cross(zf)
                rot = Matrix((x, y, zf)).transposed()
                centre = tip - y * (L / 2) + zf * (0.0004 + 0.0004 * layer)
                # Wrapped onto the claw's outer surface (it is thicker than its light patch), tip kept low.
                res.append((_place(rot, size, centre), 0.0003 + 0.0004 * layer, paw, tip.z))
        return res
    if kind == "knuckle" and i not in (90, 91, 92, 93):
        back, up = KNUCKLE_AT[i]
        for paw in FRONT_PAWS:
            claws, fwd = body.claws(paw)
            for root, tip, width in claws:
                c = root - fwd * back * MM + Vector((0, 0, up * MM))
                rot = _frame(Vector((0, 0, 1)), fwd)
                res.append((_place(rot, (width * 1.6, 0.008, 0.004), c), 0.0006, paw))
        return res
    if kind == "tip":
        b = bones["Tail_04"]
        h, t = b.head_local, b.tail_local
        L = (t - h).length
        d = (t - h).normalized()
        m = body.dominant == "Tail_04"
        P = body.co[m] - np.array(h)
        r = float(np.median(np.linalg.norm(P - np.outer(P @ np.array(d), d), axis=1)))
        a0, a1 = TIP_SPAN[fam]
        up = (Vector((0, 0, 1)) - d * d.z).normalized()
        rot = Matrix((d.cross(up), d, up)).transposed()
        centre = h + d * (L * (a0 + a1) / 2)
        res.append((_place(rot, (r * 2.5, L * (a1 - a0), r * 2.5), centre), 0.0008, "Tail_04"))
        return res
    clusters = _clusters(part)
    if i in BOX:
        lo, hi = (np.array(v) * MM for v in BOX[i])
        clusters = [(clusters[0][0], lo, hi)]
    if kind == "ring" or i in MERGE:
        by_bone = {}
        for bone, lo, hi in clusters:
            l2, h2 = by_bone.get(bone, (lo, hi))
            by_bone[bone] = (np.minimum(lo, l2), np.maximum(hi, h2))
        clusters = [(b, lo, hi) for b, (lo, hi) in by_bone.items()]
        if i in MERGE and len(clusters) > 1:
            lo = np.min([c[1] for c in clusters], 0)
            hi = np.max([c[2] for c in clusters], 0)
            clusters = [(clusters[0][0], lo, hi)]
    if i in HANG:
        # Two separate bags (the TRELLIS pair): each half of the mesh goes against its own flank.
        bone, lo, hi = clusters[0]
        c = Vector((lo + hi) / 2)
        s = float(hi[2] - lo[2]) / max(lo_dims[2], 1e-6)
        for side in (-1, 1):
            hit = body.bvh.ray_cast(c + Vector((side * 0.3, 0, 0)), Vector((-side, 0, 0)))[0]
            inner = lo_half_inner[side] * s
            t = Vector((hit.x + side * 0.002 - inner, c.y, c.z))
            res.append((Matrix.Translation(t) @ Matrix.Diagonal((s, s, s, 1.0)), 0.001, bone, None, side))
        return res
    for bone, lo, hi in clusters:
        c = Vector((lo + hi) / 2)
        if kind == "ring":
            b = bones[bone]
            axis = (b.tail_local - b.head_local).normalized()
            span = max(0.008, float(min(hi - lo)))
            radius = 0.065 if bone == "Neck" else 0.03
            res.append(_ring(body, c, axis, span, radius, 0.001 + nest, Vector((0, 0, -1))) + (bone,))
        elif kind == "shell":
            ref = SHELL_REF.get(i, bone)
            out = Vector(OUT_DIR[i]) if i in OUT_DIR else (c - body.centroid(ref, bones[ref].head_local))
            rot = _frame(out, Vector((0, 1, 0)))
            corners = np.array([[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])])
            ext = np.ptp(corners @ np.array(rot), axis=0)
            size = (ext[0] + 2 * nest, ext[1] + 2 * nest, max(ext[2], 0.004))
            b = bones[bone]
            near = {bone, *(k.name for k in b.children)} | ({b.parent.name} if b.parent else set())
            res.append((_place(rot, size, c), 0.001 + nest, near))
        else:   # mount
            if i in OUT_DIR:   # sits on top of the back: the highest spine skin under it (a ray hits the tail)
                nrm = Vector(OUT_DIR[i])
                m = (body.dominant == bone) & (np.hypot(*(body.co[:, :2] - np.array(c[:2])).T) < 0.02)
                top = body.co[m][np.argmax(body.co[m] @ np.array(nrm))]
                loc = Vector((c.x, c.y, top[2])) if nrm.z > 0.9 else Vector(top)
            else:
                loc, nrm, _, _ = body.bvh.find_nearest(c)
            rot = _frame(nrm, Vector((0, 1, 0)))
            s = float(max(hi - lo)) * (0.8 if i in (12, 74) else 1.0)
            dz = lo_dims[2] * s
            # Hanging gear (panniers) rests its bridge on the back and lets the bags hang down the sides.
            lift = 0.004 - dz / 2 if i in HANG else dz / 2 + 0.001 + nest
            centre = loc + nrm * lift
            res.append((_place(rot, (s, s, s), centre), 0.001 + nest, bone))
    return res


def _ring(body: Body, c: Vector, axis: Vector, height: float, rmax: float, margin: float, front: Vector,
          probe: float = 0.0, only=None):
    """Matrix for a canonical ring around the body section at c (axis = hole axis), and its wrap offset.
    probe > 0 measures the section in a slab that far (x height) up the axis, a quarter height thick."""
    rot = _frame(axis, front)
    u, w = np.array(rot.col[0]), np.array(rot.col[1])
    P = body.co - np.array(c)
    d = P @ np.array(axis)
    pu, pw = P @ u, P @ w
    slab = height / 4 if probe else max(height / 2, 0.004)
    m = (np.abs(d - probe * height) < slab) & (np.hypot(pu, pw) < rmax)
    if only is not None:
        m &= only
    if m.sum() < 8:
        raise ValueError(f"no body section at {tuple(round(x, 3) for x in c)}")
    cu, cw = (pu[m].min() + pu[m].max()) / 2, (pw[m].min() + pw[m].max()) / 2
    centre = c + Vector(u * cu + w * cw)
    wall = 0.004
    size = (np.ptp(pu[m]) + 2 * (margin + wall), np.ptp(pw[m]) + 2 * (margin + wall), height)
    return _place(rot, size, centre), 0.0008 + margin


# --------------------------------------------------------------------------- build

def build_parts(job: Path, arm, body_obj, root, material, parts, labels, mat_path, only=None):
    cache = job / "gear/trellis"
    fams = {fam: prepare_family(fam, cache) for fam in FAMILY}
    body = Body(body_obj, job)
    report = {}
    made = []
    for i, part in enumerate(parts):
        if only is not None and i not in only:
            continue
        fam = FAM_OF[i]
        lo = fams[fam]
        lco = _coords(lo.data)
        dims = np.ptp(lco, axis=0)
        polys = [tuple(p.vertices) for p in lo.data.polygons]
        luv = np.empty(len(lo.data.loops) * 2)
        lo.data.uv_layers["CleanUV"].data.foreach_get("uv", luv)
        luv = luv.reshape(-1, 2)
        # UVs in polygon order (the new mesh's loops follow the polygon list).
        luv = luv[np.concatenate([np.arange(p.loop_start, p.loop_start + p.loop_total) for p in lo.data.polygons])]
        verts, faces, uvs, weights = [], [], [], []
        xs = lco[:, 0]
        half_inner = {1: float(xs[xs > 0].min()) if (xs > 0).any() else 0.0,
                      -1: float(xs[xs < 0].max()) if (xs < 0).any() else 0.0}
        for M, wrap, rigid, *extra in placements(i, part, body, arm, dims, half_inner):
            own_floor = [extra[0]] if extra and extra[0] is not None else []
            half = extra[1] if len(extra) > 1 else None
            M = np.array(M)
            src_polys = polys
            src_luv = luv
            keep = None
            if half is not None:   # only the faces on that side of the mesh, re-indexed
                sel = [k for k, f in enumerate(polys) if all(xs[v] * half > 0 for v in f)]
                keep = sorted({v for k in sel for v in polys[k]})
                remap = {v: n for n, v in enumerate(keep)}
                src_polys = [tuple(remap[v] for v in polys[k]) for k in sel]
                starts = np.cumsum([0] + [len(f) for f in polys])
                src_luv = np.concatenate([luv[starts[k]:starts[k + 1]] for k in sel])
            pts = (lco if keep is None else lco[keep]) @ M[:3, :3].T + M[:3, 3]
            if wrap is not None:
                pts = body.outside(pts, wrap)
            # Hard floor: nothing but the claw sheaths goes near the ground (pads and claws stay free).
            if own_floor:
                pts[:, 2] = np.maximum(pts[:, 2], own_floor[0])
            elif KIND[i] != "talon":
                floor = (PAW_BANDS[i][0] - 2) * MM if i in PAW_BANDS else FLOOR
                pts[:, 2] = np.maximum(pts[:, 2], floor)
            base = len(verts)
            verts.extend(map(tuple, pts))
            faces.extend(tuple(base + v for v in f) for f in src_polys)
            uvs.append(src_luv)
            if isinstance(rigid, str):
                weights.extend([{rigid: 1.0}] * len(pts))
            else:   # None: any bone; a set: only those bones
                weights.extend(body.weights(pts, rigid))
        row, col = divmod(i, GRID)
        uv = np.concatenate(uvs)
        uv = np.stack(((col + PAD + uv[:, 0] * (1 - 2 * PAD)) / GRID,
                       1 - (row + PAD + (1 - uv[:, 1]) * (1 - 2 * PAD)) / GRID), axis=1)
        name = f"RKG_{i:02}"
        old = bpy.data.objects.get(name)
        if old:
            bpy.data.objects.remove(old)
        mesh = bpy.data.meshes.new(labels[i])
        mesh.from_pydata(verts, [], faces)
        mesh.update()
        mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", uv.ravel())
        for p in mesh.polygons:
            p.use_smooth = True
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        obj.parent = root
        obj["upgrade"] = labels[i]
        obj["Material_Path"] = mat_path
        obj["source"] = "trellis"
        obj["family"] = fam
        obj.modifiers.new("Armature", "ARMATURE").object = arm
        groups = {}
        for vi, wd in enumerate(weights):
            # The game stores 16-bit weights that must sum to 65535: hand the exporter exact shares.
            q = {bone: int(wt * 65535) for bone, wt in wd.items()}
            top = max(q, key=q.get)
            q[top] += 65535 - sum(q.values())
            for bone, n in q.items():
                assert bone in arm.data.bones, bone
                if n > 0:
                    groups.setdefault(bone, {}).setdefault(n, []).append(vi)
        for bone, by_w in groups.items():
            vg = obj.vertex_groups.new(name=bone)
            for n, ids in by_w.items():
                vg.add(ids, n / 65535, "REPLACE")
        mesh.materials.append(material)
        report[name] = {"label": labels[i], "family": fam, "verts": len(verts), "tris": len(faces)}
        made.append(obj)
    for lo in fams.values():
        bpy.data.objects.remove(lo)
    check([o for o in root.children if o.get("source") == "trellis"], body)
    atlas(cache, job / "gear/maps")
    (job / "gear/trellis/report.json").write_text(json.dumps(report, indent=1))
    print("TRELLIS gear:", len(made), "parts,", sum(r["tris"] for r in report.values()), "tris")
    return made


def check(objs, body: Body):
    """No gear under the pads or around the claws, except the sheaths that ride on them."""
    claw_pts = []
    for paw in FRONT_PAWS:
        claws, _ = body.claws(paw)
        claw_pts += [(r, t) for r, t, _ in claws]
    tips = np.array([t for _, t in claw_pts])
    bad = []
    for obj in objs:
        i = int(obj.name[4:])
        co = _coords(obj.data)
        kind = KIND[i]
        if kind != "talon" and co[:, 2].min() < FLOOR - 1e-4:
            bad.append(f"{obj.name} {obj['upgrade']}: reaches {co[:, 2].min() * 1000:.1f} mm above the ground")
        near = np.min(np.linalg.norm(co[:, None, :] - tips[None], axis=2)) if kind != "talon" else 1
        if near < 0.008:
            bad.append(f"{obj.name} {obj['upgrade']}: {near * 1000:.1f} mm from a claw tip")
        if kind == "talon":
            if co[:, 2].min() < tips[:, 2].min() - 0.0015:
                bad.append(f"{obj.name} {obj['upgrade']}: sheath reaches below the claw tips")
    assert not bad, "claw/pad clearance:\n" + "\n".join(bad)


def atlas(cache: Path, maps: Path):
    """10 x 10 cells of 409 px, cell i = part i: its family bake, colour tinted per finish."""
    maps.mkdir(parents=True, exist_ok=True)
    cell = ATLAS // GRID
    pad = int(round(PAD * cell))
    inner = cell - 2 * pad
    out = {k: np.zeros((ATLAS, ATLAS, 4), dtype=np.float32) for k in ("color", "rough", "normal")}
    out["normal"][..., :] = (0.5, 0.5, 1.0, 1.0)
    out["rough"][..., :] = (0.6, 0.6, 0.6, 1.0)
    src = {}
    for kind in out:
        for fam in FAMILY:
            img = bpy.data.images.load(str(cache / f"{fam}_{kind}.png"))
            if kind != "color":
                img.colorspace_settings.name = "Non-Color"
            img.scale(inner, inner)
            a = np.array(img.pixels[:], dtype=np.float32).reshape(inner, inner, img.channels)
            if img.channels == 3:
                a = np.concatenate([a, np.ones((inner, inner, 1), np.float32)], 2)
            src[kind, fam] = a
            bpy.data.images.remove(img)
    for i in range(98):
        row, col = divmod(i, GRID)
        y0 = ATLAS - (row + 1) * cell   # Blender pixel rows start at the bottom
        x0 = col * cell
        for kind, arr in out.items():
            a = src[kind, FAM_OF[i]].copy()
            if kind == "color" and i in TINT:
                a[..., :3] = np.clip(a[..., :3] * np.array(TINT[i], np.float32), 0, 1)
            # Fill the padding with the edge texels so mips do not pull in the neighbour cell.
            a = np.pad(a, ((pad, pad), (pad, pad), (0, 0)), mode="edge")
            arr[y0:y0 + cell, x0:x0 + cell] = a
    out["normal"][..., 1] = 1.0 - out["normal"][..., 1]   # Blender bakes OpenGL (+Y); the game reads DirectX
    for kind, arr in out.items():
        img = bpy.data.images.new(f"RoboKitten_Gear_{kind}", ATLAS, ATLAS, alpha=False)
        if kind != "color":
            img.colorspace_settings.name = "Non-Color"
        img.pixels.foreach_set(arr.ravel())
        img.filepath_raw = str(maps / f"RoboKitten_Gear_{kind}.png")
        img.file_format = "PNG"
        img.save()
        bpy.data.images.remove(img)


def review(out_dir: Path, fams):
    """Top / front / side renders of each family GLB after CANON, with +X red, +Y green, +Z blue markers.
    blender -b -P _robo_kitten_gear_trellis.py -- review OUT_DIR [family ...]"""
    out_dir.mkdir(parents=True, exist_ok=True)
    for fam in fams:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        sc = bpy.context.scene
        obj = _import_glb(CONCEPTS / f"{fam}.glb")
        _normalize(obj, CANON.get(fam))
        for axis, col in ((0, (1, 0, 0, 1)), (1, (0, 1, 0, 1)), (2, (0, 0, 1, 1))):
            bpy.ops.mesh.primitive_cube_add(size=1)
            bar = bpy.context.active_object
            loc = [0, 0, 0]
            loc[axis] = 0.62
            bar.location = loc
            bar.scale = [0.2 if k == axis else 0.04 for k in range(3)]
            m = bpy.data.materials.new(f"axis{axis}")
            m.diffuse_color = col
            m.use_nodes = True
            m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = col
            m.node_tree.nodes["Principled BSDF"].inputs["Emission Color"].default_value = col
            m.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = 2.0
            bar.data.materials.append(m)
        sc.render.engine = "BLENDER_EEVEE"
        sc.render.resolution_x = sc.render.resolution_y = 420
        w = bpy.data.worlds.new("w")
        sc.world = w
        w.use_nodes = True
        w.node_tree.nodes["Background"].inputs[1].default_value = 2.0
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        sc.collection.objects.link(cam)
        sc.camera = cam
        cam.data.type = "ORTHO"
        cam.data.ortho_scale = 1.8
        for view, loc in (("top", (0, 0, 3)), ("front", (0, -3, 0)), ("side", (3, 0, 0)), ("persp", (2, -2, 1.6))):
            cam.location = loc
            cam.rotation_euler = (-Vector(loc)).to_track_quat("-Z", "Y").to_euler()
            sc.render.filepath = str(out_dir / f"{fam}_{view}.png")
            bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:]
    if args and args[0] == "review":
        review(Path(args[1]), args[2:] or list(FAMILY))


def fix_weight_sums(nif_path: Path) -> int:
    """The NIF exporter truncates each 16-bit skin weight on its own, so blended vertices sum to 65533-65534;
    the game data (and kitten_gear_art.read_part) need exactly 65535. Give the remainder to the largest weight
    in every .mesh the NIF names. Returns the number of vertices fixed."""
    import re
    import struct
    blob = nif_path.read_bytes()
    fixed = 0
    for ref in set(re.findall(rb"[a-f0-9]{20}\\[a-f0-9]{20}", blob)):
        path = nif_path.parent / ("geometries/" + ref.decode().replace("\\", "/") + ".mesh")
        data = bytearray(path.read_bytes())
        count = struct.unpack_from("<I", data, 4)[0]
        at = 8 + count * 2
        _, w, n = struct.unpack_from("<fII", data, at)
        at += 12 + n * 6
        for _ in range(5):
            at += 4 + 4 * struct.unpack_from("<I", data, at)[0]
        if not w:
            continue
        W = np.frombuffer(bytes(data[at + 4:at + 4 + 4 * w * n]), "<u2").reshape(n, w, 2).copy()
        total = W[:, :, 1].astype(np.int64).sum(1)
        bad = np.nonzero(total != 65535)[0]
        if not len(bad):
            continue
        top = W[bad, :, 1].argmax(1)
        W[bad, top, 1] = (W[bad, top, 1].astype(np.int64) + 65535 - total[bad]).astype(np.uint16)
        assert np.all(W[:, :, 1].astype(np.int64).sum(1) == 65535)
        data[at + 4:at + 4 + 4 * w * n] = W.tobytes()
        path.write_bytes(bytes(data))
        fixed += len(bad)
    return fixed
