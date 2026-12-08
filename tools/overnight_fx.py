"""Overnight FX generate + ESM compile.

Runs the resume-safe catalog batch twice (second pass retries failures),
then authors HAZD MODLs into ArcaneConduit.esm for whatever NIFs landed.

  python tools/overnight_fx.py
"""

from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import subprocess
import sys
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
TOOLS = ROOT / "ArcaneConduit" / "tools"
PYTHON = sys.executable


def run(script: str, *args: str) -> int:
    cmd = [PYTHON, str(TOOLS / script), *args]
    print(f"+ {' '.join(cmd)}", flush=True)
    return subprocess.call(cmd, cwd=str(TOOLS.parent))


def main() -> int:
    # First pass generates pending jobs. Second pass retries anything that
    # failed; finished artifacts are skipped.
    first = run("run_fx_batch.py", "run")
    second = run("run_fx_batch.py", "run")
    compile_rc = run("spell_design.py", "compile")
    sync_rc = run("sync_docs.py")
    verify_rc = run("verify.py")
    print(
        f"OVERNIGHT_FX_DONE first={first} retry={second} "
        f"compile={compile_rc} sync={sync_rc} verify={verify_rc}",
        flush=True,
    )
    return 0 if compile_rc == 0 and verify_rc == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
