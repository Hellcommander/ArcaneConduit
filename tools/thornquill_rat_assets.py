"""Stage the Thornquill Rat's files into Build/Data.

Takes the job's Blender export (skeleton, skin, clips, geometry) and the GLB's
own texture atlas (those UVs are the ones the skin uses) and stages:

    Meshes/Actors/ThornquillRat/...            skeleton.nif/.rig, skin, clips
    geometries/<hash>/<hash>.mesh
    Meshes/AnimTextData/Tables/Graphs/ThornquillRat_Root.agx
    Textures/Actors/ThornquillRat/ThornquillRat_Body/*_{color,normal,rough}.dds
    Materials/Actors/ThornquillRat/ThornquillRat_Body.mat

    python ArcaneConduit/tools/thornquill_rat_assets.py

The material is a clone of the MAG 1LayerStandard one, not the Character4Layer
template the other custom creatures use (those render grey in game).
Nothing is written to Data: tools/install_build.py does that.
"""
from __future__ import annotations

import json
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path.insert(0, str(ROOT))
import sfpaths  # noqa: E402

sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
sys.path.insert(0, str(HERE))
from install_mag_assets import clone_mat  # noqa: E402
from texture_pipeline import convert_pngs  # noqa: E402
from weapon_assets import MAT_TPL, extract_pbr  # noqa: E402

ACTOR = "ThornquillRat"
STEM = "ThornquillRat_Body"
JOB = sfpaths.SFMAG_TOOLS.parent / "dist" / "jobs" / "thornquill_rat"
GRAPH_NAME = f"{ACTOR}_Root.agx"
TEX_REL = Path("Textures") / "Actors" / ACTOR / STEM
MAT_REL = Path("Materials") / "Actors" / ACTOR / f"{STEM}.mat"
DONOR_FOLDER = "Actors\\QuadrupedC\\Animations"
VANILLA_ROOT = "meshes/animtextdata/tables/graphs/creature_root.agx"
# The quill shot leaves from the crest of the back. Vanilla QuadrupedC bodies carry a
# ProjectileNode under the head; ours goes in skeleton.nif (the skin NIF has no bone
# nodes) under the back bone, PROJECTILE_RISE metres above it, so it moves with the body.
PROJECTILE_PARENT = "Spine_02"
PROJECTILE_RISE = 0.075


def vanilla_root_graph() -> bytes:
    import ba2

    arc = sfpaths.DATA / "Starfield - Animations.ba2"
    for _i, name, off, packed, unpacked in ba2.iter_names(arc, (VANILLA_ROOT,)):
        if name == VANILLA_ROOT:
            return ba2.extract_one(arc, off, packed, unpacked)
    raise SystemExit(f"{VANILLA_ROOT} not in {arc}")


def add_projectile_node(path: Path) -> list[float]:
    """Add a ProjectileNode NiNode under PROJECTILE_PARENT in skeleton.nif (in place).

    NiNode transform (after controller and flags): translation at +8, 3x3 rotation
    at +20 (applied as stored, no transpose: checked against the rig's bone heads),
    scale at +56."""
    import struct

    import numpy as np
    from nif_collision import IDENTITY_NODE, NifFile, Node

    nif = NifFile(path.read_bytes())
    names, parent = {}, {}
    for i, (t, b) in enumerate(nif.blocks):
        if t == "NiNode":
            names[i] = nif.strings[struct.unpack_from("<i", b, 0)[0]]
            for c in Node.parse(bytes(b)).children:
                parent[c] = i
    if "ProjectileNode" in names.values():
        raise SystemExit(f"{path}: already has a ProjectileNode")

    def world(i: int) -> np.ndarray:
        mid = Node.parse(bytes(nif.blocks[i][1])).middle
        m = np.eye(4)
        m[:3, :3] = np.array(struct.unpack_from("<9f", mid, 20)).reshape(3, 3) * struct.unpack_from("<f", mid, 56)[0]
        m[:3, 3] = struct.unpack_from("<3f", mid, 8)
        return world(parent[i]) @ m if i in parent else m

    host = next(i for i, nm in names.items() if nm == PROJECTILE_PARENT)
    g = world(host)
    target = g[:3, 3] + np.array([0.0, 0.0, PROJECTILE_RISE])
    local = np.linalg.inv(g) @ np.append(target, 1.0)
    keep = next((j for j, (t, b) in enumerate(nif.blocks) if t == "NiStringExtraData"
                 and nif.strings[struct.unpack_from("<i", b, 0)[0]] == "sgoKeep"), -1)
    middle = bytearray(IDENTITY_NODE[:60])
    struct.pack_into("<3f", middle, 8, *[float(x) for x in local[:3]])
    node = Node.parse(bytes(nif.blocks[host][1]))
    node.children.append(len(nif.blocks))
    nif.blocks[host] = ("NiNode", node.encode())
    extra = struct.pack("<Ii", 1, keep) if keep >= 0 else struct.pack("<I", 0)
    nif.blocks.append(("NiNode", bytearray(struct.pack("<I", nif.string("ProjectileNode")) + extra + bytes(middle)
                                           + struct.pack("<iI", -1, 0))))
    path.write_bytes(nif.encode())
    return [round(float(x), 4) for x in target]


