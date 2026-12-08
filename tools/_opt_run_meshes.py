"""Stage Cursor stills into SFMAG jobs and run TRELLIS → bake → mat export → install.

  python ArcaneConduit/tools/_opt_run_meshes.py
  python ArcaneConduit/tools/_opt_run_meshes.py --only proj_cograil
  python ArcaneConduit/tools/_opt_run_meshes.py --reexport-only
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
import subprocess
import sys
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
ASSETS = sfpaths.location("cursor_assets")
JOBS = ROOT / "SFMAG" / "dist" / "jobs"
PY = sys.executable
PIPE = ROOT / "SFMAG" / "tools" / "asset_pipeline.py"
BAKE = ROOT / "ArcaneConduit" / "tools" / "weapon_assets.py"

# stem -> (kind, length_or_diameter, anchor|None, still filename)
MESHES = {
    "proj_cograil": ("projectile", 0.70, None, "proj_cograil_ref.png"),
    "proj_lumenspike": ("projectile", 0.68, None, "proj_lumenspike_ref.png"),
    "proj_starnail": ("projectile", 0.62, None, "proj_starnail_ref.png"),
    "proj_mirrorshard": ("projectile", 0.48, None, "proj_mirrorshard_ref.png"),
    "proj_cryotooth": ("projectile", 0.42, None, "proj_cryotooth_ref.png"),
    "fx_beaconstake": ("fx", 2.4, "base", "fx_beaconstake_ref.png"),
    "fx_hardlightfence": ("fx", 3.0, "base", "fx_hardlightfence_ref.png"),
    "fx_mainspring": ("fx", 2.0, "base", "fx_mainspring_ref.png"),
    "fx_glyphlatch": ("fx", 2.2, "base", "fx_glyphlatch_ref.png"),
    "fx_furnacebreath": ("fx", 2.2, "center", "fx_furnacebreath_ref.png"),
    "fx_ratchet": ("fx", 2.0, "center", "fx_ratchet_ref.png"),
    "fx_watchbeam": ("fx", 2.2, "base", "fx_watchbeam_ref.png"),
    "fx_umbrapool": ("fx", 2.6, "base", "fx_umbrapool_ref.png"),
    "fx_staticlattice": ("fx", 2.8, "center", "fx_staticlattice_ref.png"),
    "fx_coverfan": ("fx", 2.6, "base", "fx_coverfan_ref.png"),
    "fx_suppresslane": ("fx", 2.8, "base", "fx_suppresslane_ref.png"),
    "fx_eclipseshutter": ("fx", 2.4, "center", "fx_eclipseshutter_ref.png"),
    "fx_ionshear": ("fx", 2.8, "center", "fx_ionshear_ref.png"),
    "fx_sigilnest": ("fx", 2.2, "base", "fx_sigilnest_ref.png"),
    "fx_oathwire": ("fx", 2.2, "base", "fx_oathwire_ref.png"),
    "fx_killbox": ("fx", 3.0, "base", "fx_killbox_ref.png"),
    "fx_shadowhinge": ("fx", 2.4, "base", "fx_shadowhinge_ref.png"),
    "fx_prismward": ("fx", 2.2, "center", "fx_prismward_ref.png"),
    "fx_pressurelid": ("fx", 2.8, "base", "fx_pressurelid_ref.png"),
    "fx_pilotseal": ("fx", 1.8, "center", "fx_pilotseal_ref.png"),
    "fx_gravtether": ("fx", 2.0, "center", "fx_gravtether_ref.png"),
    "fx_breachmark": ("fx", 1.6, "center", "fx_breachmark_ref.png"),
}


def run(cmd: list[str]) -> int:
    print("+", " ".join(cmd), flush=True)
    return subprocess.call(cmd, cwd=str(ROOT))


def stage(stem: str, still: str) -> Path:
    src = ASSETS / still
    if not src.is_file():
        raise FileNotFoundError(src)
    run([str(PY), str(PIPE), "new-job", stem, "--force"])
    dest = JOBS / stem / "input" / "ref.png"
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dest)
    return dest


def reexport(stem: str, kind: str, size: float, anchor: str | None) -> int:
    mat = f"Materials/ArcaneConduit/{stem}.mat"
    if kind == "projectile":
        return run(
            [
                str(PY),
                str(PIPE),
                "export-proj",
                "--job",
                stem,
                "--name",
                stem,
                "--length",
                str(size),
                "--material",
                mat,
                "--output-folder",
                "Meshes/ArcaneConduit",
            ]
        )
    cmd = [
        str(PY),
        str(PIPE),
        "export-fx",
        "--job",
        stem,
        "--name",
        stem,
        "--diameter",
        str(size),
        "--material",
        mat,
        "--output-folder",
        "Meshes/ArcaneConduit",
    ]
    if anchor:
        cmd.extend(["--anchor", anchor])
    return run(cmd)


def process(stem: str, *, skip_run: bool = False) -> int:
    kind, size, anchor, still = MESHES[stem]
    if not skip_run:
        ref = stage(stem, still)
        cmd = [
            str(PY),
            str(PIPE),
            "run",
            "--kind",
            kind,
            "--job",
            stem,
            "--name",
            stem,
            "--reference",
            str(ref),
            "--output-folder",
            "Meshes/ArcaneConduit",
            "--autostart",
        ]
        if kind == "projectile":
            cmd.extend(["--length", str(size)])
        else:
            cmd.extend(["--diameter", str(size)])
            if anchor:
                cmd.extend(["--anchor", anchor])
        rc = run(cmd)
        if rc != 0:
            return rc
        rc = run([str(PY), str(BAKE), "bake", "--job", stem, "--stem", stem])
        if rc != 0:
            return rc
    rc = reexport(stem, kind, size, anchor)
    if rc != 0:
        return rc
    return run([str(PY), str(PIPE), "install", "--job", stem])


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", action="append", default=[])
    ap.add_argument("--reexport-only", action="store_true")
    ap.add_argument("--skip-existing", action="store_true")
    args = ap.parse_args()
    stems = args.only or list(MESHES.keys())
    failed = []
    for stem in stems:
        nif = ROOT / "Data" / "Meshes" / "ArcaneConduit" / f"{stem}.nif"
        mat = ROOT / "Data" / "Materials" / "ArcaneConduit" / f"{stem}.mat"
        if args.skip_existing and nif.is_file() and mat.is_file() and not args.reexport_only:
            print(f"skip {stem} (exists)", flush=True)
            # still stamp material if missing from nif run
            if reexport(stem, *MESHES[stem][:3]) == 0:
                run([str(PY), str(PIPE), "install", "--job", stem])
            continue
        print(f"\n==== {stem} ====", flush=True)
        try:
            rc = process(stem, skip_run=args.reexport_only and nif.is_file())
        except FileNotFoundError as e:
            print(f"missing still: {e}", flush=True)
            failed.append(stem)
            continue
        if rc != 0:
            failed.append(stem)
    print("failed:", failed)
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
