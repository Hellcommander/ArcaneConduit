"""Turn a TRELLIS mesh of the Conduit concept into Body.glb, the textured master conduit_orrery.py exports.

User, 2026-12-12: the Orrery's procedural primitives looked "filled with crayons"; the new art is a
local TRELLIS mesh of the chosen concept (ArcaneConduit/assets/concept/conduit_v3, job
SFMAG/dist/jobs/weap_conduit_v3). Its behaviours and animations stay ChatGPT's: the native
controller (ConduitVisuals.cpp) moves nodes it finds by name, around each node's own origin. The user
said the parts need not stay where the Orrery had them: "adapt animations and behaviors to new
locations". So the new mesh is labelled by its OWN structure (REGIONS below: grip, capacitor gem,
weave chamber, upper lattice, floating ring, cage rods by sector, spinning core, crown petals by sector,
iris) with the same node names the controller drives, and each moving part's pivot is measured from
the mesh (ring centre, core axis, each petal's hinge at its base, iris centre) and written to
Body.json, which conduit_orrery.py uses instead of its own PIVOTS. Orrery nodes the new design does not
have (second ring, vents, iris ports, sigils, grip details) are left out; the controller skips nodes it
does not find. Kept from the Orrery: the sights (Iron, ScopeRail) and the five school irises, moved to
the new iris centre. Fixed by the game, not by us: the sight line (SIGHT_TOP) and the bore height
(BORE: the muzzle socket P-ProjectileNode).

Fit (measured from Orrery.glb): forward +Y, up +Z, metres, y 0.018..0.769, bore z 0.060. Nothing but
the sights may rise above SIGHT_TOP (the vanilla Big Bang sight line, conduit_sight.P_SCOPE). Where the
concept is taller, the part above the bore is flattened toward the bore; the muzzle crown is scaled
radially so it stays round.

Glass levels (user: "different levels of transparency where best each"; more see-through also helps
first-person view). Each triangle gets one tier from its own texture colour and place:
    energy  ~60%, glowing   bright saturated blue/violet/orange (weave threads, core, iris, gems)
    crystal ~45%            light, slightly blue, in the muzzle crown (petal blades)
    glass   ~25%            bluish mid-tone (chamber walls, ring glass)
    smoked  ~35%            dark metal above SMOKE_Z (upper housing/cage in the sight line)
    solid   100%            everything else (grip, frame, brass, rails)

    python conduit_body.py fit   [--job weap_conduit_v3]   # Body.glb + Body_*.png + preview, in assets/ConduitOrrery
    python conduit_body.py preview                          # redraw body_preview.png only

Body.glb node names are slot__label__tier (the Orrery's own slot__label__finish scheme, tier instead of
finish). The exporter reads it when it is present.
"""
from __future__ import annotations

import argparse
import io
import json
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(ROOT), str(HERE)]
import sfpaths  # noqa: E402

SRC = HERE.parent / "assets" / "ConduitOrrery"
JOBS = sfpaths.SFMAG_TOOLS.parent / "dist" / "jobs"
TIERS = {"solid": 1.0, "smoked": 0.35, "glass": 0.25, "crystal": 0.45, "energy": 0.60}
KEEP = {"Iron", "ScopeRail"}              # Orrery parts that keep their own geometry
Y0, Y1 = 0.018, 0.769                     # Orrery length
BORE = 0.060
SIGHT_RISE = 0.025                        # sights raised this much above the Big Bang's (own aim data, conduit_zoom.py)
SIGHT_TOP = 0.108 + SIGHT_RISE            # a little under the raised notch line conduit_orrery checks
SMOKE_Z = 0.082 + SIGHT_RISE                           # dark metal above this is in the sight line -> smoked glass
MUZZLE_FROM = 0.84                        # fraction of the length where the crown starts (radial squash)
LAYOUT = {"flip_length": "auto", "flip_up": False,
          # Fractions of the length (rear 0 -> muzzle 1), measured on the concept splice_ring_open.png.
          "ring": [0.50, 0.64], "cage": [0.64, 0.78], "crown": 0.78,
          "grip": [0.23, 0.34], "trigger": [0.30, 0.36], "gem": [0.15, 0.23], "mag": [0.36, 0.50],
          "below": 0.030,          # this far under the bore = hanging below the body (grip, gem, mag)
          "core_r": 0.016,         # inside this radius in the cage: the spinning core
          "iris_r": 0.020,         # inside this radius in the crown: the iris lens
          "focus_len": 0.025}      # first part of the crown: the focus collar the petals hinge on
