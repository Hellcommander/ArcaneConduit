"""Generate biometal living-hull SFX via AAMT index + Stable Audio 3.

Retrieves from the assets_audio library's _aamt_index (CLAP + tag + spectral),
conditions SA3 with those clips as init_audio, writes plugin masters to
Data/Sound/ArcaneConduit/biometal_*.wav.

Events match ARC::Audio::Play names in ShipWeaponPowers ShipEntity.cpp:
  biometal_pulse     heart / vascular glow
  biometal_overload  catastrophic organ burst
  biometal_hop       Void-Touched phase hop

  python ArcaneConduit/tools/gen_biometal_audio.py
  python ArcaneConduit/tools/gen_biometal_audio.py --force
  python ArcaneConduit/tools/gen_biometal_audio.py --only pulse
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
import os
import sys
from pathlib import Path

os.environ.setdefault("TORCHDYNAMO_DISABLE", "1")
os.environ.setdefault("TORCH_COMPILE_DISABLE", "1")
os.environ.setdefault("AAMT_AUDIO_UNIQUE", "1")
# Hybrid: load into RAM, keep T5 + autoencoder there, DiT on GPU.
os.environ.setdefault("AAMT_STABLE_AUDIO_DEVICE", "hybrid")
os.environ.setdefault("AAMT_STABLE_AUDIO_OFFLOAD_AE", "1")
os.environ.setdefault("AAMT_STABLE_AUDIO_MODEL", "medium")

SHARED = sfpaths.location("aamt_shared")
LIBRARY = sfpaths.location("assets_audio")
DEST = (sfpaths.DATA / r"Sound\ArcaneConduit")
MANIFEST = DEST / "sources.json"

sys.path.insert(0, str(SHARED))

from audio_pipeline import generate_audio, search, status  # noqa: E402

JOBS = [
    {
        "event": "biometal_pulse",
        "duration": 0.9,
        "archetype": "organic",
        "tags": ("cyborg", "spell"),
        "strength": 0.68,
        "query": "organic metallic heartbeat pulse iron hull vascular",
        "prompt": (
            "living iron hull heartbeat pulse, organic metallic thud with a "
            "vascular glow, wet metal heart of a biometal ship, short punchy "
            "game sfx, no music, no voice"
        ),
    },
    {
        "event": "biometal_overload",
        "duration": 1.6,
        "archetype": "impact",
        "tags": ("chaos", "agony"),
        "strength": 0.72,
        "query": "metal explosion shatter chaos organ burst overload",
        "prompt": (
            "catastrophic living hull organ burst, iron scream and wet metal "
            "rupture, instability overload of a biometal ship, punchy game "
            "impact, no music, no voice"
        ),
    },
    {
        "event": "biometal_hop",
        "duration": 1.05,
        "archetype": "magic",
        "tags": ("whoosh", "spell"),
        "strength": 0.62,
        "query": "void teleport whoosh rift portal phase hop",
        "prompt": (
            "void-touched ship phase hop, spatial teleport whoosh with rift "
            "tar flutter, short game magic sfx, no music, no voice"
        ),
    },
]


def _record_source(event: str) -> None:
    dest = DEST / f"{event}.wav"
    if not dest.is_file():
        return
    sources: dict[str, str] = {}
    if MANIFEST.is_file():
        try:
            sources = json.loads(MANIFEST.read_text(encoding="utf-8"))
        except json.JSONDecodeError:
            sources = {}
    sources[event] = f"stable-audio :: {dest.name}"
    MANIFEST.write_text(json.dumps(sources, indent=2) + "\n", encoding="utf-8")


def main() -> int:
    info = status(library=LIBRARY)
    sa3 = info.get("stable_audio") or {}
    print(
        f"[audio] index {info.get('index_dir')}  assets={info.get('assets')}  "
        f"clap={info.get('has_clap_index')}  tag={info.get('has_tag_index')}  "
        f"spectral={info.get('has_spectral_index')}  "
        f"sa3={sa3.get('ready')} model={sa3.get('model')}",
        flush=True,
    )
    if not info.get("has_clap_index") and not info.get("has_tag_index"):
        print("[audio] index missing — run: python audio_pipeline.py ingest --fast", flush=True)
        return 2
    if not sa3.get("ready"):
        print(f"[audio] Stable Audio 3 not ready: {sa3.get('error')}", flush=True)
        return 3

    force = "--force" in sys.argv
    only = None
    if "--only" in sys.argv:
        i = sys.argv.index("--only")
        if i + 1 < len(sys.argv):
            only = sys.argv[i + 1].strip()

    DEST.mkdir(parents=True, exist_ok=True)
    for job in JOBS:
        if only and job["event"] != only and job["event"] != f"biometal_{only}":
            continue
        out = DEST / f"{job['event']}.wav"
        if out.is_file() and not force:
            print(f"skip {out.name} (exists; pass --force to redo)", flush=True)
            _record_source(job["event"])
            continue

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
            model_name=os.environ.get("AAMT_STABLE_AUDIO_MODEL", "medium"),
        )
        _record_source(job["event"])
        print(f"wrote {out}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
