"""Edit overnight Arcane Conduit FX with the shared AAMT tool.

Does not wipe job folders (unlike `asset_pipeline.py run --force`). For each
finished job:

  1. Park the overnight PNG as *_v1.png (once).
  2. SD 3.5 img2img on :1338 (--from-existing) to clean the silhouette.
  3. Meshes: TRELLIS remesh from the edited still, then prep/export/install.
     Flipbooks: re-slice the edited sheet and convert DDS.

  python tools/edit_fx_batch.py status
  python tools/edit_fx_batch.py run
  python tools/edit_fx_batch.py run --id proj_ember
  python tools/edit_fx_batch.py run --only flipbook
  python tools/edit_fx_batch.py run --force   # re-edit even if edited.json exists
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
BRIDGE = ROOT / "SFMAG" / "tools" / "aamt_bridge.py"
JOBS = ROOT / "SFMAG" / "dist" / "jobs"
DATA = ROOT / "Data"
LOG = Path(__file__).resolve().parent / "fx_edit.log"
STATUS = JOBS / "_arcane_fx_edit_status.json"
PYTHON = sys.executable
MESH_FOLDER = "Meshes/ArcaneConduit"
TEX_FOLDER = DATA / "Textures" / "ArcaneConduit"

STRENGTH = {
    "projectile": 0.48,
    "fx": 0.46,
    "flipbook": 0.62,
    "weapon": 0.48,
}

EDIT_SUFFIX = {
    "projectile": (
        "solid closed machined object, orthographic side view, object centered "
        "in frame, isolated on plain grey background, hard surface studio "
        "product photo, no motion blur, no glow, no particles"
    ),
    "fx": (
        "single complete hard-surface shell, orthographic view, object centered "
        "in frame, isolated on plain grey background, studio product photo, "
        "no fire, no smoke, no particles, no glow halo"
    ),
    "flipbook": (
        "every cell filled, same subject centered in every cell, sequential "
        "animation frames, 4x4 sprite sheet, pure black background, no empty "
        "cells, no collage"
    ),
    "weapon": (
        "solid closed machined pistol receiver, orthographic side view, object "
        "centered in frame, isolated on plain grey background, hard surface "
        "studio product photo, sharp chamfered edges, CAD, no clay, no hand, "
        "no barrel, no motion blur, no glow"
    ),
}

NEGATIVES = {
    "projectile": (
        "motion blur, glow, halo, light trail, lens flare, sparks, beam, energy "
        "aura, smoke, fire, transparent, particles, background scene, stars, "
        "multiple objects, text, watermark, hollow casing, hole in the nose, "
        "flat, flat lay, clay, clay render, blob, melted, organic, lumpy"
    ),
    "fx": (
        "fire, flames, smoke, debris, motion blur, glow, halo, lens flare, "
        "sparks, particles, background scene, explosion photo, real explosion, "
        "multiple objects, text, watermark, flat, clay, blob, melted"
    ),
    "flipbook": (
        "photograph, realistic photo, background scene, borders, grid lines, "
        "frame numbers, text, watermark, labels, collage of different subjects, "
        "perspective, depth of field, empty cells, subject in one corner"
    ),
    "weapon": (
        "hand, hands, finger, glove, holster, person, arm, long barrel, rifle, "
        "muzzle flash, motion blur, glow, halo, lens flare, sparks, energy aura, "
        "transparent, particles, background scene, multiple objects, text, watermark, "
        "clay, clay render, blob, melted, organic, rounded blob, lumpy, wax"
    ),
}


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


def _job_dir(entry: dict) -> Path:
    return JOBS / entry["id"]


def _marker(entry: dict) -> Path:
    return _job_dir(entry) / "input" / "edited.json"


def _already_edited(entry: dict) -> bool:
    return _marker(entry).is_file()


# The pipeline prints arrows and other non-cp1252 characters. Captured stdout
# inherits the console codepage, so a successful stage can still die printing
# its own success line -- keep every child on UTF-8. SD's idle timer is raised
# for the same reason a batch keeps the server: reloading the pipeline between
# jobs costs more than holding the VRAM.
CHILD_ENV = {
    "AAMT_SD_KEEP_SERVER": "1",
    "SD_IDLE_SHUTDOWN_SEC": "3600",
    "PYTHONIOENCODING": "utf-8",
    "PYTHONUTF8": "1",
}


def _run(cmd: list[str], *, timeout: int | None = None) -> tuple[int, str]:
    proc = subprocess.run(
        cmd,
        cwd=str(PIPELINE.parent),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout,
        env={**os.environ, **CHILD_ENV},
    )
    return proc.returncode, (proc.stdout or "") + (proc.stderr or "")


def _pipeline(args: list[str], *, timeout: int | None = None) -> tuple[int, str]:
    # --json is a global flag: it keeps stage output machine-readable and off
    # the decorative print paths.
    return _run([PYTHON, str(PIPELINE), *args, "--json"], timeout=timeout)


def _ensure_sd() -> bool:
    """The bridge's img2img call raises if :1338 is down, and SD auto-exits on
    an idle timer, so a long batch has to re-arm it rather than assume it."""
    code, out = _run([PYTHON, str(BRIDGE), "ensure", "image"])
    if code != 0:
        _log(f"[fail] shared SD not available: {out[-600:]}")
        return False
    return True


def _img2img(prompt: str, src: Path, dest: Path, *, strength: float, negative: str, seed: int) -> tuple[int, str]:
    dest.parent.mkdir(parents=True, exist_ok=True)
    return _run(
        [
            PYTHON,
            str(BRIDGE),
            "image",
            prompt,
            "-o",
            str(dest),
            "--from-existing",
            str(src),
            "--strength",
            str(strength),
            "--negative",
            negative,
            "--seed",
            str(seed),
        ]
    )


def _copy_flipbook(entry: dict) -> None:
    job = _job_dir(entry)
    src_dir = job / "dist" / "Textures" / "SFMAG"
    TEX_FOLDER.mkdir(parents=True, exist_ok=True)
    if not src_dir.is_dir():
        return
    for src in src_dir.glob(f"{entry['name']}_color.*"):
        shutil.copy2(src, TEX_FOLDER / src.name)


def _mark(entry: dict, extra: dict) -> None:
    path = _marker(entry)
    path.parent.mkdir(parents=True, exist_ok=True)
    payload = {"edited": _now(), "tool": "aamt-img2img", **extra}
    path.write_text(json.dumps(payload, indent=2), encoding="utf-8")


def _edit_prompt(entry: dict) -> str:
    kind = entry["kind"]
    return f"{entry['prompt']}, {EDIT_SUFFIX[kind]}"


def _seed(entry: dict) -> int:
    return abs(hash(entry["id"] + ":edit")) % 100000


def edit_one(entry: dict, *, force: bool, dry: bool) -> str:
    ident = entry["id"]
    kind = entry["kind"]
    job = _job_dir(entry)
    if not job.is_dir():
        _log(f"[fail] {ident} has no job folder")
        return "fail"
    if _already_edited(entry) and not force:
        _log(f"[skip] {ident} already edited ({_marker(entry)})")
        return "skip"
    if dry:
        _log(f"[dry]  {ident} ({kind}) strength={STRENGTH[kind]}")
        return "dry"

    _log(f"[start] {ident} ({kind}) img2img strength={STRENGTH[kind]}")
    t0 = time.time()
    prompt = _edit_prompt(entry)
    negative = NEGATIVES[kind]
    strength = STRENGTH[kind]
    seed = _seed(entry)

    if kind == "flipbook":
        src = job / "input" / f"{entry['name']}_sheet_src.png"
        if not src.is_file():
            _log(f"[fail] {ident} missing {src}")
            return "fail"
        parked = job / "input" / f"{entry['name']}_sheet_src_v1.png"
        if not parked.is_file():
            shutil.copy2(src, parked)
        edited = job / "input" / f"{entry['name']}_sheet_edit.png"
        code, out = _img2img(prompt, parked, edited, strength=strength, negative=negative, seed=seed)
        (LOG.parent / "fx_edit_last.txt").write_text(out[-8000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} img2img exit {code}\n{out[-1500:]}")
            return "fail"
        shutil.copy2(edited, src)
        code, out = _pipeline(
            [
                "flipbook",
                "--job",
                ident,
                "--name",
                entry["name"],
                "--image",
                str(src),
                "--grid",
                entry.get("grid", "4x4"),
                "--dds",
            ]
        )
        (LOG.parent / "fx_edit_last.txt").write_text(out[-8000:], encoding="utf-8")
        if code != 0:
            _log(f"[fail] {ident} flipbook exit {code}\n{out[-1500:]}")
            return "fail"
        _copy_flipbook(entry)
        _mark(entry, {"strength": strength, "source": str(parked)})
        _log(f"[ok]   {ident} flipbook in {time.time() - t0:.0f}s")
        return "ok"

    src = job / "input" / "reference.png"
    if not src.is_file():
        _log(f"[fail] {ident} missing {src}")
        return "fail"
    parked = job / "input" / "reference_v1.png"
    if not parked.is_file():
        shutil.copy2(src, parked)
    edited = job / "input" / "reference_edit.png"
    code, out = _img2img(prompt, parked, edited, strength=strength, negative=negative, seed=seed)
    (LOG.parent / "fx_edit_last.txt").write_text(out[-8000:], encoding="utf-8")
    if code != 0:
        _log(f"[fail] {ident} img2img exit {code}\n{out[-1500:]}")
        return "fail"
    shutil.copy2(edited, src)

    gen = [
            "generate",
            "--job",
            ident,
            "--reference",
            str(src),
            "--autostart",
            "--seed",
            str(seed),
            "--kind",
            kind,
        ]
    if kind == "weapon":
        gen += ["--piece", entry.get("piece", "Receiver")]
    code, out = _pipeline(gen)
    (LOG.parent / "fx_edit_last.txt").write_text(out[-12000:], encoding="utf-8")
    if code != 0:
        _log(f"[fail] {ident} trellis exit {code}\n{out[-2000:]}")
        return "fail"

    code, out = _pipeline(["prep", "--job", ident])
    if code != 0:
        _log(f"[fail] {ident} prep exit {code}\n{out[-1500:]}")
        return "fail"

    if kind == "projectile":
        export = [
            "export-proj",
            "--job",
            ident,
            "--name",
            entry["name"],
            "--length",
            str(entry.get("length", 0.55)),
            "--output-folder",
            MESH_FOLDER,
        ]
        if entry.get("pivot"):
            export += ["--pivot", entry["pivot"]]
    elif kind == "weapon":
        # Unique Conduit kitbash → export-conduit-weapon (CPA), not Inflictor graft.
        mesh_cfg = ROOT / "SFMAG" / "tools" / "mesh_pipeline.json"
        unique = False
        try:
            unique = bool(json.loads(mesh_cfg.read_text(encoding="utf-8")).get("weapon", {}).get("unique_kitbash"))
        except Exception:
            unique = False
        conduit_piece = entry.get("conduit_piece")
        if unique and not entry.get("force_donor") and not entry.get("donor"):
            if not conduit_piece:
                _log(
                    f"[skip] {ident} unique_kitbash without conduit_piece — "
                    "set catalog conduit_piece (spine|barrel|grip|…)"
                )
                return "skip"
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
            ]
            if entry.get("material"):
                export += ["--material", entry["material"]]
        else:
            export = [
                "export-weapon",
                "--job",
                ident,
                "--name",
                entry["name"],
                "--piece",
                entry.get("piece", "Receiver"),
                "--hide-other",
                "--output-folder",
                MESH_FOLDER,
            ]
            if entry.get("material"):
                export += ["--material", entry["material"]]
            if entry.get("donor"):
                export += ["--donor", str(entry["donor"])]
            if entry.get("force_donor"):
                export.append("--force-donor")
    else:
        export = [
            "export-fx",
            "--job",
            ident,
            "--name",
            entry["name"],
            "--diameter",
            str(entry.get("diameter", 3.0)),
            "--anchor",
            entry.get("anchor", "center"),
            "--output-folder",
            MESH_FOLDER,
        ]
    code, out = _pipeline(export)
    (LOG.parent / "fx_edit_last.txt").write_text(out[-12000:], encoding="utf-8")
    if code != 0:
        _log(f"[fail] {ident} export exit {code}\n{out[-2000:]}")
        return "fail"

    code, out = _pipeline(["install", "--job", ident])
    if code != 0:
        _log(f"[fail] {ident} install exit {code}\n{out[-1500:]}")
        return "fail"

    _mark(entry, {"strength": strength, "source": str(parked)})
    _log(f"[ok]   {ident} remeshed in {time.time() - t0:.0f}s")
    return "ok"


def cmd_status(cat: dict) -> int:
    jobs = cat["jobs"]
    ok = sum(1 for j in jobs if _already_edited(j))
    print(f"{ok}/{len(jobs)} jobs have an AAMT edit pass")
    for entry in jobs:
        flag = "EDIT" if _already_edited(entry) else "raw "
        print(f"  {flag}  {entry['id']:16} {entry['kind']:10} {entry.get('school', '')}")
    if STATUS.is_file():
        print(f"\nlast edit status: {STATUS}")
        print(STATUS.read_text(encoding="utf-8")[:2000])
    return 0


def cmd_run(cat: dict, *, only: str | None, ident: str | None, dry: bool, force: bool) -> int:
    jobs = cat["jobs"]
    if ident:
        jobs = [j for j in jobs if j["id"] == ident]
        if not jobs:
            print(f"no job id {ident}", file=sys.stderr)
            return 2
    if only:
        jobs = [j for j in jobs if j["kind"] == only]
    totals = {"ok": 0, "skip": 0, "fail": 0, "dry": 0}
    _log(f"edit start  {len(jobs)} job(s)  only={only or 'all'}  force={force}  dry={dry}")
    _save_status({"state": "running", "totals": totals, "current": None})

    if not dry and not _ensure_sd():
        _save_status({"state": "failed", "totals": totals, "current": None})
        return 1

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
        result = edit_one(entry, force=force, dry=dry)
        totals[result] = totals.get(result, 0) + 1

    _save_status({"state": "done", "totals": totals, "current": None})
    _log(f"edit done  {totals}")
    print(json.dumps(totals, indent=2))
    return 0 if totals.get("fail", 0) == 0 else 1


def main() -> int:
    parser = argparse.ArgumentParser(description="AAMT img2img edit of overnight FX jobs")
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("status")
    p_run = sub.add_parser("run")
    p_run.add_argument("--only", choices=("projectile", "fx", "flipbook"))
    p_run.add_argument("--id")
    p_run.add_argument("--dry-run", action="store_true")
    p_run.add_argument("--force", action="store_true")
    args = parser.parse_args()
    cat = _load()
    if args.command == "status":
        return cmd_status(cat)
    return cmd_run(
        cat,
        only=args.only,
        ident=args.id,
        dry=args.dry_run,
        force=args.force,
    )


if __name__ == "__main__":
    raise SystemExit(main())
