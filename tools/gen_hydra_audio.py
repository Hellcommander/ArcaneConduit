"""Generate Hydra split SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Multi-head split: fractured energy trails and a multi-tone splitting crack.
Retrieves archive DNA, conditions SA3 with init_audio, writes masters to
Data/Sound/ArcaneConduit/hydra_*.wav.

Uses the shared backend default: hybrid GPU DiT + CPU/RAM conditioner,
VRAM capped at AAMT_STABLE_AUDIO_GPU_FRACTION (default 60%).

  python ArcaneConduit/tools/gen_hydra_audio.py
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
        "event": "hydra_split",
        "duration": 1.3,
        "archetype": "magic",
        "strength": 0.58,
        "tags": ["magic", "spell", "energy", "shatter"],
        "prompt": (
            "arcane hydra spell splitting into multiple heads, fractured energy "
            "trails branching outward, chaotic branching arcs and a multi-tone "
            "splitting crack, short punchy game magic sfx, no music"
        ),
    },
    {
        "event": "hydra_cascade",
        "duration": 1.15,
        "archetype": "magic",
        "strength": 0.52,
        "tags": ["magic", "spark", "delay", "spell"],
        "prompt": (
            "delayed hydra cascade pop, delayed arcane fission with a short "
            "instability crackle then a second split burst, lingering hazard "
            "magic game sfx, no music"
        ),
    },
    {
        "event": "hydra_crackle",
        "duration": 0.55,
        "archetype": "magic",
        "strength": 0.48,
        "tags": ["magic", "spark", "spell", "short"],
        "prompt": (
            "tiny hydra head spawn crackle, short sharp ember-mana spark with a "
            "thin serpentine hiss as one head forks off, dry micro burst game "
            "magic sfx, no music, no boom"
        ),
    },
]


def main() -> int:
    DEST.mkdir(parents=True, exist_ok=True)
    force = "--force" in sys.argv
    only = None
    if "--only" in sys.argv:
        i = sys.argv.index("--only")
        if i + 1 < len(sys.argv):
            only = sys.argv[i + 1].strip()
    for job in JOBS:
        if only and job["event"] != only and job["event"] != f"hydra_{only}":
            continue
        out = DEST / f"{job['event']}.wav"
        if out.is_file() and not force and only is None:
            print(f"skip {out.name} (exists; pass --force to redo)", flush=True)
            continue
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
