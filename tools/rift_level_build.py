"""Infinite Rift level geometry: voxel volume -> pieces -> NIF, per level.

One real interior cell per Rift level (rift_levels.json). Interiors have no
planet heightmap, so every level gets its own floor / wall / ceiling meshes:

  stage 1 (voxel)   the stem's coded landing ground (sfform.landing_ground_spec
                    + _sculpt_overlay_meters) is the base floor; the level is
                    closed into a cavity and carved by `terrain.shape`. The
                    volume is a signed-distance voxel grid (OpenVDB, inside
                    headless Blender); the surface is meshed, decimated, cut
                    into pieces (< 65,535 verts each), UV'd and written as GLB.
  stage 2 (export)  each piece GLB -> NIF + hashed .mesh through the project's
                    Geometry Bridge exporter (same operator export-fx uses),
                    validated, then staged under Build/Data.
  manifest          pieces, bounds, entry / gate pads, prop slots, the Rift
                    code's own anchor points mapped into the level, and box
                    collision primitives (see COLLISION below).
  props (--props)   hero prop plan per level; `--props run` makes them with the
                    local SD + TRELLIS servers under the gpu_hub job lease.

  python ArcaneConduit/tools/rift_level_build.py --level Skyneedle
  python ArcaneConduit/tools/rift_level_build.py --all --stage voxel
  python ArcaneConduit/tools/rift_level_build.py --level Clockwork --stage export
  python ArcaneConduit/tools/rift_level_build.py --level Clockwork --props plan
  python ArcaneConduit/tools/rift_level_build.py --list

Work folder:  Build/RiftLevels/<Stem>/   (job.json, pieces/*.glb, level.glb,
              preview.png, manifest.json, collision_boxes.json, props.json)
Stage:        Build/Data/Meshes/ArcaneConduit/Rift/<Stem>/*.nif
              Build/Data/geometries/<hash>/<hash>.mesh
Nothing is written into Data/.

SCALE. Starfield world units are metres. RiftDungeon.cpp places its refs at
x -160..530, y -130..216 "units", which read as metres would be a 700 m floor;
the level is built at RIFT_CODE_SCALE (0.1): those points land inside an
80 x 48 m room, x -22..58, y -20..28, entry pad at the cell origin. The mapped
anchor points and the floor height under each are in the manifest.

COLLISION. NIFs written by the Geometry Bridge carry no Havok
(bhkNPCollisionObject / bhkPhysicsSystem); vanilla walkable statics do, inside
the NIF. Nothing in this repo writes that data. The fallback here is engine
box primitives: Starfield.esm has STAT CollisionMarker (0x00000021) placed
3,361 times with a 32-byte XPRM box. The solid voxels are covered with
axis-aligned boxes (collision_boxes.json) for a later record step to place.
Not tested in game.

The same file runs inside Blender (`blender --background --python <this> --
<job.json>`); the driver starts that itself.
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

try:
    import bpy  # noqa: F401
    IN_BLENDER = True
except ImportError:
    IN_BLENDER = False

# --------------------------------------------------------------------------- #
# Shared constants (driver and Blender side)
# --------------------------------------------------------------------------- #

RIFT_CODE_SCALE = 0.1          # RiftDungeon.cpp units -> level metres
ROOM_X = (-22.0, 58.0)         # level frame, metres, cell origin = entry pad
ROOM_Y = (-20.0, 28.0)
SHELL = 1.5                    # solid margin kept around the frame
ENTRY_XY = (0.0, 0.0)
GATE_XY = (42.0, 0.0)          # RiftDungeon floor-0 gate (420, 0) * scale
PAD_R = 3.0                    # flat clear pad radius
PAD_CLEAR = 2.8                # clear height above a pad
HGRID_STEP = 0.5               # base height grid resolution handed to Blender
HGRID_SAMPLES_PER_M = 3.0      # sfform 384² samples per level metre
TILE = 20.0                    # piece tile edge, metres
MAX_VERTS = 60000              # per piece, under the 65,535 .mesh limit
UV_METRES = 4.0                # one UV tile per 4 m (world-space box projection)
PREVIEW_SIZE = 640
MESH_REL = "Meshes/ArcaneConduit/Rift"
MAT_REL = "Materials\\ArcaneConduit\\Rift"

# z range of the voxel domain per shape (metres, entry pad = 0)
SHAPE_Z = {
    "spire": (-4, 46), "ceiling_sea": (-6, 24), "weft_grove": (-5, 13),
    "rail_canyon": (-14, 14), "sea_stacks": (-10, 16), "overlap": (-9, 17),
    "circle_field": (-4, 16), "grid_shell": (-5, 14), "deep_city": (-6, 22),
    "float_isles": (-22, 18), "impact_glass": (-8, 16), "foundry": (-5, 13),
    "crooked_city": (-4, 28), "neon_lattice": (-11, 16), "dunes": (-5, 18),
    "razor_ice": (-4, 16), "gear_halls": (-4, 13), "gaze_field": (-4, 22),
    "chained_canopy": (-4, 24),
}
# Gaussian blur of the base height grid (metres); keeps planet steps walkable
SHAPE_BLUR = {"spire": 0.45, "grid_shell": 0.0, "razor_ice": 0.5}
# shapes whose route is meant to have jump / bridge gaps
SHAPE_GAPS = {"float_isles", "sea_stacks", "grid_shell"}

# RiftDungeon.cpp ApplyFloorLayout base positions (code units)
RIFT_ANCHORS = {
    "gate_floor0": (420.0, 0.0, 24.0),
    "gate_jitter_centre": (380.0, 0.0, 24.0),
    "beacon": (-160.0, 120.0, 24.0),
    "bloom": (280.0, 180.0, 24.0),
    "pad_0": (220.0, -80.0, 0.0),
    "pad_1": (260.0, 60.0, 0.0),
    "pad_2": (320.0, -40.0, 0.0),
    "pad_3": (360.0, 100.0, 0.0),
    "pad_4": (480.0, 40.0, 0.0),
    "feature_mist": (200.0, 20.0, 8.0),
    "feature_crush": (400.0, -10.0, 8.0),
    "feature_teeth": (300.0, 80.0, 8.0),
}


def stem_seed(stem: str, salt: int = 0) -> int:
    h = 2166136261
    for ch in f"{stem}:{salt}".encode():
        h = ((h ^ ch) * 16777619) & 0xFFFFFFFF
    return h


# =========================================================================== #
# Blender side
# =========================================================================== #
if IN_BLENDER:
    import numpy as np

    PI = math.pi

    # ---------------------------------------------------------------- noise --
    def _hash2(a, b, seed):
        n = (a * 374761393 + b * 668265263 + seed * 1442695041) & 0xFFFFFFFF
        n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
        n ^= n >> 16
        return n.astype(np.float64) / 0xFFFFFFFF * 2.0 - 1.0

    def vnoise(x, y, seed):
        """Value noise in [-1, 1] on arrays."""
        x = np.asarray(x, np.float64)
        y = np.asarray(y, np.float64)
        xi = np.floor(x).astype(np.int64)
        yi = np.floor(y).astype(np.int64)
        xf = x - xi
        yf = y - yi
        u = xf * xf * (3 - 2 * xf)
        w = yf * yf * (3 - 2 * yf)
        a = _hash2(xi, yi, seed)
        b = _hash2(xi + 1, yi, seed)
        c = _hash2(xi, yi + 1, seed)
        d = _hash2(xi + 1, yi + 1, seed)
        return (a + (b - a) * u) * (1 - w) + (c + (d - c) * u) * w

    def fbm(x, y, seed, octaves=3):
        out = 0.0
        amp = 1.0
        tot = 0.0
        for o in range(octaves):
            out = out + amp * vnoise(x * (2 ** o), y * (2 ** o), seed + o * 101)
            tot += amp
            amp *= 0.5
        return out / tot

    def sstep(e0, e1, x):
        t = np.clip((x - e0) / np.maximum(1e-9, e1 - e0), 0.0, 1.0)
        return t * t * (3 - 2 * t)

    def smin(a, b, k):
        h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
        return b + (a - b) * h - k * h * (1 - h)

    def blur2(a, sigma_cells):
        if sigma_cells <= 0.05:
            return a
        r = max(1, int(round(sigma_cells * 2.5)))
        k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma_cells) ** 2)
        k /= k.sum()
        p = np.pad(a, ((r, r), (0, 0)), mode="edge")
        a = sum(k[i] * p[i:i + a.shape[0]] for i in range(2 * r + 1))
        p = np.pad(a, ((0, 0), (r, r)), mode="edge")
        return sum(k[i] * p[:, i:i + a.shape[1]] for i in range(2 * r + 1))

    # ------------------------------------------------------------------ ctx --
    class Ctx:
        """Voxel frame + the stem's base floor. SDF convention: d < 0 is solid."""

        def __init__(self, job):
            self.job = job
            self.stem = job["stem"]
            self.shape = job["shape"]
            self.v = v = float(job["voxel"])
            self.seed = int(job["seed"])
            self.rng = np.random.default_rng(self.seed)
            z0, z1 = SHAPE_Z[self.shape]
            self.zr = (float(z0), float(z1))
            self.origin = np.array([ROOM_X[0] - SHELL, ROOM_Y[0] - SHELL, z0 - SHELL])
            ext = np.array([ROOM_X[1] + SHELL, ROOM_Y[1] + SHELL, z1 + SHELL]) - self.origin
            self.n = tuple(int(math.ceil(e / v)) + 1 for e in ext)
            self.x = self.origin[0] + np.arange(self.n[0]) * v
            self.y = self.origin[1] + np.arange(self.n[1]) * v
            self.z = self.origin[2] + np.arange(self.n[2]) * v
            self.X = self.x[:, None, None].astype(np.float32)
            self.Y = self.y[None, :, None].astype(np.float32)
            self.Z = self.z[None, None, :].astype(np.float32)
            self.x2 = self.x[:, None] + 0 * self.y[None, :]
            self.y2 = self.y[None, :] + 0 * self.x[:, None]
            self.H0 = self._base_floor()
            self.entry = (ENTRY_XY[0], ENTRY_XY[1], 0.0)
            self.gate = (GATE_XY[0], GATE_XY[1], 0.0)
            self.heroes = []      # (x, y, z hint, label)
            self.notes = []

        def _base_floor(self):
            g = np.array(self.job["hgrid"], np.float64)        # [ix][iy], metres rel. pad
            step = float(self.job["hgrid_step"])
            gx = (self.x - ROOM_X[0]) / step
            gy = (self.y - ROOM_Y[0]) / step
            gx = np.clip(gx, 0, g.shape[0] - 1.001)
            gy = np.clip(gy, 0, g.shape[1] - 1.001)
            ix = np.floor(gx).astype(int)
            iy = np.floor(gy).astype(int)
            fx = (gx - ix)[:, None]
            fy = (gy - iy)[None, :]
            a = g[np.ix_(ix, iy)]
            b = g[np.ix_(ix + 1, iy)]
            c = g[np.ix_(ix, iy + 1)]
            d = g[np.ix_(ix + 1, iy + 1)]
            h = (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy
            return blur2(h, SHAPE_BLUR.get(self.shape, 0.8) / self.v)

        # 2D helpers ------------------------------------------------------- #
        def n2(self, scale, salt=0, octaves=3):
            return fbm(self.x2 / scale, self.y2 / scale, (self.seed + salt * 7919) & 0x7FFFFFFF, octaves)

        def r2(self, cx, cy):
            return np.hypot(self.x2 - cx, self.y2 - cy)

        def at(self, H, x, y):
            i = int(np.clip(round((x - self.origin[0]) / self.v), 0, self.n[0] - 1))
            j = int(np.clip(round((y - self.origin[1]) / self.v), 0, self.n[1] - 1))
            return float(H[i, j])

        def flat(self, H, pads, r0=PAD_R + 0.5, r1=PAD_R + 4.5):
            """Blend a height map to pad height around each (x, y, z)."""
            H = H.copy()
            for (px, py, pz) in pads:
                t = sstep(r0, r1, self.r2(px, py))
                H = pz + (H - pz) * t
            return H

        def dome(self, h_mid, h_edge, salt=11, rough=0.8):
            cx = (ROOM_X[0] + ROOM_X[1]) / 2
            cy = (ROOM_Y[0] + ROOM_Y[1]) / 2
            q = ((self.x2 - cx) / ((ROOM_X[1] - ROOM_X[0]) / 2)) ** 2 + ((self.y2 - cy) / ((ROOM_Y[1] - ROOM_Y[0]) / 2)) ** 2
            return h_edge + (h_mid - h_edge) * np.clip(1 - q, 0, 1) + rough * self.n2(6.0, salt)

        # 3D helpers ------------------------------------------------------- #
        def terrain(self, H, C=None):
            d = self.Z - H[:, :, None].astype(np.float32)
            if C is not None:
                d = np.minimum(d, C[:, :, None].astype(np.float32) - self.Z)
            return d

        def room(self, wobble=1.2, inset=0.0, salt=5):
            """Solid outside the level frame (rounded, noisy walls)."""
            cx = (ROOM_X[0] + ROOM_X[1]) / 2
            cy = (ROOM_Y[0] + ROOM_Y[1]) / 2
            hx = (ROOM_X[1] - ROOM_X[0]) / 2 - inset
            hy = (ROOM_Y[1] - ROOM_Y[0]) / 2 - inset
            rad = 6.0
            qx = np.abs(self.x2 - cx) - (hx - rad)
            qy = np.abs(self.y2 - cy) - (hy - rad)
            sd = np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - rad
            sd = sd + wobble * (self.n2(5.0, salt) * 0.5 + 0.5)
            return (-sd)[:, :, None].astype(np.float32) + 0 * self.Z

        def cyl(self, cx, cy, r):
            return np.hypot(self.X - cx, self.Y - cy) - r

        def slab(self, z0, z1):
            return np.maximum(z0 - self.Z, self.Z - z1)

        def box(self, cx, cy, cz, hx, hy, hz, yaw=0.0, tilt=0.0, tilt_axis=0.0):
            """Rotated box SDF. yaw about z; tilt about a horizontal axis at tilt_axis."""
            px = self.X - cx
            py = self.Y - cy
            pz = self.Z - cz
            if tilt:
                ca, sa = math.cos(tilt_axis), math.sin(tilt_axis)
                u = px * ca + py * sa          # along the lean direction
                w = -px * sa + py * ca
                ct, st = math.cos(tilt), math.sin(tilt)
                u2 = u * ct - pz * st
                pz = u * st + pz * ct
                px = u2 * ca - w * sa
                py = u2 * sa + w * ca
            c, s = math.cos(yaw), math.sin(yaw)
            qx = np.abs(px * c + py * s) - hx
            qy = np.abs(-px * s + py * c) - hy
            qz = np.abs(pz) - hz
            return np.maximum(np.maximum(qx, qy), qz)

        def capsule(self, a, b, r):
            ax, ay, az = a
            bx, by, bz = b
            dx, dy, dz = bx - ax, by - ay, bz - az
            ll = dx * dx + dy * dy + dz * dz
            t = np.clip(((self.X - ax) * dx + (self.Y - ay) * dy + (self.Z - az) * dz) / max(ll, 1e-9), 0, 1)
            return np.sqrt((self.X - ax - t * dx) ** 2 + (self.Y - ay - t * dy) ** 2 + (self.Z - az - t * dz) ** 2) - r

        def sphere(self, cx, cy, cz, r, sx=1.0, sy=1.0, sz=1.0):
            return (np.sqrt(((self.X - cx) / sx) ** 2 + ((self.Y - cy) / sy) ** 2 + ((self.Z - cz) / sz) ** 2) - r) * min(sx, sy, sz)

        def scatter(self, count, min_dist, avoid=(), avoid_r=7.0, margin=6.0, tries=4000):
            """Seeded points in the frame, apart from each other and from `avoid`."""
            pts = []
            for _ in range(tries):
                if len(pts) >= count:
                    break
                x = self.rng.uniform(ROOM_X[0] + margin, ROOM_X[1] - margin)
                y = self.rng.uniform(ROOM_Y[0] + margin, ROOM_Y[1] - margin)
                if any(math.hypot(x - a[0], y - a[1]) < avoid_r for a in avoid):
                    continue
                if any(math.hypot(x - p[0], y - p[1]) < min_dist for p in pts):
                    continue
                pts.append((x, y))
            return pts

    # --------------------------------------------------------------- shapes --
    # Each returns the SDF (d < 0 solid) and may move c.entry / c.gate and add
    # c.heroes. All are seeded through c.rng / c.seed and sized by constants at
    # the top of the function.

    def sh_spire(c):
        """One needle peak; a ledge spirals up it to the gate platform."""
        cx, cy, top = 30.0, 4.0, 40.0
        pitch, turns, width, thick = 7.0, 3.5, 3.8, 1.0
        th0 = PI                                   # ledge starts facing the entry
        base_r, tip_r = 9.0, 2.2
        H = c.H0 * 0.6
        sx, sy = cx + (base_r + width * 0.5) * math.cos(th0), cy + (base_r + width * 0.5) * math.sin(th0)
        zb = c.at(H, sx, sy)
        H = c.flat(H, [c.entry, (sx, sy, zb)])
        d = np.minimum(c.terrain(H, c.dome(44.0, 30.0)), c.room())
        rr = np.hypot(c.X - cx, c.Y - cy)
        ang = np.arctan2(c.Y - cy, c.X - cx)
        rad = tip_r + (base_r - tip_r) * np.clip(1 - c.Z / top, 0, 1) ** 1.6
        rad = rad + 0.5 * np.sin(ang * 5 + c.Z * 0.35 + c.seed % 7)
        d = np.minimum(d, np.maximum(rr - rad, c.Z - top) * 0.7)
        th = np.mod(ang - th0, 2 * PI)
        u = (c.Z - (zb - 0.2)) / pitch - th / (2 * PI)
        fl = np.floor(u)
        h_above = (u - fl) * pitch
        h_below = (fl + 1 - u) * pitch
        s_up = fl + 1 + th / (2 * PI)
        ok = (s_up >= 0) & (s_up <= turns)
        sdz = np.where(h_below < thick, -np.minimum(thick - h_below, h_below), np.minimum(h_above, h_below - thick))
        sdz = np.where(ok, sdz, 1.0)
        d = np.minimum(d, np.maximum(sdz, rr - (rad + width)))
        ge = th0 + turns * 2 * PI
        gz = zb - 0.2 + pitch * turns
        gr = tip_r + (base_r - tip_r) * max(0.0, 1 - gz / top) ** 1.6 + width * 0.75
        c.gate = (cx + gr * math.cos(ge), cy + gr * math.sin(ge), gz)
        c.heroes += [(sx - 4.0, sy, zb, "spire_foot"), (cx + 16.0, cy - 12.0, 0.0, "needle_field")]
        c.notes.append(f"needle at ({cx},{cy}), ledge pitch {pitch} m x {turns} turns, gate on the top landing")
        return d

    def sh_ceiling_sea(c):
        """Dry seabed under a flat 'water' ceiling with gravity wells rising into it."""
        sea_z, well_r, well_h = 8.5, 4.2, 12.0
        H = c.flat(c.H0 * 0.8 + 0.5 * np.sin(c.x2 * 0.55 + 2.0 * c.n2(9.0, 1)), [c.entry, c.gate])
        C = sea_z + 0.25 * np.sin(c.x2 * 0.8) * np.sin(c.y2 * 0.7) + 0 * c.x2
        wells = c.scatter(5, 13.0, avoid=[c.entry, c.gate], avoid_r=8.0, margin=9.0)
        for (wx, wy) in wells:
            r = c.r2(wx, wy)
            C = np.maximum(C, sea_z + well_h * (1 - sstep(well_r - 0.6, well_r + 0.6, r)))
            H = H + 1.6 * (1 - sstep(0.0, well_r * 1.6, r))          # mound under each well
        H = c.flat(H, [c.entry, c.gate])
        d = np.minimum(c.terrain(H, C), c.room(wobble=0.6))
        for (wx, wy) in wells:                                      # ledge ring inside each well
            ring = np.maximum(np.abs(np.hypot(c.X - wx, c.Y - wy) - (well_r - 0.6)) - 0.9, c.slab(sea_z + 4.0, sea_z + 4.8))
            d = np.minimum(d, ring)
            c.heroes.append((wx, wy, 1.0, "gravity_well"))
        return d

    def sh_weft_grove(c):
        """Root arches and woven hollows; no straight wall."""
        arches = 11
        H = c.flat(c.H0 * 0.7 + 0.8 * c.n2(7.0, 2), [c.entry, c.gate])
        C = 7.0 + 3.0 * c.n2(8.0, 3) - 2.5 * np.clip(c.n2(4.0, 4), 0, 1)
        d = np.minimum(c.terrain(H, C), c.room(wobble=5.0))
        pts = c.scatter(arches, 8.0, avoid=[c.entry, c.gate], avoid_r=6.5)
        for i, (ax, ay) in enumerate(pts):
            R = c.rng.uniform(3.2, 5.5)
            tube = c.rng.uniform(0.55, 0.95)
            yaw = c.rng.uniform(0, PI)
            px, py = c.X - ax, c.Y - ay
            u = px * math.cos(yaw) + py * math.sin(yaw)
            w = -px * math.sin(yaw) + py * math.cos(yaw)
            z = c.Z - (c.at(H, ax, ay) - 0.4)
            ring = np.hypot(np.hypot(u, z) - R, w * (1 + 0.15 * np.sin(u))) - tube
            d = smin(d, ring, 0.8)
            if i < 3:
                c.heroes.append((ax, ay, c.at(H, ax, ay), "root_arch"))
        for (kx, ky) in c.scatter(6, 9.0, avoid=[c.entry, c.gate] + pts, avoid_r=6.0):   # woven pillars
            d = smin(d, c.cyl(kx, ky, 1.1) + 0.5 * np.sin(c.Z * 1.3 + kx), 1.2)
        return d

    def sh_rail_canyon(c):
        """A canyon cut across the room, crossed by iron spans."""
        half_w, depth, spans = 6.5, 10.0, 4
        a, b = (-22.0, 26.0), (58.0, -22.0)                      # canyon axis
        ux, uy = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(ux, uy)
        ux, uy = ux / ln, uy / ln
        along = (c.x2 - a[0]) * ux + (c.y2 - a[1]) * uy
        across = -(c.x2 - a[0]) * uy + (c.y2 - a[1]) * ux + 2.5 * np.sin(along * 0.13 + c.seed % 5)
        cut = 1 - sstep(half_w - 1.5, half_w + 1.0, np.abs(across))
        rim = c.H0 * 0.6 + 0.3 * c.n2(5.0, 1)
        H = rim * (1 - cut) + (-depth + 0.8 * c.n2(4.0, 2)) * cut
        H = c.flat(H, [c.entry, c.gate])
        d = np.minimum(c.terrain(H, c.dome(13.0, 9.0)), c.room())
        for i in range(spans):
            t = (i + 0.7) / (spans + 0.4) * ln + c.rng.uniform(-2.0, 2.0)
            mx, my = a[0] + ux * t, a[1] + uy * t
            yaw = math.atan2(uy, ux) + PI / 2 + c.rng.uniform(-0.15, 0.15)
            z = max(c.at(rim, mx - uy * 9, my + ux * 9), c.at(rim, mx + uy * 9, my - ux * 9)) + 0.1
            d = np.minimum(d, c.box(mx, my, z - 0.4, half_w + 4.0, 1.6, 0.4, yaw=yaw))          # deck
            for side in (-1.3, 1.3):                                                             # rails
                ox, oy = side * math.cos(yaw + PI / 2), side * math.sin(yaw + PI / 2)
                d = np.minimum(d, c.box(mx + ox, my + oy, z + 0.25, half_w + 4.0, 0.14, 0.25, yaw=yaw))
            d = np.minimum(d, c.box(mx, my, z - 0.4 - depth / 2, 0.7, 0.7, depth / 2, yaw=yaw))   # pier
            if i in (0, spans - 1):
                c.heroes.append((mx, my, z, "iron_span"))
        for off in (-1.2, 1.2):                                   # track along the canyon floor
            p0 = (a[0] + ux * 6 - uy * off, a[1] + uy * 6 + ux * off, -depth + 1.0)
            p1 = (b[0] - ux * 6 - uy * off, b[1] - uy * 6 + ux * off, -depth + 1.0)
            d = np.minimum(d, c.capsule(p0, p1, 0.28))
        return d

    def sh_sea_stacks(c):
        """Rock stacks standing in open water; gaps are for the lightning bridges."""
        water_floor, extra = -7.0, 9
        chain = [(0.0, 0.0), (9.5, 4.5), (18.5, -3.5), (27.0, 3.0), (35.0, -2.5), (42.0, 0.0)]
        stacks = [(x + c.rng.uniform(-1, 1) * (0 < i < 5), y + c.rng.uniform(-1.5, 1.5) * (0 < i < 5)) for i, (x, y) in enumerate(chain)]
        stacks += c.scatter(extra, 9.0, avoid=stacks, avoid_r=9.0)
        H = water_floor + 0.25 * c.H0 + 0.7 * c.n2(6.0, 1)
        d = np.minimum(c.terrain(H, c.dome(15.0, 10.0)), c.room())
        ang_n = 0.6 * c.n2(2.5, 9)[:, :, None].astype(np.float32)
        for i, (sx, sy) in enumerate(stacks):
            r = 3.6 if i in (0, 5) else c.rng.uniform(2.6, 4.2)
            top = 0.0 if i in (0, 5) else c.rng.uniform(-0.6, 2.4)
            flare = 0.9 * np.clip((top - c.Z) / 8.0, 0, 1)
            col = np.maximum(c.cyl(sx, sy, r) - flare + ang_n, c.Z - top)
            d = np.minimum(d, col)
            if i in (2, 3):
                c.heroes.append((sx, sy, top, "bridge_pylon"))
        return d

    def sh_overlap(c):
        """Two rooms carved through each other at an angle; everything else is solid."""
        a = c.box(20.0, 0.5, 4.2, 37.0, 8.5, 4.6, yaw=math.radians(9))
        b = c.box(21.0, 3.0, 4.6, 30.0, 7.5, 5.0, yaw=math.radians(-28), tilt=math.radians(7), tilt_axis=math.radians(-28))
        e = c.box(20.0, 2.0, 9.5, 9.0, 9.0, 6.5, yaw=math.radians(40))        # shared atrium
        air = np.minimum(np.minimum(a, b), e)
        floor = c.flat(0.25 * c.H0 + 0.2 * c.n2(5.0, 1), [c.entry, c.gate])
        air = np.maximum(air, floor[:, :, None].astype(np.float32) - 0.4 - c.Z)   # keep room A's floor relief
        d = -air
        c.heroes += [(20.0, 2.0, 0.0, "seam_core"), (8.0, 10.0, 1.0, "phase_door"), (33.0, -7.0, -1.0, "phase_door")]
        return d

    def sh_circle_field(c):
        """Flat field of sunken summoning rings."""
        rings, ring_r, ring_w, ring_d = 8, 4.2, 1.3, 0.75
        H = c.H0 * 0.25 + 0.12 * c.n2(4.0, 1)
        pts = c.scatter(rings, 11.5, avoid=[c.entry, c.gate], avoid_r=9.5, margin=8.0)
        for (rx, ry) in pts:
            r = c.r2(rx, ry)
            zc = c.at(H, rx, ry)
            H = zc + (H - zc) * sstep(ring_r + 1.5, ring_r + 5.0, r)                      # level the ring site
            H = H - ring_d * (1 - sstep(ring_w * 0.5 - 0.25, ring_w * 0.5 + 0.25, np.abs(r - ring_r)))
            H = H + 0.25 * (1 - sstep(1.0, 1.6, r))                                         # centre stone
            c.heroes.append((rx, ry, zc + 0.25, "summon_ring"))
        H = c.flat(H, [c.entry, c.gate])
        return np.minimum(c.terrain(H, c.dome(14.0, 7.0)), c.room(wobble=0.8))

    def sh_grid_shell(c):
        """Hard-edged square terraces under a coffered shell."""
        cell, step = 4.0, 0.6
        gx = np.floor(c.x2 / cell + 0.5)
        gy = np.floor(c.y2 / cell + 0.5)
        lvl = np.round((vnoise(gx * 0.37, gy * 0.37, c.seed) * 2.2 + c.H0 * 0.5) / step) * step
        ex = np.abs(c.x2 / cell + 0.5 - np.floor(c.x2 / cell + 0.5) - 0.5) * cell
        ey = np.abs(c.y2 / cell + 0.5 - np.floor(c.y2 / cell + 0.5) - 0.5) * cell
        H = c.flat(lvl, [c.entry, c.gate], r0=PAD_R + 1.0, r1=PAD_R + 1.4)
        coffer = 0.9 * (np.maximum(ex, ey) > cell * 0.5 - 0.35)
        C = 11.0 - coffer - 0.5 * np.floor(c.r2(18, 4) / 12.0)
        d = np.minimum(c.terrain(H, C), c.room(wobble=0.0))
        for (px, py) in c.scatter(7, 10.0, avoid=[c.entry, c.gate], avoid_r=8.0):          # flicker blocks
            bx, by = round(px / cell) * cell, round(py / cell) * cell
            d = np.minimum(d, c.box(bx, by, 5.0, 0.9, 0.9, 8.0))
            c.heroes.append((bx + cell, by, 0.0, "flicker_node"))
        return d

    def sh_deep_city(c):
        """Drowned street grid of blocks under a pressure dome."""
        pitch, street = 11.0, 4.6
        H = c.flat(c.H0 * 0.3 - 1.6 * sstep(0.2, 0.6, c.n2(18.0, 1) * 0.5 + 0.5), [c.entry, c.gate])
        d = np.minimum(c.terrain(H, c.dome(20.0, 4.0, rough=0.2)), c.room(wobble=0.3))
        ox, oy = 5.5, 5.5
        for ix in range(-3, 6):
            for iy in range(-3, 4):
                bx, by = ox + ix * pitch, oy + iy * pitch
                if not (ROOM_X[0] + 3 < bx < ROOM_X[1] - 3 and ROOM_Y[0] + 3 < by < ROOM_Y[1] - 3):
                    continue
                if min(math.hypot(bx - p[0], by - p[1]) for p in (c.entry, c.gate)) < 6.5:
                    continue
                if c.rng.random() < 0.14:
                    c.heroes.append((bx, by, 0.0, "plaza"))
                    continue                                                   # open plaza
                h = c.rng.uniform(3.5, 13.0)
                hw = (pitch - street) / 2 * c.rng.uniform(0.8, 1.0)
                blk = c.box(bx, by, h / 2 - 3.0, hw, hw, h / 2 + 3.0, yaw=c.rng.uniform(-0.06, 0.06))
                if c.rng.random() < 0.4:                                       # stepped tower
                    blk = np.minimum(blk, c.box(bx, by, h + 2.0, hw * 0.55, hw * 0.55, 3.0))
                d = np.minimum(d, blk)
        return d

    def sh_float_isles(c):
        """Islands drifting over a void; long jumps instead of corridors."""
        extra = 7
        chain = [(0.0, 0.0, 0.0), (9.0, -4.0, 1.2), (17.5, 3.5, 2.6), (26.0, -3.0, 1.4), (34.5, 3.0, 3.2), (42.0, 0.0, 2.4)]
        isles = [(x, y, z, 4.6 if i in (0, 5) else c.rng.uniform(3.2, 4.4)) for i, (x, y, z) in enumerate(chain)]
        for (x, y) in c.scatter(extra, 10.0, avoid=chain, avoid_r=9.5, margin=8.0):
            isles.append((x, y, c.rng.uniform(-5.0, 7.0), c.rng.uniform(2.6, 5.0)))
        d = np.minimum(c.terrain(np.full_like(c.H0, c.zr[0] + 1.0), c.dome(17.0, 12.0)), c.room())
        top_n = (0.35 * c.H0 * sstep(4.0, 9.0, np.minimum(c.r2(*c.entry[:2]), c.r2(42.0, 0.0))))[:, :, None].astype(np.float32)
        for i, (x, y, z, r) in enumerate(isles):
            rr = np.hypot(c.X - x, c.Y - y) + 0.5 * np.sin(np.arctan2(c.Y - y, c.X - x) * 3 + i)
            below = np.clip(z - c.Z, 0, None)
            body = rr - r * np.clip(1 - (below / (r * 1.5)) ** 1.5, 0, 1)        # tapering root
            body = np.maximum(body, c.Z - (z + np.clip(top_n, -0.3, 0.9) * (rr < r)))
            body = np.maximum(body, (z - r * 1.5) - c.Z)
            d = np.minimum(d, body)
            if 0 < i < 5 and i % 2 == 0 or i == 7:
                c.heroes.append((x, y, z, "isle_anchor"))
        c.gate = (42.0, 0.0, 2.4)
        return d

    def sh_impact_glass(c):
        """Crater bowls of fused glass."""
        bowls = 6
        H = c.H0 * 0.7
        pts = c.scatter(bowls, 13.0, avoid=[c.entry, c.gate], avoid_r=10.0, margin=9.0)
        for (bx, by) in pts:
            R = c.rng.uniform(5.0, 8.0)
            dep = c.rng.uniform(2.4, 4.2)
            t = c.r2(bx, by) / R
            H = H + np.where(t < 1, -dep * (1 - t * t), 0.0) + 1.1 * np.exp(-((t - 1.05) / 0.22) ** 2)
            c.heroes.append((bx, by, c.at(H, bx, by), "impact_core"))
        H = c.flat(H, [c.entry, c.gate])
        d = np.minimum(c.terrain(H, c.dome(14.0, 8.0, rough=1.6)), c.room())
        for (bx, by) in pts[:3]:                                            # glass shards at the rims
            for k in range(3):
                a = c.rng.uniform(0, 2 * PI)
                sx, sy = bx + 7.5 * math.cos(a), by + 7.5 * math.sin(a)
                if min(math.hypot(sx - p[0], sy - p[1]) for p in (c.entry, c.gate)) < 5.0:
                    continue
                d = np.minimum(d, c.box(sx, sy, c.at(H, sx, sy) + 1.6, 0.35, 1.3, 2.6, yaw=a, tilt=0.35, tilt_axis=a))
        return d

    def sh_foundry(c):
        """Three foundry halls joined by doorways, cut by slag channels."""
        wall_t, chan_w, chan_d = 1.2, 2.6, 1.7
        halls_x = (-18.0, 8.0, 32.0, 54.0)                                  # hall boundaries
        H = c.flat(c.H0 * 0.2, [c.entry, c.gate])
        chans = []
        for i in range(3):
            cx = (halls_x[i] + halls_x[i + 1]) / 2 + (6.0 if i != 1 else 0.0) * (1 if i == 0 else -1)
            chans.append(cx)
            H = H - chan_d * (1 - sstep(chan_w / 2 - 0.2, chan_w / 2 + 0.2, np.abs(c.x2 - cx)))
        H = c.flat(H, [c.entry, c.gate], r0=PAD_R + 0.3, r1=PAD_R + 1.0)
        C = 10.0 + 0 * c.x2 - 1.2 * (np.abs(np.mod(c.x2, 8.0) - 4.0) < 0.5)   # roof beams
        d = np.minimum(c.terrain(H, C), c.room(wobble=0.0, inset=1.0))
        for i, wx in enumerate(halls_x[1:3]):                               # dividing walls with doorways
            wall = np.maximum(np.abs(c.X - wx) - wall_t / 2, -c.Z - 5)
            for dy in (-9.0 + 4.0 * i, 9.0 - 3.0 * i):
                door = np.maximum(np.maximum(np.abs(c.Y - dy) - 2.4, c.Z - 3.6), np.abs(c.X - wx) - 2.0)
                wall = np.maximum(wall, -door)
            door = np.maximum(np.maximum(np.abs(c.Y) - 2.6, c.Z - 4.2), np.abs(c.X - wx) - 2.0)
            d = np.minimum(d, np.maximum(wall, -door))
        for cx in chans:                                                    # slab bridges over the channels
            for by in (0.0, -12.0, 13.0):
                d = np.minimum(d, c.box(cx, by, -0.2, chan_w / 2 + 0.6, 1.5, 0.2))
        for (px, py) in [(x, y) for x in (-10.0, 20.0, 43.0) for y in (-13.0, 20.0)]:   # crucible plinths
            d = np.minimum(d, np.maximum(c.cyl(px, py, 2.2), c.Z - 1.1))
            c.heroes.append((px, py, 1.1, "crucible"))
        return d

    def sh_crooked_city(c):
        """Leaning towers over broken streets."""
        towers = 12
        crack = np.abs(c.n2(9.0, 3, octaves=2))
        H = c.H0 * 0.5 - 1.3 * (1 - sstep(0.0, 0.07, crack))
        H = c.flat(H, [c.entry, c.gate])
        d = np.minimum(c.terrain(H, c.dome(26.0, 14.0)), c.room())
        pts = c.scatter(towers, 9.5, avoid=[c.entry, c.gate], avoid_r=8.0, margin=7.0)
        for i, (tx, ty) in enumerate(pts):
            h = c.rng.uniform(10.0, 23.0)
            hw = c.rng.uniform(2.0, 3.4)
            lean = math.radians(c.rng.uniform(5.0, 16.0))
            axis = c.rng.uniform(0, 2 * PI)
            t = c.box(tx, ty, h / 2 - 2.0, hw, hw * c.rng.uniform(0.8, 1.2), h / 2 + 2.0, yaw=c.rng.uniform(0, PI / 2), tilt=lean, tilt_axis=axis)
            if c.rng.random() < 0.5:                                        # snapped top
                t = np.maximum(t, (c.Z - h * 0.75) + 0.6 * (c.X - tx) * math.cos(axis) + 0.6 * (c.Y - ty) * math.sin(axis))
            d = np.minimum(d, t)
            if i < 3:
                c.heroes.append((tx + hw + 2.5, ty, c.at(H, tx + hw + 2.5, ty), "fall_marker"))
        return d

    def sh_neon_lattice(c):
        """Open lattice of beams over a glowing plane."""
        pitch, beam_w, beam_t, plane_z = 7.0, 1.1, 0.35, -8.0
        H = np.full_like(c.H0, plane_z) + 0.08 * c.H0
        d = np.minimum(c.terrain(H, c.dome(14.0, 11.0, rough=0.0)), c.room(wobble=0.0))
        ax = np.abs(np.mod(c.X + pitch / 2, pitch) - pitch / 2)
        ay = np.abs(np.mod(c.Y + pitch / 2, pitch) - pitch / 2)
        drop_x = vnoise(np.floor(c.x2 / pitch) * 1.7, np.round(c.y2 / pitch) * 1.3, c.seed) > 0.45     # missing beams
        drop_y = vnoise(np.round(c.x2 / pitch) * 1.1, np.floor(c.y2 / pitch) * 1.9, c.seed + 5) > 0.45
        keep = (np.abs(c.y2) < 0.6) | (np.abs(c.y2 - 7.0) < 0.6)                                        # two guaranteed lanes
        bx = np.where((drop_x & ~keep)[:, :, None], 9.0, np.maximum(ay - beam_w / 2, np.abs(c.Z + beam_t) - beam_t))
        by = np.where(drop_y[:, :, None], 9.0, np.maximum(ax - beam_w / 2, np.abs(c.Z + beam_t) - beam_t))
        d = np.minimum(d, np.minimum(bx, by))
        post = np.maximum(np.maximum(ax, ay) - 0.3, c.Z + beam_t)                                       # posts down to the plane
        d = np.minimum(d, post)
        up = np.maximum(np.minimum(np.maximum(ay - 0.3, np.abs(c.Z - 6.0) - 0.25),                     # upper layer, offset
                                   np.maximum(np.abs(np.mod(c.X, pitch * 2) - pitch) - 0.3, np.abs(c.Z - 6.0) - 0.25)), -1e9)
        d = np.minimum(d, up)
        for (nx_, ny_) in ((14.0, 7.0), (28.0, 0.0), (28.0, 14.0), (7.0, -14.0)):                       # node decks
            d = np.minimum(d, c.box(nx_, ny_, -beam_t, 2.4, 2.4, beam_t))
            c.heroes.append((nx_, ny_, 0.0, "pulse_node"))
        return d

    def sh_dunes(c):
        """Rolling dunes with flat rock islands."""
        rocks = 6
        dune = 1.6 * np.sin(c.x2 * 0.28 + 0.12 * c.y2 + 1.5 * c.n2(14.0, 1)) + 0.9 * np.sin(c.x2 * 0.11 - c.y2 * 0.21 + c.seed % 9)
        H = c.H0 * 1.0 + dune + 0.5
        pts = c.scatter(rocks, 12.0, avoid=[c.entry, c.gate], avoid_r=9.0, margin=8.0)
        for (rx, ry) in pts + [c.entry[:2], c.gate[:2]]:
            R = c.rng.uniform(3.8, 5.6)
            zt = (c.at(H, rx, ry) + 1.3) if (rx, ry) in pts else 0.0
            edge = R + 1.0 * c.n2(2.0, int(rx * 13) & 255)
            w = 1 - sstep(edge - 0.5, edge + 0.9, c.r2(rx, ry))
            H = H * (1 - w) + zt * w
            if (rx, ry) in pts:
                c.heroes.append((rx, ry, zt, "rock_island"))
        return np.minimum(c.terrain(H, c.dome(17.0, 9.0)), c.room())

    def sh_razor_ice(c):
        """Blade-thin ice ridges with cut passes; lanes run between them."""
        spacing, blade_h, yaw = 6.5, 7.5, math.radians(24)
        H = c.flat(c.H0 * 0.35, [c.entry, c.gate])
        d = np.minimum(c.terrain(H, c.dome(15.0, 9.0, rough=1.2)), c.room())
        u = c.x2 * math.cos(yaw) + c.y2 * math.sin(yaw)                      # across the blades
        w = -c.x2 * math.sin(yaw) + c.y2 * math.cos(yaw)                     # along the blades
        idx = np.floor(u / spacing + 0.5)
        off = np.abs(u - idx * spacing)
        crest = blade_h * (0.55 + 0.45 * vnoise(idx * 3.1, w * 0.18, c.seed)) * (0.6 + 0.4 * np.sin(w * 0.35 + idx * 1.7))
        gap = sstep(1.6, 2.6, np.abs(np.mod(w + idx * 9.7 + c.seed % 11, 17.0) - 8.5))      # passes through each blade
        crest = crest * gap * sstep(PAD_R + 1.0, PAD_R + 3.0, np.minimum(c.r2(*c.entry[:2]), c.r2(*c.gate[:2])))
        hz = np.clip((c.Z - H[:, :, None]) / np.maximum(crest, 0.05)[:, :, None], 0, 1)
        blade = np.maximum(off[:, :, None] - (0.75 * (1 - hz) ** 1.4 + 0.02), c.Z - (H + crest)[:, :, None]).astype(np.float32)
        d = np.minimum(d, blade)
        c.heroes += [(21.0, 6.0, 0.0, "wind_vane"), (10.0, -12.0, 0.0, "ice_blade_cluster"), (36.0, 14.0, 0.0, "ice_blade_cluster")]
        return d

    def sh_gear_halls(c):
        """Rooms that are the insides of meshing gears; all else is solid."""
        tooth, door_w, door_h = 1.15, 4.6, 3.6
        gears = [  # cx, cy, R, teeth, ceiling, hub radius
            (0.0, 0.0, 11.5, 14, 7.5, 0.0),
            (21.5, 1.5, 10.5, 12, 9.5, 2.4),
            (42.0, 0.0, 11.5, 14, 7.5, 0.0),
            (21.5, 17.5, 6.6, 9, 5.5, 1.5),
            (9.0, -13.5, 5.0, 7, 5.0, 1.1),
        ]
        H = c.flat(c.H0 * 0.45, [c.entry, c.gate])
        air = None
        for i, (gx, gy, R, n, ceil, hub) in enumerate(gears):
            rr = np.hypot(c.X - gx, c.Y - gy)
            ang = np.arctan2(c.Y - gy, c.X - gx) + (c.seed % 17) * 0.1 * (i + 1)
            prof = R + tooth * np.clip(np.sin(ang * n) * 2.5, -1, 1)
            a = np.maximum(rr - prof, c.Z - (ceil + 0.6 * np.clip(np.sin(ang * n) * 2.5, -1, 1) * (rr > R * 0.55)))
            air = a if air is None else np.minimum(air, a)
        for (i, j) in ((0, 1), (1, 2), (1, 3), (0, 4)):                       # where the teeth mesh: a doorway
            ax_, ay_, bx_, by_ = gears[i][0], gears[i][1], gears[j][0], gears[j][1]
            yaw = math.atan2(by_ - ay_, bx_ - ax_)
            t = gears[i][2] / (gears[i][2] + gears[j][2])
            mx, my = ax_ + (bx_ - ax_) * t, ay_ + (by_ - ay_) * t
            air = np.minimum(air, c.box(mx, my, c.at(H, mx, my) + door_h / 2 - 0.5, 3.0, door_w / 2, door_h / 2 + 0.5, yaw=yaw))
        air = np.maximum(air, H[:, :, None].astype(np.float32) - c.Z)
        d = -air
        for i, (gx, gy, R, n, ceil, hub) in enumerate(gears):
            if hub <= 0:
                continue
            rr = np.hypot(c.X - gx, c.Y - gy)
            ang = np.arctan2(c.Y - gy, c.X - gx)
            d = np.minimum(d, rr - (hub + 0.35 * np.clip(np.sin(ang * 8) * 2.5, -1, 1)))                # toothed axle
            d = np.minimum(d, np.maximum(rr - (hub + 1.6), c.Z - (c.at(H, gx, gy) + 0.45)))             # axle dais
            c.heroes.append((gx + hub + 2.6, gy, c.at(H, gx, gy), "axle"))
        c.heroes.append((6.5, 5.5, 0.0, "timestop_pad"))
        c.notes.append("gears: " + "; ".join(f"({g[0]},{g[1]}) R{g[2]} {g[3]} teeth" for g in gears))
        return d

    def sh_gaze_field(c):
        """Low basalt maze under a single eye."""
        cell, wall_h, wall_t = 5.0, 1.7, 0.9
        cols = int((ROOM_X[1] - ROOM_X[0] - 6) // cell)
        rows = int((ROOM_Y[1] - ROOM_Y[0] - 6) // cell)
        x0 = ROOM_X[0] + 3 + ((ROOM_X[1] - ROOM_X[0] - 6) - cols * cell) / 2
        y0 = ROOM_Y[0] + 3 + ((ROOM_Y[1] - ROOM_Y[0] - 6) - rows * cell) / 2
        open_e = np.zeros((cols, rows), bool)       # passage to +x neighbour
        open_n = np.zeros((cols, rows), bool)       # passage to +y neighbour
        seen = np.zeros((cols, rows), bool)
        stack = [(0, 0)]
        seen[0, 0] = True
        while stack:                                # seeded depth-first maze: always one connected field
            i, j = stack[-1]
            nb = [(i + a, j + b) for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)) if 0 <= i + a < cols and 0 <= j + b < rows and not seen[i + a, j + b]]
            if not nb:
                stack.pop()
                continue
            ni, nj = nb[int(c.rng.integers(len(nb)))]
            if ni != i:
                open_e[min(i, ni), j] = True
            else:
                open_n[i, min(j, nj)] = True
            seen[ni, nj] = True
            stack.append((ni, nj))
        for _ in range(cols * rows // 5):           # extra loops so the eye cannot corner the player
            i, j = int(c.rng.integers(cols - 1)), int(c.rng.integers(rows - 1))
            open_e[i, j] = True
            open_n[i, j] = True
        H = c.flat(c.H0 * 0.3, [c.entry, c.gate])
        d = np.minimum(c.terrain(H, c.dome(20.0, 8.0)), c.room())
        top = H[:, :, None].astype(np.float32) + wall_h + (0.35 * c.n2(1.5, 2))[:, :, None].astype(np.float32)
        for i in range(cols):
            for j in range(rows):
                cx, cy = x0 + (i + 0.5) * cell, y0 + (j + 0.5) * cell
                if i < cols - 1 and not open_e[i, j]:
                    d = np.minimum(d, np.maximum(np.maximum(np.abs(c.X - (cx + cell / 2)) - wall_t / 2, np.abs(c.Y - cy) - cell / 2 - wall_t / 2), c.Z - top))
                if j < rows - 1 and not open_n[i, j]:
                    d = np.minimum(d, np.maximum(np.maximum(np.abs(c.Y - (cy + cell / 2)) - wall_t / 2, np.abs(c.X - cx) - cell / 2 - wall_t / 2), c.Z - top))
        ex, ey = 18.0, 4.0                                                   # the eye
        d = np.maximum(d, -c.sphere(ex, ey, 19.5, 7.0))                      # socket in the ceiling
        d = np.minimum(d, c.sphere(ex, ey, 17.0, 4.2))
        d = np.minimum(d, c.capsule((ex, ey, 20.0), (ex, ey, 27.0), 1.3))    # stalk
        for p in (c.entry, c.gate):                                          # clear the maze off the pads
            d = np.maximum(d, -np.maximum(c.cyl(p[0], p[1], PAD_R + 0.8), c.slab(p[2], p[2] + PAD_CLEAR + 1.0)))
        c.heroes += [(ex, ey, 0.0, "under_the_eye"), (x0 + cell * 1.5, y0 + cell * (rows - 1.5), 0.0, "shade_stone"), (x0 + cell * (cols - 1.5), y0 + cell * 1.5, 0.0, "shade_stone")]
        return d

    def sh_chained_canopy(c):
        """Self-similar trunks: each trunk ringed by smaller copies; canopies chained by branches."""
        levels = ((3.0, 12.5), (1.25, 6.5), (0.5, 3.3))                      # radius, height per scale
        H = c.flat(c.H0 * 0.6 + 0.4 * c.n2(6.0, 1), [c.entry, c.gate])
        d = np.minimum(c.terrain(H, c.dome(23.0, 15.0)), c.room(wobble=2.5))
        big = [(12.0, 13.0), (27.0, -9.0), (44.0, 14.0), (-8.0, -10.0)]
        trunks = []

        def clear(x, y, r):
            return (min(math.hypot(x - p[0], y - p[1]) for p in (c.entry, c.gate)) > PAD_R + r + 1.0
                    and ROOM_X[0] + 3 < x < ROOM_X[1] - 3 and ROOM_Y[0] + 3 < y < ROOM_Y[1] - 3)

        def grow(x, y, lvl, phase):
            r, h = levels[lvl]
            if not clear(x, y, r):
                return
            trunks.append((x, y, lvl))
            if lvl + 1 < len(levels):
                ring = 7.5 if lvl == 0 else 3.2
                for k in range(5):
                    a = phase + k * 2 * PI / 5
                    grow(x + ring * math.cos(a), y + ring * math.sin(a), lvl + 1, a + 0.6)

        for i, (bx, by) in enumerate(big):
            grow(bx, by, 0, c.rng.uniform(0, 2 * PI))
        for (x, y, lvl) in trunks:
            r, h = levels[lvl]
            zb = c.at(H, x, y)
            rr = np.hypot(c.X - x, c.Y - y)
            flare = r * 0.6 * np.exp(-np.clip(c.Z - zb, 0, None) / (r * 0.8))
            trunk = np.maximum(rr - r - flare, c.Z - (zb + h))
            cap = c.sphere(x, y, zb + h, r * 2.6, sz=0.42)                  # canopy
            d = np.minimum(d, np.minimum(trunk, cap))
            if lvl == 0:                                                     # hollow through the trunk foot
                yaw = c.rng.uniform(0, PI)
                d = np.maximum(d, -np.maximum(c.box(x, y, zb + 1.3, r + 1.5, 1.2, 1.6, yaw=yaw), -(c.Z - zb)))
                c.heroes.append((x + (r + 2.2) * math.cos(yaw), y + (r + 2.2) * math.sin(yaw), zb, "hollow_mouth"))
        for i in range(len(big)):                                            # chains between the big canopies
            a, b = big[i], big[(i + 1) % len(big)]
            if clear(a[0], a[1], 3.0) and clear(b[0], b[1], 3.0):
                d = np.minimum(d, c.capsule((a[0], a[1], 10.0), (b[0], b[1], 10.0), 0.5))
        return d

    SHAPES = {
        "spire": sh_spire, "ceiling_sea": sh_ceiling_sea, "weft_grove": sh_weft_grove,
        "rail_canyon": sh_rail_canyon, "sea_stacks": sh_sea_stacks, "overlap": sh_overlap,
        "circle_field": sh_circle_field, "grid_shell": sh_grid_shell, "deep_city": sh_deep_city,
        "float_isles": sh_float_isles, "impact_glass": sh_impact_glass, "foundry": sh_foundry,
        "crooked_city": sh_crooked_city, "neon_lattice": sh_neon_lattice, "dunes": sh_dunes,
        "razor_ice": sh_razor_ice, "gear_halls": sh_gear_halls, "gaze_field": sh_gaze_field,
        "chained_canopy": sh_chained_canopy,
    }

    # ------------------------------------------------------------- finalize --
    def finalize(c, d):
        """Pads win over the carve; the domain border is always solid."""
        d = d.astype(np.float32)
        for (px, py, pz) in (c.entry, c.gate):
            rr = np.hypot(c.X - px, c.Y - py)
            slab = np.maximum(rr - (PAD_R + 0.3), np.maximum((pz - 1.0) - c.Z, c.Z - pz))
            d = np.minimum(d, slab)
            clear = np.maximum(rr - PAD_R, np.maximum(pz - c.Z, c.Z - (pz + PAD_CLEAR)))
            d = np.maximum(d, -clear)
        lim = 3.0 * c.v
        d = np.clip(d, -lim, lim)
        b = 2
        for sl in ((slice(0, b), slice(None), slice(None)), (slice(-b, None), slice(None), slice(None)),
                   (slice(None), slice(0, b), slice(None)), (slice(None), slice(-b, None), slice(None)),
                   (slice(None), slice(None), slice(0, b)), (slice(None), slice(None), slice(-b, None))):
            d[sl] = -lim
        return d

    def flood_air(air, seed):
        """Air voxels connected to `seed` (6-neighbour), by axis sweeps."""
        r = np.zeros_like(air)
        r[seed] = air[seed]
        last = -1
        while True:
            for ax in range(3):
                rv = np.moveaxis(r, ax, 0)
                av = np.moveaxis(air, ax, 0)
                for i in range(1, rv.shape[0]):
                    rv[i] |= rv[i - 1] & av[i]
                for i in range(rv.shape[0] - 2, -1, -1):
                    rv[i] |= rv[i + 1] & av[i]
            now = int(r.sum())
            if now == last:
                return r
            last = now

    # ------------------------------------------------------------- analysis --
    def idx_of(c, p):
        return tuple(int(np.clip(round((p[k] - c.origin[k]) / c.v), 0, c.n[k] - 1)) for k in range(3))

    def walk_voxels(c, solid, clear_m=2.1):
        """Air voxels with solid right below and `clear_m` of air above."""
        air = ~solid
        w = air.copy()
        w[:, :, 1:] &= solid[:, :, :-1]
        w[:, :, 0] = False
        for k in range(1, int(round(clear_m / c.v))):
            w[:, :, :-k] &= air[:, :, k:]
            w[:, :, -k:] = False
        return w

    def walk_reach(c, w, start, step_m=0.6):
        """Flood from `start` over walk voxels: 8-neighbours, |dz| <= step."""
        from collections import deque

        nx, ny, nz = w.shape
        si, sj, sk = start
        ks = np.nonzero(w[si, sj, max(0, sk - 4):sk + 5])[0]
        seen = np.zeros_like(w)
        if len(ks) == 0:
            return seen
        s = (si, sj, max(0, sk - 4) + int(ks[np.argmin(np.abs(ks - 4))]))
        seen[s] = True
        q = deque([s])
        dz = int(round(step_m / c.v))
        nb = [(a, b) for a in (-1, 0, 1) for b in (-1, 0, 1) if a or b]
        while q:
            i, j, k = q.popleft()
            for a, b in nb:
                ii, jj = i + a, j + b
                if not (0 <= ii < nx and 0 <= jj < ny):
                    continue
                for kk in range(max(0, k - dz), min(nz, k + dz + 1)):
                    if w[ii, jj, kk] and not seen[ii, jj, kk]:
                        seen[ii, jj, kk] = True
                        q.append((ii, jj, kk))
        return seen

    def floor_at(c, w, x, y, zhint, search=3.0):
        """Walk surface nearest to a hint: (x, y, z) or None."""
        i, j, k = idx_of(c, (x, y, zhint))
        r = int(search / c.v)
        best = None
        for rad in range(0, r + 1, 2):
            i0, i1 = max(0, i - rad), min(c.n[0], i + rad + 1)
            j0, j1 = max(0, j - rad), min(c.n[1], j + rad + 1)
            sub = np.argwhere(w[i0:i1, j0:j1, :])
            if len(sub) == 0:
                continue
            sub = sub + (i0, j0, 0)
            cost = np.abs(sub[:, 0] - i) + np.abs(sub[:, 1] - j) + 0.5 * np.abs(sub[:, 2] - k)
            best = sub[int(np.argmin(cost))]
            break
        if best is None:
            return None
        return [round(float(c.x[best[0]]), 2), round(float(c.y[best[1]]), 2), round(float(c.z[best[2]] - c.v / 2), 2)]

    def prop_slots(c, w, reach, count=5):
        """Flat, roomy walk spots far from the pads and from each other."""
        base = reach if reach.sum() > 200 else w
        flat = base | np.roll(base, 1, 2) | np.roll(base, -1, 2)
        m = int(round(1.2 / c.v))
        acc = np.zeros(flat.shape, np.int16)
        for a in range(-m, m + 1, 2):
            for b in range(-m, m + 1, 2):
                acc += np.roll(np.roll(flat, a, 0), b, 1)
        need = int(0.9 * len(range(-m, m + 1, 2)) ** 2)
        cand = np.argwhere(base & (acc >= need))
        if len(cand) == 0:
            return []
        pos = c.origin[None, :] + cand * c.v
        chosen = [np.array(c.entry), np.array(c.gate)] + [np.array(h[:3]) for h in c.heroes]
        dist = np.min(np.stack([np.linalg.norm(pos - p[None, :], axis=1) for p in chosen]), axis=0)
        out = []
        for _ in range(count):
            i = int(np.argmax(dist))
            if dist[i] < 5.0:
                break
            p = pos[i]
            out.append({"label": "open_floor", "position": [round(float(p[0]), 2), round(float(p[1]), 2), round(float(p[2] - c.v / 2), 2)],
                        "max_radius": 1.2, "source": "auto"})
            dist = np.minimum(dist, np.linalg.norm(pos - p[None, :], axis=1))
        return out

    def collision_boxes(c, solid, cell_m=1.2):
        """Cover every solid cell that touches air with axis-aligned boxes inside the solid.

        xy cells are `cell_m`, z cells are one voxel, so floor heights keep
        voxel accuracy. A coarse cell is solid when at least half its voxels
        are. Boxes may reach into rock that touches no air.
        """
        f = max(1, int(round(cell_m / c.v)))
        nx, ny, nz = (solid.shape[0] // f) * f, (solid.shape[1] // f) * f, solid.shape[2]
        g = solid[:nx, :ny].reshape(nx // f, f, ny // f, f, nz).mean(axis=(1, 3)) >= 0.5
        gx, gy, gz = g.shape
        air = ~g
        surf = np.zeros_like(g)
        surf[1:] |= air[:-1]
        surf[:-1] |= air[1:]
        surf[:, 1:] |= air[:, :-1]
        surf[:, :-1] |= air[:, 1:]
        surf[:, :, 1:] |= air[:, :, :-1]
        surf[:, :, :-1] |= air[:, :, 1:]
        surf &= g
        todo = surf.copy()
        total = int(surf.sum())
        boxes = []
        order = np.argwhere(todo)
        order = order[np.lexsort((order[:, 0], order[:, 1], -order[:, 2]))]
        for (i, j, k) in order:
            if not todo[i, j, k]:
                continue
            k0 = k
            while k0 > 0 and g[i, j, k0 - 1]:
                k0 -= 1
            k1 = k + 1
            while k1 < gz and g[i, j, k1]:
                k1 += 1
            i0, i1, j0, j1 = i, i + 1, j, j + 1
            grew = True
            while grew:
                grew = False
                if i1 < gx and g[i1, j0:j1, k0:k1].all():
                    i1 += 1
                    grew = True
                if i0 > 0 and g[i0 - 1, j0:j1, k0:k1].all():
                    i0 -= 1
                    grew = True
                if j1 < gy and g[i0:i1, j1, k0:k1].all():
                    j1 += 1
                    grew = True
                if j0 > 0 and g[i0:i1, j0 - 1, k0:k1].all():
                    j0 -= 1
                    grew = True
            todo[i0:i1, j0:j1, k0:k1] = False
            lo = c.origin + np.array([i0 * f, j0 * f, k0]) * c.v - c.v / 2
            hi = c.origin + np.array([i1 * f, j1 * f, k1]) * c.v - c.v / 2
            boxes.append({"center": [round(float(x), 3) for x in (lo + hi) / 2],
                          "half_extents": [round(float(x), 3) for x in (hi - lo) / 2]})
        cover = np.zeros_like(g)
        bad = 0
        # verify from the box list itself: no box holds an air cell, every surface cell is inside a box
        for b in boxes:
            lo = (np.array(b["center"]) - np.array(b["half_extents"]) + c.v / 2 - c.origin) / c.v
            hi = (np.array(b["center"]) + np.array(b["half_extents"]) + c.v / 2 - c.origin) / c.v
            i0, i1 = int(round(lo[0] / f)), int(round(hi[0] / f))
            j0, j1 = int(round(lo[1] / f)), int(round(hi[1] / f))
            k0, k1 = int(round(lo[2])), int(round(hi[2]))
            bad += int((~g[i0:i1, j0:j1, k0:k1]).sum())
            cover[i0:i1, j0:j1, k0:k1] = True
        missed = int((surf & ~cover).sum())
        return boxes, {"cell_xy_m": f * c.v, "cell_z_m": c.v, "boxes": len(boxes), "surface_cells": total,
                       "surface_cells_uncovered": missed, "air_cells_inside_boxes": bad}

    # ------------------------------------------------------------- meshing --
    def to_mesh_arrays(c, d):
        import openvdb as vdb

        grid = vdb.FloatGrid(float(-3.0 * c.v))
        grid.copyFromArray(np.ascontiguousarray(d))
        pts, tris, quads = grid.convertToPolygons(isovalue=0.0, adaptivity=0.0)
        pts = np.asarray(pts, np.float64)
        tri = np.asarray(tris, np.int64).reshape(-1, 3)
        q = np.asarray(quads, np.int64).reshape(-1, 4)
        tri = np.concatenate([tri, q[:, [0, 1, 2]], q[:, [0, 2, 3]]]) if len(q) else tri
        # orientation: normals must point into the air (d > 0)
        s = tri[:: max(1, len(tri) // 4000)]
        a, b, e = pts[s[:, 0]], pts[s[:, 1]], pts[s[:, 2]]
        n = np.cross(b - a, e - a)
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        probe = np.clip(np.round((a + b + e) / 3 + n * 0.9).astype(int), 0, np.array(c.n) - 1)
        if (d[probe[:, 0], probe[:, 1], probe[:, 2]] > 0).mean() < 0.5:
            tri = tri[:, ::-1]
        return c.origin[None, :] + pts * c.v, tri

    def new_mesh_object(name, verts, tris):
        me = bpy.data.meshes.new(name)
        me.vertices.add(len(verts))
        me.vertices.foreach_set("co", np.asarray(verts, np.float32).ravel())
        me.loops.add(len(tris) * 3)
        me.loops.foreach_set("vertex_index", np.asarray(tris, np.int32).ravel())
        me.polygons.add(len(tris))
        me.polygons.foreach_set("loop_start", np.arange(0, len(tris) * 3, 3, dtype=np.int32))
        me.polygons.foreach_set("loop_total", np.full(len(tris), 3, np.int32))
        me.polygons.foreach_set("use_smooth", np.ones(len(tris), bool))
        me.update(calc_edges=True)
        me.validate()
        ob = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(ob)
        return ob

    def mesh_arrays(ob):
        me = ob.data
        me.calc_loop_triangles()
        v = np.empty(len(me.vertices) * 3, np.float32)
        me.vertices.foreach_get("co", v)
        t = np.empty(len(me.loop_triangles) * 3, np.int32)
        me.loop_triangles.foreach_get("vertices", t)
        nrm = np.empty(len(me.vertices) * 3, np.float32)
        me.vertex_normals.foreach_get("vector", nrm)
        return v.reshape(-1, 3).astype(np.float64), t.reshape(-1, 3), nrm.reshape(-1, 3).astype(np.float64)

    def decimate(ob, target_tris):
        n = len(ob.data.polygons)
        if n <= target_tris:
            return n
        bpy.context.view_layer.objects.active = ob
        ob.select_set(True)
        mod = ob.modifiers.new("dec", "DECIMATE")
        mod.decimate_type = "COLLAPSE"
        mod.ratio = target_tris / n
        mod.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=mod.name)
        return len(ob.data.polygons)

    def split_tiles(v, tri, tile, max_verts):
        """Face lists per piece: xy tiles first, halved on the long axis while too heavy."""
        cen = v[tri].mean(axis=1)
        ti = np.floor((cen[:, 0] - ROOM_X[0] + SHELL) / tile).astype(int)
        tj = np.floor((cen[:, 1] - ROOM_Y[0] + SHELL) / tile).astype(int)
        out = []

        def push(ids, tag):
            if len(np.unique(tri[ids])) <= max_verts:
                out.append((tag, ids))
                return
            p = cen[ids]
            ax = int(np.argmax(p.max(axis=0) - p.min(axis=0)))
            med = np.median(p[:, ax])
            lo = ids[p[:, ax] <= med]
            hi = ids[p[:, ax] > med]
            if len(lo) == 0 or len(hi) == 0:
                out.append((tag, ids))
                return
            push(lo, tag + "a")
            push(hi, tag + "b")

        for key in sorted(set(zip(ti.tolist(), tj.tolist()))):
            ids = np.nonzero((ti == key[0]) & (tj == key[1]))[0]
            push(ids, f"x{key[0]}y{key[1]}")
        return out

    def box_uv(v, tri, nrm_face):
        """World-space box projection, one UV tile per UV_METRES. Per-loop (T*3, 2)."""
        p = v[tri]                                   # T,3,3
        ax = np.argmax(np.abs(nrm_face), axis=1)     # dominant axis per face
        uv = np.empty((len(tri), 3, 2))
        for a, (u_ax, v_ax) in enumerate(((1, 2), (0, 2), (0, 1))):
            m = ax == a
            uv[m, :, 0] = p[m][:, :, u_ax] / UV_METRES
            uv[m, :, 1] = p[m][:, :, v_ax] / UV_METRES
        return uv.reshape(-1, 2)

    def make_piece(name, v, tri, nrm, origin, mat):
        used, inv = np.unique(tri, return_inverse=True)
        lt = inv.reshape(-1, 3)
        pv = v[used]
        ob = new_mesh_object(name, pv - origin[None, :], lt)
        me = ob.data
        a, b, e = pv[lt[:, 0]], pv[lt[:, 1]], pv[lt[:, 2]]
        fn = np.cross(b - a, e - a)
        uvl = me.uv_layers.new(name="UVMap")
        uvl.data.foreach_set("uv", box_uv(pv, lt, fn).astype(np.float32).ravel())
        try:        # normals from the whole level, so shading is continuous across piece seams
            me.normals_split_custom_set_from_vertices([tuple(x) for x in nrm[used]])
        except Exception as exc:  # noqa: BLE001
            print("custom normals skipped:", exc)
        me.materials.append(mat)
        ob.location = origin
        return ob, len(used), len(lt), pv.min(axis=0), pv.max(axis=0)

    def export_glb(path, objects):
        bpy.ops.object.select_all(action="DESELECT")
        for o in objects:
            o.select_set(True)
        bpy.context.view_layer.objects.active = objects[0]
        bpy.ops.export_scene.gltf(filepath=str(path), export_format="GLB", use_selection=True, export_yup=True,
                                  export_apply=False, export_normals=True, export_texcoords=True)

    def view_object(work, v, tri, upside_down):
        """Preview-only copy of the level with lighting baked into a ramp texture.

        mesh_edit.py preview draws front faces, so its three side views already look
        into the cavity through the near wall. Its fourth view looks up from below;
        the `upside_down` copy (rotated 180 degrees about x) turns that into a view
        from above with the ceiling culled. The tool lights from behind, so the ramp
        (u = light from above, v = height) carries the relief.
        """
        a, b, e = v[tri[:, 0]], v[tri[:, 1]], v[tri[:, 2]]
        n = np.cross(b - a, e - a)
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        light = np.array([0.35, -0.5, 0.8])
        light /= np.linalg.norm(light)
        lum = 0.22 + 0.78 * np.clip(n @ light, 0, 1)
        zc = (a[:, 2] + b[:, 2] + e[:, 2]) / 3
        hgt = (zc - zc.min()) / max(1e-6, zc.max() - zc.min())
        size = 128
        ramp = np.array([[0.20, 0.30, 0.55], [0.35, 0.60, 0.50], [0.85, 0.75, 0.45], [0.95, 0.55, 0.35], [1.0, 1.0, 1.0]])
        t = np.linspace(0, 1, size) * (len(ramp) - 1)
        i0 = np.clip(np.floor(t).astype(int), 0, len(ramp) - 2)
        col = ramp[i0] + (ramp[i0 + 1] - ramp[i0]) * (t - i0)[:, None]            # by height (rows)
        px = np.ones((size, size, 4), np.float32)
        px[:, :, :3] = col[:, None, :] * np.linspace(0, 1, size)[None, :, None]   # by light (columns)
        pm = bpy.data.materials.get("rift_preview")
        if pm is None:
            img = bpy.data.images.new("rift_preview_ramp", size, size, alpha=False)
            img.pixels.foreach_set(px.ravel())
            img.filepath_raw = str(work / "preview_ramp.png")
            img.file_format = "PNG"
            img.save()
            pm = bpy.data.materials.new("rift_preview")
            pm.use_nodes = True
            nt = pm.node_tree
            tex = nt.nodes.new("ShaderNodeTexImage")
            tex.image = img
            bsdf = nt.nodes.get("Principled BSDF")
            if bsdf is not None:
                nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
        ob = new_mesh_object("view_top" if upside_down else "view", v * np.array([1.0, -1.0, -1.0]) if upside_down else v, tri)
        uv = np.repeat(np.stack([0.02 + 0.96 * lum, 0.02 + 0.96 * hgt], axis=1), 3, axis=0)
        ob.data.uv_layers.new(name="UVMap").data.foreach_set("uv", uv.astype(np.float32).ravel())
        ob.data.materials.append(pm)
        return ob

    # ---------------------------------------------------------- stage voxel --
    def bl_voxel(job):
        import time

        t0 = time.time()
        work = Path(job["work"])
        pieces_dir = work / "pieces"
        pieces_dir.mkdir(parents=True, exist_ok=True)
        for old in pieces_dir.glob("*.glb"):
            old.unlink()
        bpy.ops.wm.read_factory_settings(use_empty=True)
        c = Ctx(job)
        d = finalize(c, SHAPES[c.shape](c))
        air = d >= 0
        main = flood_air(air, idx_of(c, (c.entry[0], c.entry[1], c.entry[2] + 1.0)))
        sealed = int((air & ~main).sum())
        d[air & ~main] = -3.0 * c.v                 # air pockets the player can never reach become rock
        gate_air = bool(main[idx_of(c, (c.gate[0], c.gate[1], c.gate[2] + 1.0))])
        solid = d < 0
        print(f"[voxel] {c.stem} {c.shape} grid {c.n} voxel {c.v} m solid {solid.mean():.2%} ({time.time() - t0:.1f}s)")

        w = walk_voxels(c, solid)
        reach = walk_reach(c, w, idx_of(c, (c.entry[0], c.entry[1], c.entry[2] + c.v)))
        gi = idx_of(c, (c.gate[0], c.gate[1], c.gate[2] + c.v))
        gate_reached = bool(reach[max(0, gi[0] - 3):gi[0] + 4, max(0, gi[1] - 3):gi[1] + 4, max(0, gi[2] - 3):gi[2] + 4].any())
        print(f"[voxel] walk voxels {int(w.sum())}, reached from entry {int(reach.sum())}, gate reached {gate_reached} ({time.time() - t0:.1f}s)")

        slots = []
        for (hx, hy, hz, label) in c.heroes:
            p = floor_at(c, w, hx, hy, hz)
            if p is not None:
                slots.append({"label": label, "position": p, "max_radius": 1.5, "source": "shape",
                              "reachable_on_foot": bool(reach[idx_of(c, (p[0], p[1], p[2] + c.v))])})
        slots += prop_slots(c, w, reach)

        anchors = {}
        for key, (ax, ay, az) in RIFT_ANCHORS.items():
            lx, ly = ax * RIFT_CODE_SCALE, ay * RIFT_CODE_SCALE
            p = floor_at(c, w, lx, ly, 0.0, search=4.0)
            anchors[key] = {"code_units": [ax, ay, az], "level_xy": [round(lx, 2), round(ly, 2)], "nearest_floor": p}

        boxes, box_stats = collision_boxes(c, solid)
        (work / "collision_boxes.json").write_text(json.dumps({
            "stem": c.stem, "primitive": "axis-aligned box, metres, cell space",
            "base_form": "CollisionMarker [STAT:00000021] in Starfield.esm; XPRM type 1",
            "stats": box_stats, "boxes": boxes}), encoding="utf-8")
        print(f"[voxel] collision boxes {box_stats} ({time.time() - t0:.1f}s)")

        v, tri = to_mesh_arrays(c, d)
        raw_tris = len(tri)
        ob = new_mesh_object("level_raw", v, tri)
        area = 0.5 * np.linalg.norm(np.cross(v[tri[:, 1]] - v[tri[:, 0]], v[tri[:, 2]] - v[tri[:, 0]]), axis=1).sum()
        target = int(min(raw_tris, max(40000, area * float(job["tris_per_m2"]))))
        decimate(ob, target)
        v, tri, nrm = mesh_arrays(ob)
        bpy.data.objects.remove(ob, do_unlink=True)
        print(f"[voxel] mesh {raw_tris} -> {len(tri)} tris, area {area:.0f} m2 ({time.time() - t0:.1f}s)")

        col = job.get("color") or [150, 150, 150, 255]
        mat = bpy.data.materials.new(f"Rift_{c.stem}")
        mat.diffuse_color = (col[0] / 255, col[1] / 255, col[2] / 255, 1.0)
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if bsdf is not None:
            bsdf.inputs["Base Color"].default_value = (col[0] / 255, col[1] / 255, col[2] / 255, 1.0)
            bsdf.inputs["Roughness"].default_value = 0.85

        pieces = []
        objs = []
        for n, (tag, ids) in enumerate(split_tiles(v, tri, float(job.get("tile") or TILE), MAX_VERTS)):
            sub = tri[ids]
            pv = v[np.unique(sub)]
            origin = np.round((pv.min(axis=0) + pv.max(axis=0)) / 2, 2)
            name = f"Rift_{c.stem}_{n:02d}"
            o, nv, nt, lo, hi = make_piece(name, v, sub, nrm, origin, mat)
            objs.append(o)
            o.location = (0, 0, 0)
            export_glb(pieces_dir / f"{name}.glb", [o])
            o.location = origin
            pieces.append({"name": name, "tile": tag, "glb": f"pieces/{name}.glb", "verts": nv, "tris": nt,
                           "position": [float(x) for x in origin],
                           "bounds_min": [round(float(x), 3) for x in lo], "bounds_max": [round(float(x), 3) for x in hi]})
        export_glb(work / "level.glb", objs)
        export_glb(work / "level_view.glb", [view_object(work, v, tri, False)])
        export_glb(work / "level_view_top.glb", [view_object(work, v, tri, True)])

        result = {
            "stem": c.stem, "shape": c.shape, "seed": c.seed, "voxel_m": c.v,
            "grid": list(c.n), "grid_origin": [float(x) for x in c.origin],
            "units": "metres; Starfield world units, cell origin = entry pad; x east, y north, z up",
            "bounds_min": [round(float(x), 3) for x in v.min(axis=0)],
            "bounds_max": [round(float(x), 3) for x in v.max(axis=0)],
            "entry_pad": {"position": [round(float(x), 3) for x in c.entry], "radius": PAD_R, "clear_height": PAD_CLEAR},
            "gate_pad": {"position": [round(float(x), 3) for x in c.gate], "radius": PAD_R, "clear_height": PAD_CLEAR},
            "walk": {"walk_voxels": int(w.sum()), "reached_from_entry": int(reach.sum()),
                     "gate_reached_on_foot": gate_reached, "gate_in_same_air_volume": gate_air,
                     "sealed_air_voxels_filled": sealed, "step_m": 0.6, "clear_m": 2.1,
                     "gaps_by_design": c.shape in SHAPE_GAPS},
            "mesh": {"raw_tris": raw_tris, "tris": int(len(tri)), "verts": int(len(v)), "surface_area_m2": round(float(area), 1),
                     "uv": f"world-space box projection, 1 UV tile = {UV_METRES} m"},
            "pieces": pieces, "prop_slots": slots, "rift_code_anchors": anchors,
            "collision": {"file": "collision_boxes.json", **box_stats},
            "notes": c.notes, "seconds": round(time.time() - t0, 1),
        }
        (work / "voxel_result.json").write_text(json.dumps(result, indent=1), encoding="utf-8")
        print(f"[voxel] done {c.stem}: {len(pieces)} pieces ({time.time() - t0:.1f}s)")

    # --------------------------------------------------------- stage export --
    def bl_export(job):
        """Piece GLB -> NIF + hashed .mesh with the project's Geometry Bridge operator."""
        sys.path.insert(0, str(Path(job["sfmag_tools"]) / "blender"))
        sys.path.insert(0, str(Path(job["sfmag_tools"])))
        from _bootstrap import bootstrap
        from _mesh_ops import set_material_path
        from _sgb_io import clear_scene
        from bundle_fixup import fix_bundle

        bundle = Path(job["bundle"])
        boot = bootstrap(export_dir=str(bundle), assets_dir=job["data"])
        out = []
        for piece in job["pieces"]:
            clear_scene()
            bpy.ops.import_scene.gltf(filepath=piece["glb"])
            meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
            row = {"name": piece["name"], "ok": False}
            out.append(row)
            if len(meshes) != 1:
                row["error"] = f"expected one mesh, got {len(meshes)}"
                continue
            ob = meshes[0]
            bpy.ops.object.select_all(action="DESELECT")
            ob.select_set(True)
            bpy.context.view_layer.objects.active = ob
            if ob.parent is not None:
                mw = ob.matrix_world.copy()
                ob.parent = None
                ob.matrix_world = mw
            bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
            for other in [o for o in bpy.context.scene.objects if o is not ob]:
                bpy.data.objects.remove(other, do_unlink=True)
            ob.name = piece["name"]
            ob["BSGeometry_Name"] = piece["name"]
            row["normals"] = exact_vertex_normals(ob.data)
            # The bridge allocates its per-corner table with np.empty and only fills the colour
            # fields when the mesh has a colour attribute; without one, leftover memory decides
            # which corners weld (same piece: 5,873 verts one run, 1,7xx expected). White is neutral.
            me = ob.data
            if me.color_attributes.render_color_index == -1:
                ca = me.color_attributes.new("Color", "FLOAT_COLOR", "POINT")
                ca.data.foreach_set("color", np.ones(len(me.vertices) * 4, np.float32))
                me.color_attributes.render_color_index = 0
                me.color_attributes.active_color_index = 0
            row["material"] = set_material_path(ob, job["material"])
            co = np.empty(len(ob.data.vertices) * 3, np.float32)
            ob.data.vertices.foreach_get("co", co)
            co = co.reshape(-1, 3)
            row["blender_bounds"] = [[round(float(x), 3) for x in co.min(axis=0)], [round(float(x), 3) for x in co.max(axis=0)]]
            nif = Path(piece["nif"])
            nif.parent.mkdir(parents=True, exist_ok=True)
            try:
                res = bpy.ops.export_scene.custom_nif(filepath=str(nif), max_border=0, export_sf_mesh_hash_result=True,
                                                      use_internal_geom_data=False, WEIGHTS=False)
            except Exception as exc:  # noqa: BLE001
                row["error"] = f"custom_nif raised: {exc!r}"
                continue
            row["ok"] = "FINISHED" in res and nif.is_file()
            row["nif"] = str(nif)
            if not row["ok"]:
                row["error"] = f"custom_nif returned {res}"
        fix = fix_bundle(bundle, move=True)
        Path(job["result"]).write_text(json.dumps({"bootstrap": {k: str(v) for k, v in boot.items()}, "pieces": out, "bundle_fixup": fix}, indent=1), encoding="utf-8")

    def exact_vertex_normals(me):
        """Store normals as one exact vector per vertex.

        The glTF importer writes corner-fan encoded custom normals; decoded, the corners of
        one vertex differ in the last digits, and the bridge welds on exact equality, so a
        piece can leave with three vertices per triangle. A point-domain `custom_normal`
        vector attribute decodes to the same value on every corner.
        """
        nl = len(me.loops)
        cn = np.empty(nl * 3, np.float32)
        me.corner_normals.foreach_get("vector", cn)
        vi = np.empty(nl, np.int32)
        me.loops.foreach_get("vertex_index", vi)
        acc = np.zeros((len(me.vertices), 3), np.float64)
        np.add.at(acc, vi, cn.reshape(-1, 3))
        ln = np.linalg.norm(acc, axis=1, keepdims=True)
        acc = np.where(ln > 1e-9, acc / np.maximum(ln, 1e-9), np.array([0.0, 0.0, 1.0]))
        old = me.attributes.get("custom_normal")
        if old is not None:
            me.attributes.remove(old)
        try:
            attr = me.attributes.new("custom_normal", "FLOAT_VECTOR", "POINT")
            attr.data.foreach_set("vector", acc.astype(np.float32).ravel())
            me.update()
            return "point custom_normal"
        except Exception as exc:  # noqa: BLE001
            return f"left as imported ({exc})"

    def bl_main():
        job = json.loads(Path(sys.argv[sys.argv.index("--") + 1]).read_text(encoding="utf-8"))
        if job["stage"] == "voxel":
            bl_voxel(job)
        elif job["stage"] == "export":
            bl_export(job)
        else:
            raise SystemExit(f"unknown stage {job['stage']}")

    if __name__ == "__main__":
        try:
            bl_main()
        except Exception:
            import traceback

            traceback.print_exc()
            sys.exit(3)

# =========================================================================== #
# Driver side (system Python)
# =========================================================================== #
else:
    import argparse
    import re
    import shutil
    import subprocess

    sys.path.insert(0, str(next(p for p in Path(__file__).resolve().parents if (p / "sfpaths.py").is_file())))
    import sfpaths  # noqa: E402

    HERE = Path(__file__).resolve().parent
    LEVELS_JSON = HERE / "rift_levels.json"
    WORK_ROOT = sfpaths.GAME_ROOT / "Build" / "RiftLevels"
    STAGE_MESH = sfpaths.STAGE / MESH_REL

    # ------------------------------------------------------------- helpers --
    def load_levels() -> list[dict]:
        """Rift levels, then the hub cells (e.g. the Veil Mire cave) built the same way."""
        doc = json.loads(LEVELS_JSON.read_text(encoding="utf-8"))
        return doc["levels"] + [dict(h, hub=True) for h in doc.get("hubs", [])]

    def work_dir(stem: str) -> Path:
        return WORK_ROOT / stem

    def base_height_grid(stem: str) -> tuple[list[list[float]], dict]:
        """The stem's coded landing ground, cropped to the level frame (metres, pad = 0).

        A hub names the planet whose ground it uses in "ground" (VeilMire -> VeilNursery)."""
        sys.path.insert(0, str(HERE))
        import sfform  # noqa: PLC0415

        spec = sfform.landing_ground_spec(stem)
        grid = sfform._sculpt_overlay_meters(spec)  # noqa: SLF001
        cx, cy = sfform.LANDING_PAD_SAMPLE
        res = sfform.OVERLAY_BTD_RES
        k = HGRID_SAMPLES_PER_M
        nx = int(round((ROOM_X[1] - ROOM_X[0]) / HGRID_STEP)) + 1
        ny = int(round((ROOM_Y[1] - ROOM_Y[0]) / HGRID_STEP)) + 1
        out = []
        for i in range(nx):
            gx = min(max(cx + (ROOM_X[0] + i * HGRID_STEP) * k, 0.0), res - 1.001)
            x0 = int(gx)
            fx = gx - x0
            col = []
            for j in range(ny):
                gy = min(max(cy + (ROOM_Y[0] + j * HGRID_STEP) * k, 0.0), res - 1.001)
                y0 = int(gy)
                fy = gy - y0
                if grid is None:
                    col.append(0.0)
                    continue
                h = ((grid[y0][x0] * (1 - fx) + grid[y0][x0 + 1] * fx) * (1 - fy)
                     + (grid[y0 + 1][x0] * (1 - fx) + grid[y0 + 1][x0 + 1] * fx) * fy)
                col.append(round(h - spec.z, 4))
            out.append(col)
        info = {"profile": spec.profile, "motif": spec.motif, "motion": spec.motion, "pad_z": spec.z,
                "samples_per_metre": k, "source": "sfform.landing_ground_spec + _sculpt_overlay_meters"}
        return out, info

    def run_blender(job_path: Path, log_path: Path, timeout: int) -> int:
        exe = sfpaths.location("blender")
        cmd = [str(exe), "--background", "--python", str(Path(__file__).resolve()), "--", str(job_path)]
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, errors="replace")
        log_path.write_text((proc.stdout or "") + "\n--- stderr ---\n" + (proc.stderr or ""), encoding="utf-8")
        for line in (proc.stdout or "").splitlines():
            if line.startswith("[voxel]") or "Traceback" in line or "Error" in line:
                print("   ", line)
        return proc.returncode

    def write_manifest(stem: str, update: dict) -> Path:
        path = work_dir(stem) / "manifest.json"
        doc = json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}
        doc.update(update)
        path.write_text(json.dumps(doc, indent=1), encoding="utf-8")
        return path

    # --------------------------------------------------------------- voxel --
    def stage_voxel(level: dict, args) -> bool:
        stem = level["stem"]
        shape = level["terrain"]["shape"]
        if shape not in SHAPE_Z:
            print(f"!! {stem}: unknown terrain.shape {shape!r}")
            return False
        work = work_dir(stem)
        work.mkdir(parents=True, exist_ok=True)
        hgrid, hinfo = base_height_grid(level.get("ground", stem))
        pal = level.get("palette") or {}
        job = {
            "stage": "voxel", "stem": stem, "shape": shape, "work": str(work),
            "voxel": args.voxel, "seed": stem_seed(stem, args.seed), "tris_per_m2": args.tris_per_m2,
            "hgrid": hgrid, "hgrid_step": HGRID_STEP, "tile": level.get("tile", TILE), "color": pal.get("rock_tint") or pal.get("color"),
        }
        job_path = work / "job_voxel.json"
        job_path.write_text(json.dumps(job), encoding="utf-8")
        print(f"== {stem}: voxel stage ({shape})")
        rc = run_blender(job_path, work / "voxel.log", args.timeout)
        res_path = work / "voxel_result.json"
        if rc != 0 or not res_path.is_file():
            print(f"!! {stem}: voxel stage failed (rc {rc}); see {work / 'voxel.log'}")
            return False
        res = json.loads(res_path.read_text(encoding="utf-8"))
        res.update({
            "name": level["name"], "cell": level.get("cell"), "theme": level.get("theme"),
            "gravity": level.get("gravity"), "palette": pal, "terrain": level["terrain"], "feature": level.get("feature"),
            "base_floor": hinfo, "rift_code_scale": RIFT_CODE_SCALE,
            "frame": {"x": list(ROOM_X), "y": list(ROOM_Y), "z": list(SHAPE_Z[shape])},
            "material": f"{MAT_REL}\\{stem}.mat", "material_exists": False,
            "hub": bool(level.get("hub")),
        })
        for old in ("export",):
            res.pop(old, None)
        path = work / "manifest.json"
        path.write_text(json.dumps(res, indent=1), encoding="utf-8")
        heavy = [p for p in res["pieces"] if p["verts"] >= 65535]
        print(f"   {len(res['pieces'])} pieces, {res['mesh']['tris']} tris, gate reached on foot: {res['walk']['gate_reached_on_foot']}"
              f", collision boxes: {res['collision']['boxes']}" + (f"  !! {len(heavy)} pieces over the vertex limit" if heavy else ""))
        if not args.no_preview:
            preview(stem)
        return not heavy

    def preview(stem: str) -> Path | None:
        """preview.png: mesh_edit.py four-view sheet of the level interior.

        Panels front / right / back come from level_view.glb; the fourth panel is the
        tool's last view of level_view_top.glb (the level turned over), which is the
        level seen from above with the ceiling culled.
        """
        from PIL import Image  # noqa: PLC0415

        tool = sfpaths.location("aamt_shared") / "mesh_edit.py"
        work = work_dir(stem)
        sheets = []
        for glb_name in ("level_view.glb", "level_view_top.glb"):
            glb = work / glb_name
            out = work / (glb.stem + ".png")
            if not tool.is_file() or not glb.is_file():
                print(f"   preview skipped (missing {tool if not tool.is_file() else glb})")
                return None
            rc = subprocess.run([sys.executable, str(tool), "preview", str(glb), str(out), "--size", str(PREVIEW_SIZE)],
                                capture_output=True, text=True, timeout=900)
            if rc.returncode != 0 or not out.is_file():
                print(f"   preview failed: {(rc.stderr or rc.stdout)[-300:]}")
                return None
            sheets.append(out)
        side = Image.open(sheets[0]).convert("RGB")
        top = Image.open(sheets[1]).convert("RGB")
        n = PREVIEW_SIZE
        panel = top.crop((3 * n, 24, 4 * n, 24 + n)).rotate(180)
        side.paste(panel, (3 * n, 24))
        side = side.point(lambda x: min(255, int(x * 2.3)))        # the tool lights from behind; lift the baked relief
        png = work / "preview.png"
        side.save(png)
        for tmp in sheets:
            tmp.unlink()
        print(f"   preview {png}")
        return png

    # -------------------------------------------------------------- export --
    HK_MARKERS = (b"bhkNPCollisionObject", b"bhkPhysicsSystem", b"hknp")

    def stage_export(level: dict, args) -> bool:
        stem = level["stem"]
        work = work_dir(stem)
        man_path = work / "manifest.json"
        if not man_path.is_file():
            print(f"!! {stem}: no manifest; run the voxel stage first")
            return False
        man = json.loads(man_path.read_text(encoding="utf-8"))
        bundle = work / "bundle"
        if bundle.is_dir():
            shutil.rmtree(bundle)
        sfmag = sfpaths.SFMAG_TOOLS
        job = {
            "stage": "export", "stem": stem, "bundle": str(bundle), "data": str(sfpaths.DATA),
            "sfmag_tools": str(sfmag), "material": man["material"], "result": str(work / "export_result.json"),
            "pieces": [{"name": p["name"], "glb": str(work / p["glb"]),
                        "nif": str(bundle / MESH_REL / stem / f"{p['name']}.nif")} for p in man["pieces"]],
        }
        job_path = work / "job_export.json"
        job_path.write_text(json.dumps(job), encoding="utf-8")
        print(f"== {stem}: export stage ({len(job['pieces'])} pieces)")
        res_path = Path(job["result"])
        if res_path.is_file():
            res_path.unlink()
        rc = run_blender(job_path, work / "export.log", args.timeout)
        if not res_path.is_file():
            print(f"!! {stem}: export stage failed (rc {rc}); see {work / 'export.log'}")
            write_manifest(stem, {"export": {"ok": False, "error": f"blender rc {rc}", "log": str(work / 'export.log')}})
            return False
        res = json.loads(res_path.read_text(encoding="utf-8"))
        sys.path.insert(0, str(sfmag))
        import starfield_mesh  # noqa: PLC0415

        rows = []
        ok_all = True
        staged = []
        for p, r in zip(man["pieces"], res["pieces"]):
            row = {"name": p["name"], "ok": False}
            rows.append(row)
            nif = bundle / MESH_REL / stem / f"{p['name']}.nif"
            if not r.get("ok") or not nif.is_file():
                row["error"] = r.get("error", "no NIF written")
                ok_all = False
                continue
            data = nif.read_bytes()
            geo = sorted(set(m.decode() for m in re.findall(rb"[0-9a-f]{20}\\[0-9a-f]{20}", data)))
            row.update({"nif_bytes": len(data), "geometry": geo,
                        "material_in_nif": man["material"].encode() in data,
                        "havok_in_nif": any(k in data for k in HK_MARKERS)})
            meshes = []
            for g in geo:
                mp = bundle / "geometries" / (g.replace("\\", "/") + ".mesh")
                if not mp.is_file():
                    row["error"] = f"missing {mp}"
                    continue
                info = starfield_mesh.read_mesh(mp)
                d = starfield_mesh.mesh_info_dict(info)
                meshes.append({"mesh": f"geometries/{g.replace(chr(92), '/')}.mesh", "bytes": mp.stat().st_size, **{k: d[k] for k in d if k in (
                    "version", "num_verts", "num_vertices", "vertex_count", "num_indices", "index_count", "num_triangles", "triangle_count", "scale", "bounds_min", "bounds_max", "uv_count", "num_uv")}})
                staged.append((mp, sfpaths.STAGE / "geometries" / (g.replace("\\", "/") + ".mesh")))
            row["meshes"] = meshes
            row["ok"] = bool(meshes) and "error" not in row
            if row["ok"]:
                staged.append((nif, STAGE_MESH / stem / nif.name))
            ok_all &= row["ok"]
        if ok_all:
            # The bridge salts the geometry folder name per export, so a re-export never
            # overwrites: drop what this level staged last time, then stage the new set.
            ledger = work / "staged.json"
            if ledger.is_file():
                for rel in json.loads(ledger.read_text(encoding="utf-8")):
                    old = sfpaths.STAGE / rel
                    if old.is_file():
                        old.unlink()
                        if old.parent.parent.name == "geometries" and not any(old.parent.iterdir()):
                            old.parent.rmdir()
            for src, dst in staged:
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, dst)
            ledger.write_text(json.dumps(sorted(dst.relative_to(sfpaths.STAGE).as_posix() for _, dst in staged), indent=1), encoding="utf-8")
        export = {"ok": ok_all, "staged": ok_all, "stage_folder": str(STAGE_MESH / stem) if ok_all else None,
                  "exporter": "void_sfg_bridge export_scene.custom_nif (hashed external .mesh, no weights)",
                  "pieces": rows}
        write_manifest(stem, {"export": export})
        for p in man["pieces"]:
            p["nif"] = f"{MESH_REL}/{stem}/{p['name']}.nif" if ok_all else None
        write_manifest(stem, {"pieces": man["pieces"]})
        print(f"   export ok: {ok_all}; NIFs with Havok blocks: {sum(1 for r in rows if r.get('havok_in_nif'))}/{len(rows)}"
              + (f"; staged -> {STAGE_MESH / stem}" if ok_all else ""))
        return ok_all

    # --------------------------------------------------------------- props --
    PROP_STYLE = ("single object, centred, full object in frame, three-quarter view, plain white background, "
                  "studio lighting, hard silhouette, game prop")
    PROP_NEGATIVE = ("motion blur, glow, trail, lens flare, sparks, beam, aura, transparent, smoke, background, "
                     "scenery, floor, room, people, text")
    # label -> (what it is, widest size in metres)
    PROP_BRIEFS = {
        "spire_foot": ("weathered stone waymarker cairn with iron climbing ring", 2.2),
        "needle_field": ("cluster of sharp basalt needles", 3.0),
        "gravity_well": ("coral-crusted stone ring pedestal", 2.6),
        "root_arch": ("knotted root lantern post, woven wood", 2.4),
        "iron_span": ("riveted iron rail buffer stop with lamp", 2.2),
        "bridge_pylon": ("copper lightning pylon with ceramic insulators", 3.2),
        "seam_core": ("fractured crystal monolith split along a seam", 3.0),
        "phase_door": ("free-standing stone door frame, half dissolved", 2.8),
        "summon_ring": ("carved summoning altar stone with brazier", 1.8),
        "flicker_node": ("hard-edged projector pylon, faceted", 2.2),
        "plaza": ("barnacled bronze fountain statue", 3.0),
        "isle_anchor": ("mooring post with heavy chain and anchor", 2.4),
        "impact_core": ("fused glass meteorite core on a slag base", 2.2),
        "crucible": ("iron foundry crucible on trunnions", 2.6),
        "fall_marker": ("leaning broken concrete column with rebar", 3.0),
        "pulse_node": ("angular synth beacon tower", 2.4),
        "rock_island": ("sandstone outcrop with bleached bones", 2.6),
        "wind_vane": ("ice-rimed iron wind vane", 2.4),
        "ice_blade_cluster": ("cluster of thin ice blades", 2.8),
        "axle": ("brass clockwork governor with flyweights", 2.4),
        "timestop_pad": ("brass pendulum clock pedestal", 2.0),
        "under_the_eye": ("basalt obelisk carved with a single eye", 3.0),
        "shade_stone": ("low basalt shelter slab on two stones", 2.4),
        "hollow_mouth": ("gnarled root gate arch, miniature tree", 2.6),
        "open_floor": ("rubble pile matching the level", 1.8),
    }

    def props_plan(level: dict) -> dict | None:
        stem = level["stem"]
        man_path = work_dir(stem) / "manifest.json"
        if not man_path.is_file():
            print(f"!! {stem}: no manifest; run the voxel stage first")
            return None
        man = json.loads(man_path.read_text(encoding="utf-8"))
        props = {}
        for slot in man.get("prop_slots", []):
            label = slot["label"]
            if label == "open_floor":
                continue
            brief, size = PROP_BRIEFS.get(label, ("weathered stone marker", 2.0))
            key = f"rift_{stem}_{label}".lower()
            entry = props.setdefault(key, {
                "stem": key, "label": label, "size_m": size, "anchor": "base", "target_tris": 12000,
                "prompt": f"{brief}, {level.get('theme', '')} theme, {PROP_STYLE}",
                "negative": PROP_NEGATIVE, "seed": stem_seed(key) % 100000, "ref_wh": [640, 640], "trellis_resolution": 512,
                "ref": f"props/{key}/ref.png", "glb": f"props/{key}/model.glb",
                "nif": f"{MESH_REL}/{stem}/props/{key}.nif", "slots": [],
            })
            entry["slots"].append(slot["position"])
        plan = {
            "stem": stem, "generated": False,
            "pipeline": [
                "gpu_hub.hold_gpu_job(label)  # Tools/Common/gpu_hub.py; waits for a running game to release the card",
                "aamt_bridge.ensure('image'); aamt_bridge.make_image(prompt, ref.png, seed, negative_prompt, width, height, steps=20)  # local SD 3.5",
                "aamt_bridge.make_mesh(ref.png, model.glb, resolution=512, seed)  # local TRELLIS.2 via Tools/Shared/trellis_http_client.generate_mesh",
                "mesh_edit.py preview model.glb sheet.png  # look before export",
                "asset_pipeline.py export-fx --model model.glb --diameter size_m --anchor base --target-tris N --output-folder Meshes/ArcaneConduit/Rift/<Stem>/props",
                "weapon_assets.bake (GLB PBR -> DDS + cloned .mat), re-export with --material, validate, install to stage",
            ],
            "props": list(props.values()),
        }
        path = work_dir(stem) / "props.json"
        path.write_text(json.dumps(plan, indent=1), encoding="utf-8")
        write_manifest(stem, {"props": {"file": "props.json", "count": len(props), "generated": False}})
        print(f"== {stem}: prop plan, {len(props)} props -> {path}")
        return plan

    def props_run(level: dict, args) -> bool:
        """SD reference -> TRELLIS GLB for every planned prop, under one GPU job lease.

        Local servers only (shared toolkit SD 3.5 + TRELLIS.2). The lease is taken
        before any server starts; gpu_hub waits while a game holds the card.
        """
        plan = props_plan(level)
        if plan is None:
            return False
        stem = level["stem"]
        sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
        import aamt_bridge  # noqa: PLC0415

        if aamt_bridge._ensure_path() is None:  # noqa: SLF001
            print("!! shared AI toolkit not found (sfpaths aamt_shared)")
            return False
        from gpu_hub import hold_gpu_job, release_gpu_job  # noqa: PLC0415

        print(f"== {stem}: waiting for the GPU job lease")
        hold_gpu_job(f"rift_level_build.py props {stem}", timeout=args.gpu_wait)
        ok = True
        try:
            todo = [p for p in plan["props"] if args.only_prop in (None, p["stem"])]
            refs = [p for p in todo if not (work_dir(stem) / p["ref"]).is_file()]
            if refs:
                up = aamt_bridge.ensure("image")
                if not up.get("ok"):
                    print(f"!! SD start failed: {up.get('error')}")
                    return False
                for p in refs:
                    dest = work_dir(stem) / p["ref"]
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    aamt_bridge.make_image(p["prompt"], dest, seed=p["seed"], negative_prompt=p["negative"],
                                           width=p["ref_wh"][0], height=p["ref_wh"][1], steps=20, timeout=1500)
                    print(f"   ref {dest}")
                aamt_bridge.stop_image()
            for p in todo:
                ref = work_dir(stem) / p["ref"]
                glb = work_dir(stem) / p["glb"]
                if glb.is_file() and not args.regen:
                    continue
                if not ref.is_file():
                    ok = False
                    continue
                aamt_bridge.make_mesh(ref, glb, resolution=p["trellis_resolution"], seed=p["seed"])
                print(f"   glb {glb}")
                tool = sfpaths.location("aamt_shared") / "mesh_edit.py"
                subprocess.run([sys.executable, str(tool), "preview", str(glb), str(glb.with_name("sheet.png"))], timeout=600)
        finally:
            aamt_bridge.stop_mesh()
            release_gpu_job()
        done = sum(1 for p in plan["props"] if (work_dir(stem) / p["glb"]).is_file())
        write_manifest(stem, {"props": {"file": "props.json", "count": len(plan["props"]), "generated": done == len(plan["props"]),
                                        "glb_done": done, "nif_done": 0}})
        print(f"   {done}/{len(plan['props'])} prop GLBs. Next: look at each sheet.png, then export with asset_pipeline.py export-fx (see props.json).")
        return ok

    # ---------------------------------------------------------------- main --
    def main() -> int:
        ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
        ap.add_argument("--level", action="append", help="level stem (repeatable)")
        ap.add_argument("--all", action="store_true")
        ap.add_argument("--list", action="store_true")
        ap.add_argument("--stage", choices=("voxel", "export", "all", "none"), default="all")
        ap.add_argument("--voxel", type=float, default=0.3, help="voxel size in metres")
        ap.add_argument("--tris-per-m2", type=float, default=9.0, help="decimation budget per m² of surface")
        ap.add_argument("--seed", type=int, default=0, help="salt mixed into the per-stem seed")
        ap.add_argument("--timeout", type=int, default=3000, help="seconds per Blender run")
        ap.add_argument("--no-preview", action="store_true")
        ap.add_argument("--props", choices=("plan", "run"), help="plan: write props.json (no GPU). run: SD + TRELLIS under the gpu_hub lease")
        ap.add_argument("--only-prop")
        ap.add_argument("--regen", action="store_true", help="props run: regenerate existing GLBs")
        ap.add_argument("--gpu-wait", type=float, default=None, help="props run: seconds to wait for the GPU lease (default: wait)")
        args = ap.parse_args()

        levels = load_levels()
        if args.list:
            for lv in levels:
                done = (work_dir(lv["stem"]) / "manifest.json").is_file()
                print(f"{lv['stem']:14} {lv['terrain']['shape']:15} {'built' if done else '-'}")
            return 0
        if args.all:
            chosen = levels
        elif args.level:
            by = {lv["stem"].lower(): lv for lv in levels}
            missing = [s for s in args.level if s.lower() not in by]
            if missing:
                print(f"unknown level(s): {missing}; known: {', '.join(lv['stem'] for lv in levels)}")
                return 2
            chosen = [by[s.lower()] for s in args.level]
        else:
            ap.print_help()
            return 2
        stage = "none" if (args.props and args.stage == "all") else args.stage
        failed = []
        for lv in chosen:
            ok = True
            if stage in ("voxel", "all"):
                ok = stage_voxel(lv, args)
            if ok and stage in ("export", "all"):
                ok = stage_export(lv, args)
            if ok and args.props == "plan":
                ok = props_plan(lv) is not None
            elif ok and args.props == "run":
                ok = props_run(lv, args)
            if not ok:
                failed.append(lv["stem"])
        if failed:
            print(f"FAILED: {', '.join(failed)}")
            return 1
        return 0

    if __name__ == "__main__":
        raise SystemExit(main())
