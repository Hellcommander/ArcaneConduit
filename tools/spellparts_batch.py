"""Unique projectile meshes with FLP-driven parts: Neutrino Burst, Exotic Matter
Capsule, Temporal Echo Shot.

Same route as run_fx_batch.py's MULTI_MESH kits (Electric Orb etc.), local
models only, staged output only:

  images  local SD 3.5 stills (AAMT server, SD_SKIP_T5=1) under the gpu_hub
          lease -> SFMAG/dist/jobs/<job>/input/candidates/*.png
  pick    copy a chosen candidate to input/reference.png
  mesh    TRELLIS.2 from input/reference.png (asset_pipeline generate) under
          the lease; the previous job inputs are moved to _prev_<date>/ first
  build   prep -> sgb_cli export-spellparts (Core + named parts, see
          SFMAG/tools/blender/_spellparts_seg.py) -> asset_pipeline install
          (stages into Build/Data) -> weapon_assets.bake (material + DDS,
          staged) with a flat normal map -> .flp.json sidecar -> AI labels

    python ArcaneConduit/tools/spellparts_batch.py images [--id proj_neutrino]
    python ArcaneConduit/tools/spellparts_batch.py pick proj_neutrino <candidate.png>
    python ArcaneConduit/tools/spellparts_batch.py mesh [--id ...]
    python ArcaneConduit/tools/spellparts_batch.py build [--id ...]

Nothing here writes Data; install with tools/install_build.py --only.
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
import os
import shutil
import subprocess
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
TOOLS = ROOT / "SFMAG" / "tools"
HERE = Path(__file__).resolve().parent
JOBS = ROOT / "SFMAG" / "dist" / "jobs"
PIPELINE = TOOLS / "asset_pipeline.py"
SEG_SRC = ROOT / "SFCoreFixes" / "plugins" / "FluidProbe" / "Segments"
SEG_STAGE = sfpaths.STAGE_SFSE_PLUGINS / "MadScience" / "Segments"
LOG = HERE / "spellparts_batch.log"
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(TOOLS / "blender"))
sys.path.insert(0, str(HERE))

NEG = ("glow, light rays, trail, motion blur, sparks, smoke, particles, hand, person, text, watermark, "
       "multiple objects, cropped, cut off, perspective distortion, busy background, shadow")

# Prompts put the subject first: SD_SKIP_T5 cuts CLIP prompts at 77 tokens.
JOBS_SPEC = {
    "proj_neutrino": {
        "spell": "NeutrinoBurst", "layout": "neutrino", "length": 0.42, "seeds": (4101, 4102),
        "prompt": "faint translucent frosted glass orb projectile, hollow sphere with a thin machined silver "
                  "equatorial ring and small faceted glass panels, pale blue white, single object, studio "
                  "product photo, orthographic side view, centered, plain grey background",
    },
    "proj_exotic_capsule": {
        "spell": "ExoticCapsule", "layout": "exotic_capsule", "length": 0.44, "seeds": (4201, 4202),
        "prompt": "sealed exotic matter capsule projectile, short armoured gunmetal vial with domed end caps "
                  "and two raised containment bands, dark violet glass window showing a swirling core, single "
                  "object, studio product photo, orthographic side view, centered, plain grey background",
    },
    "proj_temporal_echo": {
        "spell": "TemporalEcho", "layout": "temporal_echo", "length": 0.5, "seeds": (4301, 4302),
        "prompt": "slender prismatic glass rod projectile with a pointed tip and three stacked translucent "
                  "ring collars along its body, iridescent violet and cyan, single object, studio product "
                  "photo, orthographic side view, centered, plain grey background",
    },
}

AI_REF = {
    "DigitalSourceType": "http://cv.iptc.org/newscodes/digitalsourcetype/trainedAlgorithmicMedia",
    "Description": "AI-generated: image made locally with Stable Diffusion 3.5 (Stability AI community licence), "
                   "used as a reference still for TRELLIS.2; the meshes made from it are what ships in Arcane Conduit.",
    "Software": "Stable Diffusion 3.5 (local AAMT server)",
    "Source": "Stable Diffusion 3.5",
}
AI_MESH = {
    "DigitalSourceType": "http://cv.iptc.org/newscodes/digitalsourcetype/trainedAlgorithmicMedia",
    "Description": "AI-generated: mesh made locally with TRELLIS.2 (image-to-3D) from a Stable Diffusion 3.5 "
                   "reference still, for Arcane Conduit.",
    "Software": "TRELLIS.2; reference from Stable Diffusion 3.5",
    "Source": "TRELLIS.2 from a Stable Diffusion 3.5 reference",
}


def log(msg: str) -> None:
    line = f"{datetime.now(timezone.utc).isoformat(timespec='seconds')}  {msg}"
    print(line, flush=True)
    with LOG.open("a", encoding="utf-8") as fh:
        fh.write(line + "\n")


def py(*args: str, env: dict | None = None, timeout: int | None = None) -> tuple[int, str]:
    proc = subprocess.run([sys.executable, *args], cwd=str(TOOLS), capture_output=True, text=True,
                          env=env, timeout=timeout)
    return proc.returncode, (proc.stdout or "") + (proc.stderr or "")


def take_lease(label: str) -> None:
    import aamt_bridge
    aamt_bridge._ensure_path()
    import gpu_hub
    holder = gpu_hub.current_job()
    if holder and holder.get("pid") == os.getpid():
        return
    if holder:
        log(f"GPU lease held by {holder.get('label')} (pid {holder.get('pid')}); waiting")
    t0 = time.time()
    gpu_hub.hold_gpu_job(f"spellparts_batch {label}")
    log(f"GPU lease taken ({label}) after {time.time() - t0:.0f}s wait")


def release_lease() -> None:
    try:
        import gpu_hub
        gpu_hub.release_gpu_job()
        log("GPU lease released")
    except Exception as exc:  # noqa: BLE001
        log(f"lease release: {exc}")


def selected(ident: str | None) -> list[str]:
    return [ident] if ident else list(JOBS_SPEC)


def phase_images(ident: str | None) -> int:
    import aamt_bridge
    os.environ["SD_SKIP_T5"] = "1"   # inherited by the server the bridge starts
    take_lease("images")
    fails = 0
    try:
        aamt_bridge.stop_image()     # a server started with T5 OOMs every request
        ens = aamt_bridge.ensure("image")
        if not ens.get("ok"):
            log(f"!! SD ensure failed: {ens}")
            return 1
        for job in selected(ident):
            spec = JOBS_SPEC[job]
            out_dir = JOBS / job / "input" / "candidates"
            out_dir.mkdir(parents=True, exist_ok=True)
            for seed in spec["seeds"]:
                out = out_dir / f"{job}_s{seed}.png"
                if out.is_file():
                    continue
                t0 = time.time()
                try:
                    aamt_bridge.make_image(spec["prompt"], out, seed=seed, negative_prompt=NEG,
                                           width=1024, height=1024, timeout=900)
                    log(f"SD {job} seed {seed} ok in {time.time() - t0:.0f}s -> {out.name}")
                except Exception as exc:  # noqa: BLE001
                    fails += 1
                    log(f"!! SD {job} seed {seed} failed after {time.time() - t0:.0f}s: {exc}")
    finally:
        aamt_bridge.stop_image()
        release_lease()
    return 1 if fails else 0


def phase_pick(job: str, candidate: str) -> int:
    src = Path(candidate)
    if not src.is_absolute():
        src = JOBS / job / "input" / "candidates" / candidate
    dest = JOBS / job / "input" / "reference.png"
    if dest.is_file():
        park(job, [dest])
    shutil.copy2(src, dest)
    meta = {"picked": src.name, "prompt": JOBS_SPEC[job]["prompt"], "negative": NEG,
            "generator": "Stable Diffusion 3.5 (local AAMT, SD_SKIP_T5=1)", "at": datetime.now(timezone.utc).isoformat()}
    (JOBS / job / "input" / "reference.json").write_text(json.dumps(meta, indent=2), encoding="utf-8")
    log(f"pick {job}: {src.name} -> {dest}")
    return 0


def park(job: str, files: list[Path]) -> None:
    """Move earlier inputs aside (provenance) instead of overwriting them."""
    jd = JOBS / job
    stamp = datetime.fromtimestamp(min(f.stat().st_mtime for f in files if f.exists()))
    dest_root = jd / f"_prev_{stamp:%Y%m%d}"
    for f in files:
        if not f.exists():
            continue
        dest = dest_root / f.relative_to(jd)
        dest.parent.mkdir(parents=True, exist_ok=True)
        if dest.exists():
            continue
        shutil.move(str(f), str(dest))
        log(f"  parked {f.relative_to(jd)} -> {dest.relative_to(jd)}")


def phase_mesh(ident: str | None) -> int:
    jobs = [j for j in selected(ident) if (JOBS / j / "input" / "reference.png").is_file()]
    if not jobs:
        log("mesh: no picked reference.png")
        return 1
    env = dict(os.environ)
    env["AAMT_TRELLIS_KEEP_SERVER"] = "1"
    env.pop("NoDefaultCurrentDirectoryInExePath", None)   # TRELLIS launcher bat needs it unset
    take_lease("mesh")
    fails = 0
    try:
        for job in jobs:
            jd = JOBS / job
            park(job, [jd / "input" / "model.glb", jd / "prep", jd / "sgb_export"])
            spec = JOBS_SPEC[job]
            t0 = time.time()
            code, out = py(str(PIPELINE), "generate", "--job", job, "--kind", "projectile",
                           "--reference", str(jd / "input" / "reference.png"), "--autostart",
                           "--resolution", "512", "--seed", str(spec["seeds"][0]), env=env, timeout=3600)
            ok = code == 0 and (jd / "input" / "model.glb").is_file()
            log(f"TRELLIS {job}: {'ok' if ok else 'FAILED'} in {time.time() - t0:.0f}s")
            if not ok:
                fails += 1
                log(out[-2000:])
    finally:
        py("aamt_bridge.py", "stop-mesh")
        release_lease()
    return 1 if fails else 0


def write_sidecar(job: str, layout: str, parts: list[str]) -> list[Path]:
    from _spellparts_seg import tag_for  # pure python at import time (bpy only inside functions)
    segs = []
    for node in ["Core", *parts]:
        row: dict = {"id": f"{job[5:]}_{node.lower()}", "node": node}
        for pair in tag_for(layout, node).split(";"):
            k, _, v = pair.partition("=")
            try:
                row[k] = float(v) if "." in v else int(v)
            except ValueError:
                row[k] = v
        segs.append(row)
    doc = {
        "comment": (f"FLP parts for {job} (spellparts_batch.py, layout {layout}). Nodes are separate meshes in "
                    f"Meshes\\ArcaneConduit\\{job}.nif, bound by exact name (SegmentRegistry ApplySidecar). "
                    "Internal_*/Echo_* start hidden and are revealed by reveal= on break; Swell_* are morph "
                    "handles (MorphDrive swell on absorb)."),
        "segments": segs,
    }
    text = json.dumps(doc, indent=2) + "\n"
    out = []
    for folder in (SEG_SRC, SEG_STAGE):
        folder.mkdir(parents=True, exist_ok=True)
        (folder / f"{job}.flp.json").write_text(text, encoding="utf-8")
        out.append(folder / f"{job}.flp.json")
    return out


def label(job: str) -> None:
    sys.path.insert(0, str(ROOT / "SFCoreFixes" / "plugins" / "Climb" / "tools"))
    from ai_label import label_glb, label_png
    jd = JOBS / job
    for f in [jd / "input" / "reference.png", *(jd / "input" / "candidates").glob("*.png")]:
        if f.is_file():
            label_png(f, AI_REF)
    for f in (jd / "input" / "model.glb", jd / "prep" / "model_prep.glb"):
        if f.is_file():
            label_glb(f, AI_MESH)


def hide_start_hidden(nif: Path, layout: str) -> list[str]:
    """Set the NiAVObject hidden bit on every node tagged hidden=1 (Internal_*, Echo_*).

    The same bit SegmentRegistry sets on first scan (flags |= 1), written into the
    file so the parts stay hidden even if no scan runs on the projectile. The nodes
    stay in their parent's child list, so reveal= can still find and show them.
    """
    import struct
    from material_links import Nif
    from nif_proxy import _av_header
    from _spellparts_seg import tag_for

    data = nif.read_bytes()
    doc = Nif(data)
    out = bytearray(data)
    done, o = [], doc.blocks_at
    for ti, size in zip(doc.type_index, doc.sizes):
        if doc.types[ti] in ("BSGeometry", "NiNode"):
            name_i, flags_at = _av_header(data[o:o + size])
            name = doc.strings[name_i] if 0 <= name_i < len(doc.strings) else ""
            try:
                hidden = "hidden=1" in tag_for(layout, name)
            except KeyError:
                hidden = False
            if hidden:
                (flags,) = struct.unpack_from("<I", data, o + flags_at)
                struct.pack_into("<I", out, o + flags_at, flags | 1)
                done.append(name)
        o += size
    nif.write_bytes(bytes(out))
    return done


def phase_build(ident: str | None) -> int:
    from blender_runner import parse_json_stdout, run_blender
    import weapon_assets
    from flat_normal_maps import flat_dds
    fails = 0
    for job in selected(ident):
        spec = JOBS_SPEC[job]
        jd = JOBS / job
        if not (jd / "input" / "model.glb").is_file():
            log(f"!! {job}: no input/model.glb")
            fails += 1
            continue
        t0 = time.time()
        code, out = py(str(PIPELINE), "prep", "--job", job, "--hard-surface", timeout=1800)
        if code != 0:
            log(f"!! {job} prep failed\n{out[-1500:]}")
            fails += 1
            continue
        nif_rel = f"Meshes/ArcaneConduit/{job}.nif"
        out_nif = jd / "sgb_export" / Path(nif_rel)
        mat = f"Materials\\ArcaneConduit\\{job}.mat"
        bcode, bout = run_blender(["export-spellparts", "--model", str(jd / "prep" / "model_prep.glb"),
                                   "--output", str(out_nif), "--layout", spec["layout"], "--material", mat,
                                   "--kind", "proj", "--length", str(spec["length"]), "--target-tris", "6000",
                                   "--hard-surface", "--no-collision"], timeout=1800)
        payload = parse_json_stdout(bout)
        if bcode != 0 or not payload or not payload.get("ok"):
            log(f"!! {job} export-spellparts: {(payload or {}).get('error') or bout[-2000:]}")
            fails += 1
            continue
        meta_path = jd / "job.json"
        meta = json.loads(meta_path.read_text(encoding="utf-8")) if meta_path.is_file() else {}
        meta["kind"] = "projectile"
        meta.setdefault("steps", []).append({"export_spellparts": payload["output_nif"], "layout": spec["layout"],
                                             "parts": payload["parts"], "tris": payload.get("tris"),
                                             "material": mat, "normalize": payload.get("normalize")})
        meta["bundle_required"] = [nif_rel]
        meta_path.write_text(json.dumps(meta, indent=2), encoding="utf-8")
        code, out = py(str(PIPELINE), "install", "--job", job, timeout=1800)
        if code != 0:
            log(f"!! {job} install (stage) failed\n{out[-1500:]}")
            fails += 1
            continue
        hidden = [hide_start_hidden(f, spec["layout"]) for f in (sfpaths.STAGE / nif_rel, out_nif)][0]
        log(f"  {job}: hidden bit set on {hidden}")
        # Material + textures from the new GLB's atlas (staged), then a flat normal
        # map: Sobel-from-albedo normals over TRELLIS islands read as mirror foil.
        for stale in (weapon_assets.MAT_DEST / f"{job}.mat", weapon_assets.TEX_DEST / f"{job}_color.dds"):
            stale.unlink(missing_ok=True)
        if weapon_assets.bake(job, job) != 0:
            log(f"!! {job} texture bake failed")
            fails += 1
            continue
        (weapon_assets.TEX_DEST / f"{job}_normal.dds").write_bytes(flat_dds())
        sidecars = write_sidecar(job, spec["layout"], payload["parts"])
        label(job)
        log(f"build {job}: parts={payload['parts']} tris={payload.get('tris')} sidecar={sidecars[-1]} "
            f"in {time.time() - t0:.0f}s")
    return 1 if fails else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("images", "mesh", "build"):
        p = sub.add_parser(name)
        p.add_argument("--id", choices=list(JOBS_SPEC))
    p = sub.add_parser("pick")
    p.add_argument("job", choices=list(JOBS_SPEC))
    p.add_argument("candidate")
    args = ap.parse_args()
    if args.cmd == "images":
        return phase_images(args.id)
    if args.cmd == "mesh":
        return phase_mesh(args.id)
    if args.cmd == "build":
        return phase_build(args.id)
    return phase_pick(args.job, args.candidate)


if __name__ == "__main__":
    raise SystemExit(main())
