"""Generate hydromancy / mortar impact SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

Dry delivery clips only. Runtime PlayImpact retints them for material, energy,
wetness, height, occupancy occlusion, and corruption — do not bake a unique
wav per Cluster / Wildmagic / Dim Rift / leftover.

  python ArcaneConduit/tools/gen_hydro_audio.py
  python ArcaneConduit/tools/gen_hydro_audio.py --force
  python ArcaneConduit/tools/gen_hydro_audio.py --only hydro_splash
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
        "event": "hydro_cast",
        "duration": 0.85,
        "archetype": "magic",
        "tags": ("water", "spell"),
        "strength": 0.70,
        "query": "water magic spell whoosh splash pressurized jet cast",
        "prompt": (
            "short pressurized water-magic cast, wet whoosh with a glassy "
            "arcane attack, hydraulic surge from a staff, punchy game magic "
            "sfx, no music, no voice"
        ),
    },
    {
        "event": "hydro_impact",
        "duration": 0.70,
        "archetype": "impact",
        "tags": ("water", "impact"),
        "strength": 0.72,
        "query": "water impact slap splash hit body punch wet",
        "prompt": (
            "short wet impact click, water slap body with a tight attack and "
            "brief mid thud, game hit sfx, no music, no voice"
        ),
    },
    {
        "event": "hydro_splash",
        "duration": 1.15,
        "archetype": "water",
        "tags": ("water", "splash"),
        "strength": 0.74,
        "query": "water splash droplet spray puddle rain wave",
        "prompt": (
            "water splash spray and droplet scatter, puddle slap with a short "
            "tail, game splash sfx, no music, no voice"
        ),
    },
    {
        "event": "hydro_cut",
        "duration": 0.65,
        "archetype": "impact",
        "tags": ("water", "whoosh"),
        "strength": 0.68,
        "query": "high pressure water jet cut hiss slice hydraulic",
        "prompt": (
            "collimated hydraulic cut, high-pressure water jet hiss with a "
            "sharp slice transient, short game sfx, no music, no voice"
        ),
    },
    {
        "event": "hydro_column",
        "duration": 1.55,
        "archetype": "water",
        "tags": ("water", "impact"),
        "strength": 0.73,
        "query": "waterfall cascade dump rumble splash overhead falling water",
        "prompt": (
            "overhead waterfall dump, falling water column with low rumble "
            "and splash on impact, short game magic sfx, no music, no voice"
        ),
    },
    {
        "event": "hydro_loop",
        "duration": 2.40,
        "archetype": "water",
        "tags": ("water", "whoosh"),
        "strength": 0.66,
        "query": "flowing water rush stream loop whoosh geyser",
        "prompt": (
            "loopable rushing water stream, sustained hydro magic flow with "
            "soft geyser rumble, seamless game loop feel, no music, no voice"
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
            sources = json.loads(dest.parent.joinpath("sources.json").read_text(encoding="utf-8"))
        except json.JSONDecodeError:
            sources = {}
    sources[event] = f"stable-audio :: {dest.name} :: assets_audio"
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
        name = str(job["event"])
        if only and name != only and name != f"hydro_{only}" and only not in name:
            continue
        out = DEST / f"{name}.wav"
        if out.is_file() and not force:
            print(f"skip {out.name} (exists; pass --force to redo)", flush=True)
            _record_source(name)
            continue

        query = str(job["query"])
        tags = list(job.get("tags") or [])
        print(f"\n== {name}  query={query!r}  arch={job['archetype']} ==", flush=True)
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
            model_name=os.environ.get("AAMT_STABLE_AUDIO_MODEL", "medium"),
        )
        _record_source(name)
        print(f"wrote {out}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
