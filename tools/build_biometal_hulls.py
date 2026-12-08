"""Deprecated entry point — use build_biometal_plugin.py.

Writes Data/MadScience_Biometal.esm (Small master, Starfield.esm only).
Does not master ArcaneConduit.esm.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_biometal_plugin import main  # noqa: E402

if __name__ == "__main__":
    raise SystemExit(main())
