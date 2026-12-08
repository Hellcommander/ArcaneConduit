"""Generate remaining Opt module SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

  python ArcaneConduit/tools/gen_opt_modules_audio.py
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import sys
from pathlib import Path

SHARED = sfpaths.location("aamt_shared")
DEST = (sfpaths.DATA / r"Sound\ArcaneConduit")

sys.path.insert(0, str(SHARED))

from audio_pipeline import generate_audio  # noqa: E402

# (prefix, theme prompt fragment)
MODULES = [
    ("glyph", "etched floor rune glyph arming and latching"),
    ("watchrune", "watching hardpoint rune turret thin beam"),
    ("lane", "hard-light linear lane fence zone"),
    ("starspike", "hard-light star spike pin"),
    ("umbra", "umbra shadow pool shutter"),
    ("stake", "planted photonics beacon stake"),
    ("prism", "hard-light prism ward reflect"),
    ("cryocrust", "cryonic brittle ice crust crack"),
    ("tacticsdash", "tactical flank dash shove"),
    ("breachmark", "hull seam breach mark stamp"),
    ("tracernet", "tracer net web mark"),
    ("pilotseal", "DEST machine seal plate"),
    ("gravtether", "gravitic tether yank hold"),
    ("lattice", "voltaic static lattice threads"),
]

EVENTS = [
    ("spawn", 0.85, "magic", 0.55, "igniting, short game magic sfx, no music"),
    ("loop", 2.0, "magic", 0.48, "sustained drone, loopable game magic, no music"),
    ("hit", 0.8, "impact", 0.60, "contact hit, short game impact, no music"),
    ("break", 1.0, "impact", 0.58, "collapse end, short game impact, no music"),
]


def main() -> int:
    DEST.mkdir(parents=True, exist_ok=True)
    for prefix, theme in MODULES:
        for suffix, dur, arch, strength, tail in EVENTS:
            event = f"{prefix}_{suffix}"
            out = DEST / f"{event}.wav"
            prompt = f"{theme} {tail}"
            print(f"\n== {event} {dur}s ==", flush=True)
            generate_audio(
                prompt,
                out,
                duration=dur,
                k=4,
                strength=strength,
                archetype=arch,
                engine="stable-audio",
            )
            print(f"wrote {out}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
