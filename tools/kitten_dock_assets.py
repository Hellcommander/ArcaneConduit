"""Add the Kitten Dock charging pod to an installable Robo-Kitten set (Claude, 2026-12-10).

The pod model is ChatGPT's: the user's Designer concept with the cat and room removed, TRELLIS for the base
mesh, then SFMAG/dist/jobs/kitten_dock/fit/fit.py (clear canopy cut out, padded cushion, light guides, inner
liner) -> fit/export/KittenDock.nif + geometries. This tool turns that export into game files and puts them in
a copy of a packed set (robokitten_candidate_pack.py layout: <root>/Mod):

    1. textures    the shell's colour map with the TRELLIS bake speckles removed, constant roughness, flat
                   normals; cushion and light textures (small constants)
    2. materials   PodShell, PodCushion (1LayerStandard clones), KittenDock_Lens (emissive, as the kitten's glow)
    3. collision   one convex body: the pedestal up to the cushion, so the dock can be activated and the kitten
                   stands at pad height. The dome has none (the kitten is moved inside it).
    4. set         NIF + meshes into "ArcaneConduit_RoboKitten - Main.ba2", loose materials, textures loose and
                   in the Textures archive, and the dock record's model path in the plugin

    python ArcaneConduit/tools/kitten_dock_assets.py --base <set root with Mod/> --root Build/RoboKitten-Dock

Nothing is written to Data or Build/Data: install with robokitten_candidate_install.py --root <root> --data-apply.
"""
from __future__ import annotations

import argparse
import json
import math
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(HERE), str(ROOT / "SFMAG" / "tools"), str(ROOT)]
import sfpaths  # noqa: E402

JOB = sfpaths.SFMAG_TOOLS.parent / "dist" / "jobs" / "kitten_dock"
ARCHIVE = "ArcaneConduit_RoboKitten - Main.ba2"
PLUGIN = "ArcaneConduit_RoboKitten.esm"
DOCK_EDID = "Arc_Acti_KittenDock"
PEARL_LOW, PEARL_HIGH = 196, 236          # shell map brightness band
LENS_EXPOSURE, LENS_EMITTANCE = "2.000000", "12.000000"
MODEL = r"Actors\RoboKitten\Dock\KittenDock.nif"          # relative to Meshes
TEX_REL = Path("Textures") / "RoboKitten" / "Dock"
MAT_REL = Path("Materials") / "Actors" / "RoboKitten"
PAD_HEIGHT = 0.579          # metres: where the kitten's origin sits when napping flush on the cushion (fit check)
BASE_RADII = (1.05, 0.90)   # collision footprint of the pedestal, metres (x, y)


def clean_speckles(src: Path, dst: Path) -> float:
    """TRELLIS baked black blotches onto surfaces its views did not see. Where a pixel is much darker than its
    neighbourhood and the neighbourhood is bright, take the neighbourhood's colour. Large dark areas (the
    badge recess, the slots, the base inset) have a dark neighbourhood and are kept. Returns the share changed."""
    import numpy as np
    from PIL import Image, ImageFilter

    img = Image.open(src).convert("RGB")
    small = img.resize((img.width // 4, img.height // 4), Image.BOX).filter(ImageFilter.MedianFilter(15))
    med = small.resize(img.size, Image.BILINEAR)
    a = np.asarray(img, dtype=np.float32) / 255.0
    m = np.asarray(med, dtype=np.float32) / 255.0
    lum, mlum = a.mean(axis=2), m.mean(axis=2)
    mask = (mlum > 0.35) & (lum < 0.62 * mlum)
    grown = np.asarray(Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(7))
                       .filter(ImageFilter.GaussianBlur(2)), dtype=np.float32)[..., None] / 255.0
    out = a * (1.0 - grown) + m * grown
    Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)).save(dst)
    return float(mask.mean())


