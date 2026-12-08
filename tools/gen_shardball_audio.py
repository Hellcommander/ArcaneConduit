"""Generate Crystalline Shardball SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Retrieves ice / glass archive DNA, conditions SA3 with init_audio, writes
plugin masters to Data/Sound/ArcaneConduit/shardball_*.wav.

  python ArcaneConduit/tools/gen_shardball_audio.py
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
        "event": "shardball_spawn",
        "duration": 1.4,
        "archetype": "magic",
        "strength": 0.58,
        "prompt": (
            "crystalline ice sphere forming and launching, cold glassy whoosh, "
            "faceted ice projectile spawn, short punchy game magic sfx, no music"
        ),
    },
    {
        "event": "shardball_bounce",
        "duration": 0.7,
        "archetype": "impact",
        "strength": 0.55,
        "prompt": (
            "hard ice crystal ricochet hit, sharp glassy clack, short rebound "
            "impact, game sfx, no music"
        ),
    },
    {
        "event": "shardball_shatter",
        "duration": 1.8,
        "archetype": "impact",
        "strength": 0.60,
        "prompt": (
            "crystalline ice sphere shattering into razor shards, broken glass "
            "and frozen crystal crack burst, bright edge glints, punchy game "
            "impact, no music"
        ),
    },
    {
        "event": "shardball_shard",
        "duration": 0.9,
        "archetype": "impact",
        "strength": 0.55,
        "prompt": (
            "single ice shard streak and sting hit, thin crystalline whistle "
            "then sharp ice chip impact, short game sfx, no music"
        ),
    },
    {
        "event": "shardball_react",
        "duration": 1.2,
        "archetype": "magic",
        "strength": 0.55,
        "prompt": (
            "ice reacting with heat and metal, melt hiss plus brittle crystal "
            "stress crackle, short elemental reaction game sfx, no music"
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
