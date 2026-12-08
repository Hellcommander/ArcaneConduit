"""Slim the Arcane Conduit so it blocks less of the view while aiming.

Asked for 2026-12-07 ("slim the gun so it doesn't block visual while aiming").
The parts above the bore (spine, weave, barrel) are scaled in the GUN's frame by the same amounts:
narrower about the centre line (x = 0) and lower about the bore line
(z = 0.06), length unchanged. Because they all get the same gun-frame
scaling, the upper gun shrinks as one piece and the parts still meet (grip,
cell and mag, under the gun where the hand is, keep their size);
seats, sockets, ProjectileNode and every NIF stay as they are. Normals and
tangents get the matching transform. Uniform scaling stretches nothing
(unlike the reverted conduit_slit.py, which squashed vertices onto a floor).

Gun frame (pieces/cut.json): +Y along the barrel, +Z up, bore at z 0.06; a
part vertex maps to the gun as seat + geometry_0 translate + scale * local.

Uncut sources: the first run copies the installed meshes into
<job>/mesh_source/ and every run scales from those, so reruns never stack.
Output is STAGED to Build/Data only:

    python conduit_slim.py                       # width 0.72, height 0.85
    python conduit_slim.py --width 0.8 --height 0.9
    python conduit_slim.py --files               # for install_build.py --only

conduit_sight.py builds the rear sight on top of the slimmed spine; run it
after this. conduit_weapon.py export (and the Energy-Focus installer) undo
both: rerun them after either.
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
BORE_Z = 0.06

# part: (render mesh, seat key, geometry_0 translate z, geometry_0 scale) -- read from the installed NIFs 2026-12-07
# Only the parts above the bore block the view; grip, cell and mag (under the
# gun, where the hand is) keep their size. Their transforms are kept here for
# reference (conduit_sight.py reads the spine).
ALL_PARTS = {
    "spine": ("geometries/88130474a6b35954cd51/34abc73209b58b477163.mesh", "spine", -0.039, 1.0),
    "grip": ("geometries/68e25f605b55f9a33709/34abc73209b58b477163.mesh", "grip", -0.018, 0.86),
    "cell": ("geometries/81ab8e58993e87cd76c2/34abc73209b58b477163.mesh", "cell", 0.0, 1.0),
    "mag": ("geometries/d096779702ab8f5a214f/34abc73209b58b477163.mesh", "mag", 0.0, 1.0),
    "weave": ("geometries/74b6c4fd1de0044f1a77/34abc73209b58b477163.mesh", "weave", -0.042, 0.80),
    "barrel": ("geometries/76f9eba5110402f145fa/123cb9d9412c4b3b3f9f.mesh", "barrel", 0.0, 1.0),
}
PARTS = {k: ALL_PARTS[k] for k in ("spine", "weave", "barrel")}


class Mesh:
    """Positions, normals and tangents of a v1/v2 .mesh, rewritten in place."""

    def __init__(self, data: bytes) -> None:
        self.data = bytearray(data)
        (nidx,) = struct.unpack_from("<I", data, 4)
        self.nidx = nidx
        o = 8 + 2 * nidx
        self.scale, _wpv, self.count = struct.unpack_from("<fII", data, o)
        self.scale_at = o
        o += 12
        self.pos_at = o
        o += 6 * self.count
        for _ in range(2):
            (n,) = struct.unpack_from("<I", data, o)
            o += 4 + 4 * n
        self.uv_at = self.pos_at + 6 * self.count + 4
        (n,) = struct.unpack_from("<I", data, o)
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

    def triangles(self) -> np.ndarray:
        return np.frombuffer(self.data, "<u2", self.nidx, 8).astype(np.int64).reshape(-1, 3)

    def uvs(self) -> np.ndarray:
        return np.frombuffer(self.data, "<f2", 2 * self.count, self.uv_at).astype(np.float64).reshape(-1, 2)

    def positions(self) -> np.ndarray:
        q = np.frombuffer(self.data, "<i2", 3 * self.count, self.pos_at).astype(np.float64).reshape(-1, 3)
        return q * (self.scale / 32767.0)

    def set_positions(self, p: np.ndarray) -> None:
        q = np.clip(np.rint(p * (32767.0 / self.scale)), -32767, 32767).astype("<i2")
        self.data[self.pos_at:self.pos_at + 6 * self.count] = q.tobytes()

    def _unpack(self, at: int):
        raw = np.frombuffer(self.data, "<u4", self.count, at).astype(np.uint32)
        v = np.stack([(raw >> s) & 1023 for s in (0, 10, 20)], 1).astype(np.float64) / 1023.0 * 2.0 - 1.0
        return v, raw >> 30

    def _pack(self, at: int, v: np.ndarray, w: np.ndarray) -> None:
        v = v / np.maximum(np.linalg.norm(v, axis=1), 1e-9)[:, None]
        q = np.clip(np.rint((v + 1.0) * 0.5 * 1023.0), 0, 1023).astype(np.uint32)
        raw = q[:, 0] | (q[:, 1] << 10) | (q[:, 2] << 20) | (w.astype(np.uint32) << 30)
        self.data[at:at + 4 * self.count] = raw.astype("<u4").tobytes()

    def transform(self, sx: float, sz: float, cz: float) -> None:
        """Scale x by sx and z by sz about (x 0, z cz), in this mesh's own frame."""
        p = self.positions()
        p[:, 0] *= sx
        p[:, 2] = cz + (p[:, 2] - cz) * sz
        self.set_positions(p)
        n, nw = self._unpack(self.nrm_at)
        n[:, 0] /= sx
        n[:, 2] /= sz
        self._pack(self.nrm_at, n, nw)
        t, tw = self._unpack(self.tan_at)
        t[:, 0] *= sx
        t[:, 2] *= sz
        self._pack(self.tan_at, t, tw)


def seats() -> dict[str, list[float]]:
    return json.loads((JOB / "pieces" / "cut.json").read_text())["seats"]


def source(rel: str) -> Path:
    """The unscaled mesh: copied once from the installed game, then always reused."""
    keep = JOB / "mesh_source" / rel
    if not keep.is_file():
        old = JOB / "slit_source" / rel   # the earlier slit run kept the same originals
        installed = old if old.is_file() else sfpaths.DATA / rel
        if not installed.is_file():
            raise SystemExit(f"missing {installed}")
        keep.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(installed, keep)
    return keep


def slim(rel: str, seat_z: float, tz: float, s: float, width: float, height: float) -> Mesh:
    m = Mesh(source(rel).read_bytes())
    local_bore = (BORE_Z - seat_z - tz) / s   # the bore line in this mesh's frame
    m.transform(width, height, local_bore)
    return m


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--width", type=float, default=0.72, help="width factor (default 0.72)")
    ap.add_argument("--height", type=float, default=0.85, help="height factor about the bore (default 0.85)")
    ap.add_argument("--files", action="store_true", help="list the staged files and stop")
    a = ap.parse_args()
    if a.files:
        for rel, *_ in PARTS.values():
            print(rel)
        return 0
    st = seats()
    for part, (rel, key, tz, s) in PARTS.items():
        m = slim(rel, st[key][2], tz, s, a.width, a.height)
        out = sfpaths.STAGE / rel
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(bytes(m.data))
        print(f"{part:7s} width x{a.width} height x{a.height} -> {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
