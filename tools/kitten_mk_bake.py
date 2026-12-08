"""Re-bake Astra's Robo-Kitten Mk I-IV textures onto the installed body's UV layout.

Astra's corrected kitten body (Astra-Creature-Art: creature_rigs/RoboKitten_Body.glb, astra_task1/model.glb) has the
exact geometry of the installed body (all 14097 triangles match, 0.7 mm) but its own UV unwrap; its Mk I colour/glow
maps (astra_task1) and Mk II-IV recolours (astra_task2) are painted for that unwrap. The installed body
(Data/geometries/9da355f5ae8052cd3562/d83ce796c93e9412dd1f.mesh, from Astra's export_native_skins.py, which keeps the
installed mesh and only rewrites skin weights) has the original unwrap. So every installed texel is filled from
Astra's map at the same surface point: per matched triangle, barycentric coordinates in the installed UV space give
the point's UV in Astra's unwrap; the colour is sampled there (bilinear). Unpainted texels get a few pixels of
padding from their neighbours (no seams under mipmaps).

No mesh, skin or rig changes: the Mk materials only point at the baked maps.

    python kitten_mk_bake.py --art <extracted Astra-Creature-Art> [--size 2048] [--out <dir>]
writes <out>/RoboKitten_Body_{color,glow}_Mk{I,II,III,IV}.png (default out: SFMAG/dist/jobs/robo_kitten/input/mk_textures)
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

BODY_MESH = Path("geometries/9da355f5ae8052cd3562/d83ce796c93e9412dd1f.mesh")
NATIVE_TO_GLB = np.array([[-1.0, 0, 0], [0, 0, 1.0], [0, 1.0, 0]])   # as Astra's exporter; symmetric, own inverse
SETS = {
    "MkI": ("astra_task1/RoboKitten_Body_color.png", "astra_task1/RoboKitten_Body_glow.png"),
    "MkII": ("astra_task2/RoboKitten_Body_color_MkII.png", "astra_task2/RoboKitten_Body_glow_MkII.png"),
    "MkIII": ("astra_task2/RoboKitten_Body_color_MkIII.png", "astra_task2/RoboKitten_Body_glow_MkIII.png"),
    "MkIV": ("astra_task2/RoboKitten_Body_color_MkIV.png", "astra_task2/RoboKitten_Body_glow_MkIV.png"),
}


def read_mesh(path: Path) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """(positions m, triangles, uv) of a Starfield .mesh."""
    buf = path.read_bytes()
    (nidx,) = struct.unpack_from("<I", buf, 4)
    tris = np.frombuffer(buf, "<u2", nidx, 8).astype(np.int64).reshape(-1, 3)
    off = 8 + 2 * nidx
    scale, _w, count = struct.unpack_from("<fII", buf, off)
    pos = np.frombuffer(buf, "<i2", 3 * count, off + 12).astype(np.float64).reshape(-1, 3) * (scale / 32767.0)
    off += 12 + 6 * count
    (nuv,) = struct.unpack_from("<I", buf, off)
    uv = np.frombuffer(buf, "<f2", 2 * nuv, off + 4).astype(np.float64).reshape(-1, 2)
    return pos, tris, uv


def read_glb(path: Path) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """(positions, triangles, uv) of the first primitive of a GLB."""
    b = path.read_bytes()
    off, js, bin_ = 12, None, None
    while off < len(b):
        ln, typ = struct.unpack_from("<I4s", b, off)
        chunk = b[off + 8:off + 8 + ln]
        js = json.loads(chunk) if typ == b"JSON" else js
        bin_ = chunk if typ == b"BIN\x00" else bin_
        off += 8 + ln

    def acc(i: int) -> np.ndarray:
        a = js["accessors"][i]
        bv = js["bufferViews"][a["bufferView"]]
        n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
        dt = {5126: np.float32, 5123: np.uint16, 5125: np.uint32}[a["componentType"]]
        if bv.get("byteStride"):
            raise ValueError("interleaved GLB buffers are not handled")
        start = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(bin_, dtype=dt, count=a["count"] * n, offset=start).reshape(a["count"], n)

    pr = js["meshes"][0]["primitives"][0]
    return (acc(pr["attributes"]["POSITION"]).astype(np.float64), acc(pr["indices"]).reshape(-1, 3).astype(np.int64),
            acc(pr["attributes"]["TEXCOORD_0"]).astype(np.float64))


def correspondence(pos_a, tri_a, pos_b, tri_b) -> np.ndarray:
    """For each triangle of A: B's vertex index at each of A's corners (matched by position, 0.5 mm grid)."""
    def keyed(p):
        return [tuple(v) for v in np.round(p * 2000).astype(np.int64).tolist()]
    ka, kb = keyed(pos_a), keyed(pos_b)
    by_set = {}
    for t, (i, j, k) in enumerate(tri_b.tolist()):
        by_set[frozenset((kb[i], kb[j], kb[k]))] = t
    out = np.empty_like(tri_a)
    for t, (i, j, k) in enumerate(tri_a.tolist()):
        tb = by_set.get(frozenset((ka[i], ka[j], ka[k])))
        if tb is None:
            raise ValueError(f"installed triangle {t} has no counterpart in Astra's mesh")
        corners = {kb[v]: v for v in tri_b[tb].tolist()}
        out[t] = [corners[ka[i]], corners[ka[j]], corners[ka[k]]]
    return out


def bilinear(img: np.ndarray, u: np.ndarray, v: np.ndarray) -> np.ndarray:
    h, w = img.shape[:2]
    x = np.clip(u * w - 0.5, 0, w - 1.001)
    y = np.clip(v * h - 0.5, 0, h - 1.001)
    x0, y0 = x.astype(int), y.astype(int)
    fx, fy = (x - x0)[:, None], (y - y0)[:, None]
    a, b = img[y0, x0], img[y0, x0 + 1]
    c, d = img[y0 + 1, x0], img[y0 + 1, x0 + 1]
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def texel_map(uv_a, tri_a, uv_b, corr, size: int):
    """Texels covered by A's UV triangles -> (rows, cols, source uv in B)."""
    rows, cols, src = [], [], []
    for t in range(len(tri_a)):
        pa = uv_a[tri_a[t]] * size
        pb = uv_b[corr[t]]
        x0, y0 = np.floor(pa.min(0)).astype(int)
        x1, y1 = np.ceil(pa.max(0)).astype(int)
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, size - 1), min(y1, size - 1)
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        p = np.c_[gx.ravel(), gy.ravel()]
        v0, v1 = pa[1] - pa[0], pa[2] - pa[0]
        den = v0[0] * v1[1] - v1[0] * v0[1]
        if abs(den) < 1e-12:
            continue
        d = p - pa[0]
        l1 = (d[:, 0] * v1[1] - v1[0] * d[:, 1]) / den
        l2 = (v0[0] * d[:, 1] - d[:, 0] * v0[1]) / den
        l0 = 1 - l1 - l2
        inside = (l0 >= -1e-4) & (l1 >= -1e-4) & (l2 >= -1e-4)
        if not inside.any():
            continue
        bary = np.c_[l0, l1, l2][inside]
        rows.append((p[inside, 1] - 0.5).astype(int))
        cols.append((p[inside, 0] - 0.5).astype(int))
        src.append(bary @ pb)
    return np.concatenate(rows), np.concatenate(cols), np.concatenate(src)


