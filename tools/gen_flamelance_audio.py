"""Generate Flame Lance SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Charge → throw flame spear: condense, held rumble, throw whoosh, impact nova.

  python ArcaneConduit/tools/gen_flamelance_audio.py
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

JOBS = [
    {
        "event": "flamelance_charge",
        "duration": 1.2,
        "archetype": "magic",
        "strength": 0.56,
        "prompt": (
            "flame spear condensing in the hand, heat and pressure building, "
            "crackling fire magic charge-up, short game magic sfx, no music"
        ),
    },
    {
        "event": "flamelance_stream",
        "duration": 2.0,
        "archetype": "magic",
        "strength": 0.60,
        "prompt": (
            "held flaming spear rumble, dense crackling fire in a solid "
            "lance shape, loopable heat pressure not a wide breath cone, "
            "short game magic sfx, no music"
        ),
    },
    {
        "event": "flamelance_throw",
        "duration": 0.9,
        "archetype": "magic",
        "strength": 0.62,
        "prompt": (
            "thrown flame spear whoosh, sharp fire lance leaving the hand, "
            "fast pressurized heat projectile flyby, short game magic sfx, "
            "no music"
        ),
    },
    {
        "event": "flamelance_collapse",
        "duration": 1.3,
        "archetype": "impact",
        "strength": 0.64,
        "prompt": (
            "flame spear impact burst, thrown fire lance hits and dumps "
            "heat, punchy magic detonation with ember scatter, short "
            "game impact, no music"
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
        )
        print(f"wrote {out}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
