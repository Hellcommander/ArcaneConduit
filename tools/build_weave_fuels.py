"""Build local combustion profiles and per-section rigid triangle cache."""
from collections import Counter
import mmap
import sys
from pathlib import Path
import re
import struct
import zlib
from nif_collision import ba2

root = Path(__file__).resolve().parents[2]
data = root / "Data"
out = root / "Build/Weave/astral-surface/Data/SFSE/Plugins/ArcaneConduit/WeaveFuels.txt"


def models():
    with (data/"Starfield.esm").open("rb") as file, mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ) as m:
        p = 24 + struct.unpack_from("<I", m, 4)[0]
        while p < len(m):
            sig, size, kind = struct.unpack_from("<4sI4s", m, p)
            assert sig == b"GRUP" and size >= 24
            if kind in (b"STAT", b"MISC", b"BOOK", b"MSTT", b"CONT", b"FURN", b"DOOR", b"ACTI", b"FLOR", b"TREE"):
                i = p+24
                while i < p+size:
                    tag, length, flags, base = struct.unpack_from("<4sIII", m, i)
                    assert tag == kind
                    buf = m[i+24:i+24+length]
                    i += 24+length
                    if flags & 0x40000:
                        buf = zlib.decompress(buf[4:])
                    j = 0
                    while j+6 <= len(buf):
                        name, n = struct.unpack_from("<4sH", buf, j)
                        if name == b"MODL":
                            path = buf[j+6:j+6+n].rstrip(b"\0").decode("utf8", "replace")
                            if path.lower().endswith(".nif") and ".." not in path:
                                yield base, "meshes/"+path.lower().replace("\\", "/")
                            break
                        if name == b"XXXX":
                            break
                        j += 6+n
            p += size


def profile(buf):
    kinds = set()
    for path in re.findall(rb"materials[\\/][ -~]*?\.mat\b", buf.lower()):
        if re.search(rb"metal|glass|stone|concrete|ceramic|steel|composite|fireproof|nonflammable", path):
            return 0
        hits = {i for i, token in enumerate((b"paper|cardboard|newsprint", b"wood|plywood", b"cotton|textile|fabric|cloth|canvas",
                                          b"leather|suede|hide_tanned", b"drygrass|dry_grass|strawbale|haybale|dryleaf|dryleaves|deadleaf|deadleaves",
                                          b"cork|bamboo|wicker|rattan", b"plastic|polyethylene|polypropylene", b"rubber|neoprene"), 1)
                if re.search(token, path)}
        if not hits:
            return 0
        kinds.update(hits)
    return kinds.pop() if len(kinds) == 1 else 0


def surfaces(buf):
    from nif_collision import NifFile
    n = NifFile(buf)
    labels = set()
    result = []
    for tag, body in n.blocks:
        if tag != "BSGeometry":
            continue
        label, = struct.unpack_from("<I", body)
        name = n.strings[label]
        if not name or name in labels or any(c in name for c in "\t\r\n\0"):
            return []
        labels.add(name)
        match = re.search(rb"([a-f0-9]{20})[^a-f0-9]([a-f0-9]{20})", body)
        if not match:
            return []
        # First mesh slot follows skin, shader and alpha refs, presence
        # byte, three u32 fields and the length-prefixed geometry path.
        skin, shader, alpha = struct.unpack_from("<iii", body, match.start()-29)
        if skin != -1 or not 0 <= shader < len(n.blocks):
            return []
        typ, prop = n.blocks[shader]
        if typ != "BSLightingShaderProperty":
            return []
        mat, = struct.unpack_from("<I", prop)
        path = n.strings[mat] if mat < len(n.strings) else ""
        kind = profile(path.encode())
        mesh = "geometries/%s/%s.mesh" % tuple(x.decode() for x in match.groups())
        result.append((name, kind, mesh))
    return result


if __name__ == "__main__":
    from build_weave_skin import encode, string
    files = {}
    for suffix in ("01", "02", "Patch"):
        a = data/("Starfield - Meshes"+suffix+".ba2")
        for _, path, *entry in ba2.iter_names(a, (".nif", ".mesh")):
            files[path.lower().replace("\\", "/")] = (a, *entry)

    def load(path):
        loose = data/path
        return loose.read_bytes() if loose.is_file() else ba2.extract_one(*files[path])

    from nif_collision import CollisionError
    rows, shapes, cache = {}, set(), {}
    # Pass one records shared mesh keys. Stream payloads to disk to keep RAM
    # bounded even with large architectural models.

    skipped = Counter()
    for base, path in models():
        if path not in files:
            continue
        if path not in cache:
            cache[path] = []
            try:
                raw = load(path)
                parts = surfaces(raw)
                if not parts or len(parts)>128:
                    continue
                shapes.update(mesh for _, _, mesh in parts)
                cache[path] = parts
            except (CollisionError, AssertionError, KeyError, IndexError, ValueError, struct.error, UnicodeError) as ex:
                skipped[type(ex).__name__] += 1
        if cache[path]:
            rows[base] = cache[path]
    print("models", len(cache), "mesh keys", len(shapes), skipped, flush=True)
    if "--materials-only" in sys.argv:
        # Retain the validated binary only when every section still matches.
        lines = []
        for row in out.read_text(encoding="utf8").splitlines():
            base, _, mesh, label = row.split("\t")
            kind, = [k for name, k, key in rows[int(base)] if name == label and key == mesh]
            lines.append(f"{base}\t{kind}\t{mesh}\t{label}\n")
        print(Counter(line.split("\t")[1] for line in lines))
        tmp = out.with_suffix(".tmp")
        tmp.write_text("".join(lines), encoding="utf8")
        tmp.replace(out)
        sys.exit(0)
    binary = out.with_name("WeaveSurfaces.bin")
    offsets = {}
    with binary.with_suffix(".tmp").open("wb") as f:
        f.write(b"WSK2"+bytes(8))
        for mesh in sorted(shapes, key=lambda m: files.get(m, ())):
            try:
                blob = encode(load(mesh), [], [])
            except (AssertionError, KeyError, IndexError, ValueError, struct.error):
                skipped["mesh"] += 1
                continue
            offsets[mesh] = (f.tell(), len(blob))
            f.write(blob)
        index = f.tell()
        for mesh, (offset, size) in offsets.items():
            f.write(string(mesh)+struct.pack("<QI",offset,size))
        f.write(b"\0")
        f.seek(4)
        f.write(struct.pack("<Q",index))
    rows = {form: parts for form, parts in rows.items() if all(m in offsets for _, _, m in parts)}
    mixed = sum(len({k for _, k, _ in parts})>1 for parts in rows.values())
    print("forms",len(rows),"mixed",mixed,"meshes",len(offsets),skipped,Counter(k for parts in rows.values() for _, k, _ in parts))
    assert mixed > 1000 and len(rows)>2000 and all(0 < k < 0x1000000 for k in rows)
    tmp = out.with_suffix(".tmp")
    tmp.write_text("".join(f"{base}\t{kind}\t{mesh}\t{name}\n" for base, parts in sorted(rows.items())
                           for name,kind,mesh in parts), encoding="utf8")
    binary.with_suffix(".tmp").replace(binary)
    tmp.replace(out)
    print(binary.stat().st_size)
