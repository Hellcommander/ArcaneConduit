"""Overnight Arcane Conduit projectile / explosion / flipbook batch.

Drives the shared AAMT SD 3.5 + TRELLIS.2 pipeline through
SFMAG/tools/asset_pipeline.py. Resume-safe: finished artifacts are skipped.
One GPU, sequential jobs. .psfx and Wwise are not generated (no headless path).

  python tools/run_fx_batch.py status
  python tools/run_fx_batch.py run
  python tools/run_fx_batch.py run --only projectile
  python tools/run_fx_batch.py run --id proj_ember
  python tools/run_fx_batch.py run --dry-run

Leave `run` going overnight. Re-run the same command in the morning; it
continues from the first unfinished job.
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
CATALOG = Path(__file__).resolve().parent / "fx_catalog.json"
PIPELINE = ROOT / "SFMAG" / "tools" / "asset_pipeline.py"
JOBS = ROOT / "SFMAG" / "dist" / "jobs"
DATA = ROOT / "Data"
LOG = Path(__file__).resolve().parent / "fx_batch.log"
STATUS = ROOT / "SFMAG" / "dist" / "jobs" / "_arcane_fx_status.json"
PYTHON = sys.executable
MESH_FOLDER = "Meshes/ArcaneConduit"
TEX_FOLDER = DATA / "Textures" / "ArcaneConduit"
SHARED_MESHES = Path(
    str(sfpaths.location("aamt_concept_meshes"))
)
UNIQUE_OK = "unique_mesh.ok"

sys.path.insert(0, str(ROOT / "SFMAG" / "tools"))
from mesh_quality import job_mesh_ok  # noqa: E402


def _load() -> dict:
    return json.loads(CATALOG.read_text(encoding="utf-8"))


def _now() -> str:
    return datetime.now(timezone.utc).isoformat()


def _log(msg: str) -> None:
    line = f"{_now()}  {msg}"
    print(line, flush=True)
    LOG.parent.mkdir(parents=True, exist_ok=True)
    with LOG.open("a", encoding="utf-8") as fh:
        fh.write(line + "\n")


def _save_status(payload: dict) -> None:
    STATUS.parent.mkdir(parents=True, exist_ok=True)
    payload["updated"] = _now()
    STATUS.write_text(json.dumps(payload, indent=2), encoding="utf-8")


def _artifact(entry: dict) -> Path:
    kind = entry["kind"]
    name = entry["name"]
    if kind == "flipbook":
        return TEX_FOLDER / f"{name}_color.dds"
    return DATA / MESH_FOLDER.replace("/", os.sep) / f"{name}.nif"


def _kit(entry: dict) -> str:
    """MULTI_MESH family: catalog `kit`, else classic job-id substring."""
    k = str(entry.get("kit") or "").strip().lower()
    if k:
        return k
    ident = str(entry.get("id") or "")
    for name in (
        "vineorb",
        "burgeoning",
        "flytrap",
        "electricorb",
        "hostofchains",
        "lobbinggrenade",
    ):
        if name in ident:
            return name
    return ""


def _job_dir(entry: dict) -> Path:
    return JOBS / entry["id"]


def _unique_ok_path(entry: dict) -> Path:
    return _job_dir(entry) / UNIQUE_OK


def _cursor_ref(entry: dict) -> Path | None:
    """Cursor GenerateImage still. Marker proves it is not a local-SD leftover."""
    job = _job_dir(entry)
    if not (job / "cursor_ref.ok").is_file():
        return None
    for name in ("reference.png", "ref.png"):
        p = job / "input" / name
        if p.is_file():
            return p
    return None


def _hero_glb(entry: dict) -> Path | None:
    hint = str(entry.get("asset_hint") or "").strip()
    if hint:
        p = SHARED_MESHES / f"{hint}.glb"
        if p.is_file():
            return p
    model = Path(str(entry.get("model") or ""))
    if model.is_file():
        return model
    return None


def _is_school_clone_glb(glb: Path, entry: dict) -> bool:
    """True when this GLB is a byte-size match of the school-hero mesh."""
    if not glb.is_file():
        return False
    hero = _hero_glb(entry)
    if hero and hero.is_file() and glb.stat().st_size == hero.stat().st_size:
        return True
    return False


def _drop_school_clone_meshes(entry: dict) -> None:
    """Remove school-hero clones so unique TRELLIS does not resume them."""
    ident = entry["id"]
    job = _job_dir(entry)
    parked = JOBS / f"_{ident}_resume.glb"
    for stale in (job / "input" / "model.glb", job / "prep" / "model_prep.glb", parked):
        if not stale.is_file():
            continue
        # Prep of a clone is cheap to redo; drop it whenever unique work
        # has not stamped unique_mesh.ok. Unique input GLBs are kept.
        if stale.name == "model_prep.glb" or _is_school_clone_glb(stale, entry):
            _log(f"  dropping school clone {stale}")
            stale.unlink()


def _glb(entry: dict) -> Path | None:
    job = _job_dir(entry)
    for candidate in (
        job / "input" / "model.glb",
        job / "prep" / "model_prep.glb",
    ):
        if candidate.is_file():
            return candidate
    return None


def _done(entry: dict) -> bool:
    return _artifact(entry).is_file()


def _quality_ok(entry: dict) -> tuple[bool, str]:
    if entry["kind"] == "flipbook":
        return _done(entry), "flipbook"
    return job_mesh_ok(_job_dir(entry))


def _pipeline(
    args: list[str],
    *,
    timeout: int | None = None,
    keep_sd: bool = False,
    keep_trellis: bool | None = None,
) -> tuple[int, str]:
    cmd = [PYTHON, str(PIPELINE), *args]
    env = {**os.environ}
    if keep_sd:
        env["AAMT_SD_KEEP_SERVER"] = "1"
    else:
        env.pop("AAMT_SD_KEEP_SERVER", None)
    # None = inherit batch env (AAMT_TRELLIS_KEEP_SERVER from cmd_run).
    if keep_trellis is None:
        keep_trellis = env.get("AAMT_TRELLIS_KEEP_SERVER", "").strip().lower() in (
            "1",
            "true",
            "yes",
            "on",
        )
    if keep_trellis:
        env["AAMT_TRELLIS_KEEP_SERVER"] = "1"
    else:
        env.pop("AAMT_TRELLIS_KEEP_SERVER", None)
    proc = subprocess.run(
        cmd,
        cwd=str(PIPELINE.parent),
        capture_output=True,
        text=True,
        timeout=timeout,
        env=env,
    )
    out = (proc.stdout or "") + (proc.stderr or "")
    return proc.returncode, out


def _stop_gpu_servers() -> None:
    """Free VRAM after a batch so SA3 / the game are not starved by idle TRELLIS/SD."""
    sys.path.insert(0, str(ROOT / "SFMAG" / "tools"))
    try:
        import aamt_bridge  # type: ignore

        aamt_bridge.stop_mesh()
        aamt_bridge.stop_image()
        _log("GPU servers stopped (TRELLIS + SD)")
        return
    except Exception as exc:
        _log(f"aamt_bridge stop failed: {exc}")
    try:
        import trellis_client  # type: ignore
        import sd_client  # type: ignore

        trellis_client.stop_server()
        sd_client.stop_server()
        _log("local GPU servers stopped (TRELLIS + SD)")
    except Exception as exc:
        _log(f"local GPU stop failed: {exc}")


def _copy_flipbook(entry: dict) -> None:
    job = _job_dir(entry)
    src_dir = job / "dist" / "Textures" / "SFMAG"
    TEX_FOLDER.mkdir(parents=True, exist_ok=True)
    copied = 0
    if src_dir.is_dir():
        for src in src_dir.glob(f"{entry['name']}_color.*"):
            shutil.copy2(src, TEX_FOLDER / src.name)
            copied += 1
    gif = job / "snapshots" / f"flipbook_{entry['name']}.gif"
    if gif.is_file():
        dest = job / "snapshots"
        dest.mkdir(parents=True, exist_ok=True)
    _log(f"  flipbook files copied: {copied} -> {TEX_FOLDER}")


def run_one(entry: dict, *, dry: bool, force: bool = False) -> str:
    """Returns ok / skip / fail."""
    ident = entry["id"]
    kind = entry["kind"]
    unique_pending = bool(entry.get("unique_mesh")) and not _unique_ok_path(entry).is_file()
    if _done(entry) and not force and not unique_pending:
        ok, reason = _quality_ok(entry)
        if ok:
            _log(f"[skip] {ident} already at {_artifact(entry)}")
            return "skip"
        _log(f"[stale] {ident} NIF exists but {reason}; remeshing")
    elif unique_pending and _done(entry):
        _log(f"[stale-clone] {ident} school-clone NIF; unique remesh")
    if dry:
        _log(f"[dry]  {ident} ({kind})")
        return "dry"

    # Unique Elin remesh: Cursor GenerateImage still only. Never start local SD.
    cursor_ref = _cursor_ref(entry) if entry.get("unique_mesh") else None
    if entry.get("unique_mesh") and not cursor_ref:
        _log(f"[skip] {ident} waiting for Cursor TRELLIS still (cursor_ref.ok)")
        return "skip"

    _log(f"[start] {ident} ({kind}) school={entry.get('school')}")
    t0 = time.time()

    if kind == "flipbook":
        args = [
            "flipbook",
            "--job",
            ident,
            "--name",
            entry["name"],
            "--prompt",
            entry["prompt"],
            "--grid",
            entry.get("grid", "4x4"),
            "--dds",
            "--autostart",
        ]
        # flipbook needs a job folder
        if not _job_dir(entry).is_dir():
            _pipeline(["new-job", ident])
        code, out = _pipeline(args, keep_sd=True)
        (LOG.parent / "fx_batch_last.txt").write_text(out[-8000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} exit {code} after {time.time() - t0:.0f}s\n{out[-1500:]}")
            return "fail"
        _copy_flipbook(entry)
        if not _done(entry) and (TEX_FOLDER / f"{entry['name']}_color.png").is_file():
            # DDS convert is optional; PNG still counts as produced.
            _log(f"[warn] {ident} PNG landed, DDS missing")
        _log(f"[ok]   {ident} in {time.time() - t0:.0f}s")
        return "ok" if (_artifact(entry).is_file() or (TEX_FOLDER / f"{entry['name']}_color.png").is_file()) else "fail"

    glb = _glb(entry)
    ref = cursor_ref if cursor_ref else (_job_dir(entry) / "input" / "reference.png")
    model_arg: Path | None = None
    reference_arg: Path | None = None
    # School-hero clone is opt-in (`skip_generate`). Unique Elin remesh
    # uses a Cursor still → TRELLIS only. MULTI_MESH kits split components
    # after the unique Core exists. Elin Venus Maw is Flytrap (maw + vine +
    # gas), not Vine Orb — Vine Orb is original Conduit.
    if entry.get("skip_generate") and not entry.get("unique_mesh"):
        job = _job_dir(entry)
        (job / "input").mkdir(parents=True, exist_ok=True)
        src = Path(entry.get("model") or "")
        dest = job / "input" / "model.glb"
        if src.is_file() and not dest.is_file():
            shutil.copy2(src, dest)
            _log(f"  seeded {ident} from {src.name}")
        if dest.is_file():
            glb = dest
        elif src.is_file():
            glb = src
        if not glb:
            _log(f"[skip] {ident} no existing TRELLIS GLB")
            return "skip"
        ref = Path()
    if entry.get("unique_mesh") and (force or unique_pending):
        _drop_school_clone_meshes(entry)
        # Always remesh from the Cursor still; drop prior unique GLB so we
        # do not resume a mesh built from a local-SD still.
        for stale in (
            _job_dir(entry) / "input" / "model.glb",
            _job_dir(entry) / "prep" / "model_prep.glb",
            JOBS / f"_{ident}_resume.glb",
        ):
            if stale.is_file():
                _log(f"  dropping prior mesh {stale.name} (Cursor remesh)")
                stale.unlink()
        glb = None
    # Prefer an existing still and remesh with TRELLIS only. Unique jobs
    # never take the --prompt SD path (Cursor still required above).
    if ref.is_file() and (force or not glb or entry.get("unique_mesh")):
        if glb and glb.is_file():
            _log(f"  dropping stale mesh {glb} (remesh from {ref.name})")
            glb.unlink()
            parked_old = JOBS / f"_{entry['id']}_resume.glb"
            if parked_old.is_file():
                parked_old.unlink()
        reference_arg = ref
        _log(f"  TRELLIS-only from {ref}")
    elif glb and (not _done(entry) or unique_pending):
        parked = JOBS / f"_{entry['id']}_resume.glb"
        parked.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(glb, parked)
        model_arg = parked
        _log(f"  resuming from existing mesh {glb}")

    # Dense TRELLIS FX shells have failed Starfield NIF export at default
    # density ("too many vertices or sharp edges or uv islands"). Cap tris.
    # Vineorb is organic MULTI_MESH — needs more Core budget or it shreds.
    # Electric Orb is hard-surface MULTI_MESH (Core + Internal_Plasma + Shell/ArcPoint).
    kit = _kit(entry)
    if kit in ("vineorb", "burgeoning"):
        target_tris = int(entry.get("target_tris") or 24000)
    elif kit in ("electricorb", "hostofchains", "lobbinggrenade"):
        target_tris = int(entry.get("target_tris") or 8000)
    elif "vineorb" in ident or "burgeoning" in ident:
        target_tris = int(entry.get("target_tris") or 24000)
    elif "electricorb" in ident or "hostofchains" in ident or "lobbinggrenade" in ident:
        target_tris = int(entry.get("target_tris") or 8000)
    else:
        target_tris = int(entry.get("target_tris") or (6000 if kind in ("fx", "projectile") else 12000))

    # Unique Conduit weapons: staged generate/prep/export-conduit-weapon.
    # `asset_pipeline run --kind weapon` still routes to Inflictor export-weapon.
    if kind == "weapon":
        mesh_cfg = ROOT / "SFMAG" / "tools" / "mesh_pipeline.json"
        unique = False
        try:
            unique = bool(json.loads(mesh_cfg.read_text(encoding="utf-8")).get("weapon", {}).get("unique_kitbash"))
        except Exception:
            unique = False
        conduit_piece = entry.get("conduit_piece")
        if unique and conduit_piece and not entry.get("force_donor") and not entry.get("donor"):
            if not model_arg and not reference_arg:
                code, out = _pipeline(
                    [
                        "generate",
                        "--job",
                        ident,
                        "--kind",
                        "weapon",
                        "--piece",
                        entry.get("piece") or conduit_piece,
                        "--prompt",
                        entry["prompt"],
                        "--seed",
                        str(abs(hash(ident)) % 100000),
                        "--autostart",
                    ]
                )
                (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
                if code != 0:
                    _log(f"[fail] {ident} generate exit {code} after {time.time() - t0:.0f}s\n{out[-2000:]}")
                    return "fail"
            elif reference_arg and not model_arg:
                code, out = _pipeline(
                    [
                        "generate",
                        "--job",
                        ident,
                        "--kind",
                        "weapon",
                        "--piece",
                        entry.get("piece") or conduit_piece,
                        "--reference",
                        str(reference_arg),
                        "--seed",
                        str(abs(hash(ident)) % 100000),
                        "--autostart",
                    ]
                )
                (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
                if code != 0:
                    _log(f"[fail] {ident} generate exit {code} after {time.time() - t0:.0f}s\n{out[-2000:]}")
                    return "fail"
            code, out = _pipeline(["prep", "--job", ident, "--hard-surface"])
            if code != 0:
                _log(f"[fail] {ident} prep exit {code}\n{out[-1500:]}")
                return "fail"
            export = [
                "export-conduit-weapon",
                "--job",
                ident,
                "--name",
                entry["name"],
                "--piece",
                conduit_piece,
                "--install-data",
                "--output-folder",
                MESH_FOLDER,
                "--target-tris",
                str(target_tris),
            ]
            if entry.get("material"):
                export += ["--material", entry["material"]]
            code, out = _pipeline(export)
            (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
            if code != 0:
                _log(f"[fail] {ident} exit {code} after {time.time() - t0:.0f}s\n{out[-2000:]}")
                return "fail"
            if not _done(entry):
                _log(f"[fail] {ident} pipeline ok but missing {_artifact(entry)}")
                return "fail"
            ok, reason = _quality_ok(entry)
            if not ok:
                _log(f"[fail] {ident} installed but {reason}")
                return "fail"
            _log(f"[ok]   {ident} -> {_artifact(entry)} in {time.time() - t0:.0f}s")
            return "ok"

    # Caustic Vine Orb: TRELLIS intact Core, then export-vineorb MULTI_MESH
    # (Shell_* + Brew + Vine_*) so FLP can peel plates over damage/time.
    if _kit(entry) == "vineorb":
        job = _job_dir(entry)
        gen = [
            "generate",
            "--job",
            ident,
            "--kind",
            "projectile" if kind == "projectile" else "fx",
            "--organic",
            "--resolution",
            "512",
            "--seed",
            str(abs(hash(ident)) % 100000),
            "--autostart",
        ]
        if reference_arg:
            gen += ["--reference", str(reference_arg)]
        elif model_arg:
            # Have a GLB already — skip TRELLIS, go straight to prep/export.
            gen = None
        else:
            gen += ["--prompt", entry["prompt"]]
            _log("  WARN: no reference.png; vineorb generate will start SD then TRELLIS")

        if gen is not None:
            code, out = _pipeline(gen)
            (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
            if code != 0:
                _log(f"[fail] {ident} generate exit {code} after {time.time() - t0:.0f}s\n{out[-2000:]}")
                return "fail"

        code, out = _pipeline(["prep", "--job", ident])
        (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} prep exit {code}\n{out[-1500:]}")
            return "fail"

        prep_glb = job / "prep" / "model_prep.glb"
        if not prep_glb.is_file():
            _log(f"[fail] {ident} missing {prep_glb}")
            return "fail"

        export_root = job / "sgb_export"
        nif_rel = f"{MESH_FOLDER}/{entry['name']}.nif".replace("\\", "/")
        out_nif = export_root / nif_rel.replace("/", os.sep)
        out_nif.parent.mkdir(parents=True, exist_ok=True)
        mat = f"Materials\\ArcaneConduit\\{entry['name']}.mat"
        blender = [
            "export-vineorb",
            "--model",
            str(prep_glb),
            "--output",
            str(out_nif),
            "--material",
            mat,
            "--kind",
            "proj" if kind == "projectile" else "fx",
            "--vines",
            str(int(entry.get("vine_count") or 6)),
            "--shells",
            str(int(entry.get("shell_count") or 6)),
            "--target-tris",
            str(target_tris),
        ]
        if kind == "projectile":
            blender += ["--length", str(entry.get("length", 0.42))]
        else:
            blender += [
                "--diameter",
                str(entry.get("diameter", 2.4)),
                "--anchor",
                entry.get("anchor", "center"),
            ]

        sys.path.insert(0, str(ROOT / "SFMAG" / "tools"))
        from blender_runner import parse_json_stdout, run_blender  # noqa: E402

        bcode, bout = run_blender(blender, timeout=1800)
        (LOG.parent / "fx_batch_last.txt").write_text(bout[-16000:], encoding="utf-8")
        payload = parse_json_stdout(bout)
        if bcode != 0 or not payload or not payload.get("ok"):
            err = (payload or {}).get("error") if payload else bout[-2000:]
            _log(f"[fail] {ident} export-vineorb: {err}")
            return "fail"

        # Record required NIF so install/validate find the MULTI_MESH bundle.
        meta_path = job / "job.json"
        meta: dict = {}
        if meta_path.is_file():
            try:
                meta = json.loads(meta_path.read_text(encoding="utf-8"))
            except json.JSONDecodeError:
                meta = {}
        meta["kind"] = kind
        meta.setdefault("steps", []).append(
            {
                "export_vineorb": payload.get("output_nif"),
                "shells": payload.get("shells"),
                "vines": payload.get("vines"),
            }
        )
        required = meta.setdefault("bundle_required", [])
        if nif_rel not in [str(r).replace("\\", "/") for r in required]:
            required.append(nif_rel)
        meta_path.write_text(json.dumps(meta, indent=2), encoding="utf-8")

        code, out = _pipeline(["install", "--job", ident])
        (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} install exit {code}\n{out[-1500:]}")
            return "fail"
        if not _done(entry):
            _log(f"[fail] {ident} install ok but missing {_artifact(entry)}")
            return "fail"
        ok, reason = _quality_ok(entry)
        if not ok:
            _log(f"[fail] {ident} installed but {reason}")
            return "fail"
        _log(
            f"[ok]   {ident} MULTI_MESH shells={payload.get('shells')} "
            f"vines={payload.get('vines')} -> {_artifact(entry)} in {time.time() - t0:.0f}s"
        )
        return "ok"

    # Burgeoning Growth: TRELLIS germinating Core, then export-burgeoning
    # MULTI_MESH (Internal_Gel + Shell_* + Vine_* + Pod_*) so FLP can peel
    # as the patch expands / blooms / decays. Not Vine Orb (Brew/caustic).
    if _kit(entry) == "burgeoning":
        job = _job_dir(entry)
        gen = [
            "generate",
            "--job",
            ident,
            "--kind",
            "projectile" if kind == "projectile" else "fx",
            "--organic",
            "--resolution",
            "512",
            "--seed",
            str(abs(hash(ident)) % 100000),
            "--autostart",
        ]
        if reference_arg:
            gen += ["--reference", str(reference_arg)]
        elif model_arg:
            gen = None
        else:
            gen += ["--prompt", entry["prompt"]]
            _log("  WARN: no reference.png; burgeoning generate will start SD then TRELLIS")

        if gen is not None:
            code, out = _pipeline(gen)
            (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
            if code != 0:
                _log(f"[fail] {ident} generate exit {code} after {time.time() - t0:.0f}s\n{out[-2000:]}")
                return "fail"

        code, out = _pipeline(["prep", "--job", ident])
        (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} prep exit {code}\n{out[-1500:]}")
            return "fail"

        prep_glb = job / "prep" / "model_prep.glb"
        if not prep_glb.is_file():
            _log(f"[fail] {ident} missing {prep_glb}")
            return "fail"

        export_root = job / "sgb_export"
        nif_rel = f"{MESH_FOLDER}/{entry['name']}.nif".replace("\\", "/")
        out_nif = export_root / nif_rel.replace("/", os.sep)
        out_nif.parent.mkdir(parents=True, exist_ok=True)
        mat = entry.get("material") or f"Materials/ArcaneConduit/{entry['name']}.mat"
        mat = mat.replace("/", "\\")
        blender = [
            "export-burgeoning",
            "--model",
            str(prep_glb),
            "--output",
            str(out_nif),
            "--material",
            mat,
            "--kind",
            "proj" if kind == "projectile" else "fx",
            "--vines",
            str(int(entry.get("vine_count") or 6)),
            "--shells",
            str(int(entry.get("shell_count") or 6)),
            "--pods",
            str(int(entry.get("pod_count") or 3)),
            "--target-tris",
            str(target_tris),
        ]
        if kind == "projectile":
            blender += ["--length", str(entry.get("length", 0.42))]
        else:
            blender += [
                "--diameter",
                str(entry.get("diameter", 2.4)),
                "--anchor",
                entry.get("anchor", "center"),
            ]

        sys.path.insert(0, str(ROOT / "SFMAG" / "tools"))
        from blender_runner import parse_json_stdout, run_blender  # noqa: E402

        bcode, bout = run_blender(blender, timeout=1800)
        (LOG.parent / "fx_batch_last.txt").write_text(bout[-16000:], encoding="utf-8")
        payload = parse_json_stdout(bout)
        if bcode != 0 or not payload or not payload.get("ok"):
            err = (payload or {}).get("error") if payload else bout[-2000:]
            _log(f"[fail] {ident} export-burgeoning: {err}")
            return "fail"

        meta_path = job / "job.json"
        meta: dict = {}
        if meta_path.is_file():
            try:
                meta = json.loads(meta_path.read_text(encoding="utf-8"))
            except json.JSONDecodeError:
                meta = {}
        meta["kind"] = kind
        meta.setdefault("steps", []).append(
            {
                "export_burgeoning": payload.get("output_nif"),
                "gel": payload.get("gel"),
                "shells": payload.get("shells"),
                "vines": payload.get("vines"),
                "pods": payload.get("pods"),
                "material": payload.get("material"),
            }
        )
        required = meta.setdefault("bundle_required", [])
        if nif_rel not in [str(r).replace("\\", "/") for r in required]:
            required.append(nif_rel)
        meta_path.write_text(json.dumps(meta, indent=2), encoding="utf-8")

        code, out = _pipeline(["install", "--job", ident])
        (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} install exit {code}\n{out[-1500:]}")
            return "fail"
        if not _done(entry):
            _log(f"[fail] {ident} install ok but missing {_artifact(entry)}")
            return "fail"
        ok, reason = _quality_ok(entry)
        if not ok:
            _log(f"[fail] {ident} installed but {reason}")
            return "fail"
        _log(
            f"[ok]   {ident} MULTI_MESH gel={payload.get('gel')} "
            f"shells={payload.get('shells')} vines={payload.get('vines')} "
            f"pods={payload.get('pods')} -> {_artifact(entry)} in {time.time() - t0:.0f}s"
        )
        return "ok"

    # Electric Orb: TRELLIS capacitor Core, then export-electricorb MULTI_MESH
    # (Internal_Plasma + Shell_* + ArcPoint_*) so FLP can peel / reveal charge.
    # One mesh only — no husk nif. Prefer --energy when remeshing from reference.
    if _kit(entry) == "electricorb":
        job = _job_dir(entry)
        gen = [
            "generate",
            "--job",
            ident,
            "--kind",
            "projectile" if kind == "projectile" else "fx",
            "--energy",
            "--resolution",
            "512",
            "--seed",
            str(abs(hash(ident)) % 100000),
            "--autostart",
        ]
        if reference_arg:
            gen += ["--reference", str(reference_arg)]
        elif model_arg:
            gen = None
        else:
            gen += ["--prompt", entry["prompt"]]
            _log("  WARN: no reference.png; generate will start SD then TRELLIS")

        if gen is not None:
            code, out = _pipeline(gen)
            (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
            if code != 0:
                _log(f"[fail] {ident} generate exit {code} after {time.time() - t0:.0f}s\n{out[-2000:]}")
                return "fail"

        code, out = _pipeline(["prep", "--job", ident, "--hard-surface"])
        (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} prep exit {code}\n{out[-1500:]}")
            return "fail"

        prep_glb = job / "prep" / "model_prep.glb"
        if not prep_glb.is_file():
            _log(f"[fail] {ident} missing {prep_glb}")
            return "fail"

        export_root = job / "sgb_export"
        nif_rel = f"{MESH_FOLDER}/{entry['name']}.nif".replace("\\", "/")
        out_nif = export_root / nif_rel.replace("/", os.sep)
        out_nif.parent.mkdir(parents=True, exist_ok=True)
        mat = entry.get("material") or f"Materials/ArcaneConduit/{entry['name']}.mat"
        mat = mat.replace("/", "\\")
        blender = [
            "export-electricorb",
            "--model",
            str(prep_glb),
            "--output",
            str(out_nif),
            "--material",
            mat,
            "--kind",
            "proj" if kind == "projectile" else "fx",
            "--shells",
            str(int(entry.get("shell_count") or 6)),
            "--arcs",
            str(int(entry.get("arc_count") or 8)),
            "--target-tris",
            str(target_tris),
            "--hard-surface",
        ]
        if kind == "projectile":
            blender += ["--length", str(entry.get("length", 0.42))]
        else:
            blender += [
                "--diameter",
                str(entry.get("diameter", 1.6)),
                "--anchor",
                entry.get("anchor", "center"),
            ]

        sys.path.insert(0, str(ROOT / "SFMAG" / "tools"))
        from blender_runner import parse_json_stdout, run_blender  # noqa: E402

        bcode, bout = run_blender(blender, timeout=1800)
        (LOG.parent / "fx_batch_last.txt").write_text(bout[-16000:], encoding="utf-8")
        payload = parse_json_stdout(bout)
        if bcode != 0 or not payload or not payload.get("ok"):
            err = (payload or {}).get("error") if payload else bout[-2000:]
            _log(f"[fail] {ident} export-electricorb: {err}")
            return "fail"

        meta_path = job / "job.json"
        meta: dict = {}
        if meta_path.is_file():
            try:
                meta = json.loads(meta_path.read_text(encoding="utf-8"))
            except json.JSONDecodeError:
                meta = {}
        meta["kind"] = kind
        meta.setdefault("steps", []).append(
            {
                "export_electricorb": payload.get("output_nif"),
                "plasma": payload.get("plasma"),
                "shells": payload.get("shells"),
                "arcs": payload.get("arcs"),
                "material": payload.get("material"),
            }
        )
        required = meta.setdefault("bundle_required", [])
        if nif_rel not in [str(r).replace("\\", "/") for r in required]:
            required.append(nif_rel)
        meta_path.write_text(json.dumps(meta, indent=2), encoding="utf-8")

        code, out = _pipeline(["install", "--job", ident])
        (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} install exit {code}\n{out[-1500:]}")
            return "fail"
        if not _done(entry):
            _log(f"[fail] {ident} install ok but missing {_artifact(entry)}")
            return "fail"
        ok, reason = _quality_ok(entry)
        if not ok:
            _log(f"[fail] {ident} installed but {reason}")
            return "fail"
        _log(
            f"[ok]   {ident} MULTI_MESH plasma={payload.get('plasma')} "
            f"shells={payload.get('shells')} arcs={payload.get('arcs')} "
            f"-> {_artifact(entry)} in {time.time() - t0:.0f}s"
        )
        return "ok"

    # Lobbing Spell Grenade: TRELLIS cage Core, then export-lobbinggrenade
    # MULTI_MESH (Internal_Spell + Link_*) so FLP peels holding links. Not
    # Electric Orb (ArcPoint / ChargeUnits), not Host of Chains (Chain_*).
    if _kit(entry) == "lobbinggrenade":
        job = _job_dir(entry)
        gen = [
            "generate",
            "--job",
            ident,
            "--kind",
            "projectile" if kind == "projectile" else "fx",
            "--energy",
            "--resolution",
            "512",
            "--seed",
            str(abs(hash(ident)) % 100000),
            "--autostart",
        ]
        if reference_arg:
            gen += ["--reference", str(reference_arg)]
        elif model_arg:
            gen = None
        else:
            gen += ["--prompt", entry["prompt"]]
            _log("  WARN: no reference.png; generate will start SD then TRELLIS")

        if gen is not None:
            code, out = _pipeline(gen)
            (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
            if code != 0:
                _log(f"[fail] {ident} generate exit {code} after {time.time() - t0:.0f}s\n{out[-2000:]}")
                return "fail"

        code, out = _pipeline(["prep", "--job", ident, "--hard-surface"])
        (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} prep exit {code}\n{out[-1500:]}")
            return "fail"

        prep_glb = job / "prep" / "model_prep.glb"
        if not prep_glb.is_file():
            _log(f"[fail] {ident} missing {prep_glb}")
            return "fail"

        export_root = job / "sgb_export"
        nif_rel = f"{MESH_FOLDER}/{entry['name']}.nif".replace("\\", "/")
        out_nif = export_root / nif_rel.replace("/", os.sep)
        out_nif.parent.mkdir(parents=True, exist_ok=True)
        mat = entry.get("material") or f"Materials/ArcaneConduit/{entry['name']}.mat"
        mat = mat.replace("/", "\\")
        blender = [
            "export-lobbinggrenade",
            "--model",
            str(prep_glb),
            "--output",
            str(out_nif),
            "--material",
            mat,
            "--kind",
            "proj" if kind == "projectile" else "fx",
            "--links",
            str(int(entry.get("link_count") or entry.get("shell_count") or 6)),
            "--target-tris",
            str(target_tris),
            "--hard-surface",
        ]
        if kind == "projectile":
            blender += ["--length", str(entry.get("length", 0.44))]
        else:
            blender += [
                "--diameter",
                str(entry.get("diameter", 1.6)),
                "--anchor",
                entry.get("anchor", "center"),
            ]

        sys.path.insert(0, str(ROOT / "SFMAG" / "tools"))
        from blender_runner import parse_json_stdout, run_blender  # noqa: E402

        bcode, bout = run_blender(blender, timeout=1800)
        (LOG.parent / "fx_batch_last.txt").write_text(bout[-16000:], encoding="utf-8")
        payload = parse_json_stdout(bout)
        if bcode != 0 or not payload or not payload.get("ok"):
            err = (payload or {}).get("error") if payload else bout[-2000:]
            _log(f"[fail] {ident} export-lobbinggrenade: {err}")
            return "fail"

        meta_path = job / "job.json"
        meta: dict = {}
        if meta_path.is_file():
            try:
                meta = json.loads(meta_path.read_text(encoding="utf-8"))
            except json.JSONDecodeError:
                meta = {}
        meta["kind"] = kind
        meta.setdefault("steps", []).append(
            {
                "export_lobbinggrenade": payload.get("output_nif"),
                "spell": payload.get("spell"),
                "links": payload.get("links"),
                "material": payload.get("material"),
            }
        )
        required = meta.setdefault("bundle_required", [])
        if nif_rel not in [str(r).replace("\\", "/") for r in required]:
            required.append(nif_rel)
        meta_path.write_text(json.dumps(meta, indent=2), encoding="utf-8")

        code, out = _pipeline(["install", "--job", ident])
        (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} install exit {code}\n{out[-1500:]}")
            return "fail"
        if not _done(entry):
            _log(f"[fail] {ident} install ok but missing {_artifact(entry)}")
            return "fail"
        ok, reason = _quality_ok(entry)
        if not ok:
            _log(f"[fail] {ident} installed but {reason}")
            return "fail"
        _log(
            f"[ok]   {ident} MULTI_MESH spell={payload.get('spell')} "
            f"links={payload.get('links')} "
            f"-> {_artifact(entry)} in {time.time() - t0:.0f}s"
        )
        return "ok"

    # Host of Chains: TRELLIS braided-anchor Core, then export-hostofchains
    # MULTI_MESH (Internal_Iron + Shell_* + Chain_*) so FLP can peel as
    # links latch and ChainCharge fills. Not Host, not Flail, not Electric Orb.
    if _kit(entry) == "hostofchains":
        job = _job_dir(entry)
        gen = [
            "generate",
            "--job",
            ident,
            "--kind",
            "projectile" if kind == "projectile" else "fx",
            "--resolution",
            "512",
            "--seed",
            str(abs(hash(ident)) % 100000),
            "--autostart",
        ]
        if reference_arg:
            gen += ["--reference", str(reference_arg)]
        elif model_arg:
            gen = None
        else:
            gen += ["--prompt", entry["prompt"]]
            _log("  WARN: no reference.png; hostofchains generate will start SD then TRELLIS")

        if gen is not None:
            code, out = _pipeline(gen)
            (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
            if code != 0:
                _log(f"[fail] {ident} generate exit {code} after {time.time() - t0:.0f}s\n{out[-2000:]}")
                return "fail"

        code, out = _pipeline(["prep", "--job", ident, "--hard-surface"])
        (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} prep exit {code}\n{out[-1500:]}")
            return "fail"

        prep_glb = job / "prep" / "model_prep.glb"
        if not prep_glb.is_file():
            _log(f"[fail] {ident} missing {prep_glb}")
            return "fail"

        export_root = job / "sgb_export"
        nif_rel = f"{MESH_FOLDER}/{entry['name']}.nif".replace("\\", "/")
        out_nif = export_root / nif_rel.replace("/", os.sep)
        out_nif.parent.mkdir(parents=True, exist_ok=True)
        mat = entry.get("material") or f"Materials/ArcaneConduit/{entry['name']}.mat"
        mat = mat.replace("/", "\\")
        blender = [
            "export-hostofchains",
            "--model",
            str(prep_glb),
            "--output",
            str(out_nif),
            "--material",
            mat,
            "--kind",
            "proj" if kind == "projectile" else "fx",
            "--shells",
            str(int(entry.get("shell_count") or 6)),
            "--chains",
            str(int(entry.get("chain_count") or 8)),
            "--target-tris",
            str(target_tris),
            "--hard-surface",
        ]
        if kind == "projectile":
            blender += ["--length", str(entry.get("length", 0.44))]
        else:
            blender += [
                "--diameter",
                str(entry.get("diameter", 2.4)),
                "--anchor",
                entry.get("anchor", "center"),
            ]

        sys.path.insert(0, str(ROOT / "SFMAG" / "tools"))
        from blender_runner import parse_json_stdout, run_blender  # noqa: E402

        bcode, bout = run_blender(blender, timeout=1800)
        (LOG.parent / "fx_batch_last.txt").write_text(bout[-16000:], encoding="utf-8")
        payload = parse_json_stdout(bout)
        if bcode != 0 or not payload or not payload.get("ok"):
            err = (payload or {}).get("error") if payload else bout[-2000:]
            _log(f"[fail] {ident} export-hostofchains: {err}")
            return "fail"

        meta_path = job / "job.json"
        meta: dict = {}
        if meta_path.is_file():
            try:
                meta = json.loads(meta_path.read_text(encoding="utf-8"))
            except json.JSONDecodeError:
                meta = {}
        meta["kind"] = kind
        meta.setdefault("steps", []).append(
            {
                "export_hostofchains": payload.get("output_nif"),
                "iron": payload.get("iron"),
                "shells": payload.get("shells"),
                "chains": payload.get("chains"),
                "material": payload.get("material"),
            }
        )
        required = meta.setdefault("bundle_required", [])
        if nif_rel not in [str(r).replace("\\", "/") for r in required]:
            required.append(nif_rel)
        meta_path.write_text(json.dumps(meta, indent=2), encoding="utf-8")

        code, out = _pipeline(["install", "--job", ident])
        (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} install exit {code}\n{out[-1500:]}")
            return "fail"
        if not _done(entry):
            _log(f"[fail] {ident} install ok but missing {_artifact(entry)}")
            return "fail"
        ok, reason = _quality_ok(entry)
        if not ok:
            _log(f"[fail] {ident} installed but {reason}")
            return "fail"
        _log(
            f"[ok]   {ident} MULTI_MESH iron={payload.get('iron')} "
            f"shells={payload.get('shells')} chains={payload.get('chains')} "
            f"-> {_artifact(entry)} in {time.time() - t0:.0f}s"
        )
        return "ok"

    args = [
        "run",
        "--kind",
        kind,
        "--job",
        ident,
        "--name",
        entry["name"],
        "--output-folder",
        MESH_FOLDER,
        "--seed",
        str(abs(hash(ident)) % 100000),
        "--resolution",
        "512",
        "--target-tris",
        str(target_tris),
    ]
    if reference_arg:
        args += ["--reference", str(reference_arg), "--autostart"]
    elif model_arg:
        args += ["--model", str(model_arg)]
    else:
        args += ["--prompt", entry["prompt"], "--autostart"]
        _log("  WARN: no reference.png; this run will start SD then TRELLIS")
    if entry.get("surface") == "organic" or entry.get("organic"):
        args.append("--organic")
    elif entry.get("surface") == "molten":
        args.append("--molten")
    elif entry.get("surface") == "ice":
        args.append("--ice")
    elif entry.get("surface") == "energy":
        args.append("--energy")
    if kind == "projectile":
        args += ["--length", str(entry.get("length", 0.55))]
        if entry.get("pivot"):
            args += ["--pivot", entry["pivot"]]
        if entry.get("material"):
            mat = DATA / entry["material"].replace("/", os.sep)
            if mat.is_file():
                args += ["--material", entry["material"]]
    elif kind == "weapon":
        args += ["--piece", entry.get("piece", "Receiver")]
        args.append("--hide-other")
        if entry.get("material"):
            args += ["--material", entry["material"]]
    else:
        args += [
            "--diameter",
            str(entry.get("diameter", 3.0)),
            "--anchor",
            entry.get("anchor", "center"),
        ]
        if entry.get("material"):
            mat = DATA / entry["material"].replace("/", os.sep)
            if mat.is_file():
                args += ["--material", entry["material"]]

    code, out = _pipeline(args)
    (LOG.parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
    if code != 0:
        _log(f"[fail] {ident} exit {code} after {time.time() - t0:.0f}s\n{out[-2000:]}")
        return "fail"
    if not _done(entry):
        _log(f"[fail] {ident} pipeline ok but missing {_artifact(entry)}")
        return "fail"
    ok, reason = _quality_ok(entry)
    if not ok:
        _log(f"[fail] {ident} installed but {reason}")
        return "fail"
    _log(f"[ok]   {ident} -> {_artifact(entry)} in {time.time() - t0:.0f}s")
    return "ok"


def cmd_status(cat: dict) -> int:
    jobs = cat["jobs"]
    counts = {"ok": 0, "stale": 0, "pending": 0, "by_kind": {}}
    rows = []
    for entry in jobs:
        kind = entry["kind"]
        counts["by_kind"].setdefault(kind, {"ok": 0, "stale": 0, "pending": 0})
        done = _done(entry)
        quality, reason = _quality_ok(entry) if done else (False, "missing")
        if done and quality:
            counts["ok"] += 1
            counts["by_kind"][kind]["ok"] += 1
            mark = "OK"
        elif done:
            counts["stale"] += 1
            counts["by_kind"][kind]["stale"] += 1
            mark = "STALE"
        else:
            counts["pending"] += 1
            counts["by_kind"][kind]["pending"] += 1
            mark = ".."
        extra = f"  {reason}" if mark == "STALE" else ""
        rows.append(f"  {mark:5} {entry['id']:16} {kind:10} {entry.get('school', '')}{extra}")
    print(f"{counts['ok']} ok / {counts['stale']} stale / {counts['pending']} pending  of {len(jobs)}")
    for kind, nums in counts["by_kind"].items():
        print(f"  {kind:10} ok={nums['ok']} stale={nums['stale']} pending={nums['pending']}")
    print("\n".join(rows))
    if STATUS.is_file():
        print(f"\nlast batch status: {STATUS}")
        print(STATUS.read_text(encoding="utf-8")[:2000])
    return 0


def cmd_run(
    cat: dict,
    *,
    only: str | None,
    ident: str | None,
    prefix: str | None = None,
    elin: bool = False,
    dry: bool,
    force: bool = False,
) -> int:
    jobs = cat["jobs"]
    if ident:
        jobs = [j for j in jobs if j["id"] == ident]
        if not jobs:
            print(f"no job id {ident}", file=sys.stderr)
            return 2
    if elin:
        jobs = [
            j
            for j in jobs
            if j.get("elin") or "_elin_" in str(j.get("id", ""))
        ]
        if not jobs:
            print("no elin jobs", file=sys.stderr)
            return 2
    if prefix:
        jobs = [j for j in jobs if str(j.get("id", "")).startswith(prefix)]
        if not jobs:
            print(f"no job id prefix {prefix}", file=sys.stderr)
            return 2
    if only:
        jobs = [j for j in jobs if j["kind"] == only]
    totals = {"ok": 0, "skip": 0, "fail": 0, "dry": 0}
    _log(f"batch start  {len(jobs)} job(s)  only={only or 'all'}  dry={dry}")
    _save_status({"state": "running", "totals": totals, "current": None})

    # Multi-job remesh: keep TRELLIS warm between jobs, then always tear it
    # down so VRAM is free for SA3 / SD / the game. Single-job stops after
    # generate_mesh's finally (default KEEP off).
    prev_keep = os.environ.get("AAMT_TRELLIS_KEEP_SERVER")
    # Cursor stills → TRELLIS-only. Keep TRELLIS warm across Elin unique jobs.
    # Non-unique batches that still call local SD must not hold TRELLIS.
    elin_cursor = bool(elin) and bool(jobs) and all(
        j.get("unique_mesh") or j.get("elin") for j in jobs
    )
    will_sd = (not elin_cursor) and bool(jobs) and any(
        j.get("kind") == "flipbook"
        or (
            not j.get("unique_mesh")
            and not (_job_dir(j) / "input" / "reference.png").is_file()
            and not (_job_dir(j) / "input" / "model.glb").is_file()
        )
        for j in jobs
    )
    batch_keep = (not dry) and len(jobs) > 1 and not will_sd
    if batch_keep:
        os.environ["AAMT_TRELLIS_KEEP_SERVER"] = "1"
        _log("AAMT_TRELLIS_KEEP_SERVER=1 for multi-job batch; will stop at end")
    try:
        for i, entry in enumerate(jobs, 1):
            _save_status(
                {
                    "state": "running",
                    "totals": totals,
                    "current": entry["id"],
                    "index": i,
                    "of": len(jobs),
                }
            )
            _log(f"-- {i}/{len(jobs)} {entry['id']}")
            result = run_one(entry, dry=dry, force=force)
            if result == "ok" and entry.get("unique_mesh"):
                _unique_ok_path(entry).write_text("ok\n", encoding="utf-8")
            totals[result] = totals.get(result, 0) + 1
    finally:
        if prev_keep is None:
            os.environ.pop("AAMT_TRELLIS_KEEP_SERVER", None)
        else:
            os.environ["AAMT_TRELLIS_KEEP_SERVER"] = prev_keep
        if not dry:
            _stop_gpu_servers()

    _save_status({"state": "done", "totals": totals, "current": None})
    _log(f"batch done  {totals}")
    return 0 if totals.get("fail", 0) == 0 else 1


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("status")
    p_run = sub.add_parser("run")
    p_run.add_argument("--only", choices=("projectile", "fx", "flipbook", "weapon"))
    p_run.add_argument("--id", dest="ident")
    p_run.add_argument("--prefix", dest="prefix", help="run jobs whose id starts with this string")
    p_run.add_argument("--elin", action="store_true", help="only Elin jobs (unique TRELLIS per spell)")
    p_run.add_argument("--dry-run", action="store_true")
    p_run.add_argument("--force", action="store_true", help="regenerate even if the NIF already exists")
    args = ap.parse_args()
    cat = _load()
    if args.cmd == "status":
        return cmd_status(cat)
    return cmd_run(
        cat,
        only=args.only,
        ident=args.ident,
        prefix=getattr(args, "prefix", None),
        elin=getattr(args, "elin", False),
        dry=args.dry_run,
        force=getattr(args, "force", False),
    )


if __name__ == "__main__":
    raise SystemExit(main())
