"""Find and repair broken model -> material -> texture links.

Three faults this covers (found 2026-12-04 by scanning Meshes\\ArcaneConduit):

* 389 effect models carry the exporter's default material path
  (Materials\\SFMAG\\fx_default.mat, a file that never existed) although a
  material named after the model sits in Materials\\ArcaneConduit. repoint()
  rewrites the path inside the NIF; anim_textdata.py calls it on the copy it
  packs, so the loose files in Data stay untouched.
* About 30 older effect models have no material of their own. --stage
  authors Materials\\SFMAG\\fx_default.mat (plain matte grey) so they resolve.
* The Rift level pieces name Materials\\ArcaneConduit\\Rift\\<Level>.mat, which
  was never authored. --stage builds a tiling rock set per level from the
  level's palette (world-space UVs, 1 tile = 4 m) and the .mat for it.

* Every material cloned from our template said "use a constant for
  metalness" without giving the constant; the engine's default is 1, so the
  model rendered as chrome. --stage writes the constant (0) into every such
  material of the mod; install_mag_assets.clone_mat now does it for new ones.

A NIF stores the material twice: the path in the header string table and
"MaterialID", a NiIntegerExtraData holding CRC-32 (start value 0, no final
inversion) of the lower-case backslash path. Both are rewritten.

    python material_links.py --plan
    python material_links.py --stage     # then install, then pack_textures.py
"""
from __future__ import annotations

import argparse
import json
import struct
import subprocess
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

sys.path.insert(0, str(sfpaths.GAME_ROOT / "SFMAG" / "tools"))
from install_mag_assets import explicit_metalness  # noqa: E402

BS = chr(92)
MODEL_ROOT = "ArcaneConduit"
OWN_MATERIALS = f"Materials{BS}ArcaneConduit{BS}"
DEFAULT_MAT = f"Materials{BS}SFMAG{BS}fx_default.mat"
# Shared stand-ins the exporters write when no material is passed. A model on
# one of these has no look of its own (flat grey), and projectile_default's
# textures sit in Textures\SFMAG, which no archive carries.
PLACEHOLDER_MATS = {DEFAULT_MAT.lower(), f"materials{BS}sfmag{BS}projectile_default.mat"}
JOBS = sfpaths.GAME_ROOT / "SFMAG" / "dist" / "jobs"
# Material folders written by our own tools. Materials\Actors holds clones of
# vanilla creature materials as well; only the exporter's own layout (constants
# in slots 2, 4 and 19) is touched there.
METAL_ROOTS = ("ArcaneConduit", "SFMAG", "MSBombs", "Actors")
TEMPLATE_MAT = "hull_scSpaceShark"          # a plain 3-texture 1LayerStandard material of ours
RIFT_BUILD = sfpaths.GAME_ROOT / "Build" / "RiftLevels"
TEXTURE_SIZE = 1024
# Levels whose manifest carries no palette.
FALLBACK_PALETTE = {"surface1": [112, 116, 124, 255], "surface2": [58, 60, 68, 255], "rock_tint": [150, 152, 160, 255]}


def material_id(path: str) -> int:
    return (zlib.crc32(path.lower().replace("/", BS).encode("ascii"), 0xFFFFFFFF) ^ 0xFFFFFFFF) & 0xFFFFFFFF