def pad(img: np.ndarray, filled: np.ndarray) -> np.ndarray:
    """Every unpainted texel takes its nearest painted one (edge to edge, like the installed atlas): black gaps
    between this unwrap's small islands would bleed into them in the game's distance mips."""
    from scipy import ndimage
    _d, (iy, ix) = ndimage.distance_transform_edt(~filled, return_indices=True)
    return img[iy, ix]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--art", type=Path, required=True, help="extracted Astra-Creature-Art folder")
    ap.add_argument("--size", type=int, default=2048)
    ap.add_argument("--out", type=Path, default=sfpaths.GAME_ROOT / "SFMAG/dist/jobs/robo_kitten/input/mk_textures")
    args = ap.parse_args(argv)

    pos_a, tri_a, uv_a = read_mesh(sfpaths.DATA / BODY_MESH)
    pos_b, tri_b, uv_b = read_glb(args.art / "creature_rigs/RoboKitten_Body.glb")
    pos_b = pos_b @ NATIVE_TO_GLB.T
    corr = correspondence(pos_a, tri_a, pos_b, tri_b)
    rows, cols, src = texel_map(uv_a, tri_a, uv_b, corr, args.size)
    filled = np.zeros((args.size, args.size), bool)
    filled[rows, cols] = True
    print(f"{len(tri_a)} triangles matched; {filled.mean() * 100:.1f}% of the {args.size}px atlas covered")

    args.out.mkdir(parents=True, exist_ok=True)
    for mk, files in SETS.items():
        for kind, rel in zip(("color", "glow"), files):
            img = np.asarray(Image.open(args.art / rel).convert("RGB"), np.float64) / 255.0
            out = np.zeros((args.size, args.size, 3))
            out[rows, cols] = bilinear(img, src[:, 0], src[:, 1])
            out = pad(out, filled)
            dest = args.out / f"RoboKitten_Body_{kind}_{mk}.png"
            Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8)).save(dest)
            print(f"  {dest.name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