SLOT = {"Conduit_Grip": "grip", "Conduit_Trigger": "grip", "Conduit_Cell": "cell", "Conduit_Mag": "mag",
        "Conduit_Weave": "weave", "Conduit_Lattice": "weave", "Chassis": "spine"}   # everything else: barrel


def job_glb(job: str) -> Path:
    for sub in ("prep/model_prep.glb", "input/model.glb"):
        if (JOBS / job / sub).is_file():
            return JOBS / job / sub
    raise SystemExit(f"no GLB in {JOBS / job}")


def textures_of(mesh) -> tuple[np.ndarray, np.ndarray | None]:
    """(albedo RGB float array, metallic-roughness RGB or None) from the TRELLIS material."""
    from PIL import Image

    mat = mesh.visual.material
    base = getattr(mat, "baseColorTexture", None) or getattr(mat, "image", None)
    if base is None:
        raise SystemExit("the GLB has no colour texture")
    mr = getattr(mat, "metallicRoughnessTexture", None)
    return (np.asarray(base.convert("RGB"), np.float32) / 255.0,
            None if mr is None else np.asarray(mr.convert("RGB"), np.float32) / 255.0)


def orient(v: np.ndarray, lay: dict) -> np.ndarray:
    """TRELLIS axes -> game axes. Length = the longest axis (TRELLIS has used X and Z), up = glTF +Y,
    muzzle = the end whose last 12% is widest (the petal crown). Right-handed result."""
    ext = np.ptp(v, 0)
    along = int(np.argmax(ext))
    up = 1 if along != 1 else 2
    side = 3 - along - up
    p = np.stack([v[:, side], v[:, along], v[:, up]], 1)
    t = (p[:, 1] - p[:, 1].min()) / np.ptp(p[:, 1])
    front, rear = p[t > 0.88], p[t < 0.12]
    flip = np.ptp(front[:, 0]) * np.ptp(front[:, 2]) < np.ptp(rear[:, 0]) * np.ptp(rear[:, 2])
    if lay.get("flip_length") is not None:
        flip = bool(lay["flip_length"]) ^ False if lay.get("flip_length") != "auto" else flip
    if flip:
        p[:, 1] *= -1
    if lay.get("flip_up"):
        p[:, 2] *= -1
    # Keep the mesh right-handed whatever the source axes were.
    m = np.zeros((3, 3))
    m[0, side], m[1, along], m[2, up] = 1, (-1 if flip else 1), (-1 if lay.get("flip_up") else 1)
    if np.linalg.det(m) < 0:
        p[:, 0] *= -1
    return p


def fit(p: np.ndarray) -> tuple[np.ndarray, dict]:
    """Scale to the Orrery length, put the bore at BORE, then keep the top under SIGHT_TOP."""
    p = p.copy()
    s = (Y1 - Y0) / np.ptp(p[:, 1])
    p *= s
    p[:, 1] += Y0 - p[:, 1].min()
    t = (p[:, 1] - Y0) / (Y1 - Y0)
    # Bore = middle of the front cage (where the core sits), measured before any squash.
    cage = p[(t > 0.62) & (t < 0.80)]
    p[:, 0] -= (cage[:, 0].max() + cage[:, 0].min()) / 2
    p[:, 2] += BORE - (cage[:, 2].max() + cage[:, 2].min()) / 2
    info = {"scale": float(s)}
    # Per 2 cm band: how far the top must come down. Bodywork: flatten what is above the bore.
    # Crown: scale x and z about the bore so the petals stay round.
    bands = np.clip(((p[:, 1] - Y0) / 0.02).astype(int), 0, None)
    k = np.ones(bands.max() + 1)
    for b in range(len(k)):
        top = p[bands == b, 2].max() if (bands == b).any() else BORE
        if top > SIGHT_TOP:
            k[b] = (SIGHT_TOP - BORE) / (top - BORE)
    k = np.minimum.accumulate(np.minimum(k, np.r_[k[1:], 1]))[::-1][::-1]   # no band squashed less than its neighbour
    k = np.array([k[max(0, b - 1):b + 2].min() for b in range(len(k))])
    kk = k[bands]
    crown = t >= MUZZLE_FROM
    above = (p[:, 2] > BORE) & ~crown
    p[above, 2] = BORE + (p[above, 2] - BORE) * kk[above]
    p[crown, 0] *= kk[crown]
    p[crown, 2] = BORE + (p[crown, 2] - BORE) * kk[crown]
    info["squash_min"] = float(k.min())
    info["size"] = [round(float(a), 3) for a in np.ptp(p, 0)]
    return p, info


