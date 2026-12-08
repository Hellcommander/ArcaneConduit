"""Generate Electric Orb SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Hanging capacitor trigger: spawn zap, charge hum, arc snap, EMP bloom, rupture.
Not lightning_* (Ball Lightning) and not magmaorb_*.

  python ArcaneConduit/tools/gen_electricorb_audio.py
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import os
import sys
from pathlib import Path

os.environ.setdefault("AAMT_AUDIO_UNIQUE", "1")

SHARED = sfpaths.location("aamt_shared")
DEST = (sfpaths.DATA / r"Sound\ArcaneConduit")

sys.path.insert(0, str(SHARED))

from audio_pipeline import generate_audio  # noqa: E402

JOBS = [
    {
        "event": "electricorb_spawn",
        "duration": 1.1,
        "archetype": "magic",
        "strength": 0.56,
        "prompt": (
            "contained electric capacitor orb igniting, sharp high-frequency "
            "zap and charged sphere whoosh, short game magic sfx, no music"
        ),
    },
    {
        "event": "electricorb_loop",
        "duration": 2.4,
        "archetype": "magic",
        "strength": 0.50,
        "prompt": (
            "high-frequency electrical hum of a charged plasma capacitor, "
            "rising static crackle corona, loopable game magic drone, no music"
        ),
    },
    {
        "event": "electricorb_arc",
        "duration": 0.9,
        "archetype": "impact",
        "strength": 0.62,
        "prompt": (
            "sharp branching lightning arc zap from a small orb, punchy "
            "electric snap, short game impact, no music"
        ),
    },
    {
        "event": "electricorb_emp",
        "duration": 1.5,
        "archetype": "impact",
        "strength": 0.64,
        "prompt": (
            "blue-white EMP bloom from an overloaded capacitor, low rumble "
            "and electromagnetic burst, punchy game explosion, no music"
        ),
    },
    {
        "event": "electricorb_rupture",
        "duration": 1.4,
        "archetype": "impact",
        "strength": 0.66,
        "prompt": (
            "electric orb rupturing, plasma shell cracking with a voltaic "
            "shockwave, short game explosion, no music"
        ),
    },
]


def main() -> int:
    DEST.mkdir(parents=True, exist_ok=True)
    for job in JOBS:
        out = DEST / f"{job['event']}.wav"
        print(f"\n== {job['event']} {job['duration']}s ==", flush=True)
        generate_audio(
            job["prompt"],
            out,
            duration=job["duration"],
            k=4,
            strength=job["strength"],
            archetype=job["archetype"],
            engine="stable-audio",
            unique=True,
        )
        print(f"wrote {out}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
