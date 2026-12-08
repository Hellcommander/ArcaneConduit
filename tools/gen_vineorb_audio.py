"""Generate Caustic Vine Orb SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Wet corrosive vessel: charge pressure, vine latch, throw, rupture dump, hiss.

  python ArcaneConduit/tools/gen_vineorb_audio.py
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
        "event": "vineorb_charge",
        "duration": 1.6,
        "archetype": "magic",
        "strength": 0.55,
        "prompt": (
            "pressurized acid vessel filling, wet organic vines tightening, "
            "corrosive liquid slosh under pressure, short game magic sfx, no music"
        ),
    },
    {
        "event": "vineorb_latch",
        "duration": 0.8,
        "archetype": "impact",
        "strength": 0.55,
        "prompt": (
            "wet vine tendril latching onto flesh, sticky organic snap, "
            "short game impact, no music"
        ),
    },
    {
        "event": "vineorb_throw",
        "duration": 0.9,
        "archetype": "magic",
        "strength": 0.58,
        "prompt": (
            "throwing a heavy liquid-filled glass orb, wet whoosh, sealed "
            "acid container launch, short punchy game sfx, no music"
        ),
    },
    {
        "event": "vineorb_pop",
        "duration": 1.5,
        "archetype": "impact",
        "strength": 0.62,
        "prompt": (
            "acid container rupturing, glass vessel burst dumping corrosive "
            "liquid forward, wet splash burst, punchy game impact, no music"
        ),
    },
    {
        "event": "vineorb_hiss",
        "duration": 1.4,
        "archetype": "magic",
        "strength": 0.55,
        "prompt": (
            "wet corrosive spray hiss, acid vapor after a liquid dump, "
            "chemical sizzle, short game sfx, no music"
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
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