def labels_for(p: np.ndarray, faces: np.ndarray, tier: np.ndarray, lay: dict) -> np.ndarray:
    """Node name per triangle, from where it sits in the new gun."""
    c = p[faces].mean(1)
    t = (c[:, 1] - Y0) / (Y1 - Y0)
    dz = c[:, 2] - BORE
    r = np.hypot(c[:, 0], dz)
    ang = np.mod(np.arctan2(dz, c[:, 0]), 2 * np.pi)
    lit = np.isin(tier, ["energy", "glass"])
    out = np.full(len(c), "Chassis", dtype=object)
    inside = lambda k: (t >= lay[k][0]) & (t < lay[k][1])
    # Body: the glowing chamber pulses as the weave, the top as the lattice, the rest is chassis.
    body = t < lay["ring"][0]
    out[body & lit] = "Conduit_Weave"
    out[body & ~lit & (c[:, 2] > SMOKE_Z)] = "Conduit_Lattice"
    low = dz < -lay["below"]
    out[low & inside("mag")] = "Conduit_Mag"
    out[low & inside("gem")] = "Conduit_Cell"
    out[low & inside("grip")] = "Conduit_Grip"
    out[low & inside("trigger") & (dz > -lay["below"] - 0.045)] = "Conduit_Trigger"
    # Floating ring: the outer band around the barrel; inside it is barrel housing.
    ring = inside("ring")
    out[ring] = "Conduit_Barrel"
    out[ring & (r > 0.030)] = "Conduit_Ring_01"
    # Cage: core in the middle spins, rods around it orbit (5 sectors, as Rod_01..05).
    cage = inside("cage")
    out[cage & (r < lay["core_r"])] = "Conduit_RodRing"
    for j in range(5):
        sector = cage & (r >= lay["core_r"]) & (np.floor(ang / (2 * np.pi / 5)).astype(int) == j)
        out[sector] = f"Conduit_Rod_{j + 1:02}"
    # Crown: collar, iris, and 8 petals hinged on the collar (sector j centred on (j+.5)*45 degrees,
    # the angle ConduitVisuals.cpp gives Conduit_Petal<j>).
    crown = t >= lay["crown"]
    out[crown] = "Conduit_Focus"
    y_crown = Y0 + lay["crown"] * (Y1 - Y0)
    petal = crown & (c[:, 1] > y_crown + lay["focus_len"]) & (r >= lay["iris_r"])
    for j in range(8):
        out[petal & (np.floor(ang / (np.pi / 4)).astype(int) == j)] = f"Conduit_Petal{j}"
    out[crown & (r < lay["iris_r"])] = "Conduit_FocusLens"
    return out


def pivots_for(p: np.ndarray, faces: np.ndarray, label: np.ndarray, lay: dict) -> dict:
    """Pivot per node in metres (game axes). Spinning/orbiting parts sit on the bore axis; petals hinge at
    the inner end of each blade; everything else pulses about its own centre."""
    c = p[faces].mean(1)
    out = {}
    for name in sorted(set(label)):
        pts = c[label == name]
        if name.startswith(("Conduit_Rod", "Conduit_Ring_01", "Conduit_Focus")):
            out[name] = [0.0, float(pts[:, 1].mean()), BORE]
        elif name.startswith("Conduit_Petal"):
            r = np.hypot(pts[:, 0], pts[:, 2] - BORE)
            base = pts[r <= np.quantile(r, 0.15)]
            out[name] = [float(v) for v in base.mean(0)]
        else:
            out[name] = [float(v) for v in (pts.min(0) + pts.max(0)) / 2]
    lens = c[label == "Conduit_FocusLens"]
    out["Conduit_Ring_Iris"] = [0.0, float(lens[:, 1].max() if len(lens) else Y1 - 0.02), BORE]
    return out