class Nif:
    """Just enough of the header to read and replace strings."""

    def __init__(self, data: bytes) -> None:
        self.data = data
        o = data.index(b"\n") + 1 + 4 + 1 + 4      # version line, version, endian, user version
        blocks, bs_version = struct.unpack_from("<II", data, o)
        o += 8
        o += 1 + data[o]                               # author
        if bs_version > 130:
            o += 4
        o += 1 + data[o]                               # process script
        o += 1 + data[o]                               # export script
        (types,) = struct.unpack_from("<H", data, o)
        o += 2
        self.types = []
        for _ in range(types):
            (n,) = struct.unpack_from("<I", data, o)
            self.types.append(data[o + 4:o + 4 + n].decode("latin1"))
            o += 4 + n
        self.type_index = struct.unpack_from(f"<{blocks}H", data, o)
        o += 2 * blocks
        self.sizes = struct.unpack_from(f"<{blocks}I", data, o)
        o += 4 * blocks
        self.strings_at = o
        count, _longest = struct.unpack_from("<II", data, o)
        o += 8
        self.strings = []
        for _ in range(count):
            (n,) = struct.unpack_from("<I", data, o)
            self.strings.append(data[o + 4:o + 4 + n].decode("latin1"))
            o += 4 + n
        self.strings_end = o
        (groups,) = struct.unpack_from("<I", data, o)
        self.blocks_at = o + 4 + 4 * groups

    def materials(self) -> list[str]:
        return [s for s in self.strings if s.lower().endswith(".mat")]

    def with_material(self, old: str, new: str) -> bytes:
        strings = [new if s == old else s for s in self.strings]
        table = struct.pack("<II", len(strings), max(len(s) for s in strings))
        for s in strings:
            raw = s.encode("latin1")
            table += struct.pack("<I", len(raw)) + raw
        body = bytearray(self.data[self.strings_end:])
        old_id, new_id = struct.pack("<I", material_id(old)), struct.pack("<I", material_id(new))
        o = self.blocks_at - self.strings_end
        for index, size in zip(self.type_index, self.sizes):
            if self.types[index] == "NiIntegerExtraData" and size == 8 and body[o + 4:o + 8] == old_id:
                body[o + 4:o + 8] = new_id
            o += size
        return self.data[:self.strings_at] + table + bytes(body)


def _mat_exists(path: str) -> bool:
    rel = Path(*path.replace("/", BS).split(BS))
    return (sfpaths.DATA / rel).is_file() or (sfpaths.STAGE / rel).is_file()


def _placeholder(path: str) -> bool:
    """A path that should give way to the model's own material: the exporter's default, or a dead one."""
    return path.lower() in PLACEHOLDER_MATS or not _mat_exists(path)


def repoint(data: bytes, stem: str) -> tuple[bytes, str | None]:
    """The NIF with a dead material path swapped for the model's own material.

    Returns (data, None) when nothing needed changing or no own material exists.
    """
    nif = Nif(data)
    own = f"{OWN_MATERIALS}{stem}.mat"
    changed = None
    for path in nif.materials():
        if _placeholder(path) and path.lower() != own.lower() and _mat_exists(own):
            data = Nif(data).with_material(path, own)
            changed = own
    return data, changed


def archived_names() -> set[str]:
    """Lower-case backslash names of every file in every archive in Data and Build/Data.

    The game takes this mod's models and textures from archives only, so a
    texture that is merely loose counts as missing.
    """
    names: set[str] = set()
    for folder in (sfpaths.DATA, sfpaths.STAGE):
        for arc in folder.glob("*.ba2"):
            with open(arc, "rb") as fh:
                head = fh.read(24)
                if head[:4] != b"BTDX":
                    continue
                (count,) = struct.unpack_from("<I", head, 12)
                (offset,) = struct.unpack_from("<Q", head, 16)
                fh.seek(offset)
                table = fh.read()
            o = 0
            for _ in range(count):
                if o + 2 > len(table):
                    break
                (n,) = struct.unpack_from("<H", table, o)
                names.add(table[o + 2:o + 2 + n].decode("latin1").lower().replace("/", BS))
                o += 2 + n
    return names


def job_glb(stem: str) -> Path | None:
    """The GLB a model was exported from (its UVs are the model's), if the job is still on disk."""
    for sub in ("prep/model_prep.glb", "input/model.glb"):
        glb = JOBS / stem / sub
        if glb.is_file():
            return glb
    return None


