"""Generate Magma Orb SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Pressurized dense-iron vessel: throw rumble, intact loop, crack, rupture
roar, lingering lava. Shell is iron/ember, not glass.

  python ArcaneConduit/tools/gen_magmaorb_audio.py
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
        "event": "magmaorb_spawn",
        "duration": 1.2,
        "archetype": "magic",
        "strength": 0.58,
        "prompt": (
            "heavy molten iron orb thrown, deep volcanic whoosh with dense "
            "metal mass and lava weight, short game magic sfx, no music"
        ),
    },
    {
        "event": "magmaorb_loop",
        "duration": 2.4,
        "archetype": "magic",
        "strength": 0.52,
        "prompt": (
            "deep pressurized magma rumble inside a dense iron vessel, low "
            "volcanic boil and heat hiss, loopable game magic drone, no music"
        ),
    },
    {
        "event": "magmaorb_crack",
        "duration": 1.1,
        "archetype": "impact",
        "strength": 0.60,
        "prompt": (
            "dense searing iron shell cracking under pressure, metal fracture "
            "with lava hiss leak, short game impact, no music"
        ),
    },
    {
        "event": "magmaorb_rupture",
        "duration": 1.6,
        "archetype": "impact",
        "strength": 0.68,
        "prompt": (
            "violent magma orb explosion, deep volcanic roar, slag shrapnel "
            "and fire shockwave, punchy game explosion, no music"
        ),
    },
    {
        "event": "magmaorb_lava",
        "duration": 2.2,
        "archetype": "magic",
        "strength": 0.50,
        "prompt": (
            "bubbling lava pool after eruption, thick molten rock simmer and "
            "ember crackle, lingering game hazard sfx, no music"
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
