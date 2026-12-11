"""Pad the Robo-Kitten's skinned meshes to 8 bone weights per vertex (Claude, 2026-12-11).

Found by bot test: the smooth-body kitten was not drawn in game at all (only a few stray specks), from its first
install on 2026-12-10 15:30 on. The old kitten, which was drawn, stores 8 weights per vertex in its .mesh; the
smooth body's export stores 6. This rewrites the meshes of a packed set with two empty (bone 0, weight 0) slots
added per vertex, in the archive and loose. Whether this is the cause is what the test run decides.

    python ArcaneConduit/tools/kitten_mesh_weights8.py --base Build/RoboKitten-Packed --root Build/RoboKitten-W8
"""
from __future__ import annotations

import argparse
import re
import shutil
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(HERE), str(ROOT / "SFMAG" / "tools"), str(ROOT)]
import sfpaths  # noqa: E402

WANT = 8


def pad(data: bytes) -> bytes | None:
    """The mesh with WANT weights per vertex, or None when it has none / already has that many."""
    import numpy as np

    nidx = struct.unpack_from("<I", data, 4)[0]
    at = 8 + 2 * nidx
    scale, wpv, n = struct.unpack_from("<fII", data, at)
    if wpv in (0, WANT) or wpv > WANT:
        return None
    head_at = at
    at += 12 + 6 * n
    for _ in range(5):
        at += 4 + 4 * struct.unpack_from("<I", data, at)[0]
    count = struct.unpack_from("<I", data, at)[0]
    if count != n * wpv:
        raise ValueError(f"weights block holds {count} entries, expected {n * wpv}")
    weights = np.frombuffer(data, "<u2", 2 * count, at + 4).reshape(n, 2 * wpv)
    wide = np.zeros((n, 2 * WANT), dtype="<u2")
    wide[:, :2 * wpv] = weights
    rest = data[at + 4 + 4 * count:]
    return (data[:head_at] + struct.pack("<fII", scale, WANT, n) + data[head_at + 12:at]
            + struct.pack("<I", n * WANT) + wide.tobytes() + rest)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--base", type=Path, required=True)
    ap.add_argument("--root", type=Path, required=True)
    args = ap.parse_args()
    import ba2_pack

    base, mod = args.base.resolve() / "Mod", args.root.resolve() / "Mod"
    if mod.exists():
        shutil.rmtree(mod)
    shutil.copytree(base, mod)
    arc = next(p for p in mod.iterdir() if p.name.lower().endswith("- main.ba2"))
    entries = ba2_pack.read(arc)
    skinned = set()
    for name, blob in entries:
        if name.lower().endswith(".nif") and b"BSSkin::Instance" in blob:
            skinned |= {"geometries/" + m.decode().replace("\\", "/") + ".mesh" for m in re.findall(rb"[0-9a-f]{20}\\[0-9a-f]{20}", blob)}
    out, done = [], []
    for name, blob in entries:
        key = name.lower().replace("\\", "/")
        new = pad(blob) if key in skinned else None
        if new is not None:
            done.append(key)
            loose = mod / key
            if loose.is_file():
                loose.write_bytes(new)
            blob = new
        out.append((name, blob))
    ba2_pack.write(out, arc)
    print(f"padded to {WANT} weights per vertex: {done or 'nothing'}; archive check: {ba2_pack.check(arc) or 'ok'}")
    return 0 if done else 1


if __name__ == "__main__":
    raise SystemExit(main())
