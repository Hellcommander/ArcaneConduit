"""Per-ship work queue for the biometal hulls: hollow survey + what each ship still needs.

The user (2026-12-05): "edit the mesh and make new props that player can use" /
"queue for every ship". For every hull_sc*.nif this measures the hull's own
hollow on a 0.5 m grid (vertical rays through the render mesh, the same test
ship_fitout.py uses):

  floor cells   columns with a cavity >= 2.2 m tall (a person fits)
  decks         connected floor regions (neighbours within 0.6 m height = walkable step)
  steps         places where two big decks meet with a rise > 0.6 m (need a grown ramp)

and writes assets/Transcendence/ship_queue.json with, per hull: the decks,
the steps, which family it belongs to, which interior/usable props exist, and
the queue of steps still open:
  collision   columns-mode collision staged             (nif_collision.py --mode columns)
  ramps       grown ramps for every step between level floors (SFMAG/tools/ramp_planner.py -> hull_edits.py)
  deck        the hollow is mostly sloped (a bowl): grow a level floor into it (not built yet)
  fitout      a layout placing the family props          (ship_fitout.py LAYOUTS)
  usables     the family's usable props generated        (SFMAG/tools/batch_usable_interiors.py)
  tested      a bot photo run inside

    python ship_queue.py              survey every hull, write the queue, print a table
    python ship_queue.py --only scBiometalDragon,scHornRam
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

import numpy as np
from scipy import ndimage

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402
import ship_fitout as sf  # noqa: E402

TX = HERE.parent / "assets" / "Transcendence"
OUT = TX / "ship_queue.json"
CELL = 0.5
HEADROOM = 2.2
STEP = 0.6          # walkable rise between neighbouring cells
MIN_DECK_M2 = 6.0   # smaller floor patches are nooks, not decks
FLAT_RISE = 0.25    # level floor: <= 0.25 m per 0.5 m cell (~27 deg)
MIN_FLAT_M2 = 4.0   # a ledge is worth a ramp only if both sides have this much level floor
FLAT_SHARE = 0.2    # below this share of level floor the hollow is a bowl (the walked dragon hall is 0.36)

FAMILIES = [  # stem regex -> family manifest stem (interiors_manifest / usables_manifest)
    (r"^scBiometalDragon", "scBiometalDragon"),
    (r"^scSpaceWhale", "scSpaceWhale"),
    (r"^scSpaceManta", "scSpaceManta"),
    (r"^scLeviathan", "scLeviathan"),
    (r"^scCeratotitan", "scCeratotitan"),
    (r"^scHorn", "scHorn"),
    (r"^scSpaceShark", "scSpaceShark"),
    (r"^scVoidShark", "scVoidShark"),
]
USABLE_SHIP = {"scLeviathan": "scLeviathanBase", "scHorn": "scHornRam"}


def family(hull: str) -> str | None:
    return next((f for rx, f in FAMILIES if re.match(rx, hull)), None)


def survey(hull: str, keep: bool = False, tris: np.ndarray | None = None) -> dict:
    """keep=True adds '_cells' (deck -> [(i, j, k)]), '_floors', '_xs', '_ys' for ramp_planner.py."""
    if tris is None:
        tris = sf._tris(f"Meshes/ArcaneConduit/hull_{hull}.nif")
    cols = sf.Columns(tris)
    p = tris.reshape(-1, 3)
    mn, mx = p.min(0), p.max(0)
    xs = np.arange(mn[0] + CELL / 2, mx[0], CELL)
    ys = np.arange(mn[1] + CELL / 2, mx[1], CELL)
    # every cavity floor per column (a column can hold several decks)
    floors: dict[tuple[int, int], list[tuple[float, float]]] = {}
    for j, y in enumerate(ys):
        for i, x in enumerate(xs):
            z = cols.crossings(float(x), float(y))
            if len(z) % 2 or len(z) < 4:
                continue
            got = [(z[k], z[k + 1] - z[k]) for k in range(1, len(z) - 1, 2) if z[k + 1] - z[k] >= HEADROOM]
            if got:
                floors[(i, j)] = got
    # connect cells into decks: 4-neighbours whose floors differ by <= STEP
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
            nb = floors.get((i + di, j + dj))
            if not nb:
                continue
            for kk, (z1, _h) in enumerate(nb):
                if abs(z1 - z0) <= STEP:
                    parent[find(q)] = find(index[(i + di, j + dj, kk)])
    groups: dict[int, list] = {}
    for n, q in index.items():
        groups.setdefault(find(q), []).append(n)
    decks = []
    for members in groups.values():
        area = len(members) * CELL * CELL
        if area < MIN_DECK_M2:
            continue
        zs = np.array([floors[(i, j)][k][0] for i, j, k in members])
        hs = np.array([floors[(i, j)][k][1] for i, j, k in members])
        cx = np.array([xs[i] for i, _j, _k in members])
        cy = np.array([ys[j] for _i, j, _k in members])
        mem = set(members)
        flat = 0
        for i, j, k in members:          # level floor: every same-deck neighbour within FLAT_RISE
            z0 = floors[(i, j)][k][0]
            # per direction, the nearest same-deck floor (a deck can stack over itself: a spiral)
            rises = []
            for di, dj in ((1, 0), (0, 1), (-1, 0), (0, -1)):
                near = [abs(floors[(i + di, j + dj)][kk][0] - z0)
                        for kk in range(len(floors.get((i + di, j + dj), []))) if (i + di, j + dj, kk) in mem]
                if near:
                    rises.append(min(near))
            flat += bool(rises) and max(rises) <= FLAT_RISE
        decks.append(dict(area_m2=round(area, 1), flat_m2=round(flat * CELL * CELL, 1),
                          floor_z=round(float(np.median(zs)), 2),
                          z_range=[round(float(zs.min()), 2), round(float(zs.max()), 2)],
                          headroom=round(float(np.median(hs)), 1),
                          x=[round(float(cx.min()), 1), round(float(cx.max()), 1)],
                          y=[round(float(cy.min()), 1), round(float(cy.max()), 1)],
                          cells=[(int(i), int(j), int(k)) for i, j, k in members]))
    decks.sort(key=lambda d: -d["area_m2"])
    # steps: adjacent cells of two different big decks
    owner = {}
    for n, d in enumerate(decks):
        for c in d["cells"]:
            owner[c] = n
    steps: dict[tuple[int, int], dict] = {}
    for (i, j, k), n in owner.items():
        z0, h0 = floors[(i, j)][k]
        for di, dj in ((1, 0), (0, 1), (-1, 0), (0, -1)):
            for kk, (z1, _h) in enumerate(floors.get((i + di, j + dj), [])):
                m = owner.get((i + di, j + dj, kk))
                # a step is a ledge you could ramp up to: the lower deck's open space
                # must reach well past the upper floor (stacked decks are not steps)
                if m is None or m == n or z1 - z0 <= STEP or z0 + h0 < z1 + 1.8 or z1 - z0 > 8.0:
                    continue
                key = (min(n, m), max(n, m))
                s = steps.setdefault(key, dict(decks=list(key), rise=0.0, at=None, n=0))
                s["n"] += 1
                if z1 - z0 > s["rise"]:
                    s["rise"] = round(z1 - z0, 2)
                    s["at"] = [round(float(xs[i]), 1), round(float(ys[j]), 1), round(z0, 2)]
    cells = [d.pop("cells") for d in decks]
    total = sum(d["area_m2"] for d in decks)
    out = dict(size=[round(float(v), 1) for v in (mx - mn)], floor_m2=round(total, 1), decks=decks[:8],
               steps=sorted(steps.values(), key=lambda s: -s["n"])[:8])
    if keep:
        out.update(_cells=cells, _floors=floors, _xs=xs, _ys=ys)
    return out


def status(hull: str, fam: str | None) -> dict:
    stage_col = (sfpaths.STAGE / "Meshes" / "ArcaneConduit" / f"hull_{hull}.nif")
    data_col = (sfpaths.DATA / "Meshes" / "ArcaneConduit" / f"hull_{hull}.nif")
    nif = stage_col if stage_col.is_file() else data_col
    # columns mode writes every box into ONE physics system; solid mode one system per
    # shell (the solid Manta has 40), and the tiny bounds-box fallback is a few KB
    blob = nif.read_bytes() if nif.is_file() else b""
    columns = blob.count(b"hkCompressedMassProperties") == 1 and len(blob) > 300_000
    sys.path.insert(0, str(sfpaths.GAME_ROOT / "SFMAG" / "tools"))
    try:
        import hull_edits
        ramps = hull in hull_edits.EDITS   # hand-written or planned (hull_edits_auto.json)
    except Exception:
        ramps = False
    fit = (TX / "ship_fitout" / f"{hull}.json").is_file()
    interior = (TX / "interiors_manifest" / f"{fam}.json") if fam else None
    usable = (TX / "usables_manifest" / f"{USABLE_SHIP.get(fam, fam)}.json") if fam else None
    n_int = len(json.loads(interior.read_text())["props"]) if interior and interior.is_file() else 0
    n_use, n_use_done = 0, 0
    if usable and usable.is_file():
        props = json.loads(usable.read_text())["props"]
        n_use = len(props)
        n_use_done = sum(1 for p in props if p.get("stagedNifExists"))
    unfit_file = sfpaths.GAME_ROOT / "SFMAG" / "dist" / "ramp_plans" / "unfit.json"
    ramp_unfit = unfit_file.is_file() and hull in json.loads(unfit_file.read_text(encoding="utf-8"))
    return dict(collision_columns=bool(columns), ramp_unfit=ramp_unfit, ramps=ramps, fitout=fit, interior_props=n_int,
                usable_props=f"{n_use_done}/{n_use}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--only", default=None)
    args = ap.parse_args()
    names = sorted({p.stem[len("hull_"):] for root in (sfpaths.DATA, sfpaths.STAGE)
                    for p in (root / "Meshes" / "ArcaneConduit").glob("hull_sc*.nif")})
    if args.only:
        names = [n for n in names if n in args.only.split(",")]
    queue = json.loads(OUT.read_text()) if OUT.is_file() else {}
    for hull in names:
        fam = family(hull)
        try:
            s = survey(hull)
        except Exception as e:  # noqa: BLE001
            print(f"!! {hull}: {e}")
            continue
        st = status(hull, fam)
        todo = []
        if s["floor_m2"] >= MIN_DECK_M2:
            if not st["collision_columns"]:
                todo.append("collision")
            decks = s["decks"]
            big_steps = [x for x in s["steps"] if x["n"] >= 2
                         and all(d < len(decks) and decks[d]["flat_m2"] >= MIN_FLAT_M2 for d in x["decks"])]
            if big_steps and not st["ramps"]:
                todo.append("ramps (no fit: lower side is a steep trough)" if st.get("ramp_unfit") else "ramps")
            if decks and decks[0]["flat_m2"] < FLAT_SHARE * decks[0]["area_m2"]:
                todo.append("deck")      # mostly sloped hollow: grow a level floor into it
            if not st["fitout"]:
                todo.append("fitout")
        if fam and not st["usable_props"].startswith(st["usable_props"].split("/")[1] + "/"):
            todo.append("usables")
        todo.append("tested")
        queue[hull] = dict(family=fam, survey=s, status=st, todo=todo)
        d0 = s["decks"][0] if s["decks"] else None
        print(f"{hull:30s} {fam or '-':16s} size {s['size']}  floor {s['floor_m2']:6.1f} m2  decks {len(s['decks'])}"
              f"  steps {len(s['steps'])}  biggest {d0['area_m2'] if d0 else 0} m2  todo {','.join(todo)}", flush=True)
    OUT.write_text(json.dumps(queue, indent=1) + "\n")
    print(f"queue -> {OUT}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