def scan() -> dict[str, list[tuple[str, str]]]:
    out: dict[str, list[tuple[str, str]]] = {"repointable": [], "bakeable": [], "placeholder": [], "dead": [],
                                             "no texture": [], "texture not archived": []}
    seen: set[str] = set()
    archived = archived_names()
    for f in sorted((sfpaths.DATA / "Meshes" / MODEL_ROOT).rglob("*.nif")):
        for path in Nif(f.read_bytes()).materials():
            own = f"{OWN_MATERIALS}{f.stem}.mat"
            if _placeholder(path) and path.lower() != own.lower() and _mat_exists(own):
                out["repointable"].append((f.name, path))
                seen.add(own.lower())
            elif path.lower() in PLACEHOLDER_MATS:
                out["bakeable" if job_glb(f.stem) else "placeholder"].append((f.stem, path))
            elif _mat_exists(path):
                seen.add(path.lower())
            else:
                out["dead"].append((f.name, path))
    for path in sorted(seen):
        rel = Path(*path.split(BS))
        src = sfpaths.STAGE / rel if (sfpaths.STAGE / rel).is_file() else sfpaths.DATA / rel
        doc = json.loads(src.read_bytes().decode("utf-8-sig"))
        for obj in doc.get("Objects", []):
            for comp in obj.get("Components", []):
                name = comp.get("Data", {}).get("FileName", "") if comp.get("Type") == "BSMaterial::MRTextureFile" else ""
                if not name:
                    continue
                parts = [p for p in name.replace("/", BS).split(BS) if p]
                parts = parts[1:] if parts[0].lower() == "data" else parts
                if BS * 2 in name:
                    out["no texture"].append((path, name + "  (doubled backslashes)"))
                elif not ((sfpaths.DATA / Path(*parts)).is_file() or (sfpaths.STAGE / Path(*parts)).is_file()):
                    out["no texture"].append((path, name))
                elif BS.join(parts).lower() not in archived:
                    out["texture not archived"].append((path, name))
    return out