def clear_sweeps(p, faces, label, lay, limit=0.1150 + SIGHT_RISE):
    """The controller scales rings, spins rods and opens petals; conduit_orrery.envelope bounds how high
    each sweep reaches. Shrink a moving part about the bore (x and z) until its sweep stays under the
    sight line, then measure the pivots again."""
    import conduit_orrery as co

    p = p.copy()
    shrunk = {}
    for _ in range(14):
        pivots = pivots_for(p, faces, label, lay)
        worst = {}
        for name, piv in pivots.items():
            if name == "Conduit_Ring_Iris" or not name.startswith("Conduit_"):
                continue
            idx = np.unique(faces[label == name])
            if not len(idx):
                continue
            high = piv[2] + co.envelope(name, p[idx] - piv)
            if high > limit:
                worst[name] = high
        if not worst:
            return p, pivots, shrunk
        for name, high in worst.items():
            idx = np.unique(faces[label == name])
            k = max(0.3, (limit - BORE) / (high - BORE) * 0.97)
            p[idx, 0] *= k
            p[idx, 2] = BORE + (p[idx, 2] - BORE) * k
            shrunk[name] = round(shrunk.get(name, 1.0) * k, 3)
    raise SystemExit(f"could not clear the sight line: {worst}")


VIEWS_DIR = SRC.parent / "concept" / "conduit_v3"
ATLAS = 2048


def project_views(p: np.ndarray, faces: np.ndarray, uv: np.ndarray, size: int = ATLAS) -> np.ndarray | None:
    """Bake the painted orthographic views (concept/conduit_v3/paint_views, painted by ChatGPT over
    paint_guides rendered from this same fit) into a new atlas.

    Each atlas texel gets its 3D point by rasterising the triangles in UV space. Every view gives a
    colour where the point is visible from it (a depth map splatted from the texel points); views are
    blended by how squarely they face the surface. A texel no view sees (inside the cage) takes the
    best-facing view anyway."""
    from PIL import Image

    meta_path = VIEWS_DIR / "views.json"
    if not (VIEWS_DIR / "paint_views").is_dir() or not meta_path.is_file():
        return None
    meta = json.loads(meta_path.read_text(encoding="utf-8"))
    tri = p[faces]
    fn = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
    # 1. Texel -> 3D point and face normal.
    pos = np.zeros((size, size, 3), np.float32)
    nrm = np.zeros((size, size, 3), np.float32)
    cov = np.zeros((size, size), bool)
    tuv = uv[faces] * [size, size]
    tuv[:, :, 1] = size - tuv[:, :, 1]                      # OpenGL v -> image rows
    for i in range(len(faces)):
        a, b, c = tuv[i]
        x0, y0 = np.floor(np.minimum(np.minimum(a, b), c)).astype(int)
        x1, y1 = np.ceil(np.maximum(np.maximum(a, b), c)).astype(int)
        x0, y0, x1, y1 = max(x0 - 1, 0), max(y0 - 1, 0), min(x1 + 1, size - 1), min(y1 + 1, size - 1)
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(d) < 1e-12:
            continue
        w0 = ((b[1] - c[1]) * (gx - c[0]) + (c[0] - b[0]) * (gy - c[1])) / d
        w1 = ((c[1] - a[1]) * (gx - c[0]) + (a[0] - c[0]) * (gy - c[1])) / d
        w2 = 1 - w0 - w1
        m = (w0 >= -0.02) & (w1 >= -0.02) & (w2 >= -0.02)
        if not m.any():
            continue
        pts = w0[m, None] * tri[i, 0] + w1[m, None] * tri[i, 1] + w2[m, None] * tri[i, 2]
        ys, xs = (gy[m] - 0.5).astype(int), (gx[m] - 0.5).astype(int)
        pos[ys, xs] = pts
        nrm[ys, xs] = fn[i]
        cov[ys, xs] = True
    P, N = pos[cov], nrm[cov]
    # 2. Per view: depth map from the texel points, then colour and weight for each visible texel.
    acc = np.zeros((len(P), 3), np.float64)
    wsum = np.zeros(len(P))
    best = np.full(len(P), -1.0)
    best_col = np.zeros((len(P), 3))
    axis = {"x": 0, "y": 1, "z": 2}
    for name, v in meta["views"].items():
        img = np.asarray(Image.open(VIEWS_DIR / "paint_views" / f"{name}.png").convert("RGB"), np.float32) / 255
        hgt, wid = img.shape[:2]
        (ha, hs), (va, vs), (da, ds) = v["horizontal"], v["vertical"], v["toward_viewer"]
        o, px = v["origin_px"], meta["px_per_m"]
        H = P[:, axis[ha]] * hs
        V = P[:, axis[va]] * vs
        D = P[:, axis[da]] * ds
        col = np.clip((o["pad"] + (H - o["h_min_m"]) * px).astype(int), 0, wid - 1)
        row = np.clip((o["pad"] + (o["v_max_m"] - V) * px).astype(int), 0, hgt - 1)
        depth = np.full((hgt, wid), -np.inf)
        np.maximum.at(depth, (row, col), D)
        from scipy.ndimage import maximum_filter
        depth = maximum_filter(depth, size=3)
        facing = N[:, axis[da]] * ds
        visible = D >= depth[row, col] - 0.004
        c = img[row, col]
        w = np.where(visible, np.clip(facing, 0, 1) ** 3, 0)
        acc += c * w[:, None]
        wsum += w
        better = facing > best
        best = np.where(better, facing, best)
        best_col[better] = c[better]
    out = np.where(wsum[:, None] > 1e-4, acc / np.maximum(wsum, 1e-9)[:, None], best_col)
    atlas = np.zeros((size, size, 3), np.float32)
    atlas[cov] = out
    # 3. Bleed island edges outward so mip levels do not pull in black.
    from scipy.ndimage import distance_transform_edt
    _, (iy, ix) = distance_transform_edt(~cov, return_indices=True)
    atlas = atlas[iy, ix]
    print(f"projected {len(meta['views'])} views onto {int(cov.sum())} texels "
          f"({(wsum > 1e-4).mean():.1%} seen directly by a view)")
    return atlas


