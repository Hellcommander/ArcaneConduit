"""Stage the Robo-Kitten's files into Build/Data (copy of thornquill_rat_assets.py).

Takes the job's Blender export (skeleton, skin, clips, geometry) and the GLB's
own texture atlas (those UVs are the ones the skin uses) and stages:

    Meshes/Actors/RoboKitten/...               skeleton.nif/.rig, skin, clips
    geometries/<hash>/<hash>.mesh
    Meshes/AnimTextData/Tables/Graphs/RoboKitten_Root.agx
    Textures/RoboKitten/RoboKitten_Body/*_{color,normal,rough}.dds
    Materials/Actors/RoboKitten/RoboKitten_Body.mat

    python ArcaneConduit/tools/robokitten_assets.py

Textures sit under Textures/RoboKitten, not Textures/Actors, so they go into the
companion's own "ArcaneConduit_RoboKitten - Textures.ba2"
(pack_textures.py --root RoboKitten), not ArcaneConduit's.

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

ACTOR = "RoboKitten"
STEM = "RoboKitten_Body"
JOB = sfpaths.SFMAG_TOOLS.parent / "dist" / "jobs" / "robo_kitten"
# Land graph (2026-12-07): the kitten runs QuadrupedC's behaviour graph (Creature_NonStrafing.agx), like the
# Thornquill Rat and every vanilla small quadruped. It used to borrow the Rat Swarm's SwimmerA graph; with soaring
# switched off that graph has no ground locomotion, so the kitten stood still ("moved 0.00 m") and never swung.
DONOR_FOLDER = "Actors\\QuadrupedC\\Animations"
GRAPH_NAME = f"{ACTOR}_Root.agx"
TEX_REL = Path("Textures") / ACTOR / STEM
MAT_REL = Path("Materials") / "Actors" / ACTOR / f"{STEM}.mat"
def stage_tree(src: Path, dest: Path) -> int:
    n = 0
    for f in src.rglob("*"):
        if f.is_file():
            out = dest / f.relative_to(src)
            out.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, out)
            n += 1
    return n


def vanilla_root_graph() -> bytes:
    import ba2

    arc = sfpaths.DATA / "Starfield - Animations.ba2"
    name_want = "meshes/animtextdata/tables/graphs/creature_root.agx"
    for _i, name, off, packed, unpacked in ba2.iter_names(arc, (name_want,)):
        if name == name_want:
            return ba2.extract_one(arc, off, packed, unpacked)
    raise SystemExit(f"{name_want} not in {arc}")


def main() -> int:
    stage = sfpaths.STAGE
    export = JOB / "sgb_export"
    actor_src = export / "Meshes" / "Actors" / ACTOR
    if not (actor_src / "CharacterAssets" / "skeleton.rig").is_file():
        print(f"no export in {actor_src}: run SFMAG/tools/blender/_robo_kitten.py fit, then export", file=sys.stderr)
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

    # The vanilla creature scaffold (COM hit sphere; controller + two bumper capsules; CCStability footprint
    # points), imported from QuadrupedC and fitted to the kitten; its own bones stay. The Blender export writes
    # none of it. See creature_scaffold.py (replaced creature_collision.py's Critter bodies, 2026-12-07).
    import creature_scaffold
    skel = actor_src / "CharacterAssets" / "skeleton.nif"
    data, info = creature_scaffold.build(skel.read_bytes(), head="Head")
    (actor_dest / "CharacterAssets" / "skeleton.nif").write_bytes(data)
    print(f"scaffold     {info} ({len(data)} bytes)")
    print(f"geometry     {stage_tree(export / 'geometries', stage / 'geometries')} -> {stage / 'geometries'}")

    # QuadrupedC clip names, Sneak_/Swim_ stance variants, creature furniture, .afx from QuadrupedC (kitten_quadc.py).
    import kitten_quadc
    rep = kitten_quadc.build(actor_dest / "Animations", actor_dest / "CharacterAssets" / "skeleton.rig")
    if not rep["ok"]:
        print(f"export lacks kitten clips {rep['missing']}", file=sys.stderr)
        return 1
    print(f"clips        {rep['clips']} QuadrupedC names, {rep['variants']} stance variants (sneak, swim, climb, leap), "
          f"{rep['furniture']} furniture; {rep['afx_from_quadc']} .afx from QuadrupedC, fallback {rep['afx_fallback']}")
    # Own copy of the land graph with the sneak / swim prefix switches (kitten_graph.py); the race names it.
    import kitten_graph
    own = kitten_graph.build()
    for name, blob in own.items():
        dest = stage / "Meshes" / "AnimTextData" / "Tables" / "Graphs" / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(blob)
        print(f"graph        {dest}")

    graph = vanilla_root_graph()
    # The folder is named twice: once as a graph input, once as its value.
    if graph.count(DONOR_FOLDER.encode()) != 2:
        print(f"vanilla Creature_Root.agx: expected {DONOR_FOLDER} twice", file=sys.stderr)
        return 1
    graph = graph.replace(DONOR_FOLDER.encode(), f"Actors\\{ACTOR}\\Animations".encode())
    graph = graph.replace(b"Creature_Root", f"{ACTOR}_Root".encode())
    # The root's Swap Graph node lists the subgraphs it swaps in (Ambush/Creature_Flying/Creature_NonStrafing/...).
    # Vanilla's unlisted SGNM graphs are wrappers ("Wrapped Graph" True) around a listed one (Creature_Wrapping_SwimmerA
    # wraps Creature_Flying). Our RoboKitten_NonStrafing.agx is a full graph: unlisted, the kitten's root answered
    # Speed but never iState (bot runs 2026-12-07 18:00 / 18:15), i.e. the subgraph was never swapped in.
    import re
    row = re.search(rb"<row>\s*<prop> <type>2</type> <value></value> </prop>\s*"
                    rb"<prop> <type>2</type> <value>Creature_NonStrafing\.agx</value> </prop>\s*</row>", graph)
    if not row:
        print("vanilla Creature_Root.agx: Swap Graph row for Creature_NonStrafing.agx not found", file=sys.stderr)
        return 1
    for name in own:
        if name.encode() not in graph:
            nl = b"\r\n" if b"\r\n" in graph else b"\n"
            graph = graph[:row.end()] + nl + b"\t\t" + row.group(0).replace(
                b"Creature_NonStrafing.agx", name.encode()) + graph[row.end():]
    graph_dest = stage / "Meshes" / "AnimTextData" / "Tables" / "Graphs" / GRAPH_NAME
    graph_dest.parent.mkdir(parents=True, exist_ok=True)
    graph_dest.write_bytes(graph)
    print(f"graph        {graph_dest}")

    png_dir = JOB / "input" / "textures"
    extract_pbr(JOB / "input" / "model.glb", png_dir, STEM)
    # Clean atlas (2026-12-07): the fit re-bakes colour and roughness onto one spherical UV island
    # (_robo_kitten.bake_clean_atlas) because the TRELLIS atlas of tiny islands turned to confetti in the
    # game's mips. The skin's UVs are that layout, so its bake must replace the GLB's own images.
    baked = JOB / "input" / "textures_baked"
    for kind in ("color", "rough"):
        src = baked / f"{STEM}_{kind}.png"
        if src.is_file():
            shutil.copyfile(src, png_dir / f"{STEM}_{kind}.png")
            print(f"baked        {kind} <- {src.name}")
    from PIL import Image
    # Darker metal (2026-12-07, after ChatGPT's fix of the Conduit weapon: metal mid-grey, luminance ~0.15, under a
    # 0.30 clip). At ~0.30 the kitten rendered as near-white mirror chrome in game. Scale the covered pixels to a
    # mean luminance of 0.15; saturated red accents are scaled less so the optics and seams keep their colour.
    import numpy as np
    color_png = png_dir / f"{STEM}_color.png"
    if color_png.is_file():
        img = Image.open(color_png).convert("RGB")
        a = np.asarray(img, dtype=np.float32) / 255.0
        lum = a.mean(axis=2)
        covered = lum > 0.02
        mean = float(lum[covered].mean()) if covered.any() else 0.0
        if mean > 0.16:
            k = 0.15 / mean
            sat = a.max(axis=2) - a.min(axis=2)
            keep = np.clip(sat / 0.35, 0.0, 1.0)[..., None]      # red accents: 0 = scale fully, 1 = keep
            out = a * (k + (1.0 - k) * 0.6 * keep)
            Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)).save(color_png)
            print(f"color        darkened (mean luminance {mean:.2f} -> ~0.15)")
    # Less glossy (user, 2026-12-07: "crystal" look in game): the TRELLIS roughness sits near 0.39 everywhere,
    # a polished mirror on this material. Lift it toward brushed metal: r' = 0.45 + 0.55 r (mean ~0.66).
    from PIL import Image
    rough_png = png_dir / f"{STEM}_rough.png"
    if rough_png.is_file():
        img = Image.open(rough_png)
        img.point(lambda v: int(0.45 * 255 + 0.55 * v)).save(rough_png)
        print("roughness    lifted (brushed metal)")
    tex_dest = stage / TEX_REL
    tex_dest.mkdir(parents=True, exist_ok=True)
    result = convert_pngs(png_dir, tex_dest, resize=1024, strict=False)
    if not result.get("ok"):
        print(result, file=sys.stderr)
        return 1
    print(f"textures     {result['converted']} -> {tex_dest}")
    # The extracted normal map is a Sobel pass over the TRELLIS colour atlas (island seams, mean tilt 0.25):
    # on this glossy material it draws every triangle as a tilted mirror ("crumpled foil", the conduit
    # weapon's old fault). A flat map leaves the shading to the vertex normals (SFMAG/tools/flat_normal_maps.py).
    from flat_normal_maps import flat_dds  # noqa: E402
    (tex_dest / f"{STEM}_normal.dds").write_bytes(flat_dds())
    print("normal map   flat (no albedo-derived foil)")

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
