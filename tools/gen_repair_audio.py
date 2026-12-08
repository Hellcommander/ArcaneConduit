"""Generate Repair Sphere SFX via AAMT index + Stable Audio 3.

Retrieves from the assets_audio library's _aamt_index (CLAP + tag + spectral),
conditions SA3 with those clips as init_audio, writes plugin masters to
Data/Sound/ArcaneConduit/repair_*.wav.

  python tools/gen_repair_audio.py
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
        "event": "repair_open",
        "duration": 1.8,
        "archetype": "magic",
        "tags": ("spell",),
        "strength": 0.72,
        "query": "electric spell heal whoosh crystal chime",
        "prompt": (
            "electric spell heal whoosh crystal chime, sci-fi medical sanctuary "
            "orb blooming open, short punchy game heal sfx, no music, no voice"
        ),
    },
    {
        "event": "repair_loop",
        "duration": 6.0,
        "archetype": "ambience",
        "tags": ("spell", "textures"),
        "strength": 0.74,
        "query": "electric spell loop ice singing drone hum",
        "prompt": (
            "electric spell loop ice singing drone hum, looping sterile repair "
            "field, seamless game loop bed, no music, no voice"
        ),
    },
    {
        "event": "repair_pulse",
        "duration": 0.9,
        "archetype": "ui",
        "tags": ("interface",),
        "strength": 0.70,
        "query": "interface click electric spell tick",
        "prompt": (
            "interface click electric spell tick, short repair pulse, tiny game "
            "heal trigger, no music, no voice"
        ),
    },
    {
        "event": "repair_beam",
        "duration": 1.4,
        "archetype": "laser",
        "tags": ("electric", "spell"),
        "strength": 0.72,
        "query": "lightgun electric spell laser beam",
        "prompt": (
            "lightgun electric spell laser beam, narrow medical mend stitch, "
            "short game sfx, no music, no voice"
        ),
    },
    {
        "event": "repair_drone",
        "duration": 1.5,
        "archetype": "mech",
        "tags": ("cyborg",),
        "strength": 0.72,
        "query": "cyborg servo robotic launch",
        "prompt": (
            "cyborg servo robotic launch, small medical drone taking off with a "
            "soft heal chime, short game sfx, no music, no voice"
        ),
    },
    {
        "event": "repair_overflow",
        "duration": 1.2,
        "archetype": "magic",
        "tags": ("chaos", "spell"),
        "strength": 0.73,
        "query": "chaos spell slime wet crackle",
        "prompt": (
            "chaos spell slime wet crackle, heal overflow tipping into corruption, "
            "short game sfx, no music, no voice"
        ),
    },
    {
        "event": "repair_corrupt",
        "duration": 2.2,
        "archetype": "horror",
        "tags": ("agony",),
        "strength": 0.74,
        "query": "agony horror blight flesh drone",
        "prompt": (
            "agony horror blight flesh drone, magic cancer activating, unstable "
            "tissue bloom, game sfx, no music, no voice"
        ),
    },
    {
        "event": "repair_dump",
        "duration": 1.8,
        "archetype": "impact",
        "tags": ("glass",),
        "strength": 0.72,
        "query": "broken glass earth spell shatter",
        "prompt": (
            "broken glass earth spell shatter, repair sanctuary collapsing into "
            "nanite hiss, punchy game impact, no music, no voice"
        ),
    },
]


def main() -> int:
    info = status(library=LIBRARY)
    print(
        f"[audio] index {info.get('index_dir')}  assets={info.get('assets')}  "
        f"clap={info.get('has_clap_index')}  tag={info.get('has_tag_index')}  "
        f"spectral={info.get('has_spectral_index')}",
        flush=True,
    )
    if not info.get("has_clap_index") and not info.get("has_tag_index"):
        print("[audio] index missing — run: python audio_pipeline.py ingest --fast", flush=True)
        return 2

    DEST.mkdir(parents=True, exist_ok=True)
    for job in JOBS:
        out = DEST / f"{job['event']}.wav"
        query = str(job["query"])
        tags = list(job.get("tags") or [])
        print(f"\n== {job['event']}  query={query!r}  arch={job['archetype']} ==", flush=True)
        hits = search(
            query,
            k=8,
            archetype=str(job["archetype"]),
            tags=tags or None,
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
            tags=tags or None,
            library=LIBRARY,
            engine="stable-audio",
            unique=True,
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
