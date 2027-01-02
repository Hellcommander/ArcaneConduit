"""Build and verify the Chaos Anchorage gas giant asset.

Place the TRELLIS.2 GLB at Build/ChaosAnchorageStar/Trellis/ChaosStar-raw.glb.
Prepare the cleaned GLB in Blender with chaos_star_model.py -- --prepare.
Run this script with "textures", export in Blender, then run "verify".
"""
from __future__ import annotations

import argparse
import json
import re
import struct
import subprocess
import sys
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
import sfpaths
from material_links import Nif, material_id

BUILD = ROOT / "Build/ChaosAnchorageStar/Trellis"
STAGE = BUILD / "Data"
NIF = "Meshes/ArcaneConduit/ChaosAnchorage/ChaosGasGiant.nif"
MATERIALS = {"Corona": 96}


def material_path(name):
    return f"Materials/ArcaneConduit/ChaosAnchorage/{name}.mat"


def texture_path(name):
    return f"Textures/ArcaneConduit/ChaosAnchorage/{name}_color.dds"


def make_material(template, name, intensity):
    path = material_path(name)
    doc = template.replace("BrightWhite01_Opaque", f"Emberveil_{name}")
    for index, res_id in enumerate(dict.fromkeys(re.findall(r'"ID"\s*:\s*"(res:[^"]+)"', template))):
        # Only replace local objects. Other resource references are inherited.
        if not any(o.get("ID") == res_id for o in json.loads(template)["Objects"]):
            continue
        salt = zlib.crc32(f"{path.lower()}:{index}".encode())
        doc = doc.replace(res_id, f"res:{salt:08X}:" + res_id.split(":", 2)[2])
    doc = json.loads(doc)
    doc["Filename"] = path.replace("/", "\\")
    texture = ("Data/" + texture_path(name)).replace("/", "\\")
    for obj in doc["Objects"]:
        for comp in obj.get("Components", ()):
            kind = comp["Type"]
            if kind == "BSMaterial::EmissiveSettingsComponent":
                comp["Data"]["Settings"]["Data"]["LuminousEmittance"] = str(intensity)
            if kind == "BSMaterial::TextureReplacement" and comp["Index"] == 0:
                comp["Type"] = "BSMaterial::MRTextureFile"
                comp["Data"] = {"FileName": texture}
    doc["Summary"]["Layer1"]["Textures"]["Albedo"].update(File=texture, UseReplacement=False)
    dest = STAGE / path
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_text(json.dumps(doc, indent=2), encoding="utf-8")


def restore_reference_detail(glb, baked_color, reference):
    """Wrap the cloudy reference around the cleaned mesh's UV atlas."""
    import numpy as np
    import trimesh
    from PIL import Image
    from scipy.ndimage import distance_transform_edt, map_coordinates

    mesh = trimesh.load(glb, force="mesh", process=False)
    texture = np.array(Image.open(baked_color).convert("RGB"), dtype=np.float32)
    height, width = texture.shape[:2]
    art = Image.open(reference).convert("RGBA")
    left, top, right, bottom = art.getchannel("A").point(lambda a: 255 if a >= 224 else 0).getbbox()
    source = np.array(art, dtype=np.float32)
    uv = mesh.visual.uv * (width, -height) + (0, height)
    positions = mesh.vertices - mesh.bounds.mean(axis=0)
    positions /= np.maximum(np.abs(positions).max(axis=0), 1e-6)
    atlas = np.zeros((height, width, 3), dtype=np.float32)
    painted = np.zeros((height, width), dtype=bool)

    for face in mesh.faces:
        a, b, c = uv[face]
        x0, y0 = np.maximum(0, np.floor(np.min((a, b, c), axis=0)).astype(int))
        x1, y1 = np.minimum((width, height), np.ceil(np.max((a, b, c), axis=0)).astype(int))
        dx, dy = b - a
        ex, ey = c - a
        area = dx*ey - dy*ex
        if abs(area) < 1e-8 or x0 >= x1 or y0 >= y1:
            continue
        y, x = np.mgrid[y0:y1, x0:x1]
        px, py = x + .5 - a[0], y + .5 - a[1]
        u = (px*ey - py*ex)/area
        v = (py*dx - px*dy)/area
        inside = (u >= 0) & (v >= 0) & (u+v <= 1)
        atlas[y[inside], x[inside]] = ((1-u-v)[inside, None]*positions[face[0]]
                                      + u[inside, None]*positions[face[1]]
                                      + v[inside, None]*positions[face[2]])
        painted[y[inside], x[inside]] = True
    if not painted.any():
        raise ValueError("TRELLIS atlas has no usable UV coverage")

    # Blend four directions around the rotation axis so every side shows
    # cloudy weather. Keeping the same vertical axis preserves the belts.
    x, y, z = atlas[painted].T
    accum = np.zeros((len(x), 3), dtype=np.float32)
    total = np.zeros(len(x), dtype=np.float32)
    for side, facing in ((x, z), (-z, x), (-x, -z), (z, -x)):
        scale = np.maximum(1, np.hypot(side, y))
        proj_x = (right + left)/2 + side/scale * (right-left)*.445
        proj_y = (bottom + top)/2 - y/scale * (bottom-top)*.445
        sample = np.stack([map_coordinates(source[..., i], (proj_y, proj_x), order=1)
                           for i in range(4)], axis=-1)
        weight = (.025 + np.maximum(0, facing))**6 * sample[:, 3]/255
        accum += sample[:, :3] * weight[:, None]
        total += weight
    if np.any(total <= 0):
        raise ValueError("Cloud reference fails to cover the projected globe")
    texture[painted] = accum / total[:, None]

    # Pad refined islands to keep the small mip levels from showing UV seams.
    distance, nearest = distance_transform_edt(~painted, return_indices=True)
    margin = (distance > 0) & (distance <= 5)
    texture[margin] = texture[nearest[0][margin], nearest[1][margin]]
    Image.fromarray(np.clip(texture, 0, 255).astype("uint8")).save(baked_color)

