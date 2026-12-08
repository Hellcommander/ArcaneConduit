"""Bake TRELLIS GLB textures into Starfield materials for Conduit weapon NIFs.

Pulls the albedo + metallic-roughness atlas out of a job's model.glb (those
UVs are what the kitbashed mesh actually uses), derives a normal, converts
DDS, and clones the MAG 1LayerStandard material onto ArcaneConduit paths.

  python tools/weapon_assets.py bake --job weap_conduit
  python tools/weapon_assets.py bake --job weap_conduit_barrel --stem weap_conduit_barrel
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str((sfpaths.GAME_ROOT / r"SFMAG\tools")))

from install_mag_assets import clone_mat  # noqa: E402
from sd_client import derive_normal  # noqa: E402
from texture_pipeline import convert_pngs  # noqa: E402

ROOT = sfpaths.GAME_ROOT
DATA = ROOT / "Data"
JOBS = ROOT / "SFMAG" / "dist" / "jobs"
MAT_TPL = sfpaths.resolve_data("Materials/SFMAG/MAG_standard_clean.mat")
# Outputs are staged; tools/install_build.py is the only tool that writes Data.
MAT_DEST = sfpaths.STAGE / "Materials" / "ArcaneConduit"
TEX_DEST = sfpaths.STAGE / "Textures" / "ArcaneConduit"


def _glb_chunks(data: bytes) -> tuple[dict, bytes]:
    json_len = struct.unpack_from("<I", data, 12)[0]
    gltf = json.loads(data[20 : 20 + json_len])
    bin_off = 20 + json_len
    if bin_off + 8 > len(data):
        raise ValueError("GLB has no BIN chunk")
    bin_len = struct.unpack_from("<I", data, bin_off)[0]
    blob = data[bin_off + 8 : bin_off + 8 + bin_len]
    return gltf, blob


def _image_bytes(gltf: dict, blob: bytes, image_index: int) -> bytes:
    img = gltf["images"][image_index]
    view = gltf["bufferViews"][img["bufferView"]]
    start = int(view.get("byteOffset", 0))
    return blob[start : start + int(view["byteLength"])]


def extract_pbr(glb: Path, out_dir: Path, stem: str) -> dict:
    """Write <stem>_color.png and <stem>_rough.png from the GLB atlases."""
    from PIL import Image
    import io

    gltf, blob = _glb_chunks(glb.read_bytes())
    mats = gltf.get("materials") or []
    if not mats:
        raise ValueError(f"{glb} has no materials")
    pbr = mats[0].get("pbrMetallicRoughness") or {}
    textures = gltf.get("textures") or []

    def source(tex_key: str) -> int | None:
        block = pbr.get(tex_key) or mats[0].get(tex_key)
        if not block:
            return None
        tex = textures[int(block["index"])]
        return int(tex["source"])

    color_idx = source("baseColorTexture")
    mr_idx = source("metallicRoughnessTexture")
    if color_idx is None:
        raise ValueError(f"{glb} has no baseColorTexture")

    out_dir.mkdir(parents=True, exist_ok=True)
    color_path = out_dir / f"{stem}_color.png"
    Image.open(io.BytesIO(_image_bytes(gltf, blob, color_idx))).convert("RGB").save(color_path)

    rough_path = out_dir / f"{stem}_rough.png"
    if mr_idx is not None:
        mr = Image.open(io.BytesIO(_image_bytes(gltf, blob, mr_idx))).convert("RGB")
        # glTF packs roughness in G, metallic in B.
        mr.getchannel("G").save(rough_path)
    else:
        # Metal-ish fallback: mid grey, slightly glossier in the darks.
        gray = Image.open(color_path).convert("L")
        pixels = bytes(max(40, min(210, int(180 - (p - 128) * 0.35))) for p in gray.getdata())
        Image.frombytes("L", gray.size, pixels).save(rough_path)

    normal_path = out_dir / f"{stem}_normal.png"
    derive_normal(color_path, normal_path, strength=1.8)
    return {"color": color_path, "rough": rough_path, "normal": normal_path}


def write_mat(stem: str) -> Path:
    tpl = json.loads(MAT_TPL.read_text(encoding="utf-8"))
    name = f"{stem}.mat"
    tex = lambda kind: f"Data\\Textures\\ArcaneConduit\\{stem}_{kind}.dds"
    doc = clone_mat(
        tpl,
        name,
        tex("color"),
        tex("normal"),
        tex("rough"),
        template_token="MAG_standard_clean",
    )
    doc["Filename"] = f"MATERIALS\\ArcaneConduit\\{stem}.mat"
    MAT_DEST.mkdir(parents=True, exist_ok=True)
    dest = MAT_DEST / name
    dest.write_text(json.dumps(doc, indent="\t"), encoding="utf-8")
    return dest


def bake(job_name: str, stem: str | None) -> int:
    job = JOBS / job_name
    glb = job / "input" / "model.glb"
    if not glb.is_file():
        glb = job / "prep" / "model_prep.glb"
    if not glb.is_file():
        print(f"no GLB in {job}", file=sys.stderr)
        return 1
    stem = stem or job_name
    png_dir = job / "input" / "textures"
    maps = extract_pbr(glb, png_dir, stem)
    print(f"extracted {glb.name} -> {png_dir}")
    for kind, path in maps.items():
        print(f"  {kind:7} {path.name}  {path.stat().st_size} bytes")

    TEX_DEST.mkdir(parents=True, exist_ok=True)
    result = convert_pngs(png_dir, TEX_DEST, resize=1024, strict=False)
    if not result.get("ok"):
        print(result, file=sys.stderr)
        return 1
    print(f"dds {result['converted']} -> {TEX_DEST}")

    mat = write_mat(stem)
    print(f"mat  {mat}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="command", required=True)
    p = sub.add_parser("bake")
    p.add_argument("--job", required=True)
    p.add_argument("--stem", default=None)
    args = ap.parse_args()
    if args.command == "bake":
        return bake(args.job, args.stem)
    return 2


if __name__ == "__main__":
    sys.exit(main())