def stage_tree(src: Path, dest: Path) -> int:
    n = 0
    for f in src.rglob("*"):
        if f.is_file():
            out = dest / f.relative_to(src)
            out.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, out)
            n += 1
    return n


def main() -> int:
    stage = sfpaths.STAGE
    export = JOB / "sgb_export"
    actor_src = export / "Meshes" / "Actors" / ACTOR
    if not (actor_src / "CharacterAssets" / "skeleton.rig").is_file():
        print(f"no export in {actor_src}: run SFMAG/tools/blender/_thornquill_rat.py fit, then export", file=sys.stderr)
        return 1

    actor_dest = stage / "Meshes" / "Actors" / ACTOR
    if actor_dest.exists():
        shutil.rmtree(actor_dest)
    n = 0
    for f in actor_src.rglob("*"):
        # The exporter leaves a second copy of the geometry beside the NIF.
        if f.is_file() and "geometries" not in f.relative_to(actor_src).parts:
            out = actor_dest / f.relative_to(actor_src)
            out.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, out)
            n += 1
    print(f"actor files  {n} -> {actor_dest}")
    at = add_projectile_node(actor_dest / "CharacterAssets" / "skeleton.nif")
    print(f"skeleton     ProjectileNode under {PROJECTILE_PARENT} at {at}")
    print(f"geometry     {stage_tree(export / 'geometries', stage / 'geometries')} -> {stage / 'geometries'}")

    # The root graph is vanilla Creature_Root.agx with the QuadrupedC folder renamed
    # to ours: anim_textdata.py reads the renamed input to pick QuadrupedC as the
    # donor of the graph data, which matches the retargeted QuadrupedC clips
    # (_thornquill_rat_retarget.py) and gives the rat QuadrupedC's behaviour graph
    # (FireSingle_Mouth1 = the quill shot). Until 2026-12-07 it was the SwimmerA one.
    graph = vanilla_root_graph()
    # The folder is named twice: once as a graph input, once as its value.
    if graph.count(DONOR_FOLDER.encode()) != 2:
        print(f"vanilla Creature_Root.agx: expected {DONOR_FOLDER} twice", file=sys.stderr)
        return 1
    graph = graph.replace(DONOR_FOLDER.encode(), f"Actors\\{ACTOR}\\Animations".encode())
    graph = graph.replace(b"Creature_Root", f"{ACTOR}_Root".encode())
    graph_dest = stage / "Meshes" / "AnimTextData" / "Tables" / "Graphs" / GRAPH_NAME
    graph_dest.parent.mkdir(parents=True, exist_ok=True)
    graph_dest.write_bytes(graph)
    print(f"graph        {graph_dest}")

    png_dir = JOB / "input" / "textures"
    extract_pbr(JOB / "input" / "model.glb", png_dir, STEM)
    tex_dest = stage / TEX_REL
    tex_dest.mkdir(parents=True, exist_ok=True)
    result = convert_pngs(png_dir, tex_dest, resize=1024, strict=False)
    if not result.get("ok"):
        print(result, file=sys.stderr)
        return 1
    print(f"textures     {result['converted']} -> {tex_dest}")

    def tex(kind: str) -> str:
        return "Data\\" + str(TEX_REL / f"{STEM}_{kind}.dds")

    doc = clone_mat(json.loads(MAT_TPL.read_text(encoding="utf-8")), f"{STEM}.mat", tex("color"), tex("normal"),
                    tex("rough"), template_token="MAG_standard_clean")
    doc["Filename"] = "MATERIALS\\" + str(MAT_REL.relative_to("Materials"))
    mat_dest = stage / MAT_REL
    mat_dest.parent.mkdir(parents=True, exist_ok=True)
    mat_dest.write_text(json.dumps(doc, indent="\t"), encoding="utf-8")
    print(f"material     {mat_dest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
