"""Each Chaos Anchorage planet's own ground props: concept -> SD -> TRELLIS -> NIF.

The planets must not look like the base game (user, 2026-12-05: "planets are
meant to be unique from base game and weird; currently they are just barren
rocks"). Vanilla biome scatter was tried and removed. Each world gets a prop
set drawn from its Magi-Tech concept (OpenStarbound mod, docs/bizarrePlanets.md;
chaos_anchorage.py maps stem -> concept), generated locally:

  plan   props.json per planet (prompts, sizes, scatter role). No GPU.
  run    SD 3.5 reference + TRELLIS.2 GLB per prop under the gpu_hub job lease
         (local toolkit servers only, never hosted generators).
  sheets mesh_edit.py preview per GLB, to look at before export.

Export / material / collision / packing / records are later stages
(asset_pipeline.py export-fx, weapon_assets bake, nif_collision.py,
anim_textdata.py, a STAT + BIOM placement patch).

    python planet_props.py --planet Foldwake --plan
    python planet_props.py --planet Foldwake --run [--only foldwake_time_crystals] [--regen]

Work folder: Build/PlanetProps/<Stem>/ (props.json, <prop>/ref.png, model.glb, sheet.png)
Nothing is written into Data/.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

STYLE = ("single object, centred, full object in frame, three-quarter view, plain white background, "
         "studio lighting, hard silhouette, game prop")
NEGATIVE = ("motion blur, glow, trail, lens flare, sparks, beam, aura, smoke, background, scenery, floor, "
            "room, people, text, grass, trees, vegetation")
MESH_REL = "Meshes/ArcaneConduit/Planets"

# role: hero (rare, large, landmark), cluster (mid, groups), scatter (small, dense)
# (key, prompt, widest size m, role, target tris)
PLANETS: dict[str, dict] = {
    "Foldwake": {
        "concept": "Temporal Distortion: time runs at different rates in different regions; "
                   "zones of rapid aging and of stasis; time crystals; hot, thin air, wind-cut scarps and fissures.",
        "palette": "bleached ochre stone, amber crystal, verdigris bronze",
        "props": [
            ("time_crystal_cluster",
             "cluster of tall faceted amber crystals growing from a rock base, tiny brass clock gears trapped inside the crystals",
             3.0, "cluster", 12000),
            ("stasis_boulder",
             "large boulder caught mid-explosion, cracked open with its stone fragments frozen in place around it, connected by thin crystal threads",
             4.0, "hero", 16000),
            ("aging_pillar",
             "stone pillar split down the middle, one half freshly cut with sharp clean edges, the other half ancient, deeply eroded and crumbling",
             3.5, "cluster", 10000),
            ("hourglass_spire",
             "natural rock spire pinched in the middle like an hourglass, layered sandstone strata, amber crystal band at the waist",
             7.0, "hero", 16000),
            ("frozen_wave_rock",
             "rock formation shaped like a breaking ocean wave turned to layered stone, curling crest",
             5.0, "hero", 14000),
            ("chrono_fissure_vent",
             "ground fissure vent ringed by concentric layered sediment rings, crystal teeth along the crack",
             2.5, "cluster", 9000),
            ("petrified_clock_tree",
             "petrified tree stump with growth rings carved like a clock face, spiral bronze veins in the stone",
             3.0, "cluster", 12000),
            ("crystal_shards",
             "small scatter of broken amber crystal shards and pebbles on a flat stone",
             0.9, "scatter", 4000),
            ("ribbed_scarp_boulder",
             "wind-cut boulder with stepped terraced ledges, ochre sandstone, sharp layered steps",
             2.2, "scatter", 6000),
        ],
    },
}


def work_dir(stem: str) -> Path:
    return sfpaths.STAGE.parent / "PlanetProps" / stem


def seed_of(key: str) -> int:
    return zlib.crc32(key.encode()) % 100000


def plan(stem: str) -> dict:
    spec = PLANETS[stem]
    props = []
    for key, brief, size, role, tris in spec["props"]:
        k = f"{stem}_{key}".lower()
        props.append({
            "stem": k, "label": key, "role": role, "size_m": size, "anchor": "base", "target_tris": tris,
            "prompt": f"{brief}, {spec['palette']}, {STYLE}",
            "negative": NEGATIVE, "seed": seed_of(k), "ref_wh": [640, 640], "trellis_resolution": 512,
            "ref": f"{k}/ref.png", "glb": f"{k}/model.glb", "sheet": f"{k}/sheet.png",
            "nif": f"{MESH_REL}/{stem}/{k}.nif",
        })
    out = {"planet": stem, "concept": spec["concept"], "props": props}
    d = work_dir(stem)
    d.mkdir(parents=True, exist_ok=True)
    (d / "props.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    print(f"== {stem}: {len(props)} props planned -> {d / 'props.json'}")
    return out


def run(stem: str, only: str | None, regen: bool, gpu_wait: float | None) -> bool:
    p = plan(stem)
    d = work_dir(stem)
    sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
    import aamt_bridge  # noqa: PLC0415

    if aamt_bridge._ensure_path() is None:  # noqa: SLF001
        print("!! shared AI toolkit not found (sfpaths aamt_shared)")
        return False
    from gpu_hub import hold_gpu_job, release_gpu_job  # noqa: PLC0415

    # The SD server caps itself at ~83% of the VRAM free at load (9.1 GB on the
    # 2080 Ti) and model_cpu_offload then moves the whole T5-XXL (~9.5 GB fp16)
    # onto the card to encode a prompt: every request was CUDA OOM, even 512^2
    # at 4 steps (2026-12-05). CLIP-only fits; prompts are cut at 77 tokens, so
    # each prompt leads with its subject. The server inherits this env var.
    import os  # noqa: PLC0415
    os.environ.setdefault("SD_SKIP_T5", "1")
    todo = [x for x in p["props"] if only in (None, x["stem"], x["label"])]
    print(f"== {stem}: waiting for the GPU job lease ({len(todo)} props)")
    hold_gpu_job(f"planet_props.py {stem}", timeout=gpu_wait)
    ok = True
    try:
        refs = [x for x in todo if regen or not (d / x["ref"]).is_file()]
        if refs:
            up = aamt_bridge.ensure("image")
            if not up.get("ok"):
                print(f"!! SD start failed: {up.get('error')}")
                return False
            for x in refs:
                dest = d / x["ref"]
                dest.parent.mkdir(parents=True, exist_ok=True)
                # A server left resident (or freshly started) can be out of VRAM on
                # the 11 GB card: restart it and retry once, as the SFMAG batches do.
                # We hold the job lease, so nobody else is using it.
                for attempt in (1, 2, 3):
                    try:
                        aamt_bridge.make_image(x["prompt"], dest, seed=x["seed"], negative_prompt=x["negative"],
                                               width=x["ref_wh"][0], height=x["ref_wh"][1], steps=20, timeout=1500)
                        break
                    except Exception as exc:  # noqa: BLE001
                        print(f"!! SD attempt {attempt} for {x['stem']}: {str(exc)[:160]}", flush=True)
                        aamt_bridge.stop_image()
                        if attempt == 3 or not aamt_bridge.ensure("image").get("ok"):
                            ok = False
                            break
                if dest.is_file():
                    print(f"   ref {dest}", flush=True)
            aamt_bridge.stop_image()
        tool = sfpaths.location("aamt_shared") / "mesh_edit.py"
        for x in todo:
            ref, glb = d / x["ref"], d / x["glb"]
            if glb.is_file() and not regen:
                continue
            if not ref.is_file():
                ok = False
                continue
            aamt_bridge.make_mesh(ref, glb, resolution=x["trellis_resolution"], seed=x["seed"])
            print(f"   glb {glb}", flush=True)
            subprocess.run([sys.executable, str(tool), "preview", str(glb), str(d / x["sheet"])], timeout=600)
    finally:
        aamt_bridge.stop_mesh()
        release_gpu_job()
    done = sum(1 for x in p["props"] if (d / x["glb"]).is_file())
    print(f"   {done}/{len(p['props'])} GLBs in {d}")
    return ok


TOOLS = sfpaths.GAME_ROOT / "SFMAG" / "tools"
JOBS = sfpaths.GAME_ROOT / "SFMAG" / "dist" / "jobs"
MAT_REL = "Materials/ArcaneConduit/Planets"
TEX_REL = "Textures/ArcaneConduit/Planets"


def _py(script: str, *args: str) -> int:
    print(f"   $ {script} {' '.join(args)}", flush=True)
    return subprocess.run([sys.executable, str(TOOLS / script), *args], cwd=str(sfpaths.GAME_ROOT)).returncode


def _bake(x: dict, job: Path) -> bool:
    """GLB PBR -> PNG -> DDS (stage) + cloned .mat, same as the interior prop batches.

    The normal map is flat: weapon_assets derives one from the albedo, and on
    TRELLIS atlases (one-triangle islands) that tilts every island its own way
    and the surface renders as crumpled mirror foil (2026-12-05 notes).
    Metalness is written explicitly 0 by clone_mat (an empty slot reads as chrome).
    """
    from PIL import Image  # noqa: PLC0415

    sys.path[:0] = [str(HERE), str(TOOLS)]
    import pipeline_config  # noqa: PLC0415
    import texture_pipeline  # noqa: PLC0415
    import weapon_assets  # noqa: PLC0415
    from install_mag_assets import clone_mat  # noqa: PLC0415

    if not hasattr(texture_pipeline, "pipeline_config"):
        texture_pipeline.pipeline_config = pipeline_config
    stem = x["stem"]
    png_dir = job / "input" / "textures"
    if png_dir.is_dir():
        import shutil  # noqa: PLC0415
        shutil.rmtree(png_dir)
    maps = weapon_assets.extract_pbr(job / "input" / "model.glb", png_dir, stem)
    size = Image.open(maps["color"]).size
    Image.new("RGB", size, (128, 128, 255)).save(maps["normal"])
    tex_stage = sfpaths.STAGE / TEX_REL
    tex_stage.mkdir(parents=True, exist_ok=True)
    res = texture_pipeline.convert_pngs(png_dir, tex_stage, resize=1024, strict=False)
    if not res.get("ok"):
        print(f"!! texconv failed {stem}: {res}")
        return False
    tpl = json.loads(weapon_assets.MAT_TPL.read_text(encoding="utf-8"))
    tex = lambda kind: f"Data\\Textures\\ArcaneConduit\\Planets\\{stem}_{kind}.dds"  # noqa: E731
    doc = clone_mat(tpl, f"{stem}.mat", tex("color"), tex("normal"), tex("rough"), template_token="MAG_standard_clean")
    doc["Filename"] = f"MATERIALS\\ArcaneConduit\\Planets\\{stem}.mat"
    mat_dir = sfpaths.STAGE / MAT_REL
    mat_dir.mkdir(parents=True, exist_ok=True)
    (mat_dir / f"{stem}.mat").write_text(json.dumps(doc, indent="\t"), encoding="utf-8")
    return True


def build(stem: str, only: str | None) -> bool:
    """GLB -> asset_pipeline job -> prep -> export -> bake -> export with .mat -> validate -> install (stage)."""
    import shutil  # noqa: PLC0415

    p = json.loads((work_dir(stem) / "props.json").read_text(encoding="utf-8"))
    folder = f"Meshes/ArcaneConduit/Planets/{stem}"
    ok_all = True
    for x in p["props"]:
        if only not in (None, x["stem"], x["label"]):
            continue
        glb = work_dir(stem) / x["glb"]
        if not glb.is_file():
            print(f"!! {x['stem']}: no GLB yet")
            ok_all = False
            continue
        job_name = f"planet_{x['stem']}"
        job = JOBS / job_name
        if _py("asset_pipeline.py", "new-job", job_name, "--force") != 0:
            ok_all = False
            continue
        (job / "input").mkdir(parents=True, exist_ok=True)
        shutil.copy2(glb, job / "input" / "model.glb")
        shutil.copy2(work_dir(stem) / x["ref"], job / "input" / "ref.png")
        common = ["--job", job_name, "--name", x["stem"], "--diameter", str(x["size_m"]), "--anchor", x["anchor"],
                  "--target-tris", str(x["target_tris"]), "--output-folder", folder, "--organic"]
        steps = [
            lambda: _py("asset_pipeline.py", "prep", "--job", job_name),
            lambda: _py("asset_pipeline.py", "export-fx", *common),
            lambda: 0 if _bake(x, job) else 1,
            lambda: _py("asset_pipeline.py", "export-fx", *common, "--material", f"{MAT_REL}/{x['stem']}.mat"),
            lambda: _py("asset_pipeline.py", "validate", "--job", job_name),
            lambda: _py("asset_pipeline.py", "install", "--job", job_name),
        ]
        for step in steps:
            if step() != 0:
                print(f"!! {x['stem']}: build step failed")
                ok_all = False
                break
        else:
            nif = sfpaths.STAGE / folder / f"{x['stem']}.nif"
            print(f"== {x['stem']}: {'staged ' + str(nif) if nif.is_file() else '!! NIF not in stage'}")
    return ok_all


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--planet", required=True, choices=sorted(PLANETS))
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--run", action="store_true")
    ap.add_argument("--build", action="store_true", help="export the GLBs to NIF + material + textures (stage)")
    ap.add_argument("--only")
    ap.add_argument("--regen", action="store_true")
    ap.add_argument("--gpu-wait", type=float, default=None)
    a = ap.parse_args(argv)
    if a.run:
        return 0 if run(a.planet, a.only, a.regen, a.gpu_wait) else 1
    if a.build:
        return 0 if build(a.planet, a.only) else 1
    plan(a.planet)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
