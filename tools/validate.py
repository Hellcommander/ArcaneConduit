"""Structurally validate Starfield plugins.

    python validate.py Data\\poisons.esm Data\\MadScience_AlchemistBombs.esp
    python validate.py --all
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from sfplugin import validate_plugin  # noqa: E402

ROOT = sfpaths.GAME_ROOT
DATA = ROOT / "Data"


def run(path: Path) -> bool:
    if not path.is_file():
        print(f"!! missing: {path}")
        return False
    t0 = time.perf_counter()
    problems = validate_plugin(path)
    dt = time.perf_counter() - t0
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    status = "OK  " if not problems else "FAIL"
    print(f"{status} {path.name}  {summary}  ({dt:.1f}s)")
    for p in problems:
        print(f"       - {p}")
    return not problems


def main(argv: list[str]) -> int:
    if not argv or argv == ["--all"]:
        targets = sorted(DATA.glob("*.es[mp]"))
    else:
        targets = []
        for a in argv:
            p = Path(a)
            if p.is_absolute():
                targets.append(p)
                continue
            # A bare plugin name is far more likely to mean Data\ than the
            # game root, so prefer whichever actually exists.
            for cand in (ROOT / a, DATA / a):
                if cand.is_file():
                    targets.append(cand)
                    break
            else:
                targets.append(ROOT / a)
    ok = True
    for t in targets:
        ok &= run(t)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