def rough_from_paint(albedo: np.ndarray) -> np.ndarray:
    """Roughness per texel from the painted colour. TRELLIS's own map (mean 0.29) made the navy frame a
    mirror of the white test room in game (run conduit_look_20261212-094343), so it is not used once
    the paintings are projected: gunmetal and grip matte, brass satin, glass and crystal glossy."""
    hi, lo = albedo.max(-1), albedo.min(-1)
    sat = np.where(hi > 1e-4, (hi - lo) / np.maximum(hi, 1e-4), 0)
    warm = albedo[..., 0] > albedo[..., 2] + 0.05
    r = np.full(hi.shape, 0.62, np.float32)                   # painted gunmetal
    r[hi < 0.22] = 0.80                                        # black grip, deep shadow paint
    r[warm & (sat > 0.30)] = 0.42                              # brass, orange conduits
    r[~warm & (sat > 0.50) & (hi > 0.45)] = 0.12               # blue/violet glass and glow
    r[(hi > 0.70) & (sat < 0.35)] = 0.15                       # crystal petals
    return r


def tiers_for(albedo: np.ndarray, uv: np.ndarray, faces: np.ndarray, p: np.ndarray) -> np.ndarray:
    """Glass tier per triangle from its painted colour (three samples) and place. Tuned on the projected
    ChatGPT paintings (2026-12-12): navy gunmetal stays solid even where it is painted lighter; vivid
    blue/violet is glass, its brightest cores energy; pale blue-white is crystal; brass is solid."""
    h, w = albedo.shape[:2]
    rgb = np.zeros((len(faces), 3))
    for wt in ([.6, .2, .2], [.2, .6, .2], [.2, .2, .6]):
        c = (uv[faces] * np.array(wt)[None, :, None]).sum(1)
        px = np.clip((c[:, 0] * (w - 1)).astype(int), 0, w - 1)
        py = np.clip(((1 - c[:, 1]) * (h - 1)).astype(int), 0, h - 1)   # trimesh UVs are OpenGL (v up)
        rgb += albedo[py, px] / 3
    hi, lo = rgb.max(1), rgb.min(1)
    sat = np.where(hi > 1e-4, (hi - lo) / np.maximum(hi, 1e-4), 0)
    cool = rgb[:, 2] >= rgb[:, 0]                 # blue/violet, not brass or orange
    centre = p[faces].mean(1)
    out = np.full(len(faces), "solid", dtype=object)
    out[(centre[:, 2] > SMOKE_Z) & (hi < 0.40)] = "smoked"
    out[cool & (sat > 0.50) & (hi > 0.45)] = "glass"
    out[cool & (hi > 0.70) & (sat < 0.35)] = "crystal"
    out[(sat > 0.55) & (hi > 0.80)] = "energy"
    return out


