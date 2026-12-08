"""Generate Rat Swarm SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Tiny liquid-construct rodents: spawn slosh+chitter, scuttle loop, bite, death.
Not Host (GPU liquid merge), not Device drones, not Hydra, not Horror.

  python ArcaneConduit/tools/gen_ratswarm_audio.py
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
        "event": "ratswarm_spawn",
        "duration": 1.15,
        "archetype": "magic",
        "strength": 0.54,
        "tags": ["magic", "spell", "wet", "creature"],
        "prompt": (
            "barrel eject of dozens of tiny liquid-gel rodents, wet viscera slosh "
            "then a chorus of high tiny chitters, condensation pop of slurry, "
            "short punchy game magic sfx, no music, no roar, no explosion"
        ),
    },
    {
        "event": "ratswarm_scuttle",
        "duration": 2.2,
        "archetype": "magic",
        "strength": 0.46,
        "tags": ["magic", "creature", "loop", "wet"],
        "prompt": (
            "soft mass of tiny gel rodents scuttling, wet patter of many small "
            "feet and faint chitter bed, loopable swarm movement, short game "
            "magic sfx, no music, no growl"
        ),
    },
    {
        "event": "ratswarm_bite",
        "duration": 0.45,
        "archetype": "impact",
        "strength": 0.50,
        "tags": ["impact", "creature", "wet", "short"],
        "prompt": (
            "tiny gel rodent nipping bite, wet snap and a short high chitter, "
            "micro impact game sfx, no music, no boom, no roar"
        ),
    },
    {
        "event": "ratswarm_death",
        "duration": 0.70,
        "archetype": "magic",
        "strength": 0.52,
        "tags": ["magic", "spell", "wet", "short"],
        "prompt": (
            "tiny liquid construct popping apart, wet crackle and slurry splat, "
            "short dissipating chitter, micro burst game magic sfx, no music, "
            "no explosion, no roar"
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
        if only and job["event"] != only and job["event"] != f"ratswarm_{only}":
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