def _derive_normal(src: Path, dest: Path, strength: float = 2.5) -> None:
    """sd_client.derive_normal (Sobel on the colour map's luminance) in numpy: seconds instead of a minute."""
    import numpy as np
    from PIL import Image

    g = np.pad(np.asarray(Image.open(src).convert("L"), dtype=np.float64) / 255.0, 1, mode="edge")
    gx = (g[:-2, 2:] + 2 * g[1:-1, 2:] + g[2:, 2:]) - (g[:-2, :-2] + 2 * g[1:-1, :-2] + g[2:, :-2])
    gy = (g[2:, :-2] + 2 * g[2:, 1:-1] + g[2:, 2:]) - (g[:-2, :-2] + 2 * g[:-2, 1:-1] + g[:-2, 2:])
    n = np.stack([-gx * strength, -gy * strength, np.ones_like(gx)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    Image.fromarray(((n * 0.5 + 0.5) * 255).astype("uint8"), "RGB").save(dest)


def bake_from_job(stem: str) -> bool:
    """Stage colour, normal and roughness DDS plus <stem>.mat from the model's job GLB."""
    import weapon_assets
    from texture_pipeline import convert_pngs

    glb = job_glb(stem)
    if glb is None:
        return False
    if (weapon_assets.MAT_DEST / f"{stem}.mat").is_file() and (weapon_assets.TEX_DEST / f"{stem}_color.dds").is_file():
        return True                                    # staged by an earlier run
    weapon_assets.derive_normal = _derive_normal
    png_dir = JOBS / stem / "input" / "textures"
    try:
        weapon_assets.extract_pbr(glb, png_dir, stem)
    except ValueError as exc:
        print(f"  {stem}: {exc}")
        return False
    result = convert_pngs(png_dir, weapon_assets.TEX_DEST, resize=1024, strict=False)
    if not result.get("ok"):
        print(f"  {stem}: {result}")
        return False
    weapon_assets.write_mat(stem)
    print(f"  baked {stem} from {glb.parent.name}/{glb.name}")
    return True


def fix_doubled_backslashes() -> int:
    """Stage every own material whose paths were JSON-escaped twice (the game cannot resolve them)."""
    count = 0
    for installed in (sfpaths.DATA / "Materials" / "ArcaneConduit").rglob("*.mat"):
        rel = installed.relative_to(sfpaths.DATA)
        src = sfpaths.STAGE / rel if (sfpaths.STAGE / rel).is_file() else installed
        text = src.read_bytes().decode("utf-8-sig")
        if BS * 4 not in text:
            continue
        while BS * 4 in text:
            text = text.replace(BS * 4, BS * 2)
        json.loads(text)
        dest = sfpaths.STAGE / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(text, encoding="utf-8")
        count += 1
    return count


# --- authoring -------------------------------------------------------------

def _rock(seed: int, palette: dict, flat: bool = False):
    """Tiling colour, normal and roughness images (PIL) for a rock-like surface."""
    import numpy as np
    from PIL import Image

    n = TEXTURE_SIZE
    rng = np.random.default_rng(seed)
    fy = np.fft.fftfreq(n)[:, None] * n
    fx = np.fft.fftfreq(n)[None, :] * n
    radius = np.hypot(fx, fy)
    radius[0, 0] = 1.0

    def noise(power: float, low_cut: float = 0.0) -> "np.ndarray":
        spectrum = np.fft.fft2(rng.standard_normal((n, n))) / radius ** power
        spectrum[radius < low_cut] = 0
        field = np.fft.ifft2(spectrum).real
        return (field - field.min()) / (field.max() - field.min())

    if flat:
        height = noise(1.2, 8.0) * 0.15
        shade = np.full((n, n), 0.5) + (noise(1.0, 16.0) - 0.5) * 0.08
    else:
        height = noise(1.7) * 0.75 + noise(1.0, 12.0) * 0.25
        shade = np.clip(noise(1.4) * 0.8 + noise(0.8, 24.0) * 0.4 - 0.1, 0, 1)
    dark = np.array(palette.get("surface2", FALLBACK_PALETTE["surface2"])[:3], float)
    light = np.array(palette.get("surface1", FALLBACK_PALETTE["surface1"])[:3], float)
    tint = np.array(palette.get("rock_tint", FALLBACK_PALETTE["rock_tint"])[:3], float)
    colour = dark + (light - dark) * shade[..., None]
    ridge = np.clip((height - 0.72) * 4, 0, 1)[..., None]
    colour = colour + (tint - colour) * ridge * 0.6
    dx = np.roll(height, -1, 1) - np.roll(height, 1, 1)
    dy = np.roll(height, -1, 0) - np.roll(height, 1, 0)
    strength = 6.0 if flat else 40.0
    nz = 1.0 / np.sqrt((dx * strength) ** 2 + (dy * strength) ** 2 + 1)
    normal = np.stack([-dx * strength * nz * 0.5 + 0.5, -dy * strength * nz * 0.5 + 0.5, nz * 0.5 + 0.5], -1)
    rough = np.clip(0.82 - height * 0.25, 0.4, 1.0)
    as8 = lambda a: np.clip(a if a.max() > 1.5 else a * 255, 0, 255).astype("uint8")  # noqa: E731
    return (Image.fromarray(as8(colour), "RGB"), Image.fromarray(as8(normal), "RGB"), Image.fromarray(as8(rough), "L"))


def _to_dds(pngs: dict[str, Path], out: Path) -> None:
    texconv = sfpaths.location("texconv")
    # Creation Engine 2: colour BC7 sRGB, normal BC5 signed, roughness BC4.
    for kind, fmt in (("color", "BC7_UNORM_SRGB"), ("normal", "BC5_SNORM"), ("rough", "BC4_UNORM")):
        cmd = [str(texconv), "-y", "-nologo", "-f", fmt, "-dx10", "-o", str(out)]
        if kind == "color":
            cmd.append("-srgb")
        subprocess.run(cmd + [str(pngs[kind])], check=True, capture_output=True)


def _clone_material(stem: str, mat_rel: str, tex_rel: str) -> dict:
    template_path = sfpaths.DATA / "Materials" / "ArcaneConduit" / f"{TEMPLATE_MAT}.mat"
    template = json.loads(template_path.read_bytes().decode("utf-8-sig"))
    ids = [o["ID"] for o in template["Objects"] if str(o.get("ID", "")).startswith("res:")]
    id_map = {}
    for i, old in enumerate(ids):
        parts = old.split(":")
        id_map[old] = f"res:{zlib.crc32(mat_rel.lower().encode() + bytes([i])) & 0xFFFFFFFF:08X}:{parts[2]}:{parts[3]}"
    files = {0: f"Data{BS}{tex_rel}_color.dds", 1: f"Data{BS}{tex_rel}_normal.dds", 3: f"Data{BS}{tex_rel}_rough.dds"}

    def walk(node):
        if isinstance(node, dict):
            return {k: walk(v) for k, v in node.items()}
        if isinstance(node, list):
            return [walk(v) for v in node]
        if isinstance(node, str):
            return id_map.get(node, node.replace(TEMPLATE_MAT, stem) if node.startswith(TEMPLATE_MAT) else node)
        return node

    doc = walk(template)
    doc["Filename"] = mat_rel.upper().replace(stem.upper() + ".MAT", stem + ".mat")
    for obj in doc["Objects"]:
        for comp in obj.get("Components", []):
            if comp.get("Type") == "BSMaterial::MRTextureFile" and comp.get("Index") in files:
                comp["Data"]["FileName"] = files[comp["Index"]]
    slots = doc.get("Summary", {}).get("Layer1", {}).get("Textures", {})
    for slot, index in (("Albedo", 0), ("Normal", 1), ("Roughness", 3)):
        if slot in slots:
            slots[slot]["File"] = files[index]
    return doc


def author(stem: str, mat_rel: str, tex_rel: str, seed: int, palette: dict, flat: bool = False) -> None:
    tex_dir = (sfpaths.STAGE / Path(*tex_rel.split(BS))).parent
    tex_dir.mkdir(parents=True, exist_ok=True)
    pngs = {}
    for kind, image in zip(("color", "normal", "rough"), _rock(seed, palette, flat)):
        pngs[kind] = tex_dir / f"{Path(*tex_rel.split(BS)).name}_{kind}.png"
        image.save(pngs[kind])
    _to_dds(pngs, tex_dir)
    for p in pngs.values():
        p.unlink()
    dest = sfpaths.STAGE / Path(*mat_rel.split(BS))
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_text(json.dumps(_clone_material(stem, mat_rel, tex_rel), indent="\t"), encoding="utf-8")
    print(f"  staged {mat_rel}")


def stage(report: dict) -> None:
    print(f"  doubled backslashes fixed in {fix_doubled_backslashes()} material(s)")
    # Models with no material of their own, and materials whose textures were never made.
    stems = {stem for stem, _path in report["bakeable"]}
    stems |= {Path(mat.split(BS)[-1]).stem for mat, name in report["no texture"] if "doubled" not in name}
    baked = sum(bake_from_job(stem) for stem in sorted(stems))
    print(f"  {baked} of {len(stems)} material(s) baked from job GLBs")
    wanted = {path for _name, path in report["dead"]}
    for path in sorted(wanted):
        parts = path.split(BS)
        stem = Path(parts[-1]).stem
        if path.lower() == DEFAULT_MAT.lower():
            grey = {"surface1": [150, 150, 150, 255], "surface2": [120, 120, 120, 255], "rock_tint": [150, 150, 150, 255]}
            # Under Textures\ArcaneConduit so pack_textures.py picks it up.
            author(stem, path, f"Textures{BS}ArcaneConduit{BS}{stem}", 1, grey, flat=True)
        elif len(parts) == 4 and parts[2].lower() == "rift":
            manifest = RIFT_BUILD / stem / "manifest.json"
            level = json.loads(manifest.read_text(encoding="utf-8")) if manifest.is_file() else {}
            author(stem, path, f"Textures{BS}ArcaneConduit{BS}Rift{BS}{stem}",
                   int(level.get("seed", zlib.crc32(stem.encode()))) & 0x7FFFFFFF, level.get("palette") or {})
        else:
            print(f"  no rule to author {path}")


def stage_metalness() -> int:
    """Stage every material whose metalness constant has no value, with the value written."""
    count = 0
    for root in METAL_ROOTS:
        for installed in (sfpaths.DATA / "Materials" / root).rglob("*.mat"):
            rel = installed.relative_to(sfpaths.DATA)
            src = sfpaths.STAGE / rel if (sfpaths.STAGE / rel).is_file() else installed
            try:
                doc = json.loads(src.read_bytes().decode("utf-8-sig"))
            except ValueError:
                print(f"  unreadable: {rel}")
                continue
            slots = {c.get("Index") for o in doc.get("Objects", []) for c in o.get("Components", [])
                     if c.get("Type") == "BSMaterial::TextureReplacement"}
            if root == "Actors" and not {2, 4, 19} <= slots:
                continue
            if explicit_metalness(doc):
                dest = sfpaths.STAGE / rel
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_text(json.dumps(doc, indent="	"), encoding="utf-8")
                count += 1
    return count


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true", help="report broken links; write nothing")
    ap.add_argument("--stage", action="store_true", help="author the missing materials into Build/Data")
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")
    report = scan()
    for kind, rows in report.items():
        print(f"{kind}: {len(rows)}")
        for target in sorted({r[1] for r in rows})[:8]:
            print(f"    {target}  ({sum(1 for r in rows if r[1] == target)})")
    if args.stage:
        stage(report)
        print(f"  metalness constant written into {stage_metalness()} material(s)")
        print("install (game closed): python tools/install_build.py --apply, then pack_textures.py --stage and anim_textdata.py --stage")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