def make_textures():
    from weapon_assets import extract_pbr

    art = BUILD / "Textures"
    glb = BUILD / "ChaosGiant-clean.glb"
    with zipfile.ZipFile(ROOT / "Tools/ContentResources.zip") as archive:
        template = archive.read("Materials/Effects/Emissives/BrightWhite01_Opaque.mat").decode()
    for name, intensity in MATERIALS.items():
        png = extract_pbr(glb, art, name)["color"]
        restore_reference_detail(glb, png, BUILD / "Emberveil-cloud-reference.png")
        out = (STAGE / texture_path(name)).parent
        out.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(sfpaths.location("texconv")), "-nogpu", "-y", "-f", "BC7_UNORM_SRGB",
                        "-m", "0", "-o", str(out), str(png)], check=True)
        make_material(template, name, intensity)

def verify_bundle():
    nif = Nif((STAGE / NIF).read_bytes())
    material_paths = {material_path(name).replace("/", "\\") for name in MATERIALS}
    assert set(nif.materials()) == material_paths
    offset = nif.blocks_at
    shape_names, material_keys = set(), set()
    for type_index, size in zip(nif.type_index, nif.sizes):
        block_type = nif.types[type_index]
        if block_type == "BSGeometry":
            shape_names.add(nif.strings[struct.unpack_from("<I", nif.data, offset)[0]])
        if block_type == "NiIntegerExtraData":
            name, key = struct.unpack_from("<II", nif.data, offset)
            if nif.strings[name] == "MaterialID":
                material_keys.add(key)
        offset += size
    assert shape_names == set(MATERIALS)
    assert material_keys == {material_id(path) for path in material_paths}
    refs = set(re.findall(rb"[0-9a-f]{20}\\[0-9a-f]{20}", nif.data))
    assert len(refs) == len(MATERIALS)
    for ref in refs:
        assert (STAGE / "geometries" / (ref.decode() + ".mesh")).stat().st_size > 0
    for name in MATERIALS:
        assert (STAGE / material_path(name)).is_file()
        dds = (STAGE / texture_path(name)).read_bytes()
        assert dds[:4] == b"DDS "
        height, width = struct.unpack_from("<II", dds, 12)
        assert struct.unpack_from("<I", dds, 28)[0] == max(width, height).bit_length()

    print(f"Verified {STAGE / NIF}, {len(refs)} geometry reference(s), and all materials and mipmaps.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("textures", "verify"))
    args = parser.parse_args()
    if args.action == "textures":
        make_textures()
    else:
        verify_bundle()
