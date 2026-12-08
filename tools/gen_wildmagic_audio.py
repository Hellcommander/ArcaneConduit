"""Generate Wildmagic SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Chaos meta-tag cues: InstabilityPulse dump and TriggerChaos microburst.
Retrieves archive DNA, conditions SA3 with init_audio, writes masters to
Data/Sound/ArcaneConduit/wildmagic_*.wav.

Uses the shared backend default: hybrid GPU DiT + CPU/RAM conditioner,
VRAM capped at AAMT_STABLE_AUDIO_GPU_FRACTION (default 60%).

  python ArcaneConduit/tools/gen_wildmagic_audio.py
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

# Keep SA3 off torch.compile / Dynamo (Windows triton gap).
os.environ.setdefault("TORCHDYNAMO_DISABLE", "1")
os.environ.setdefault("TORCH_COMPILE_DISABLE", "1")
os.environ.setdefault("AAMT_AUDIO_UNIQUE", "1")

SHARED = sfpaths.location("aamt_shared")
DEST = (sfpaths.DATA / r"Sound\ArcaneConduit")
LIBRARY = sfpaths.location("assets_audio")

sys.path.insert(0, str(SHARED))

from audio_pipeline import generate_audio  # noqa: E402

JOBS = [
    {
        "event": "wildmagic_pulse",
        "duration": 1.6,
        "archetype": "magic",
        "strength": 0.58,
        "tags": ["chaos", "dimensional", "portal", "magic"],
        "prompt": (
            "wild magic chaos surge exploding outward, dark fantasy chaos "
            "detonation with dimensional portal rip and dissonant shimmer, "
            "unstable arcane pulse boom, punchy short game magic impact sfx, "
            "no music"
        ),
    },
    {
        "event": "wildmagic_crackle",
        "duration": 1.1,
        "archetype": "magic",
        "strength": 0.55,
        "tags": ["electric", "spark", "magic", "spell"],
        "prompt": (
            "wild magic electric arcane crackle microburst, sudden electric "
            "spell glitch snap with warped sparkle and brief unstable hiss, "
            "short spontaneous magic surge game sfx, no music"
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
            tags=job.get("tags"),
            engine="stable-audio",
            unique=True,
            library=LIBRARY,
            model_name=os.environ.get("AAMT_STABLE_AUDIO_MODEL", "small-sfx"),
        )
        print(f"wrote {out}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
