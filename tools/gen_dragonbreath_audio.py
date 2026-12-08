"""Generate Dragon Breath SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Charged elemental exhalation: pressure build, roaring stream, collapse blast.

  python ArcaneConduit/tools/gen_dragonbreath_audio.py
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
        "event": "dragonbreath_charge",
        "duration": 1.6,
        "archetype": "magic",
        "strength": 0.58,
        "prompt": (
            "deep pressurized dragon breath building in the throat, heat and "
            "air pressure rising, rumbling inhale of fire magic, short game "
            "magic sfx, no music"
        ),
    },
    {
        "event": "dragonbreath_stream",
        "duration": 2.2,
        "archetype": "magic",
        "strength": 0.62,
        "prompt": (
            "sustained roaring flame breath cone, deep fire roar with crackling "
            "embers, continuous elemental exhalation stream, short game magic "
            "sfx loopable feel, no music"
        ),
    },
    {
        "event": "dragonbreath_collapse",
        "duration": 1.4,
        "archetype": "impact",
        "strength": 0.64,
        "prompt": (
            "overpressure breath collapse into a violent backblast, fiery "
            "detonation dump, punchy magic impact with ember scatter, short "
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
            unique=True,
        )
        print(f"wrote {out}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
