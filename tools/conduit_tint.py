"""Per-school glow on the Conduit itself, instead of an effect shader on the whole player.

2026-12-07: the [ConduitVisuals] tint played the school's EFSH on the player, and an
EFSH covers the whole actor: the character looked like thermal vision. The user chose
per-school copies: every glowing part of the gun gets one hidden copy per school, the
same mesh with a material whose emission is that school's colour. ConduitVisuals shows
the copy of the docked spell's school and hides the rest (the plain geometry_0, blue,
is the default for a school without a row here).

The glow is the emissivity block conduit_weapon.py add_glow() puts in weap_conduit.mat
(albedo above the clip threshold emits); only its tint changes per school.

    python conduit_tint.py --plan
    python conduit_tint.py --stage      # materials + part NIFs + Main.ba2 entry swap, staged

Add a school: one row in SCHOOLS, rerun --stage, install. Nothing in the plugin changes.

Part NIFs: each geometry_0 BSGeometry is copied as "Tint_<School>" (hidden), with its own
MaterialID NiIntegerExtraData (offset 8 of the geometry block) and its own
BSLightingShaderProperty named with the tinted material path (offset 120). Read from the
installed loose NIF (as exported), written to the stage; the archive copy gets the
exporter stand-in hidden like every packed model (nif_proxy.hide_proxy).
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(ROOT), str(HERE), str(ROOT / "SFMAG" / "tools")]
import sfpaths  # noqa: E402
from material_links import material_id  # noqa: E402
from nif_collision import NifFile, Node  # noqa: E402

B = chr(92)
MAT_DIR = "Materials" + B + "ArcaneConduit" + B
BASE_MAT = "weap_conduit"
PARTS = ["weap_conduit", "weap_conduit_grip", "weap_conduit_cell", "weap_conduit_mag",
         "weap_conduit_weave", "weap_conduit_barrel"]
ARCHIVE = "ArcaneConduit - Main.ba2"
GEO_MATID_AT = 8      # BSGeometry: extra-data ref (the MaterialID block)
GEO_SHADER_AT = 120   # BSGeometry: BSLightingShaderProperty ref
GEO_FLAGS_AT = 16     # NiAVObject flags; bit 0 = hidden

# Emission colour per school (linear 0..1). The 20 schools in [Spells] on 2026-12-07.
SCHOOLS: dict[str, tuple[float, float, float]] = {
    "Abyssal": (0.40, 0.06, 0.55),
    "Atmospherics": (0.70, 0.90, 1.00),
    "Bindings": (0.85, 0.60, 0.20),
    "Celestial": (1.00, 0.93, 0.60),
    "Clockwork": (0.90, 0.68, 0.28),
    "Cryonics": (0.40, 0.85, 1.00),
    "Entropy": (0.55, 0.75, 0.15),
    "Gravitics": (0.35, 0.20, 0.90),
    "Hydromancy": (0.10, 0.55, 1.00),
    "Illumination": (1.00, 1.00, 0.85),
    "Kinetics": (1.00, 0.55, 0.20),
    "Osmotics": (0.20, 0.85, 0.60),
    "Phasics": (0.75, 0.40, 1.00),
    "Photonics": (1.00, 0.95, 0.30),
    "Pyrolysis": (1.00, 0.30, 0.05),
    "Runics": (0.20, 0.90, 0.90),
    "Synthetics": (0.20, 1.00, 0.50),
    "Tactics": (0.90, 0.20, 0.25),
    "Vitalics": (0.30, 1.00, 0.30),
    "Voltaics": (0.55, 0.75, 1.00),
}


def tint_mat_name(school: str) -> str:
    return f"{BASE_MAT}_tint_{school.lower()}"


def make_material(base: dict, school: str, rgb: tuple[float, float, float]) -> dict | None:
    """The base material with its emission tinted, its own file name and its own resource IDs."""
    name = tint_mat_name(school)
    text = json.dumps(base)
    # Fresh resource IDs per file (kept from the A/B tool): identical res: IDs in two loose
    # materials would be one object to the material database.
    ids = [o["ID"] for o in base["Objects"] if isinstance(o.get("ID"), str) and o["ID"].startswith("res:")]
    for i, old in enumerate(ids):
        parts = old.split(":")
        text = text.replace(old, f"res:{zlib.crc32(name.encode() + bytes([i])) & 0xFFFFFFFF:08X}:{parts[2]}:{parts[3]}")
    doc = json.loads(text)
    doc["Filename"] = ("MATERIALS" + B + "ArcaneConduit" + B + name + ".mat")
    root = next((o for o in doc["Objects"] if "ID" not in o), None)
    block = next((c for c in (root or {}).get("Components", []) if c.get("Type") == "BSMaterial::LayeredEmissivityComponent"), None)
    if block is None:
        return None
    tint = block["Data"]["FirstLayerTint"]["Data"]["Value"]["Data"]
    tint.update({k: f"{v:.2f}" for k, v in zip("xyz", rgb)})
    for comp in root["Components"]:
        if comp.get("Type") == "BSComponentDB::CTName":
            comp["Data"]["Name"] = name
    return doc


def add_copies(data: bytes) -> tuple[bytes, int]:
    """The part NIF with one hidden Tint_<School> copy of geometry_0 per school."""
    nif = NifFile(data)
    if any(s.startswith("Tint_") for s in nif.strings):
        raise SystemExit("this NIF already has Tint_ copies: start from the exported one")
    geo_i = next(i for i, (t, b) in enumerate(nif.blocks)
                 if t == "BSGeometry" and nif.strings[struct.unpack_from("<i", b, 0)[0]] == "geometry_0")
    geo = bytes(nif.blocks[geo_i][1])
    old_id = struct.unpack_from("<i", geo, GEO_MATID_AT)[0]
    old_sh = struct.unpack_from("<i", geo, GEO_SHADER_AT)[0]
    if nif.blocks[old_id][0] != "NiIntegerExtraData" or nif.blocks[old_sh][0] != "BSLightingShaderProperty":
        raise SystemExit(f"geometry_0 layout not as expected ({nif.blocks[old_id][0]}, {nif.blocks[old_sh][0]})")
    shader = bytes(nif.blocks[old_sh][1])
    root = Node.parse(nif.blocks[0][1])
    for school in SCHOOLS:
        path = MAT_DIR + tint_mat_name(school) + ".mat"
        mid = len(nif.blocks)
        nif.blocks.append(("NiIntegerExtraData", bytearray(struct.pack("<iI", nif.string("MaterialID"), material_id(path)))))
        sh = bytearray(shader)
        struct.pack_into("<i", sh, 0, nif.string(path))
        sid = len(nif.blocks)
        nif.blocks.append(("BSLightingShaderProperty", sh))
        g = bytearray(geo)
        struct.pack_into("<i", g, 0, nif.string(f"Tint_{school}"))
        struct.pack_into("<i", g, GEO_MATID_AT, mid)
        struct.pack_into("<i", g, GEO_SHADER_AT, sid)
        struct.pack_into("<I", g, GEO_FLAGS_AT, struct.unpack_from("<I", g, GEO_FLAGS_AT)[0] | 1)
        root.children.append(len(nif.blocks))
        nif.blocks.append(("BSGeometry", g))
    nif.blocks[0] = (nif.blocks[0][0], root.encode())
    return nif.encode(), len(SCHOOLS)


def swap_into_archive(new: dict[str, bytes]) -> Path:
    """The installed Main.ba2 with only these entries replaced (appended + record repointed)."""
    import ba2
    from nif_proxy import hide_proxy

    src = sfpaths.DATA / ARCHIVE
    staged = sfpaths.STAGE / ARCHIVE
    if staged.is_file() and staged.read_bytes() != src.read_bytes():
        raise SystemExit(f"{staged} differs from the installed archive (another change is pending): not overwriting")
    idx = {x[1].lower().replace(B, "/"): x for x in ba2.iter_names(src)}
    out = bytearray(src.read_bytes())
    hsz = ba2.header_size(struct.unpack_from("<I", out, 4)[0])
    for key, data in new.items():
        if key not in idx:
            raise SystemExit(f"{key} is not in {src.name}")
        data, _ = hide_proxy(data)
        rec = hsz + 36 * idx[key][0]
        off = len(out)
        out += data
        struct.pack_into("<QII", out, rec + 16, off, 0, len(data))
        new[key] = data
    staged.parent.mkdir(parents=True, exist_ok=True)
    staged.write_bytes(bytes(out))
    chk = {x[1].lower().replace(B, "/"): x for x in ba2.iter_names(staged)}
    for key, data in new.items():
        assert ba2.extract_one(staged, *chk[key][2:5]) == data
    return staged


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    args = ap.parse_args()
    if not (args.plan or args.stage):
        raise SystemExit("pick --plan or --stage")

    base = json.loads((sfpaths.DATA / "Materials" / "ArcaneConduit" / f"{BASE_MAT}.mat").read_bytes().decode("utf-8-sig"))
    mats = {s: make_material(base, s, rgb) for s, rgb in SCHOOLS.items()}
    if any(m is None for m in mats.values()):
        raise SystemExit(f"{BASE_MAT}.mat has no emissivity block (run conduit_weapon.py textures first)")
    nifs: dict[str, bytes] = {}
    for part in PARTS:
        src = sfpaths.DATA / "Meshes" / "ArcaneConduit" / f"{part}.nif"
        nifs[part], n = add_copies(src.read_bytes())
        print(f"  {part}.nif: {n} tint copies, {len(src.read_bytes())} -> {len(nifs[part])} bytes")
    print(f"{len(mats)} school materials, {len(nifs)} parts")
    if not args.stage:
        return 0
    mat_out = sfpaths.STAGE / "Materials" / "ArcaneConduit"
    mat_out.mkdir(parents=True, exist_ok=True)
    for school, doc in mats.items():
        (mat_out / f"{tint_mat_name(school)}.mat").write_text(json.dumps(doc, indent="\t"), encoding="utf-8")
    # Only the archive copies load (loose NIFs of this mod do not); the loose NIFs in Data
    # stay as exported, which is what this tool reads, so no loose NIF is staged.
    staged = swap_into_archive({f"meshes/arcaneconduit/{p}.nif": d for p, d in nifs.items()})
    only = " ".join(f"--only Materials/ArcaneConduit/{tint_mat_name(s)}.mat" for s in SCHOOLS)
    print(f"staged {len(mats)} materials and {staged.name} ({len(nifs)} part NIFs swapped in)\n"
          f"install: python Tools/install_build.py {only} --only \"{ARCHIVE}\" --apply")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
