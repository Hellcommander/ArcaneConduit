"""Local actor geometry supplement. Require both the parent and shape names."""
from collections import defaultdict, Counter
import struct
from build_weave_skin import ah, nc, data, out, encode, string


def build():
    files = {}
    for suffix in ("01", "02", "Patch"):
        a = data/("Starfield - Meshes"+suffix+".ba2")
        for _, name, *entry in nc.ba2.iter_names(a, (".mesh", "actors/", "clothes/")):
            files[name.lower().replace("\\", "/")] = (a, *entry)

    def load(path):
        p = data/path
        return p.read_bytes() if p.is_file() else nc.ba2.extract_one(*files[path.lower().replace("\\", "/")])

    paths = {p for p in files if p.startswith(("meshes/actors/", "meshes/clothes/")) and p.endswith(".nif")}
    for folder in ("actors", "clothes"):
        paths.update(p.relative_to(data).as_posix().lower() for p in (data/"Meshes"/folder).rglob("*.nif"))
    candidates = defaultdict(list)
    counts = Counter()
    for path in sorted(paths):
        try:
            n = nc.NifFile(load(path))
            weighted = bool(ah._blocks(n, "SkinAttach"))
            rigid = path.startswith("meshes/clothes/") and not weighted
            if not weighted and not rigid:
                continue
            parts = ah.shapes(n) if weighted else [([], [], p) for p in ah.mesh_paths(n)]
            indices = [i for i, (tag, _) in enumerate(n.blocks) if tag == "BSGeometry"]
            if len(indices) != len(parts):
                continue
            parents = {}
            for tag, body in n.blocks:
                if tag == "NiNode":
                    node = nc.Node.parse(body)
                    label, = struct.unpack("<I", node.head)
                    if label < len(n.strings):
                        for child in node.children:
                            parents[child] = n.strings[label]
            for i, part in zip(indices, parts):
                name, = struct.unpack_from("<I", n.blocks[i][1])
                if name >= len(n.strings) or not n.strings[name]:
                    continue
                candidates[n.strings[name]].append((parents.get(i, ""), part))
        except (nc.CollisionError, AssertionError, KeyError, ValueError, IndexError, struct.error):
            counts["invalid"] += 1
    dest = out.with_name("WeaveAttachments.bin")
    tmp = dest.with_suffix(".tmp")
    with tmp.open("wb") as f:
        f.write(b"WSK1")
        for label, variants in sorted(candidates.items()):
            if len({p[2] for _, p in variants}) == 1 and all(p[0] for _, p in variants):
                continue
            for parent in sorted({k for k, _ in variants if k}):
                matches = [p for k, p in variants if k == parent]
                if len({p[2] for p in matches}) != 1:
                    counts["ambiguous"] += 1
                    continue
                try:
                    bones, matrices, mesh = matches[0]
                    if any(not b for b in bones):
                        continue
                    blob = encode(load(mesh), bones, matrices)
                    key = string(parent+"\x1f"+label)
                    f.write(key+struct.pack("<I",len(blob))+blob)
                    counts["weighted" if bones else "rigid"] += 1
                except (AssertionError, KeyError, ValueError, struct.error):
                    counts["invalid_mesh"] += 1
        f.write(b"\0")
    print(counts, tmp.stat().st_size)
    assert counts["weighted"]+counts["rigid"] > 0
    tmp.replace(dest)


if __name__ == "__main__":
    build()
