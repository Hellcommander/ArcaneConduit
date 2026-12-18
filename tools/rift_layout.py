"""Draw Infinite Rift floor layouts offline.

A line-for-line mirror of BuildKitLayout in
ArcaneConduit/MadScience/plugins/ArcaneConduit/src/RiftDungeon.cpp (same hash, same order of
draws), so a seed logged by the game ("[RiftDungeon] layout floor ... seed
XXXXXXXX") can be drawn here. Keep the two in step.

    python rift_layout.py --seeds 1 2 3 4 5 6        # check + sheet of layouts
    python rift_layout.py --seed 0x1A2B3C4D            # one seed from the log
    python rift_layout.py --check 5000                 # rules only, many seeds
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

M32 = 0xFFFFFFFF
TILE, RUN, RISE = 4.0, 6.0, 5.12
FIXED, TILES, STAIRS, VEINS = 9, 36, 4, 8


class Rng:
    def __init__(self, seed: int):
        self.seed, self.n = seed & M32, 0

    def next(self, mod: int) -> int:
        self.n += 1
        x = self.seed ^ ((self.n * 0x9E3779B9) & M32)
        x ^= x >> 16
        x = (x * 0x7FEB352D) & M32
        x ^= x >> 15
        x = (x * 0x846CA68B) & M32
        x ^= x >> 16
        return x % mod if mod else x


def layout(seed: int) -> dict:
    rng = Rng(seed)
    tiles = [(x, y, 0.0) for x in (-4.0, 0.0, 4.0) for y in (-4.0, 0.0, 4.0)]
    stairs: list[tuple[float, float, float]] = []
    x, cy, z, flights = 6.0, 0.0, 0.0, 0
    centre = [(0.0, 0.0, 0.0)]
    joint = []
    bridge_head, room_tiles = [], []

    def tile(tx, ty, tz):
        if len(tiles) < TILES:
            tiles.append((tx, ty, tz))

    for r in range(3):
        future_min = (3 - r) * 6
        spare = max(TILES - len(tiles) - future_min, 0)
        can = len(stairs) + 2 <= STAIRS
        want = can and (rng.next(100) < 55 or (r == 2 and flights == 0) or spare == 0)
        joint.append((x + 2.0, cy, z + 3.0))
        if want:
            stairs += [(x, cy - 2.0, z), (x, cy, z)]
            x += RUN
            z += RISE
            flights += 1
        else:
            n = min(1 + rng.next(2), max(spare, 1))
            for k in range(n):
                tile(x + 2.0 + TILE * k, cy, z)
            bridge_head.append((x + 2.0, cy, z))
            x += TILE * n
        left = TILES - len(tiles)
        later = (2 - r) * 6
        w = 3 if (r < 2 and rng.next(2) == 1 and left >= later + 9) else 2
        rcy = cy + (rng.next(3) - 1.0) * TILE
        for i in range(w):
            for j in (-1, 0, 1):
                tile(x + 2.0 + TILE * i, rcy + TILE * j, z)
                if r < 2 and j != 0 and abs(rcy + TILE * j - cy) > 0.1:   # not on a row a path uses
                    room_tiles.append((x + 2.0 + TILE * i, rcy + TILE * j, z))
        centre.append((x + 2.0 * w, rcy, z))
        x += TILE * w
        cy = rcy
    used = len(tiles)
    b, c, g = centre[1], centre[2], centre[3]
    pads = [(b[0] - 2, b[1] - 3, b[2]), (b[0] + 2, b[1] + 3, b[2]), (c[0] - 2, c[1] - 3, c[2]),
            (c[0] + 2, c[1] + 2, c[2]), (g[0] - 3, g[1] - 3, g[2])]
    bloom = (c[0], c[1] + 3.0, c[2])
    # stage 2: ore veins (same draws, same order as the plugin)
    veins = [h for h in bridge_head if rng.next(100) < 60]
    n_wall = len(veins)

    def taken(p):
        def close(q):
            return abs(p[0] - q[0]) < 2.6 and abs(p[1] - q[1]) < 2.6 and abs(p[2] - q[2]) < 1.0
        if any(close(q) for q in pads) or close(bloom):
            return True
        return any(abs(v[0] - p[0]) < 0.1 and abs(v[2] - p[2]) < 1.0 for v in veins)

    extra = 2 + rng.next(3)
    tries = added = 0
    while tries < 12 and added < extra and room_tiles:
        cand = room_tiles[rng.next(len(room_tiles))]
        if not taken(cand):
            veins.append(cand)
            added += 1
        tries += 1
    veins = veins[:VEINS]
    return {
        "veins": veins, "wall_veins": n_wall,
        "seed": seed, "tiles": tiles, "used": used, "stairs": stairs, "flights": flights, "centre": centre,
        "ring": (g[0] + 1.5, g[1], g[2] + 0.2), "console": (g[0] - 1.5, g[1] + 3.5, g[2]),
        "bloom": bloom,
        "pads": pads,
    }


def problems(lay: dict) -> list[str]:
    """Rules a layout must keep: every marker stands on a tile, the path is unbroken."""
    out = []
    tiles = lay["tiles"]

    def on_tile(p):
        return any(abs(p[0] - t[0]) <= 2.0 and abs(p[1] - t[1]) <= 2.0 and abs(p[2] - t[2]) < 0.5 for t in tiles)

    for name in ("ring", "console", "bloom"):
        if not on_tile(lay[name]):
            out.append(f"{name} not over a tile")
    for i, p in enumerate(lay["pads"]):
        if not on_tile(p):
            out.append(f"pad {i} not over a tile")
    if lay["used"] < 9 + 3 * 6:
        out.append("rooms incomplete")
    if lay["flights"] < 1:
        out.append("no stair flight")
    # walk: flood fill over tiles (edge-adjacent, same height) and stair flights
    solid = set()
    for v in lay["veins"][lay["wall_veins"]:]:
        for i, t in enumerate(tiles):
            if abs(t[0] - v[0]) < 0.1 and abs(t[1] - v[1]) < 0.1 and abs(t[2] - v[2]) < 0.1:
                solid.add(i)
    for v in lay["veins"]:
        for name in ("ring", "console", "bloom"):
            q = lay[name]
            if abs(q[0] - v[0]) < 2.0 and abs(q[1] - v[1]) < 2.0 and abs(q[2] - v[2]) < 1.0:
                out.append(f"vein on the {name}")
        if any(abs(q[0] - v[0]) < 2.0 and abs(q[1] - v[1]) < 2.0 and abs(q[2] - v[2]) < 1.0 for q in lay["pads"]):
            out.append("vein on a pad")
    seen, todo = {0}, [0]
    links = []
    for s in range(0, len(lay["stairs"]), 2):
        a = lay["stairs"][s]
        foot, head = (a[0] - 2.0, a[1] + 2.0, a[2]), (a[0] + RUN + 2.0, a[1] + 2.0, a[2] + RISE)
        links.append((foot, head))
    while todo:
        i = todo.pop()
        t = tiles[i]
        for j, u in enumerate(tiles):
            if j in seen or j in solid:
                continue
            flat = abs(t[2] - u[2]) < 0.1 and abs(t[0] - u[0]) + abs(t[1] - u[1]) == TILE
            stair = any((abs(t[0] - f[0]) < 0.1 and abs(t[1] - f[1]) <= 4.0 and abs(t[2] - f[2]) < 0.1 and
                         abs(u[0] - h[0]) < 0.1 and abs(u[1] - h[1]) <= 4.0 and abs(u[2] - h[2]) < 0.1) for f, h in links)
            if flat or stair:
                seen.add(j)
                todo.append(j)
    if len(seen) + len(solid) < lay["used"]:
        out.append(f"{lay['used'] - len(seen) - len(solid)} tile(s) unreachable from the arrival room")
    return out


def draw(lays: list[dict], out: Path) -> None:
    from PIL import Image, ImageDraw
    s, cw, ch = 9, 620, 230
    cols = 2
    rows = (len(lays) + cols - 1) // cols
    im = Image.new("RGB", (cw * cols, ch * rows), "white")
    d = ImageDraw.Draw(im)
    for n, lay in enumerate(lays):
        ox, oy = (n % cols) * cw + 70, (n // cols) * ch + 120
        X = lambda v: ox + v * s
        Y = lambda v: oy - v * s
        bad = problems(lay)
        d.text((ox - 60, oy - 112), f"seed {lay['seed']:08X}  {lay['used']} tiles  {lay['flights']} flight(s)  "
               + ("OK" if not bad else "; ".join(bad)), fill="black" if not bad else "red")
        for t in lay["tiles"][:lay["used"]]:
            level = int(round(t[2] / RISE))
            col = [(150, 185, 205), (105, 150, 195), (70, 110, 175)][min(level, 2)]
            d.rectangle([X(t[0] - 2), Y(t[1] + 2), X(t[0] + 2), Y(t[1] - 2)], fill=col, outline="black")
        for st in lay["stairs"]:
            d.rectangle([X(st[0]), Y(st[1] + 2), X(st[0] + RUN), Y(st[1])], fill=(225, 160, 80), outline="black")
        for k, v in enumerate(lay["veins"]):
            col = (120, 75, 30) if k < lay["wall_veins"] else (170, 125, 60)
            d.rectangle([X(v[0] - 1.7), Y(v[1] + 1.7), X(v[0] + 1.7), Y(v[1] - 1.7)], fill=col, outline="black")
        for p in lay["pads"]:
            d.ellipse([X(p[0]) - 3, Y(p[1]) - 3, X(p[0]) + 3, Y(p[1]) + 3], fill="red")
        r = lay["ring"]
        d.ellipse([X(r[0]) - 9, Y(r[1]) - 9, X(r[0]) + 9, Y(r[1]) + 9], outline=(150, 40, 220), width=3)
        c = lay["console"]
        d.rectangle([X(c[0]) - 3, Y(c[1]) - 3, X(c[0]) + 3, Y(c[1]) + 3], fill=(150, 40, 220))
        b = lay["bloom"]
        d.rectangle([X(b[0]) - 3, Y(b[1]) - 3, X(b[0]) + 3, Y(b[1]) + 3], fill=(40, 160, 60))
        d.ellipse([X(0) - 4, Y(0) - 4, X(0) + 4, Y(0) + 4], fill="black")
    im.save(out)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--seeds", nargs="*", type=lambda v: int(v, 0), default=[])
    ap.add_argument("--seed", type=lambda v: int(v, 0))
    ap.add_argument("--check", type=int, default=0, help="test this many seeds against the layout rules")
    ap.add_argument("--out", type=Path, default=None)
    a = ap.parse_args(argv)
    if a.check:
        bad = {}
        widths = []
        vein_counts = []
        for n in range(a.check):
            lay = layout((n * 2654435761 + 12345) & M32)
            widths.append(max(t[0] for t in lay["tiles"][:lay["used"]]))
            vein_counts.append(len(lay["veins"]))
            for p in problems(lay):
                bad.setdefault(p.split(" ", 1)[-1] if p[0].isdigit() else p, []).append(lay["seed"])
        print(f"{a.check} seeds: {sum(len(v) for v in bad.values())} problem(s); longest level {max(widths) + 2:.0f} m; veins {min(vein_counts)}-{max(vein_counts)} per floor")
        for k, v in bad.items():
            print(f"  {k}: {len(v)} seed(s), e.g. {v[0]:08X}")
        return 1 if bad else 0
    seeds = a.seeds or ([a.seed] if a.seed is not None else [1, 2, 3, 4, 5, 6])
    lays = [layout(v) for v in seeds]
    here = Path(__file__).resolve()
    root = next(p for p in here.parents if (p / "sfpaths.py").is_file())
    out = a.out or root / "Build" / "RiftLevels" / "kit_layouts.png"
    draw(lays, out)
    print(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
