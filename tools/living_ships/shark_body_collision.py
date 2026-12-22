"""Build the LivingShark's walkable shell: an invisible static model shaped like the shark's hollow skin.

The actor itself cannot carry it. creature_scaffold.py keeps the actor's movement capsules tiny (big ones shoved
the player), and bodies added to the actor's own bones are created by the game (linked bhkNPCollisionObjects on
every bone, 2026-12-12 ModBot readout) but block no character: a vanilla NPC dropped from 14 m fell straight
through the back (runs living_hull_actor_collision*_2026-12-12). Landed ships are walkable because the ship is its
own reference with its own collision, so the shark gets the same: a STAT (Arc_Stat_LivingSharkShell in
ArcaneConduit_LivingShips.esm) placed on the shark's pose, holding this model.

Shape: the body is a hollow tube of curved panels (SECTORS around each slice, one slice per spine bone, inner face
`thickness` under the skin; rays cast from the spine axis find the skin), so the pilot seat, bunk and the other
interior sockets keep room around them. Fins are a few solid convex pieces of the skin outside the tube; any fin
piece that would swallow an interior socket is dropped. Each piece is one static convex body on its own node, as
nif_collision's proven "solid" mode writes them.

Frames: skeleton.nif node rotations compose column-wise (world = parent_rot @ local_rot, translate =
parent_t + parent_rot @ t), checked 2026-12-12 against in-game node positions. The body mesh's model space is the
skeleton's bind space. In game the actor shows that space turned 180 degrees about Z (Head at actor +Y), so the
shell is written as (-x, -y, z).

    python shark_body_collision.py [--plan] [--out <shell.nif>] [--thickness 0.3]

Reads the staged body mesh and skeleton (Build/Data), writes Build/Data/Meshes/ArcaneConduit/LivingShips/
LivingShark_Shell.nif. Rerun after every body re-export.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import creature_collision as cc  # noqa: E402  (_node_name)
import nif_collision as nc  # noqa: E402

ACTOR = Path("Meshes", "Actors", "LivingShark")
SHELL = Path("Meshes", "ArcaneConduit", "LivingShips", "LivingShark_Shell.nif")
ACTOR_FRAME = np.diag([-1.0, -1.0, 1.0])       # bind space -> actor space (see Frames above)
SKELETON = ACTOR / "CharacterAssets" / "skeleton.nif"
BODY = ACTOR / "Mesh" / "LivingShark_Body" / "LivingShark_Body.nif"

# Spine bones, head to tail: each owns one slice of the body tube. Core_01 sits on Head, so Head takes the front
# (and the jaw); the slice borders lie halfway between neighbouring bones.
SPINE = ("Head", "Core_02", "Core_03", "Core_04", "Core_05", "Core_06", "Tail_01", "Tail_02", "Tail_03", "Tail_04")
# Fins: whatever skin sticks out of the tube near these bones becomes a few solid convex pieces on them.
FINS = ("Fin_Caudal_Upper", "Fin_Caudal_Lower", "Fin_Dorsal_01", "Fin_Dorsal_02", "Fin_Pectoral_L_01",
        "Fin_Pectoral_L_02", "Fin_Pectoral_R_01", "Fin_Pectoral_R_02", "Fin_Pelvic_L", "Fin_Pelvic_R")
LAYER = nc.LAYER_STATIC
SECTORS = 12               # panels around each slice
Y_STEP = 0.5               # m between ray rings along the body
FIN_PIECES = 6             # most solid pieces per fin bone
FIN_MARGIN = 0.25          # m outside the tube before skin counts as fin


def node_world(nif: nc.NifFile) -> dict[str, tuple[int, np.ndarray, np.ndarray]]:
    """name -> (block index, world translation, world rotation with local axes as columns)."""
    nodes = {i: nc.Node.parse(b) for i, (t, b) in enumerate(nif.blocks) if t == "NiNode"}
    parent = {c: i for i, n in nodes.items() for c in n.children if c in nodes}
    cache: dict[int, tuple[np.ndarray, np.ndarray]] = {}

    def solve(i: int) -> tuple[np.ndarray, np.ndarray]:
        if i not in cache:
            m = nodes[i].middle
            t = np.array(struct.unpack_from("<3f", m, 8))
            r = np.array(struct.unpack_from("<9f", m, 20)).reshape(3, 3)
            s = struct.unpack_from("<f", m, 56)[0]
            if abs(s - 1.0) > 1e-4:
                raise nc.CollisionError("scaled skeleton nodes are not supported")
            if i in parent:
                pt, pr = solve(parent[i])
                cache[i] = (pt + pr @ t, pr @ r)
            else:
                cache[i] = (t, r)
        return cache[i]

    return {cc._node_name(nif, nif.blocks[i][1]): (i, *solve(i)) for i in nodes}


def first_hits(tris: np.ndarray, origins: np.ndarray, dirs: np.ndarray, batch: int = 48) -> np.ndarray:
    """Distance to the nearest triangle along each ray (Moller-Trumbore), nan on a miss."""
    a, e1, e2 = tris[:, 0], tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]
    out = np.full(len(origins), np.nan)
    for s in range(0, len(origins), batch):
        o, d = origins[s:s + batch, None, :], dirs[s:s + batch, None, :]
        p = np.cross(d, e2[None])
        det = (e1[None] * p).sum(-1)
        ok = np.abs(det) > 1e-9
        inv = np.where(ok, 1.0 / np.where(ok, det, 1.0), 0.0)
        tv = o - a[None]
        u = (tv * p).sum(-1) * inv
        q = np.cross(tv, e1[None])
        v = (d * q).sum(-1) * inv
        t = (e2[None] * q).sum(-1) * inv
        hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 0.05)
        t = np.where(hit, t, np.inf).min(axis=1)
        out[s:s + batch] = np.where(np.isfinite(t), t, np.nan)
    return out


def tube_rays(tris: np.ndarray, spine_pts: np.ndarray, ys: np.ndarray, angles: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """First skin hit of a ray from the spine axis outwards, per (y, angle). Returns (radius, centre xz);
    radius is nan where the ray hits nothing."""
    order = np.argsort(spine_pts[:, 1])
    sy = spine_pts[order, 1]
    cx = np.interp(ys, sy, spine_pts[order, 0])
    cz = np.interp(ys, sy, spine_pts[order, 2])
    origins, dirs = [], []
    for i, y in enumerate(ys):
        for a in angles:
            origins.append((cx[i], y, cz[i]))
            dirs.append((np.cos(a), 0.0, np.sin(a)))
    origins, dirs = np.array(origins), np.array(dirs)
    # Rays never change Y. Limit each ring to triangles crossing its plane.
    low,high=tris[:,:,1].min(1),tris[:,:,1].max(1)
    radius=np.empty(len(origins))
    for i,y in enumerate(ys):
        ring=slice(i*len(angles),(i+1)*len(angles))
        subset=tris[(low<=y+1e-6)&(high>=y-1e-6)]
        radius[ring]=first_hits(subset,origins[ring],dirs[ring]) if len(subset) else np.nan
    return radius.reshape(len(ys), len(angles)), np.stack([cx, cz], axis=1)


def shell_container(body: bytes) -> nc.NifFile:
    """A NIF holding only the body NIF's root node (no children, no extra data) and a BSXFlags block."""
    src = nc.NifFile(body)
    root = nc.Node.parse(src.blocks[0][1])
    bsx = next(b for t, b in src.blocks if t == "BSXFlags")
    root.extra, root.children, root.collision = [1], [], -1
    src.blocks = [("NiNode", root.encode()), ("BSXFlags", bytearray(bsx))]
    struct.pack_into("<I", src.blocks[1][1], 4, nc.BSX_HAVOK)
    return src


