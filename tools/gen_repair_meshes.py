"""Remesh Repair FX from existing SD refs via Shared TRELLIS only.

SD stays down. Working directory for the mesh stage is Shared:

  the toolkit's Tools/Shared (sfpaths aamt_shared)

  python tools/gen_repair_meshes.py
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

SHARED = sfpaths.location("aamt_shared")
ROOT = sfpaths.GAME_ROOT
JOBS = ROOT / "SFMAG" / "dist" / "jobs"
PIPELINE = ROOT / "SFMAG" / "tools" / "asset_pipeline.py"
CATALOG = Path(__file__).resolve().parent / "fx_catalog.json"
PYTHON = sys.executable

sys.path.insert(0, str(SHARED))

from ai_resources import ensure, make_mesh  # noqa: E402
from sd_http_client import detect_server  # noqa: E402
from trellis_http_client import stop_server  # noqa: E402

IDS = ("fx_repair_sphere", "fx_repair_corrupt", "fx_repair_drone")


def _entry(ident: str) -> dict:
    cat = json.loads(CATALOG.read_text(encoding="utf-8"))
    for job in cat["jobs"]:
        if job["id"] == ident:
            return job
    raise KeyError(ident)


def _mark_hard_surface(ident: str) -> None:
    """Drop leftover energy/organic flags so prep/export apply CAD sharpen."""
    meta_path = JOBS / ident / "job.json"
    meta = json.loads(meta_path.read_text(encoding="utf-8")) if meta_path.is_file() else {}
    meta["name"] = ident
    meta["kind"] = "fx"
    meta["organic"] = False
    meta["surface"] = "hard"
    meta_path.parent.mkdir(parents=True, exist_ok=True)
    meta_path.write_text(json.dumps(meta, indent=2), encoding="utf-8")


def _pipeline(args: list[str]) -> None:
    proc = subprocess.run(
        [PYTHON, str(PIPELINE), *args],
        cwd=str(PIPELINE.parent),
        check=False,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        env={**os.environ, "AAMT_SD_KEEP_SERVER": "0", "PYTHONIOENCODING": "utf-8"},
    )
    out = (proc.stdout or "") + (proc.stderr or "")
    (Path(__file__).resolve().parent / "fx_batch_last.txt").write_text(out[-12000:], encoding="utf-8")
    if proc.returncode != 0:
        raise RuntimeError(f"pipeline {' '.join(args)} failed:\n{out[-2000:]}")
    print(out[-1500:], flush=True)


def main() -> int:
    if detect_server(verbose=False):
        print("[repair-mesh] SD is up on :1338; stop it first (one GPU).", flush=True)
        return 2

    need_mesh: list[str] = []
    for ident in IDS:
        ref = JOBS / ident / "input" / "reference.png"
        glb = JOBS / ident / "input" / "model.glb"
        if not ref.is_file():
            print(f"[repair-mesh] missing {ref}", flush=True)
            return 4
        _mark_hard_surface(ident)
        if glb.is_file() and glb.stat().st_size > 100_000:
            print(f"[repair-mesh] keep existing {ident} glb ({glb.stat().st_size} bytes)", flush=True)
        else:
            need_mesh.append(ident)

    if need_mesh:
        print("[repair-mesh] ensure TRELLIS only", flush=True)
        mesh = ensure("mesh", wait=2400)
        if not mesh.get("ready"):
            print(f"[repair-mesh] TRELLIS failed: {mesh}", flush=True)
            return 3
        try:
            for ident in need_mesh:
                ref = JOBS / ident / "input" / "reference.png"
                glb = JOBS / ident / "input" / "model.glb"
                print(f"\n== TRELLIS {ident} from {ref.name} ==", flush=True)
                if glb.is_file():
                    glb.unlink()
                make_mesh(
                    ref,
                    glb,
                    resolution=512,
                    steps=25,
                    guidance_scale=8.0,
                    mesh_simplify=80,
                    seed=abs(hash(ident)) % 100000,
                    autostart=False,
                )
                print(f"  glb {glb.stat().st_size} bytes", flush=True)
        finally:
            print("[repair-mesh] stopping TRELLIS before Blender export", flush=True)
            stop_server(force=True)
    else:
        print("[repair-mesh] all GLBs present; skipping TRELLIS", flush=True)

    for ident in IDS:
        entry = _entry(ident)
        print(f"\n== export {ident} ==", flush=True)
        prep_glb = JOBS / ident / "prep" / "model_prep.glb"
        if prep_glb.is_file():
            prep_glb.unlink()
        _pipeline(["prep", "--job", ident, "--hard-surface"])
        fx_args = [
            "export-fx",
            "--job",
            ident,
            "--name",
            entry["name"],
            "--diameter",
            str(entry.get("diameter", 2.6)),
            "--anchor",
            entry.get("anchor", "center"),
            "--output-folder",
            "Meshes/ArcaneConduit",
        ]
        if entry.get("material"):
            mat = ROOT / "Data" / entry["material"].replace("/", os.sep)
            if mat.is_file():
                fx_args += ["--material", entry["material"]]
        _pipeline(fx_args)
        _pipeline(["install", "--job", ident])
        nif = ROOT / "Data" / "Meshes" / "ArcaneConduit" / f"{entry['name']}.nif"
        print(f"  installed {nif} ({nif.stat().st_size if nif.is_file() else 0} bytes)", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
