"""Build a machine-local LOD0 collision cache from installed NIFs and geometry. Do not redistribute."""
from collections import Counter
from pathlib import Path
import struct
import numpy as np
import actor_hitboxes as ah
import nif_collision as nc

root = Path(__file__).resolve().parents[2]
data = root / "Data"
out = root / "Build/Weave/astral-surface/Data/SFSE/Plugins/ArcaneConduit/WeaveSkin.bin"


def string(s):
    b = s.encode("utf8")
    assert 0 < len(b) < 256
    return bytes([len(b)]) + b


def encode(buf, names, matrices):
    ni, = struct.unpack_from("<I", buf, 4)
    offset = 8+ni*2
    scale, width, nv = struct.unpack_from("<fII", buf, offset)
    assert 0 < ni <= 600000 and ni % 3 == 0 and 0 < nv <= 65536
    assert np.frombuffer(buf, "<u2", ni, 8).max() < nv and 0 < scale < 1000
    assert len(names) <= 512 and bool(width) == bool(names) and width <= 12
    hdr = struct.pack("<IIIIf", ni, nv, width, len(names), scale/32767)
    for name, (r, t, sc) in zip(names, matrices, strict=True):
        assert np.isfinite(r).all() and np.isfinite(t).all() and 0 < sc < 100
        hdr += string(name) + struct.pack("<12f", *(r*sc).flatten(), *t)
    start = offset + 12
    raw = buf[8:offset] + buf[start:start+6*nv]
    if width:
        at = start+6*nv
        for _ in range(5):
            at += 4+4*struct.unpack_from("<I", buf, at)[0]
        count, = struct.unpack_from("<I", buf, at)
        assert count == width*nv
        weights = np.frombuffer(buf, "<u2", count*2, at+4).reshape(nv, width, 2)
        assert np.all(weights[:, :, 1].sum(axis=1) > 0)
        assert (weights[:, :, 0][weights[:, :, 1] > 0] < len(names)).all()
        raw += buf[at+4:at+4+count*4]
    return hdr+raw


def build():
    files, shapes, counts = {}, {}, Counter()
    for suffix in ("01", "02", "Patch"):
        archive = data / ("Starfield - Meshes"+suffix+".ba2")
        for _, name, *entry in nc.ba2.iter_names(archive, (".mesh", "actors/", "clothes/")):
            files[name.lower().replace("\\", "/")] = (archive, *entry)
    def load(path):
        p = data/path
        return p.read_bytes() if p.is_file() else nc.ba2.extract_one(*files[path.lower().replace("\\", "/")])
    paths = {p for p in files if p.startswith(("meshes/actors/", "meshes/clothes/")) and p.endswith(".nif")}
    for folder in ("actors", "clothes"):
        paths.update(p.relative_to(data).as_posix().lower() for p in (data/"Meshes"/folder).rglob("*.nif"))
    shield = "meshes/combatshields/cs770a.nif"
    for path in sorted(paths | {shield}):
        try:
            n = nc.NifFile(load(path))
            if path != shield and not ah._blocks(n, "SkinAttach"):
                continue
            parts = ah.shapes(n) if path != shield else [([], [], p) for p in ah.mesh_paths(n)]
            labels = [n.strings[struct.unpack_from("<I", b)[0]] for b in ah._blocks(n, "BSGeometry")]
            if len(parts) != len(labels):
                raise ValueError("unmatched parts")
            instances = ah._blocks(n, "BSSkin::Instance")
            for i, (name, part) in enumerate(zip(labels, parts)):
                for j, bone in enumerate(part[0]):
                    if not bone:
                        ref, = struct.unpack_from("<i", instances[i], 12+4*j)
                        if 0 <= ref < len(n.blocks) and n.blocks[ref][0] == "NiNode":
                            label, = struct.unpack_from("<I", n.blocks[ref][1])
                            part[0][j] = n.strings[label]
                if not name:
                    continue
                # A reused scene name with different geometry is ambiguous.
                if name in shapes and (not shapes[name] or shapes[name][2] != part[2]):
                    shapes[name] = None
                else:
                    shapes[name] = part
        except (ValueError, KeyError, IndexError, struct.error, AssertionError) as exc:
            if path == shield:
                raise
            counts[type(exc).__name__] += 1
    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_suffix(".tmp")
    with tmp.open("wb") as f:
        f.write(b"WSK1")
        for name, part in sorted(shapes.items()):
            if not part:
                counts["ambiguous"] += 1
                continue
            try:
                bones, matrices, mesh = part
                blob = encode(load(mesh), bones, matrices)
                f.write(string(name)+struct.pack("<I", len(blob))+blob)
                counts["skin" if bones else "shield"] += 1
            except (ValueError, KeyError, IndexError, struct.error, AssertionError) as exc:
                if not part[0]:
                    raise
                counts["mesh "+type(exc).__name__] += 1
        f.write(b"\0")
    print(len(paths), counts, tmp.stat().st_size)
    assert counts["shield"] >= 12 and counts["skin"] > 0
    tmp.replace(out)


if __name__ == "__main__":
    build()