def cmd_fit(a) -> int:
    import trimesh as tm
    from PIL import Image

    lay = dict(LAYOUT)
    own = JOBS / a.job / "body_layout.json"
    if own.is_file():
        lay.update(json.loads(own.read_text(encoding="utf-8")))
    lay.update(json.loads(a.layout))
    glb = job_glb(a.job)
    mesh = tm.load(glb, force="mesh", process=False)
    albedo, mr = textures_of(mesh)
    uv = np.asarray(mesh.visual.uv, np.float64)
    faces = np.asarray(mesh.faces)
    p, info = fit(orient(np.asarray(mesh.vertices, np.float64), lay))
    painted = project_views(p, faces, uv)
    if painted is not None:
        albedo, info["albedo"] = painted, "projected paint_views"
    tier_of = tiers_for(albedo, uv, faces, p)
    label_of = labels_for(p, faces, tier_of, lay)
    pivots = pivots_for(p, faces, label_of, lay)
    p, pivots, info["shrunk"] = clear_sweeps(p, faces, label_of, lay)
    names = sorted(set(label_of))
    scene = tm.Scene()
    counts = {}
    for label in names:
        slot = SLOT.get(label, "barrel")
        for tier in TIERS:
            sel = np.nonzero((label_of == label) & (tier_of == tier))[0]
            if not len(sel):
                continue
            used, inv = np.unique(faces[sel], return_inverse=True)
            g = p[used]
            part = tm.Trimesh(np.stack([g[:, 0], g[:, 2], -g[:, 1]], 1),          # Y-up glTF, as sculpt() writes
                              inv.reshape(-1, 3), process=False)
            part.visual = tm.visual.TextureVisuals(uv=uv[used])
            key = f"{slot}__{label}__{tier}"
            scene.add_geometry(part, geom_name=key, node_name=key)
            counts[key] = len(sel)
    SRC.mkdir(parents=True, exist_ok=True)
    scene.export(SRC / "Body.glb")
    Image.fromarray((albedo * 255).astype("uint8")).save(SRC / "Body_color.png")
    if painted is not None:
        Image.fromarray((rough_from_paint(albedo) * 255).astype("uint8")).save(SRC / "Body_rough.png")
    elif mr is not None:
        Image.fromarray((mr[:, :, 1] * 255).astype("uint8")).save(SRC / "Body_rough.png")   # glTF: G = roughness
    per_tier = {t: sum(n for k, n in counts.items() if k.endswith("__" + t)) for t in TIERS}
    report = {"source": str(glb), "layout": lay, "sight_rise": SIGHT_RISE, **info, "faces": int(len(faces)), "tiers": per_tier,
              "groups": len(counts), "pivots": pivots}
    (SRC / "Body.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps({k: v for k, v in report.items() if k != "pivots"}, indent=1))
    print("nodes:", ", ".join(sorted(pivots)))
    preview(p, faces, label_of, tier_of, names)
    return 0


def preview(p, faces, label_of, tier_of, names) -> None:
    """Side view twice: coloured by glass tier, and by Orrery part (so the hand-over can be checked)."""
    from PIL import Image, ImageDraw

    tier_col = {"solid": (70, 74, 86), "smoked": (120, 120, 140), "glass": (120, 200, 255),
                "crystal": (220, 220, 255), "energy": (170, 90, 255)}
    rng = np.random.default_rng(3)
    label_col = {n: tuple(int(c) for c in rng.integers(60, 255, 3)) for n in names}
    w, h, s = 1280, 440, 1350.0
    img = Image.new("RGB", (w, 2 * h), (24, 26, 30))
    d = ImageDraw.Draw(img)
    tri = p[faces]
    order = np.argsort(tri[:, :, 0].mean(1))
    for row, colour in ((0, lambda i: tier_col[tier_of[i]]), (1, lambda i: label_col[label_of[i]])):
        for i in order:
            d.polygon([(40 + (q[1] - Y0) * s, row * h + 30 + (0.17 - q[2]) * s) for q in tri[i]], fill=colour(i))
        y = row * h + 30 + (0.17 - SIGHT_TOP) * s
        d.line([(0, y), (w, y)], fill=(255, 80, 80))
    d.text((10, 8), "glass tiers: dark=solid  grey=smoked  cyan=glass  white=crystal  violet=energy;  red line = sight limit",
           fill=(235, 235, 235))
    d.text((10, h + 8), "animated node per piece (one colour each)", fill=(235, 235, 235))
    img.save(SRC / "body_preview.png")
    print(f"wrote {SRC / 'body_preview.png'}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--job", default="weap_conduit_v3")
    ap.add_argument("--layout", default="{}", help='JSON overrides of LAYOUT, e.g. {"flip_length": true}')
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("fit")
    a = ap.parse_args()
    return {"fit": cmd_fit}[a.cmd](a)


if __name__ == "__main__":
    raise SystemExit(main())
