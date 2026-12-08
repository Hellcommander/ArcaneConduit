"""Fit a biometal hull's own hollow with the user's interior props.

The hulls are the ships: many have a walkable floor inside the mesh. This tool
takes a room layout per hull (prop stem, x, y, yaw in the hull's own frame,
head = +y) and drops each prop onto the hull's real inner floor: it casts
vertical rays through the render mesh under the prop's footprint, finds the
cavity the layout names (the floor nearest `near_z`), and sets z to the highest
floor point under the footprint so nothing sinks into a bump.

Output: assets/Transcendence/ship_fitout/<hull>.json (hull-local positions).
build_test_cell.py places it inside the yard specimen; the ship interior cell
will place the same file.

    python ship_fitout.py              # all hulls with a layout
    python ship_fitout.py scBiometalDragon
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402
import nif_collision as nc  # noqa: E402

OUT = HERE.parent / "assets" / "Transcendence" / "ship_fitout"
HEADROOM = 2.2   # a cavity needs this much clear height to count as a floor

# (prop stem suffix, x, y, yaw degrees, near_z, room). near_z picks the cavity:
# the floor surface closest to it. Positions read off the hull's floor map
# (head chamber y +18..+27 floor -4.4; great hall y -4..+16 floor -9, 12-14 m
# headroom; aft gallery y -5..-22 rising -6 -> -1.5).
LAYOUTS: dict[str, dict] = {
    "scBiometalDragon": {
        "props_prefix": "int_scBiometalDragon_",
        "entry": (2.5, 3.5, -9.0),     # player arrival point: great hall, facing the head
        "props": [
            ("cockpit_throne",          0.0, 21.0, 180.0, -4.4, "cockpit"),
            ("cockpit_nerve_console",   0.0, 23.3,   0.0, -4.4, "cockpit"),
            ("kit_rib_arch",            0.0, 18.6,   0.0, -4.4, "cockpit"),
            ("heart_core",              0.0,  1.5,   0.0, -9.0, "heart"),
            ("kit_rib_arch",            0.0,  4.1,   0.0, -9.0, "heart"),   # frames the ramp foot
            ("kit_rib_arch",            0.0, -3.5,   0.0, -7.0, "heart"),
            ("kit_ceiling_tendril",    -3.75, 3.0,   0.0, -9.0, "heart"),
            ("kit_ceiling_tendril",     3.75, 3.0,  90.0, -9.0, "heart"),
            ("kit_ceiling_tendril",    -3.75, 5.5, 180.0, -9.0, "heart"),
            ("kit_ceiling_tendril",     3.75, 5.5, 270.0, -9.0, "heart"),
            ("scale_drone",            -1.6, -8.0,   0.0, -5.2, "eggchamber"),
            ("scale_drone",             1.6, -8.0,   0.0, -5.2, "eggchamber"),
            ("egg_cluster",            -2.4, -11.0, 30.0, -4.2, "eggchamber"),
            ("egg_cluster",             2.4, -11.0, -30.0, -4.2, "eggchamber"),
            ("egg_cluster",            -2.3, -13.2, 0.0, -3.9, "eggchamber"),
            ("egg_cluster",             2.3, -13.2, 0.0, -3.9, "eggchamber"),
            ("crew_bunk_pod",          -1.9, -18.5, 0.0, -2.0, "crew"),
            ("crew_bunk_pod",           1.9, -18.5, 0.0, -2.0, "crew"),
        ],
    },
}


def _tris(rel: str) -> np.ndarray:
    path = sfpaths.resolve_data(rel)
    tris, _ = nc.nif_triangles(nc.NifFile(Path(path).read_bytes()), render=True)
    return tris


class Columns:
    """Vertical-ray crossings through a triangle soup."""

    def __init__(self, tris: np.ndarray):
        self.a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
        self.b, self.c = b, c
        self.v0 = b[:, :2] - self.a[:, :2]
        self.v1 = c[:, :2] - self.a[:, :2]
        self.d = self.v0[:, 0] * self.v1[:, 1] - self.v1[:, 0] * self.v0[:, 1]
        self.lo = np.minimum(np.minimum(self.a, b), c)
        self.hi = np.maximum(np.maximum(self.a, b), c)
        self.ok = np.abs(self.d) > 1e-12

    def crossings(self, x: float, y: float) -> list[float]:
        m = self.ok & (self.lo[:, 0] <= x) & (self.hi[:, 0] >= x) & (self.lo[:, 1] <= y) & (self.hi[:, 1] >= y)
        a, v0, v1, d = self.a[m], self.v0[m], self.v1[m], self.d[m]
        v2 = np.array([x, y]) - a[:, :2]
        u = (v2[:, 0] * v1[:, 1] - v1[:, 0] * v2[:, 1]) / d
        v = (v0[:, 0] * v2[:, 1] - v2[:, 0] * v0[:, 1]) / d
        h = (u >= 0) & (v >= 0) & (u + v <= 1)
        z = np.sort((a[:, 2] + u * (self.b[m][:, 2] - a[:, 2]) + v * (self.c[m][:, 2] - a[:, 2]))[h])
        # Same rule as nif_collision.column_boxes: only a ray through a shared edge or
        # vertex (two hits < 1 mm apart) is a duplicate, and the pair cancels. Merging
        # anything within 5 cm (the old rule) broke the parity wherever two real
        # surfaces lie close, e.g. a grown deck's underside over the 0.1 m skin.
        out: list[float] = []
        for q in z:
            if not out or q - out[-1] > 1e-3:
                out.append(float(q))
            else:
                out.pop()
        return out

    def floor(self, x: float, y: float, near_z: float) -> tuple[float, float] | None:
        """(floor top, headroom) of the cavity whose floor is closest to near_z."""
        z = self.crossings(x, y)
        best = None
        for k in range(1, len(z) - 1, 2):
            gap = z[k + 1] - z[k]
            if gap >= HEADROOM and (best is None or abs(z[k] - near_z) < abs(best[0] - near_z)):
                best = (z[k], gap)
        return best


# --------------------------------------------------------------------------- #
# Automatic layout for hulls without a hand layout
# --------------------------------------------------------------------------- #

TX = HERE.parent / "assets" / "Transcendence"
FAMILY_OF = [  # hull stem prefix -> (interiors manifest, usables manifest)
    ("scBiometalDragon", "scBiometalDragon", "scBiometalDragon"),
    ("scSpaceWhale", "scSpaceWhale", "scSpaceWhale"),
    ("scSpaceManta", "scSpaceManta", "scSpaceManta"),
    ("scLeviathan", "scLeviathan", "scLeviathanBase"),
    ("scCeratotitan", "scCeratotitan", "scCeratotitan"),
    ("scHorn", "scHorn", "scHornRam"),
    ("scSpaceShark", "scSpaceShark", "scSpaceShark"),
    ("scVoidShark", "scVoidShark", "scVoidShark"),
]
CELL = 0.5
SKIP_RX = re.compile(r"(wall_panel|wall_membrane|wall_rib|ceiling_vein)$")
CATEGORIES = [  # first match wins: (regex, category)
    (re.compile(r"(throne|bridge_seat|use_pilot_seat)$"), "seat"),
    (re.compile(r"(console|nav_|command_node|pilot_organ)"), "console"),
    (re.compile(r"use_(research|industrial|pharma|galley|weapon|armor)"), "bench"),
    (re.compile(r"(bunk|cocoon_bed|use_crew_bed)"), "bed"),
    (re.compile(r"(rib_arch|mandible|vertebra)"), "arch"),
    (re.compile(r"(tendril)"), "growth"),
    (re.compile(r"(heart|core|organ|aether|flux|lung|synaptic|pylon|trunk|spire|basin|purification|nexus)"), "core"),
    (re.compile(r"(egg|brood|drone|cradle|pod|song|sac|gill|baleen|hive|forge)"), "aft"),
]
COPIES = {"bed": 2, "growth": 2, "aft": 2}


def family_props(hull: str) -> list[str]:
    fam = next(((i, u) for pre, i, u in FAMILY_OF if hull.startswith(pre)), None)
    if not fam:
        return []
    names: list[str] = []
    for folder, stem in (("interiors_manifest", fam[0]), ("usables_manifest", fam[1])):
        path = TX / folder / f"{stem}.json"
        if not path.is_file():
            continue
        for p in json.loads(path.read_text(encoding="utf-8")).get("props", []):
            name = p.get("stem")
            if not name or SKIP_RX.search(name):
                continue
            try:
                sfpaths.resolve_data(f"Meshes/ArcaneConduit/Interiors/{name}.nif")
            except Exception:  # noqa: BLE001 - not generated yet
                continue
            if Path(sfpaths.resolve_data(f"Meshes/ArcaneConduit/Interiors/{name}.nif")).is_file():
                names.append(name)
    return names


def _category(name: str) -> str | None:
    return next((c for rx, c in CATEGORIES if rx.search(name)), None)


def _deck(cols: Columns, tris: np.ndarray) -> tuple[dict, np.ndarray, np.ndarray]:
    """Biggest walkable deck: {(i, j): (floor z, headroom)} on a CELL grid, and the grid axes."""
    from scipy import ndimage  # noqa: F401
    p = tris.reshape(-1, 3)
    mn, mx = p.min(0), p.max(0)
    xs = np.arange(mn[0] + CELL / 2, mx[0], CELL)
    ys = np.arange(mn[1] + CELL / 2, mx[1], CELL)
    floors = {}
    for j, y in enumerate(ys):
        for i, x in enumerate(xs):
            z = cols.crossings(float(x), float(y))
            if len(z) % 2 or len(z) < 4:
                continue
            got = [(z[k], z[k + 1] - z[k]) for k in range(1, len(z) - 1, 2) if z[k + 1] - z[k] >= HEADROOM]
            if got:
                floors[(i, j)] = got
    nodes = [(i, j, k) for (i, j), fl in floors.items() for k in range(len(fl))]
    index = {n: q for q, n in enumerate(nodes)}
    parent = list(range(len(nodes)))

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for (i, j, k), q in index.items():
        z0 = floors[(i, j)][k][0]
        for di, dj in ((1, 0), (0, 1)):
            for kk, (z1, _h) in enumerate(floors.get((i + di, j + dj), [])):
                if abs(z1 - z0) <= 0.6:
                    parent[find(q)] = find(index[(i + di, j + dj, kk)])
    groups: dict[int, list] = {}
    for n, q in index.items():
        groups.setdefault(find(q), []).append(n)
    if not groups:
        return {}, xs, ys
    best = max(groups.values(), key=len)
    return {(i, j): floors[(i, j)][k] for i, j, k in best}, xs, ys


def auto_layout(hull: str) -> dict | None:
    from scipy import ndimage
    names = family_props(hull)
    if not names:
        return None
    tris = _tris(f"Meshes/ArcaneConduit/hull_{hull}.nif")
    cols = Columns(tris)
    deck, xs, ys = _deck(cols, tris)
    if len(deck) * CELL * CELL < 6.0:
        return None
    ni, nj = len(xs), len(ys)
    mask = np.zeros((ni, nj), bool)
    fz = np.full((ni, nj), np.nan)
    hz = np.zeros((ni, nj))
    for (i, j), (z, h) in deck.items():
        mask[i, j], fz[i, j], hz[i, j] = True, z, h
    edge = ndimage.distance_transform_edt(mask) * CELL            # metres to the deck edge
    gx, gy = np.gradient(edge)                                   # points into the room
    jj = np.nonzero(mask.any(0))[0]
    y_lo, y_hi = ys[jj.min()], ys[jj.max()]
    span = max(1e-6, y_hi - y_lo)
    # zones split the floor area, not the length (thin nose/tail tips hold little floor)
    cell_y = np.sort([ys[j] for (_i, j) in deck])

    def tpos(y: float) -> float:
        return float(np.searchsorted(cell_y, y)) / len(cell_y)
    # centreline per row: the row's middle; a 1.2 m walkway along it stays free
    centre_x = {j: float(np.mean(xs[np.nonzero(mask[:, j])[0]])) for j in jj}
    used = np.zeros_like(mask)
    zone_y = {"fore": (0.72, 0.97), "mid": (0.3, 0.72), "aft": (0.03, 0.35), "any": (0.03, 0.97)}

    sizes = {n: (lambda p: p.max(0) - p.min(0))(_tris(f"Meshes/ArcaneConduit/Interiors/{n}.nif").reshape(-1, 3))
             for n in names}

    def footprint(x, y, yaw, sx, sy, margin=0.15):
        r = np.radians(yaw)
        cs, sn = np.cos(r), np.sin(r)
        out = []
        for fx in np.arange(-sx / 2 - margin, sx / 2 + margin + 1e-6, CELL / 2):
            for fy in np.arange(-sy / 2 - margin, sy / 2 + margin + 1e-6, CELL / 2):
                px, py = x + fx * cs - fy * sn, y + fx * sn + fy * cs
                i, j = int(round((px - xs[0]) / CELL)), int(round((py - ys[0]) / CELL))
                out.append((i, j))
        return out

    def fits(cells, height, walkway_ok):
        zs = []
        for i, j in cells:
            if not (0 <= i < ni and 0 <= j < nj) or not mask[i, j] or used[i, j]:
                return None
            if not walkway_ok and abs(xs[i] - centre_x.get(j, 1e9)) < 0.6:
                return None
            zs.append(fz[i, j])
            if hz[i, j] < height + 0.15:
                return None
        zs = np.array(zs)
        if zs.max() - zs.min() > 0.7:
            return None
        return zs

    plan, cat_count, missed = [], {}, []
    order = ["seat", "console", "core", "bench", "bed", "aft", "arch", "growth"]
    queue = sorted(((order.index(c), n, c) for n in names if (c := _category(n)) in order))
    seat_at = None
    for _o, name, cat in queue:
        for _copy in range(COPIES.get(cat, 1)):
            sx, sy, sz = sizes[name]
            zone = {"seat": "fore", "console": "fore", "core": "mid", "bench": "any", "bed": "aft",
                    "aft": "aft", "arch": "mid", "growth": "any"}[cat]
            best = None
            for zname in (zone, "any"):
              lo, hi = zone_y[zname]
              if best is not None:
                  break
              for (i, j) in deck:
                t = tpos(ys[j])
                if not (lo <= t <= hi):
                    continue
                x, y = float(xs[i]), float(ys[j])
                on_centre = abs(x - centre_x[j]) < 1.0
                if cat in ("seat", "console", "core", "arch"):
                    if not on_centre:
                        continue
                    yaw = {"seat": 180.0, "console": 0.0, "core": 0.0, "arch": 0.0}[cat]
                    if cat == "console" and seat_at is not None:
                        if not (1.0 <= y - seat_at[1] <= 2.5):
                            continue
                    score = (abs(t - (lo + hi) / 2) if cat != "seat" else -t) + 0.3 * abs(x - centre_x[j])
                    walk = True
                else:
                    d = np.array([gx[i, j], gy[i, j]])
                    if np.linalg.norm(d) < 1e-6:
                        continue
                    d /= np.linalg.norm(d)
                    yaw = float(np.degrees(np.arctan2(d[0], -d[1])))   # prop front (-y) faces into the room
                    want_edge = max(sx, sy) / 2 + 0.3
                    score = abs(edge[i, j] - want_edge) + 0.05 * abs(t - (lo + hi) / 2)
                    walk = False
                cells = footprint(x, y, yaw, sx, sy)
                zs = fits(cells, sz, walk)
                if zs is None:
                    continue
                if best is None or score < best[0]:
                    best = (score, x, y, yaw, float(np.median(zs)), cells)
            if best is None:
                missed.append(f"{name} ({cat})")
                continue
            _s, x, y, yaw, z, cells = best
            for i, j in cells:
                if 0 <= i < ni and 0 <= j < nj:
                    used[i, j] = True
            if cat == "seat":
                seat_at = (x, y)
            cat_count[cat] = cat_count.get(cat, 0) + 1
            plan.append((name, round(x, 2), round(y, 2), round(yaw, 1), round(z, 2), cat))
    def level(i, j):   # arrival on flat floor, never on a grown ramp or a slope
        nb = [fz[a, b] for a in range(i - 1, i + 2) for b in range(j - 1, j + 2)
              if (a, b) in deck]
        return len(nb) == 9 and max(nb) - min(nb) <= 0.15

    free = [(i, j) for (i, j) in deck if not used[i, j] and abs(xs[i] - centre_x[j]) < 0.3
            and 0.35 <= tpos(ys[j]) <= 0.65 and level(i, j)]
    if not free:
        free = sorted((c for c in deck if not used[c] and level(*c)),
                      key=lambda c: abs(tpos(ys[c[1]]) - 0.5) + abs(xs[c[0]] - centre_x[c[1]]))[:1]
    i, j = free[len(free) // 2] if free else next(iter(deck))
    return {"props_prefix": "", "entry": (float(xs[i]), float(ys[j]), float(fz[i, j])), "props": plan,
            "auto": True, "missed": missed}


def fit(hull: str) -> dict:
    layout = LAYOUTS.get(hull) or auto_layout(hull)
    if layout is None:
        raise ValueError(f"{hull}: no hand layout, and no family props or deck for an automatic one")
    cols = Columns(_tris(f"Meshes/ArcaneConduit/hull_{hull}.nif"))
    placed, warnings = [], []
    sizes: dict[str, np.ndarray] = {}
    for stem, x, y, yaw, near_z, room in layout["props"]:
        name = layout["props_prefix"] + stem
        rel = f"Meshes/ArcaneConduit/Interiors/{name}.nif"
        if name not in sizes:
            p = _tris(rel).reshape(-1, 3)
            sizes[name] = p.max(0) - p.min(0)
        sx, sy, sz = sizes[name]
        # footprint samples in the prop's rotated frame
        r = np.radians(yaw)
        cs, sn = np.cos(r), np.sin(r)
        floors, heads, centre = [], [], []
        for fx in np.linspace(-0.4, 0.4, 5):
            for fy in np.linspace(-0.4, 0.4, 5):
                lx, ly = fx * sx, fy * sy
                f = cols.floor(x + lx * cs - ly * sn, y + lx * sn + ly * cs, near_z)
                if f:
                    floors.append(f[0])
                    heads.append(f[1])
                    if abs(fx) <= 0.2 and abs(fy) <= 0.2:
                        centre.append(f[0])
        if not centre:
            warnings.append(f"{name} at ({x}, {y}): no floor near z {near_z}")
            continue
        # sit on the centre of the footprint; where the organic floor rises toward
        # the walls the prop's edges sink in (reads as grown in), never float far
        z = float(np.median(centre))
        floating, embedded = z - min(floors), max(floors) - z
        spread = max(floating, embedded)
        if floating > 0.25:
            warnings.append(f"{name} at ({x}, {y}): an edge floats {floating:.2f} m")
        if embedded > 0.6:
            warnings.append(f"{name} at ({x}, {y}): an edge sinks {embedded:.2f} m into the floor")
        if min(heads) + min(floors) - z < sz:
            warnings.append(f"{name} at ({x}, {y}): {sz:.1f} m tall, headroom {min(heads):.1f} m")
        placed.append({"nif": rel, "name": name, "room": room, "pos": [round(x, 3), round(y, 3), round(z, 3)],
                       "yaw": yaw, "floats": round(floating, 3), "sinks": round(embedded, 3)})
    ex, ey, ez = layout["entry"]
    f = cols.floor(ex, ey, ez)
    entry = [ex, ey, round((f[0] if f else ez) + 0.1, 3)]
    warnings += [f"auto layout found no spot for {m}" for m in layout.get("missed", [])]
    return {"hull": hull, "frame": "hull-local metres, head +y, z up, same origin as the hull NIF",
            "entry": entry, "props": placed, "warnings": warnings}


def main(argv: list[str]) -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    for hull in argv or sorted(LAYOUTS):
        data = fit(hull)
        (OUT / f"{hull}.json").write_text(json.dumps(data, indent=2))
        print(f"{hull}: {len(data['props'])} props, entry {data['entry']}")
        for p in data["props"]:
            print(f"  {p['room']:11s} {p['name']:44s} {p['pos']} yaw {p['yaw']:6.1f} floats {p['floats']} sinks {p['sinks']}")
        for w in data["warnings"]:
            print("  WARN", w)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
