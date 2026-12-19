"""Rebuild externally textured HD effects and check staged DDS against source masks."""
from source import *
from PIL import ImageChops


def check_uv(stem, model):
    from meshes import load_model, NifFile
    from collections import Counter
    def triangles(uv, indices):
        return Counter(tuple(sorted(tuple(point) for point in tri)) for tri in uv[indices])
    _, uv, _, _, faces = load_model(model, "vfx")
    expected = triangles(uv, faces)
    found = Counter()
    nif = NifFile((STAGE / "Meshes" / ART / (stem + ".nif")).read_bytes())
    root = nif.blocks[0][1]
    for j in range(struct.unpack_from("<I", root, 76)[0]):
        block = nif.blocks[struct.unpack_from("<I", root, 80+4*j)[0]][1]
        if nif.strings[struct.unpack_from("<I", block)[0]].startswith("Internal_"):
            continue
        data = (STAGE / "Geometries" / (block[145:186].decode() + ".mesh")).read_bytes()
        count = struct.unpack_from("<I", data, 4)[0]
        indices = np.frombuffer(data, "<u2", count, 8).reshape(-1,3)
        verts = struct.unpack_from("<I", data, 16 + 2*count)[0]
        offset = 20 + 2*count + 6*verts
        assert struct.unpack_from("<I", data, offset)[0] == verts
        texcoords = np.frombuffer(data, "<f2", 2*verts, offset+4).reshape(-1,2)
        found.update(triangles(texcoords, indices))
    if expected != found:
        raise ValueError(f"{stem}: {sum((expected-found).values())} missing and {sum((found-expected).values())} unexpected UV triangles")
    return len(faces)


def refresh():
    jobs = assets()
    report = json.loads((OUT / "textures.json").read_bytes())
    if set(report) - RETIRED != set(jobs):
        raise ValueError("Full texture rebuild required for changed source inventory")
    updated = {}
    for stem, (model, kind, mod) in jobs.items():
        paths = maps(model, mod)
        sources = [str(p.relative_to(D)) if p else None for p in paths]
        if kind != "vfx" or any(paths[1:]):
            if sources != report[stem]["sources"]:
                raise ValueError(f"Unexpected source change for {stem}")
            continue
        sizes = material(stem, kind, paths)
        report[stem] = dict(sources=sources, sizes=sizes)
        alpha = decode(paths[0]).getchannel("A")
        if not alpha.getextrema()[1]:
            raise ValueError(f"Empty HD mask for {stem}")
        mask = alpha.point(lambda x: int(x * .94))
        with Image.open(PNG / (stem + "_e.png")) as png:
            if ImageChops.difference(mask.resize(png.size), png).getbbox():
                raise ValueError(f"Energy mask mismatch for {stem}")
        updated[stem] = dict(texture=sources[0], alpha=alpha.getextrema(), uvTriangles=check_uv(stem, model))
    compress(updated)
    for stem in updated:
        for layer, fmt in dict(c=99, n=83, r=80, e=80).items():
            data = (TEX / f"{stem}_{layer}.dds").read_bytes()
            h,w = struct.unpack_from("<II", data, 12)
            assert [w,h] == report[stem]["sizes"][layer]
            assert data[:4] == b"DDS " and struct.unpack_from("<I",data,128)[0] == fmt
            assert struct.unpack_from("<I",data,28)[0] == max(w,h).bit_length()
            expected = 148
            for _ in range(max(w,h).bit_length()):
                expected += ((w+3)//4)*((h+3)//4)*(8 if fmt == 80 else 16)
                w,h = max(1,w//2),max(1,h//2)
            if len(data) != expected:
                raise ValueError(f"Incomplete DDS chain {stem} {layer}")
    dump(OUT / "textures.json", {s:report[s] for s in jobs})
    dump(OUT / "hd_vfx.json", updated)
    print(len(updated), "HD materials verified,", len(jobs), "active models")


if __name__ == "__main__":
    refresh()
