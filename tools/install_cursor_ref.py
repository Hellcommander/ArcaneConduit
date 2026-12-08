#!/usr/bin/env python3
"""Install a Cursor GenerateImage still as the TRELLIS reference for a job.

  python ArcaneConduit/tools/install_cursor_ref.py --job proj_elin_... --src path/to.png
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import shutil
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
JOBS = ROOT / "SFMAG" / "dist" / "jobs"


def install(job_id: str, src: Path) -> Path:
    if not src.is_file():
        raise SystemExit(f"missing source image: {src}")
    dest_dir = JOBS / job_id / "input"
    dest_dir.mkdir(parents=True, exist_ok=True)
    for name in ("reference.png", "ref.png"):
        shutil.copy2(src, dest_dir / name)
    marker = JOBS / job_id / "cursor_ref.ok"
    marker.write_text(f"{src}\n", encoding="utf-8")
    # New Cursor still invalidates a prior unique remesh stamp.
    ok = JOBS / job_id / "unique_mesh.ok"
    if ok.is_file():
        ok.unlink()
    for stale in (
        JOBS / job_id / "input" / "model.glb",
        JOBS / job_id / "prep" / "model_prep.glb",
        JOBS / f"_{job_id}_resume.glb",
    ):
        if stale.is_file():
            stale.unlink()
    print(f"installed {job_id} <- {src}")
    return dest_dir / "reference.png"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--job", required=True)
    ap.add_argument("--src", required=True, type=Path)
    args = ap.parse_args()
    install(args.job, args.src)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
