"""Generate Opt Clockwork SFX via AAMT Stable Audio 3 + the assets_audio library (sfpaths).

  python ArcaneConduit/tools/gen_opt_clockwork_audio.py
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import sys
from pathlib import Path

SHARED = sfpaths.location("aamt_shared")
DEST = (sfpaths.DATA / r"Sound\ArcaneConduit")

sys.path.insert(0, str(SHARED))

from audio_pipeline import generate_audio  # noqa: E402

JOBS = [
    # Cograil
    {"event": "cograil_spawn", "duration": 0.9, "archetype": "magic", "strength": 0.58,
     "prompt": "clockwork gear rail thrown, metal cog teeth spinning whoosh, short game magic sfx, no music"},
    {"event": "cograil_loop", "duration": 2.0, "archetype": "magic", "strength": 0.52,
     "prompt": "spinning alloy cog teeth grind loop, mechanical saw-rail whir, loopable game magic drone, no music"},
    {"event": "cograil_hit", "duration": 0.8, "archetype": "impact", "strength": 0.62,
     "prompt": "cograil teeth biting metal and flesh, sharp gear grind impact, short game impact, no music"},
    {"event": "cograil_break", "duration": 1.1, "archetype": "impact", "strength": 0.64,
     "prompt": "broken cograil shattering, stripped gear teeth scatter, punchy game impact, no music"},
    # Horology
    {"event": "horology_spawn", "duration": 0.8, "archetype": "magic", "strength": 0.55,
     "prompt": "clock escapement tick skip, single gear tooth pause click, short game magic sfx, no music"},
    {"event": "horology_loop", "duration": 2.0, "archetype": "magic", "strength": 0.48,
     "prompt": "wound mainspring tension hum, coiled clock spring drone, loopable game magic, no music"},
    {"event": "horology_hit", "duration": 0.9, "archetype": "impact", "strength": 0.60,
     "prompt": "mainspring trap dump, kinetic slam with clockwork snap, short game impact, no music"},
    {"event": "horology_break", "duration": 1.0, "archetype": "impact", "strength": 0.58,
     "prompt": "clock spring releasing violently, metal unwind clatter, short game impact, no music"},
    # Furnace Breath / SteamCone
    {"event": "furnacebreath_spawn", "duration": 0.9, "archetype": "magic", "strength": 0.56,
     "prompt": "superheated steam cone blast from muzzle, pressure hiss and scald whoosh, short game magic sfx, no music"},
    {"event": "furnacebreath_loop", "duration": 2.0, "archetype": "magic", "strength": 0.50,
     "prompt": "pressurized steam vent rumble, furnace boiler hiss, loopable game magic drone, no music"},
    {"event": "furnacebreath_hit", "duration": 0.8, "archetype": "impact", "strength": 0.60,
     "prompt": "steam scald impact, hot vapor slap, short game impact, no music"},
    {"event": "furnacebreath_break", "duration": 1.0, "archetype": "impact", "strength": 0.58,
     "prompt": "steam pressure collapse, metal vent clang, short game impact, no music"},
    # Ratchet
    {"event": "ratchet_spawn", "duration": 0.8, "archetype": "magic", "strength": 0.55,
     "prompt": "ratchet clamp locking, one-way metal teeth click, short game magic sfx, no music"},
    {"event": "ratchet_loop", "duration": 2.0, "archetype": "magic", "strength": 0.48,
     "prompt": "tightening ratchet struggle clicks, metal pawl ticks, loopable game magic, no music"},
    {"event": "ratchet_hit", "duration": 0.7, "archetype": "impact", "strength": 0.60,
     "prompt": "ratchet clamp bite, hard metal seize, short game impact, no music"},
    {"event": "ratchet_break", "duration": 1.0, "archetype": "impact", "strength": 0.58,
     "prompt": "ratchet clamp snapping open, spring release clack, short game impact, no music"},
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
        )
        print(f"wrote {out}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
