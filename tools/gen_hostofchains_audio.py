"""Generate Host of Chains SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Braided iron web: latch, tension loop, energy pulse, snap/nova.
Not Host (living liquid), not Anchorchain, not Flail, not Electric Orb.

  python ArcaneConduit/tools/gen_hostofchains_audio.py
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
        "event": "hostofchains_open",
        "duration": 1.3,
        "archetype": "magic",
        "strength": 0.56,
        "prompt": (
            "heavy iron chain latching onto metal, grapnel bite and rattling "
            "links locking, short game magic sfx, no music"
        ),
    },
    {
        "event": "hostofchains_loop",
        "duration": 2.4,
        "archetype": "magic",
        "strength": 0.50,
        "prompt": (
            "low mechanical chain creak under tension, rising metallic harmonic "
            "hum of energy in iron links, loopable field bed, short game magic "
            "sfx, no music"
        ),
    },
    {
        "event": "hostofchains_pulse",
        "duration": 0.9,
        "archetype": "magic",
        "strength": 0.58,
        "prompt": (
            "energy pulse traveling down iron chains, metallic ring and spark "
            "hop, short game magic sfx, no music"
        ),
    },
    {
        "event": "hostofchains_snap",
        "duration": 1.3,
        "archetype": "impact",
        "strength": 0.64,
        "prompt": (
            "iron chain snapping under tension then chain nova burst, sharp "
            "metallic shatter and shrapnel, short game impact, no music"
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
