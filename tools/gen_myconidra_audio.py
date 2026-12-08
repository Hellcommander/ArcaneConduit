"""Generate Myconidra predation SFX via AAMT index + Stable Audio 3.

Loads clips from the assets_audio library (sfpaths) (flesh, slime, microscale bugs), mixes
them as init_audio, conditions SA3, writes plugin masters to
Data/Sound/ArcaneConduit/myconidra_*.wav.

Locomotion AFX stays on vanilla NPC_SwimmerA_* Wwise events. These clips
cover latch / drain / maw / bite / spore / egg / feed / escape / hatch.

  python tools/gen_myconidra_audio.py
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
        "event": "myconidra_latch",
        "duration": 1.4,
        "archetype": "alien",
        "strength": 0.72,
        "query": "worm slither wet tendril organic",
        "prompt": (
            "wet fungal tendril lashing out and latching, slime whip grab, "
            "short punchy creature sfx, no music, no voice"
        ),
    },
    {
        "event": "myconidra_drain",
        "duration": 6.0,
        "archetype": "organic",
        "strength": 0.74,
        "query": "slimy texture mosquito suck eating flesh loop",
        "prompt": (
            "looping wet organic suck, slime drain through a fungal maw, "
            "seamless creature loop bed, no music, no voice"
        ),
    },
    {
        "event": "myconidra_maw",
        "duration": 1.8,
        "archetype": "organic",
        "strength": 0.73,
        "query": "insect molting flesh wet organic",
        "prompt": (
            "wet flower petals folding into a maw, flesh and slime, "
            "short creature sfx, no music, no voice"
        ),
    },
    {
        "event": "myconidra_bite",
        "duration": 0.85,
        "archetype": "organic",
        "strength": 0.74,
        "query": "flesh and blood bite chew eating",
        "prompt": (
            "wet flesh bite chew, fungal jaws closing, short punchy "
            "creature hit, no music, no voice"
        ),
    },
    {
        "event": "myconidra_spore",
        "duration": 1.6,
        "archetype": "organic",
        "strength": 0.70,
        "query": "whoosh puff dust organic slime",
        "prompt": (
            "spore cloud puff, wet fungal dust burst, short game sfx, "
            "no music, no voice"
        ),
    },
    {
        "event": "myconidra_egg",
        "duration": 1.5,
        "archetype": "organic",
        "strength": 0.72,
        "query": "slimy texture wet drop flesh",
        "prompt": (
            "wet egg sac dropping into mud, slime splat, short creature "
            "sfx, no music, no voice"
        ),
    },
    {
        "event": "myconidra_feed",
        "duration": 1.8,
        "archetype": "organic",
        "strength": 0.73,
        "query": "bugs eating flesh gulp wet",
        "prompt": (
            "creature feeding gulp, wet organic swallow, short game sfx, "
            "no music, no voice"
        ),
    },
    {
        "event": "myconidra_escape",
        "duration": 1.0,
        "archetype": "organic",
        "strength": 0.70,
        "query": "flesh tear rip wet slime",
        "prompt": (
            "tearing free of a wet tendril, flesh rip and slime snap, "
            "short punchy game sfx, no music, no voice"
        ),
    },
    {
        "event": "myconidra_hatch",
        "duration": 2.0,
        "archetype": "alien",
        "strength": 0.72,
        "query": "insect molting wet crack organic",
        "prompt": (
            "fungal egg hatching, wet shell split and slime birth, "
            "short creature sfx, no music, no voice"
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