def build(skeleton: bytes, body: bytes, *, thickness: float, fin_tolerance: float = 0.3) -> tuple[bytes, dict]:
    world = node_world(nc.NifFile(skeleton))
    missing = [b for b in SPINE + FINS if b not in world]
    if missing:
        raise nc.CollisionError(f"skeleton lacks bones {missing}")
    sockets = np.array([t for n, (_i, t, _r) in world.items() if n.startswith("Mount_")])
    model = nc.NifFile(body)
    # The separate inner film, pads and opening pod must never plug the hollow.
    # This is a read-only triangle list, not the output block table.
    if "View_Front" in model.strings:
        model.blocks = [(k,b) for k,b in model.blocks if k!="BSGeometry" or
                        model.strings[struct.unpack_from("<i",b)[0]].split('_Part')[0] in ("View_Front","LivingShark_Body")]
    tris, used = nc.nif_triangles(model, render=True)
    if "View_Front" in model.strings and len(tris)!=(116130 if "LivingShark_Body_Part01" in model.strings else 44000):
        raise nc.CollisionError("Incomplete split hull; do not stage its collision")

    spine_pts = np.stack([world[b][1] for b in SPINE])
    y0, y1 = float(tris[..., 1].min()), float(tris[..., 1].max())
    ys = np.arange(y0 + 0.05, y1 - 0.05 + 1e-6, Y_STEP)
    ys = np.append(ys, y1 - 0.05) if ys[-1] < y1 - 0.06 else ys
    angles = np.linspace(0.0, 2 * np.pi, SECTORS * 2, endpoint=False)        # two rays per panel edge span
    radius, centre = tube_rays(tris, spine_pts, ys, angles)

    # Slice borders: halfway between spine bones (sorted along y).
    order = np.argsort(spine_pts[:, 1])
    bone_y = spine_pts[order, 1]
    cuts = np.concatenate([[-np.inf], (bone_y[:-1] + bone_y[1:]) / 2, [np.inf]])
    report: dict = {"shapes": used, "triangles": int(len(tris)), "rings": int(len(ys)), "bones": {}}
    per_bone: dict[str, list] = {}
    na = len(angles)
    for k, bi in enumerate(order):
        bone = SPINE[bi]
        rows = np.where((ys >= cuts[k] - Y_STEP / 2) & (ys <= cuts[k + 1] + Y_STEP / 2))[0]
        rows = rows[(ys[rows] >= cuts[k] - Y_STEP) & (ys[rows] <= cuts[k + 1] + Y_STEP)]
        if len(rows) < 2:
            continue
        for s in range(SECTORS):
            cols = [(2 * s + j) % na for j in range(3)]                      # shared edge rays: no seams
            outer, inner = [], []
            for r in rows:
                cx, cz = centre[r]
                for c in cols:
                    rad = radius[r, c]
                    if not np.isfinite(rad):
                        continue
                    a = angles[c]
                    d = np.array([np.cos(a), 0.0, np.sin(a)])
                    base = np.array([cx, ys[r], cz])
                    outer.append(base + d * rad)
                    inner.append(base + d * max(rad - thickness, 0.05))
            if len(outer) < 4:
                continue
            per_bone.setdefault(bone, []).append(np.array(outer + inner))

    # Fins: skin outside the tube (by more than FIN_MARGIN), grouped by nearest fin bone.
    mid = tris.mean(axis=1)
    ry = np.clip(np.searchsorted(ys, mid[:, 1]), 0, len(ys) - 1)
    rel = np.stack([mid[:, 0] - centre[ry, 0], mid[:, 2] - centre[ry, 1]], axis=1)
    rr = np.linalg.norm(rel, axis=1)
    ang = np.mod(np.arctan2(rel[:, 1], rel[:, 0]), 2 * np.pi)
    col = np.round(ang / (2 * np.pi / na)).astype(int) % na
    tube_r = radius[ry, col]
    outside = ~np.isfinite(tube_r) | (rr > tube_r + FIN_MARGIN)
    fin_pts = np.stack([world[b][1] for b in FINS])
    near = np.argmin(((mid[:, None, :] - fin_pts[None]) ** 2).sum(axis=2), axis=1)
    dropped = 0
    for k, bone in enumerate(FINS):
        part = tris[outside & (near == k)]
        if len(part) < 4:
            continue
        pieces, _err = nc.convex_pieces(part, "solid", fin_tolerance, FIN_PIECES, min_size=0.5)
        for pts in pieces:
            hull = nc._hull(pts)
            if hull is not None and len(sockets) and \
                    ((sockets @ hull.equations[:, :3].T + hull.equations[:, 3]) <= 0).all(axis=1).any():
                dropped += 1                                              # would fill an interior socket
                continue
            per_bone.setdefault(bone, []).append(pts)

    # A single level crown and two shallow end ramps. Work in actor
    # metres, then return to bind coordinates for the common hull writer.
    # Stop short of the pod at y=-3.62. The bottom is inside the outer skin.
    # Shift starboard to leave the dorsal docking socket clear.
    x = float((ACTOR_FRAME @ world["Core_04"][1])[0]) + 0.32
    top = 10.56
    def strip(start, end, z0, z1):
        points = np.array([(x+dx,y,z-dz) for dx in (-0.89,0.89)
                           for y,z in ((start,z0),(end,z1)) for dz in (0.0,0.24)])
        return points @ ACTOR_FRAME
    pads = [strip(-2.25,2.55,top,top), strip(-2.93,-2.25,10.28,top),
            strip(2.55,4.20,top,9.82)]
    for pad in pads:
        hull = nc._hull(pad)
        if hull is None or (len(sockets) and
                ((sockets @ hull.equations[:,:3].T + hull.equations[:,3]) <= 0).all(axis=1).any()):
            raise nc.CollisionError("Back strip degenerate or covering a socket")
    from crew_deck import points, reserve_cabin
    for bone, shapes in per_bone.items():
        cut = reserve_cabin([p @ ACTOR_FRAME.T for p in shapes])
        per_bone[bone] = [p @ ACTOR_FRAME for p in cut]
    per_bone["Cabin"] = [np.array(panel) @ ACTOR_FRAME for panel in points()]
    per_bone["BackStrip"] = pads
    report["deck_actor_xyz"] = [x, 0.15, top]
    nif = shell_container(body)
    blobs = []
    for bone, sets in per_bone.items():
        hulls = [h for h in (nc.hull_faces(p @ ACTOR_FRAME.T) for p in sets) if h is not None]
        blobs += [nc.convex_body_blob(*h, layer=LAYER) for h in hulls]
        report["bones"][bone] = len(hulls)
    nc.attach(nif, blobs)
    report["pieces"] = len(blobs)
    report["fin_pieces_dropped_for_sockets"] = dropped
    report["rays_missed"] = int(np.isnan(radius).sum())
    out = nif.encode()
    for t_, b_ in nc.NifFile(out).blocks:
        if t_ == "bhkPhysicsSystem":
            nc.Tagfile(bytes(b_[4:]))
    return out, report


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--skeleton", type=Path, default=nc.sfpaths.STAGE / SKELETON)
    ap.add_argument("--body", type=Path, default=nc.sfpaths.STAGE / BODY)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--thickness", type=float, default=0.3)
    ap.add_argument("--plan", action="store_true", help="report only, write nothing")
    args = ap.parse_args(argv)
    data, report = build(args.skeleton.read_bytes(), args.body.read_bytes(),
                         thickness=args.thickness)
    print(report["bones"])
    print({k: v for k, v in report.items() if k != "bones"})
    if not args.plan:
        out = args.out or nc.sfpaths.STAGE / SHELL
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(data)
        print(f"wrote {out} ({len(data)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
