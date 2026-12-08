"""Cut a sighting slit along the top of the Arcane Conduit.

Asked for 2026-12-07: "top of the model parts having a slit so you can see your
target better when aiming". A groove runs the full length of the gun, centred
on the bore line, through every part that rises above the bore (spine, grip,
weave, barrel). Cell and mag sit below the bore and are not touched.

How: every render-mesh vertex inside the slit (|x| < half width, in the gun's
frame) that sits above the slit floor is lowered onto the floor and gets an
up-facing normal. The triangles that cross the slit's edge become its walls.
Vertex/triangle counts, UVs, meshlets and every NIF stay as they are, so the
parts still fit their seats exactly and the Tint_ copies (same geometry) follow.

Gun frame (from SFMAG/dist/jobs/weap_conduit_mk1/pieces/cut.json): +Y along the
barrel, +Z up, bore at z 0.06. A part vertex maps to the gun as
seat + geometry translate + geometry scale * local (the NIF geometry_0
transforms, including the Energy-Focus z offsets and scales).

Source meshes: the first run copies the installed meshes into
<job>/slit_source/ and every run cuts from those copies, so re-running with a
new width or floor never stacks cuts. Output is STAGED to Build/Data only:

    python conduit_slit.py                     # stage with defaults
    python conduit_slit.py --width 0.036 --floor 0.068
    python conduit_slit.py --files             # staged files, for install_build.py --only

Note: conduit_weapon.py export re-exports the meshes (and the Energy-Focus
installer refuses an edited barrel mesh): run this again after either.
"""
from __future__ import annotations

import argparse
import json
import shutil
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path[:0] = [str(ROOT), str(HERE), str(ROOT / "SFMAG" / "tools")]
import sfpaths  # noqa: E402

JOB = ROOT / "SFMAG" / "dist" / "jobs" / "weap_conduit_mk1"

# part: (render mesh, seat key, geometry_0 translate z, geometry_0 scale)
PARTS = {
    "spine": ("geometries/88130474a6b35954cd51/34abc73209b58b477163.mesh", "spine", -0.039, 1.0),
    "grip": ("geometries/68e25f605b55f9a33709/34abc73209b58b477163.mesh", "grip", -0.018, 0.86),
    "weave": ("geometries/74b6c4fd1de0044f1a77/34abc73209b58b477163.mesh", "weave", -0.042, 0.80),
    "barrel": ("geometries/76f9eba5110402f145fa/123cb9d9412c4b3b3f9f.mesh", "barrel", 0.0, 1.0),
}


class Mesh:
    """The parts of a v1/v2 .mesh this tool reads and rewrites in place."""

    def __init__(self, data: bytes) -> None:
        self.data = bytearray(data)
        (nidx,) = struct.unpack_from("<I", data, 4)
        o = 8 + 2 * nidx
        self.scale, wpv, self.count = struct.unpack_from("<fII", data, o)
        o += 12
        self.pos_at = o
        o += 6 * self.count
        for _ in range(2):  # uv1, uv2
            (n,) = struct.unpack_from("<I", data, o)
            o += 4 + 4 * n
        (n,) = struct.unpack_from("<I", data, o)  # colours
        o += 4 + 4 * n
        (n,) = struct.unpack_from("<I", data, o)
        if n != self.count:
            raise ValueError("normal count != vertex count")
        self.nrm_at = o + 4
        o += 4 + 4 * n
        (n,) = struct.unpack_from("<I", data, o)
        if n != self.count:
            raise ValueError("tangent count != vertex count")
        self.tan_at = o + 4

    def positions(self) -> np.ndarray:
        q = np.frombuffer(self.data, "<i2", 3 * self.count, self.pos_at).astype(np.float64).reshape(-1, 3)
        return q * (self.scale / 32767.0)

    def set_positions(self, p: np.ndarray) -> None:
        q = np.clip(np.rint(p * (32767.0 / self.scale)), -32767, 32767).astype("<i2")
        self.data[self.pos_at:self.pos_at + 6 * self.count] = q.tobytes()

    def _unpack(self, at: int) -> tuple[np.ndarray, np.ndarray]:
        raw = np.frombuffer(self.data, "<u4", self.count, at).astype(np.uint32)
        v = np.stack([(raw >> s) & 1023 for s in (0, 10, 20)], 1).astype(np.float64) / 1023.0 * 2.0 - 1.0
        return v, raw >> 30

    def _pack(self, at: int, v: np.ndarray, w: np.ndarray) -> None:
        q = np.clip(np.rint((v + 1.0) * 0.5 * 1023.0), 0, 1023).astype(np.uint32)
        raw = q[:, 0] | (q[:, 1] << 10) | (q[:, 2] << 20) | (w.astype(np.uint32) << 30)
        self.data[at:at + 4 * self.count] = raw.astype("<u4").tobytes()

    def normals(self):
        return self._unpack(self.nrm_at)

    def tangents(self):
        return self._unpack(self.tan_at)

    def set_normals(self, v, w):
        self._pack(self.nrm_at, v, w)

    def set_tangents(self, v, w):
        self._pack(self.tan_at, v, w)


def seats() -> dict[str, list[float]]:
    return json.loads((JOB / "pieces" / "cut.json").read_text())["seats"]


def source(rel: str) -> Path:
    """The uncut mesh: copied once from the installed game, then always reused."""
    keep = JOB / "slit_source" / rel
    if not keep.is_file():
        installed = sfpaths.DATA / rel
        if not installed.is_file():
            raise SystemExit(f"missing {installed}")
        keep.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(installed, keep)
    return keep


def cut(rel: str, seat_z: float, tz: float, s: float, half: float, floor: float) -> tuple[bytes, int]:
    m = Mesh(source(rel).read_bytes())
    p = m.positions()
    gx = p[:, 0] * s
    gz = seat_z + tz + p[:, 2] * s
    inside = (np.abs(gx) < half) & (gz > floor)
    if not inside.any():
        return bytes(m.data), 0
    local_floor = (floor - seat_z - tz) / s
    p[inside, 2] = local_floor
    m.set_positions(p)
    n, nw = m.normals()
    n[inside] = (0.0, 0.0, 1.0)
    m.set_normals(n, nw)
    t, tw = m.tangents()
    flat = t[inside].copy()
    flat[:, 2] = 0.0
    length = np.linalg.norm(flat, axis=1)
    flat[length < 1e-3] = (1.0, 0.0, 0.0)
    flat /= np.maximum(np.linalg.norm(flat, axis=1), 1e-9)[:, None]
    t[inside] = flat
    m.set_tangents(t, tw)
    return bytes(m.data), int(inside.sum())


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--width", type=float, default=0.030, help="slit width in metres (default 0.030)")
    ap.add_argument("--floor", type=float, default=0.070, help="slit floor height in the gun frame; bore is 0.06")
    ap.add_argument("--files", action="store_true", help="list the staged files and stop")
    a = ap.parse_args()
    if a.files:
        for rel, *_ in PARTS.values():
            print(rel)
        return 0
    st = seats()
    for part, (rel, key, tz, s) in PARTS.items():
        data, moved = cut(rel, st[key][2], tz, s, a.width / 2.0, a.floor)
        out = sfpaths.STAGE / rel
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(data)
        print(f"{part:7s} {moved:6d} vertices lowered -> {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
