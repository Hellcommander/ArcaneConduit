"""Generate Dimensional Rift SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Retrieves archive DNA, conditions SA3 with init_audio, writes plugin masters
to Data/Sound/ArcaneConduit/rift_*.wav. Run from anywhere:

  python tools/gen_rift_audio.py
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
        "event": "rift_open",
        "duration": 2.0,
        "archetype": "magic",
        "strength": 0.58,
        "prompt": (
            "dimensional rift tearing open, sharp fabric-of-space rip, "
            "subharmonic whoosh into a violet aperture, short punchy game sfx, no music"
        ),
    },
    {
        "event": "rift_loop",
        "duration": 6.0,
        "archetype": "ambience",
        "strength": 0.62,
        "prompt": (
            "looping low subharmonic hum of a stable dimensional aperture, "
            "warped space drone, slow pulsing energy torus, seamless game loop bed, no music"
        ),
    },
    {
        "event": "rift_warn",
        "duration": 2.5,
        "archetype": "magic",
        "strength": 0.55,
        "prompt": (
            "rising dissonant pitch as a dimensional rift overloads, unstable space warning, "
            "tense metallic shimmer climbing, short game sfx, no music"
        ),
    },
    {
        "event": "rift_collapse",
        "duration": 3.0,
        "archetype": "impact",
        "strength": 0.58,
        "prompt": (
            "catastrophic dimensional rift collapse, sharp tearing snap, sub bass boom, "
            "shards of space, punchy game impact, no music"
        ),
    },
    {
        "event": "rift_transfer",
        "duration": 1.6,
        "archetype": "magic",
        "strength": 0.55,
        "prompt": (
            "object passing through a dimensional portal mouth, spatial whoosh with latency flutter, "
            "short teleport transit sfx, no music"
        ),
    },
    {
        "event": "rift_shard",
        "duration": 1.2,
        "archetype": "impact",
        "strength": 0.55,
        "prompt": (
            "tiny shard of unstable space cracking like glass and digital glitch, "
            "short debris hit, game sfx, no music"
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
