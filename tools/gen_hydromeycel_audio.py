"""Generate Hydromeycel mist-organ SFX via AAMT index + Stable Audio 3.

Loads swamp/fog/organic refs from the assets_audio library (sfpaths), mixes as init_audio,
conditions SA3, writes plugin masters to
Data/Sound/ArcaneConduit/hydromeycel_*.wav.

Locomotion AFX stays silent of SwimmerA foley. These clips cover the
MadScience mist FSM: puff, looping fog bed, stalk enzyme, settle, death.

  python tools/gen_hydromeycel_audio.py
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
LIBRARY = sfpaths.location("assets_audio")
DEST = (sfpaths.DATA / r"Sound\ArcaneConduit")

sys.path.insert(0, str(SHARED))

from audio_pipeline import generate_audio, search, status  # noqa: E402

JOBS = [
    {
        "event": "hydromeycel_mist",
        "duration": 1.8,
        "archetype": "organic",
        "strength": 0.70,
        "query": "fog mist whoosh puff swamp gas organic",
        "prompt": (
            "dense ground fog exhaling from a wet fungal mat, peptide mist puff, "
            "low whoosh and swamp gas, short game sfx, no music, no voice, no roar"
        ),
    },
    {
        "event": "hydromeycel_loop",
        "duration": 6.0,
        "archetype": "organic",
        "strength": 0.72,
        "query": "fog hiss steam swamp loop organic",
        "prompt": (
            "looping low fog bed, wet membrane pores hissing toxic mist, "
            "seamless swamp gas drone, creature ambience loop, no music, no voice"
        ),
    },
    {
        "event": "hydromeycel_enzyme",
        "duration": 0.9,
        "archetype": "organic",
        "strength": 0.73,
        "query": "slime squirt wet organic inject",
        "prompt": (
            "wet enzyme squirt from a soft iris ring, slime inject, not a jaw bite, "
            "short punchy creature sfx, no music, no voice, no teeth"
        ),
    },
    {
        "event": "hydromeycel_settle",
        "duration": 1.6,
        "archetype": "organic",
        "strength": 0.70,
        "query": "fog settle mud slime wet organic",
        "prompt": (
            "toxic mist pooling into mud, fog settling on a gelatinous mat, "
            "short swamp sfx, no music, no voice"
        ),
    },
    {
        "event": "hydromeycel_death",
        "duration": 2.2,
        "archetype": "organic",
        "strength": 0.72,
        "query": "wet collapse slime deflate organic fog",
        "prompt": (
            "gelatinous fungal mat collapsing, last mist exhalation, wet deflate, "
            "short creature death sfx, no music, no voice, no scream"
        ),
    },
]


def main() -> int:
    info = status(library=LIBRARY)
    print(
        f"[audio] index {info.get('index_dir')}  assets={info.get('assets')}  "
        f"clap={info.get('has_clap_index')}  sa3={info.get('stable_audio')}",
        flush=True,
    )
    if not info.get("has_clap_index") and not info.get("has_tag_index"):
        print("[audio] index missing — run: python audio_pipeline.py ingest --fast", flush=True)
        return 2

    DEST.mkdir(parents=True, exist_ok=True)
    for job in JOBS:
        out = DEST / f"{job['event']}.wav"
        query = str(job["query"])
        print(f"\n== {job['event']}  query={query!r}  arch={job['archetype']} ==", flush=True)
        hits = search(
            query,
            k=8,
            archetype=str(job["archetype"]),
            library=LIBRARY,
        )
        if not hits:
            hits = search(query, k=8, library=LIBRARY)
        for hit in hits[:6]:
            print(f"    {hit.score:6.3f}  {hit.via:14}  {hit.record.label()}", flush=True)

        generate_audio(
            job["prompt"],
            out,
            duration=job["duration"],
            k=8,
            strength=job["strength"],
            archetype=job["archetype"],
            library=LIBRARY,
            engine="stable-audio",
            unique=True,
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