def to_dds(png: Path, dest: Path, fmt: str, srgb: bool) -> None:
    texconv = sfpaths.location("texconv")
    dest.mkdir(parents=True, exist_ok=True)
    done = subprocess.run([str(texconv), "-y", "-nologo", "-f", fmt, *(["-srgb"] if srgb else []), "-dx10", "-o", str(dest),
                           str(png)], capture_output=True, text=True, check=False)
    if done.returncode or not (dest / (png.stem + ".dds")).is_file():
        raise RuntimeError(f"texconv failed for {png.name}: {done.stdout}{done.stderr}")


def solid(path: Path, rgb: tuple[int, int, int], size: int = 16) -> Path:
    from PIL import Image

    Image.new("RGB", (size, size), rgb).save(path)
    return path


def pearl(png: Path) -> None:
    """Make the shell map one pearl white with only faint shading (2026-12-11; user: "its texture back is broken").
    The TRELLIS bake put a yellow-labelled port and dark smears on the pod's back, and its atlas is thousands of
    small islands, so painting single spots out is not practical. The map loses its colour, and its brightness is
    squeezed into a narrow light band: panel lines stay as a hint, stains and labels go."""
    from PIL import Image, ImageFilter

    im = Image.open(png).convert("RGBA")
    grey = im.convert("L").filter(ImageFilter.GaussianBlur(2))
    band = grey.point(lambda v: PEARL_LOW + (PEARL_HIGH - PEARL_LOW) * v // 255)
    tint = Image.merge("RGB", (band.point(lambda v: v * 245 // 255), band.point(lambda v: v * 248 // 255), band))
    tint.putalpha(im.getchannel("A"))
    tint.save(png)


def build_textures(stage: Path, fit: Path) -> dict:
    from flat_normal_maps import flat_dds

    dest = stage / TEX_REL
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        share = clean_speckles(fit / "PodShell_color.png", tmp / "PodShell_color.png")
        pearl(tmp / "PodShell_color.png")
        to_dds(tmp / "PodShell_color.png", dest, "BC7_UNORM_SRGB", True)
        # Pearl shell: satin, not a mirror (a glossy bright map read as chrome on the kitten).
        to_dds(solid(tmp / "PodShell_rough.png", (140, 140, 140)), dest, "BC4_UNORM", False)
        to_dds(solid(tmp / "PodCushion_color.png", (38, 46, 66)), dest, "BC7_UNORM_SRGB", True)
        to_dds(solid(tmp / "PodCushion_rough.png", (238, 238, 238)), dest, "BC4_UNORM", False)
        to_dds(solid(tmp / "KittenDock_Lens_glow.png", (20, 176, 255)), dest, "BC7_UNORM_SRGB", True)
    for stem in ("PodShell", "PodCushion"):
        (dest / f"{stem}_normal.dds").write_bytes(flat_dds())
    return {"speckle_share": share, "files": sorted(p.name for p in dest.iterdir())}


def build_materials(stage: Path, like_mat: Path) -> list[str]:
    from install_mag_assets import clone_mat
    from weapon_assets import MAT_TPL

    import robokitten_candidate_assets as cand

    def tex(name: str) -> str:
        return "Data\\" + str(TEX_REL / name)

    out = stage / MAT_REL
    out.mkdir(parents=True, exist_ok=True)
    template = json.loads(MAT_TPL.read_text(encoding="utf-8"))
    for stem in ("PodShell", "PodCushion"):
        doc = clone_mat(template, f"{stem}.mat", tex(f"{stem}_color.dds"), tex(f"{stem}_normal.dds"), tex(f"{stem}_rough.dds"),
                        template_token="MAG_standard_clean")
        doc["Filename"] = "MATERIALS\\Actors\\RoboKitten\\" + f"{stem}.mat"
        (out / f"{stem}.mat").write_text(json.dumps(doc, indent="\t"), encoding="utf-8")
    body = json.loads(like_mat.read_text(encoding="utf-8-sig"))
    like = next(o["ID"] for o in body["Objects"] if str(o.get("ID", "")).startswith("res:"))
    doc = cand.glow_material("KittenDock_Lens", tex("KittenDock_Lens_glow.dds"), like)
    # The kitten's eye strength (6 / 150) on the pod's large lenses washed its whole front out to white
    # (bot run 2026-12-11 00:29). The lenses are many times the eyes' area: far less per pixel.
    for obj in doc["Objects"]:
        for c in obj.get("Components", []):
            if c["Type"] == "BSMaterial::EmissiveSettingsComponent":
                c["Data"]["Settings"]["Data"].update(ExposureOffset=LENS_EXPOSURE, LuminousEmittance=LENS_EMITTANCE)
    doc["Filename"] = "MATERIALS\\Actors\\RoboKitten\\KittenDock_Lens.mat"
    (out / "KittenDock_Lens.mat").write_text(json.dumps(doc, indent="\t"), encoding="utf-8")
    return sorted(p.name for p in out.glob("*.mat") if p.stem in ("PodShell", "PodCushion", "KittenDock_Lens"))


def scale_dock_mesh(blob: bytes, scale: float) -> bytes:
    """The pod was fitted to the 0.95 m kitten (kitten_gaits.WORLD_SCALE 2.8). For another body size the same
    model is shrunk the way kitten_size.py shrinks the body: the .mesh position scale and the meshlet bounds."""
    import kitten_size

    held = kitten_size.S
    kitten_size.S = scale
    try:
        return kitten_size.scale_mesh(blob)[0]
    finally:
        kitten_size.S = held


def with_collision(nif_bytes: bytes, scale: float = 1.0) -> tuple[bytes, str]:
    import numpy as np

    import nif_collision as nc

    nif = nc.NifFile(nif_bytes)
    nc.strip(nif)
    if scale != 1.0:
        for i, (kind, body) in enumerate(list(nif.blocks)):
            if kind == "NiNode":
                node = nc.Node.parse(body)
                mid = bytearray(node.middle)
                struct.pack_into("<3f", mid, 8, *(v * scale for v in struct.unpack_from("<3f", mid, 8)))
                node.middle = bytes(mid)
                nif.blocks[i] = (kind, node.encode())
    radii, pad = (BASE_RADII[0] * scale, BASE_RADII[1] * scale), PAD_HEIGHT * scale
    ring = [(radii[0] * math.cos(2 * math.pi * i / 20), radii[1] * math.sin(2 * math.pi * i / 20)) for i in range(20)]
    points = np.array([(x, y, z) for z in (0.0, pad) for x, y in ring], dtype=np.float64)
    hull = nc.hull_faces(points)
    if hull is None:
        raise RuntimeError("no hull for the pedestal")
    nc.attach(nif, [nc.convex_body_blob(*hull)])
    return nif.encode(), f"1 body, {2 * radii[0]:.2f} x {2 * radii[1]:.2f} x {pad:.2f} m"


def patch_plugin(path: Path) -> str:
    import patch_record as pr

    new = MODEL.encode("latin1") + b"\0"

    def edit(sig: bytes, _form_id: int, body: bytes):
        if sig != b"ACTI":
            return None
        subs = pr._subs(body)
        edid = next((body[s + 6:e].split(b"\0", 1)[0] for tag, s, e in subs if tag == b"EDID"), b"")
        if edid.decode("latin1") != DOCK_EDID:
            return None
        for tag, s, e in subs:
            if tag == b"MODL":
                old = body[s + 6:e].split(b"\0", 1)[0].decode("latin1")
                return body[:s] + b"MODL" + struct.pack("<H", len(new)) + new + body[e:], [f"model {old} -> {MODEL}"]
        return None

    data, changed = pr.rewrite(path.read_bytes(), edit)
    if changed:
        path.write_bytes(data)
        return "; ".join(n for _edid, notes in changed for n in notes)
    return "dock model already set" if MODEL.encode("latin1") in path.read_bytes() else "DOCK RECORD NOT FOUND"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--base", type=Path, required=True, help="a packed set: the folder that holds Mod/")
    ap.add_argument("--root", type=Path, default=sfpaths.GAME_ROOT / "Build" / "RoboKitten-Dock")
    ap.add_argument("--fit", type=Path, default=JOB / "fit")
    ap.add_argument("--scale", type=float, default=1.0,
                    help="pod size relative to the fit (made for body size 2.8): body size / 2.8, e.g. 0.357 for the 0.34 m kitten")
    args = ap.parse_args()
    base, root, fit = args.base.resolve() / "Mod", args.root.resolve(), args.fit.resolve()
    data, main_stage = sfpaths.DATA.resolve(), (sfpaths.GAME_ROOT / "Build" / "Data").resolve()
    if root in (data, main_stage) or data in root.parents or main_stage in root.parents:
        print(f"refusing to build into {root}", file=sys.stderr)
        return 1
    export = fit / "export"
    nif_src = export / "KittenDock.nif"
    if not nif_src.is_file() or not (base / ARCHIVE).is_file():
        print(f"missing {nif_src} or {base / ARCHIVE}", file=sys.stderr)
        return 1
    import re

    import ba2_pack

    mod = root / "Mod"
    if mod.exists():
        shutil.rmtree(mod)
    shutil.copytree(base, mod)

    tex = build_textures(mod, fit)
    print(f"textures     {len(tex['files'])} in {TEX_REL} ({tex['speckle_share'] * 100:.1f}% of the shell map repaired)")
    body_mat = next(p for p in mod.rglob("*.mat") if p.name.lower() == "robokitten_body.mat")
    print(f"materials    {', '.join(build_materials(mod, body_mat))}")

    nif, note = with_collision(nif_src.read_bytes(), args.scale)
    keys = sorted({m.decode().replace("\\", "/") for m in re.findall(rb"[0-9a-f]{20}\\[0-9a-f]{20}", nif)})
    meshes = {}
    for key in keys:
        src = export / "geometries" / (key + ".mesh")
        if not src.is_file():
            print(f"the model names geometries/{key}.mesh, which the export does not have", file=sys.stderr)
            return 1
        meshes[f"geometries/{key}.mesh"] = src.read_bytes() if args.scale == 1.0 else scale_dock_mesh(src.read_bytes(), args.scale)
    print(f"model        {len(nif):,} bytes, {len(meshes)} meshes ({sum(map(len, meshes.values())) / 1e6:.1f} MB); collision {note}")

    arc = mod / ARCHIVE
    entries = [(k, v) for k, v in ba2_pack.read(arc)]
    have = {k.lower().replace("\\", "/") for k, _ in entries}
    nif_rel = "meshes/" + MODEL.replace("\\", "/").lower()
    entries = [(k, v) for k, v in entries if k.lower().replace("\\", "/") != nif_rel]
    entries.append((nif_rel, nif))
    for rel, blob in meshes.items():
        entries = [(k, v) for k, v in entries if k.lower().replace("\\", "/") != rel]
        entries.append((rel, blob))
        (mod / rel).parent.mkdir(parents=True, exist_ok=True)
        (mod / rel).write_bytes(blob)                       # loose too, as the body's meshes are
    ba2_pack.write(entries, arc)
    problems = ba2_pack.check(arc)
    print(f"archive      {len(entries)} members" + (f"; CHECK: {problems}" if problems else ""))

    tex_arc = mod / "ArcaneConduit_RoboKitten - Textures.ba2"
    tex_arc.unlink(missing_ok=True)
    tex_dir = next(p for p in mod.iterdir() if p.is_dir() and p.name.lower() == "textures")
    done = subprocess.run([str(sfpaths.GAME_ROOT / "Tools" / "Archive2" / "Archive2.exe"), str(tex_dir),
                           f"-c={tex_arc}", f"-r={mod}", "-f=DDS"], capture_output=True, text=True, check=False)
    if not tex_arc.is_file():
        print(f"texture archive not written ({done.returncode}): {done.stdout}{done.stderr}", file=sys.stderr)
        return 1
    print(f"textures ba2 {tex_arc.stat().st_size / 1e6:.1f} MB")

    plugin = next(p for p in mod.iterdir() if p.name.lower() == PLUGIN.lower())
    result = patch_plugin(plugin)
    print(f"plugin       {result}")
    if "NOT FOUND" in result:
        return 1
    files = [p for p in mod.rglob("*") if p.is_file()]
    print(f"set          {len(files)} files, {sum(p.stat().st_size for p in files) / 1e6:.1f} MB -> {mod}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
