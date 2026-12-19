"""Check the active D2R HD index, rig bindings and generated GLB reports."""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "d2_native"))
from source import AC, ROOT, D, assets, maps
from hd_references import inventory
from import_arendeth_d2 import selected


def check():
    pool = AC / "assets/ArendethD2"
    assert not selected(Path("dev/legacy/old.png"))
    assert not selected(Path("dev/bodies/old.glb"))
    assert selected(Path("dev/art/emblem/hailstorm.png"))
    manifest = json.loads((pool / "manifest.json").read_bytes())
    assert all(selected(Path(p).relative_to(Path(p).parts[0])) for p in manifest["sha256"])
    hd = inventory(D)
    assert hd == json.loads((pool / manifest["hdReferences"]).read_bytes())
    rows = {(mod, r["model"]): r for mod, group in hd.items() for r in group}
    jobs = assets()
    assert len(rows) == len(jobs)
    textures = set()
    for path, kind, mod in jobs.values():
        row = rows[mod, path.relative_to(D / mod).as_posix()]
        for tex in maps(path, mod):
            if tex:
                assert tex.is_file() and tex.suffix == ".texture" and tex.is_relative_to(D / mod / "hd")
                textures.add(tex)
        if kind != "character":
            continue
        assert row["lods"] and row["skeleton"] and row["animations"]
        if row["name"] == "rc_armed_zr1":
            assert row["skeleton"].endswith("/rc_armed/skeleton/rc_armed.skeleton")
        if "--exports" in sys.argv:
            out = ROOT / "Build/D2HD/Converted"
            report = json.loads((out / (row["name"] + ".json")).read_bytes())
            assert report["rigOwner"] == Path(row["skeleton"]).parent.parent.name
            assert report["albedo"] == maps(path, mod)[0].name
            assert report["clips"] and report["joints"] > 0
            assert len(report["lods"]) == len(row["lods"])
            for key in report["lods"]:
                assert (out / (key + ".glb")).stat().st_size > 0
    print(len(rows), "HD models,", len(textures), "HD texture references verified")


if __name__ == "__main__":
    check()
