"""Grade Rat Swarm TRELLIS albedo into arcane energy plasma (UV-locked).

Keeps the rodent mesh UVs from the GLB bake, remaps to cyan/violet energy,
blends a Cursor seamless plasma sample for filament detail, derives normal/
rough, texconv + clone mat.

  python ArcaneConduit/tools/author_ratswarm_tex.py
  python ArcaneConduit/tools/author_ratswarm_tex.py --job fx_ratswarm --stem fx_ratswarm
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import sys
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
sys.path.insert(0, str(ROOT / "SFMAG" / "tools"))
sys.path.insert(0, str(ROOT / "ArcaneConduit" / "tools"))

from sd_client import derive_normal  # noqa: E402
from texture_pipeline import convert_pngs  # noqa: E402
from weapon_assets import extract_pbr, write_mat  # noqa: E402

JOBS = ROOT / "SFMAG" / "dist" / "jobs"
TEX_DEST = ROOT / "Data" / "Textures" / "ArcaneConduit"
ASSETS = Path(
    str(sfpaths.location("cursor_assets"))
)

# Energy plasma palette (sRGB 0-1).
DEEP = (0.06, 0.03, 0.16)
MID = (0.12, 0.48, 0.82)
HOT = (0.72, 0.94, 1.0)
VEIN = (0.58, 0.28, 0.98)


def _lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def _lerp3(a, b, t):
    return tuple(_lerp(a[i], b[i], t) for i in range(3))


def _clamp01(x: float) -> float:
    return 0.0 if x < 0.0 else 1.0 if x > 1.0 else x


def _grade(color_src: Path, size: int, cursor: Path | None, mix: float) -> Path:
    from PIL import Image

    src = Image.open(color_src).convert("RGB").resize((size, size), Image.LANCZOS)
    px = list(src.getdata())
    out = []
    for r, g, b in px:
        rf, gf, bf = r / 255.0, g / 255.0, b / 255.0
        luma = 0.2126 * rf + 0.7152 * gf + 0.0722 * bf
        # Cool/blue bias in the bake becomes hot cores; warm darks stay deep.
        cool = _clamp01((bf - rf) * 1.4 + 0.35)
        core = _clamp01((luma - 0.42) * 2.8) ** 1.35
        vein = _clamp01(abs(gf - rf) * 2.2 + cool * 0.35) ** 1.2
        rgb = _lerp3(DEEP, MID, _clamp01(luma * 1.35 + cool * 0.25))
        rgb = _lerp3(rgb, VEIN, vein * 0.55)
        rgb = _lerp3(rgb, HOT, core * 0.85)
        # Lift so Conduit 1LayerStandard reads as emissive via bright albedo.
        gain = 1.15 + 0.55 * core
        rgb = tuple(_clamp01(c * gain) for c in rgb)
        out.append(tuple(int(c * 255) for c in rgb))

    graded = Image.new("RGB", (size, size))
    graded.putdata(out)

    if cursor and cursor.is_file() and mix > 0.0:
        cur = Image.open(cursor).convert("RGB").resize((size, size), Image.LANCZOS)
        gpx = list(graded.getdata())
        cpx = list(cur.getdata())
        blended = []
        for (r, g, b), (cr, cg, cb) in zip(gpx, cpx):
            luma = (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255.0
            w = mix * (0.55 + 0.45 * (1.0 - abs(luma - 0.55) * 1.4))
            w = _clamp01(w)
            blended.append(
                (
                    int(r * (1.0 - w) + cr * w),
                    int(g * (1.0 - w) + cg * w),
                    int(b * (1.0 - w) + cb * w),
                )
            )
        graded.putdata(blended)

    dest = color_src.with_name(color_src.name.replace("_color.png", "_color.png"))
    # Overwrite the bake color in place (UV-locked).
    graded.save(color_src)
    return color_src


def _energy_rough(color: Path, rough: Path) -> None:
    from PIL import Image

    gray = Image.open(color).convert("L")
    # Bright cores = glossier (darker rough). Deep = slightly more matte.
    pixels = [
        max(28, min(180, int(160 - (p - 40) * 0.55))) for p in gray.getdata()
    ]
    Image.frombytes("L", gray.size, bytes(pixels)).save(rough)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--job", default="proj_ratswarm")
    ap.add_argument("--stem", default=None)
    ap.add_argument("--size", type=int, default=1024)
    ap.add_argument(
        "--cursor",
        type=Path,
        default=ASSETS / "proj_ratswarm_energy_albedo.png",
    )
    ap.add_argument("--mix", type=float, default=0.48)
    args = ap.parse_args()
    stem = args.stem or args.job
    job = JOBS / args.job
    glb = job / "input" / "model.glb"
    if not glb.is_file():
        glb = job / "prep" / "model_prep.glb"
    if not glb.is_file():
        print(f"no GLB in {job}", file=sys.stderr)
        return 1

    tex_dir = job / "input" / "textures"
    maps = extract_pbr(glb, tex_dir, stem)
    print(f"extracted {glb.name}")
    _grade(maps["color"], args.size, args.cursor, args.mix)
    print(f"graded energy albedo -> {maps['color']}")
    _energy_rough(maps["color"], maps["rough"])
    derive_normal(maps["color"], maps["normal"], strength=2.0)
    print(f"normal/rough refreshed")

    TEX_DEST.mkdir(parents=True, exist_ok=True)
    result = convert_pngs(tex_dir, TEX_DEST, resize=args.size, strict=False)
    if not result.get("ok"):
        print(result, file=sys.stderr)
        return 1
    mat = write_mat(stem)
    print(f"dds {result['converted']} -> {TEX_DEST}")
    print(f"mat  {mat}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
