"""Clone fx_lightning_orb.mat -> proj_electricorb.mat (+ optional fx alias).

Electric Orb is a hanging trigger capacitor, not Ball Lightning.
One mesh (proj_electricorb); FLP crack=/detach releases charge — no husk nif.
TRELLIS: run_fx_batch.py run --id proj_electricorb only.

  python ArcaneConduit/tools/clone_electricorb_mat.py
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
import shutil
import zlib
from pathlib import Path

DATA = sfpaths.DATA
TEMPLATE = DATA / "Materials" / "ArcaneConduit" / "fx_lightning_orb.mat"
TOKEN_OLD = "fx_lightning_orb"

TEX_CANDIDATES = [
    {
        "color": DATA / "Textures" / "ArcaneConduit" / "fx_lightning_orb_color.dds",
        "normal": DATA / "Textures" / "ArcaneConduit" / "fx_lightning_orb_normal.dds",
        "rough": DATA / "Textures" / "ArcaneConduit" / "fx_lightning_orb_rough.dds",
    },
    {
        "color": DATA / "Textures" / "ArcaneConduit" / "fx_meteorite_color.dds",
        "normal": DATA / "Textures" / "ArcaneConduit" / "fx_meteorite_normal.dds",
        "rough": DATA / "Textures" / "ArcaneConduit" / "fx_meteorite_rough.dds",
    },
]


def _walk_replace(obj, mapping: dict[str, str]):
    if isinstance(obj, dict):
        return {k: _walk_replace(v, mapping) for k, v in obj.items()}
    if isinstance(obj, list):
        return [_walk_replace(v, mapping) for v in obj]
    if isinstance(obj, str):
        return mapping.get(obj, obj)
    return obj


def clone(template: dict, stem: str) -> dict:
    local_ids: list[str] = []
    for entry in template.get("Objects", []):
        eid = entry.get("ID")
        if isinstance(eid, str) and eid.startswith("res:"):
            local_ids.append(eid)

    salt = stem.encode("utf-8")
    id_map: dict[str, str] = {}
    for i, old in enumerate(local_ids):
        parts = old.split(":")
        new_hi = zlib.crc32(salt + bytes([i])) & 0xFFFFFFFF
        id_map[old] = f"res:{new_hi:08X}:{parts[2]}:{parts[3]}" if len(parts) >= 4 else old

    cloned = _walk_replace(template, id_map)
    cloned["Filename"] = f"MATERIALS\\ArcaneConduit\\{stem}.mat"

    color = f"Data\\Textures\\ArcaneConduit\\{stem}_color.dds"
    normal = f"Data\\Textures\\ArcaneConduit\\{stem}_normal.dds"
    rough = f"Data\\Textures\\ArcaneConduit\\{stem}_rough.dds"

    summary = cloned.get("Summary", {}).get("Layer1", {}).get("Textures", {})
    if "Albedo" in summary:
        summary["Albedo"]["File"] = color
        summary["Albedo"]["UseReplacement"] = False
    if "Normal" in summary:
        summary["Normal"]["File"] = normal
        summary["Normal"]["UseReplacement"] = False
    if "Roughness" in summary:
        summary["Roughness"]["File"] = rough
        summary["Roughness"]["UseReplacement"] = False

    for entry in cloned.get("Objects", []):
        for comp in entry.get("Components", []):
            if comp.get("Type") == "BSComponentDB::CTName":
                name = comp.get("Data", {}).get("Name", "")
                comp["Data"]["Name"] = name.replace(TOKEN_OLD, stem)
            if comp.get("Type") == "BSMaterial::MRTextureFile":
                idx = comp.get("Index", 0)
                if idx == 0:
                    comp["Data"]["FileName"] = color
                elif idx == 1:
                    comp["Data"]["FileName"] = normal
                elif idx == 3:
                    comp["Data"]["FileName"] = rough
    return cloned


def pick_textures() -> dict[str, Path]:
    for pack in TEX_CANDIDATES:
        if all(p.is_file() for p in pack.values()):
            return pack
    raise SystemExit("missing lightning-orb and meteorite DDS templates")


def ensure_textures(stem: str, src: dict[str, Path]) -> None:
    tex_dir = DATA / "Textures" / "ArcaneConduit"
    tex_dir.mkdir(parents=True, exist_ok=True)
    for kind, path in src.items():
        dest = tex_dir / f"{stem}_{kind}.dds"
        if not dest.is_file() or dest.stat().st_size != path.stat().st_size:
            shutil.copy2(path, dest)
            print(f"copied {dest.name}")
        else:
            print(f"ok {dest.name}")


def main() -> int:
    if not TEMPLATE.is_file():
        raise SystemExit(f"missing template {TEMPLATE}")
    template = json.loads(TEMPLATE.read_text(encoding="utf-8"))
    src = pick_textures()
    mat_dir = DATA / "Materials" / "ArcaneConduit"
    mat_dir.mkdir(parents=True, exist_ok=True)

    for stem in ("proj_electricorb", "fx_electricorb"):
        ensure_textures(stem, src)
        doc = clone(template, stem)
        dest = mat_dir / f"{stem}.mat"
        dest.write_text(json.dumps(doc, indent=2), encoding="utf-8")
        print(f"wrote {dest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
