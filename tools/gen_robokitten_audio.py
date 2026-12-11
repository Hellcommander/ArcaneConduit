"""Generate the Robo-Kitten sound set with Stable Audio 3 (local only), unique takes.

Vocals (meow, chirp, trill, purr, hiss, growl, taunt, hurt, powerdown) are guided by the CC0 kitten
recordings in <assets_audio>/Sounds to use as base for robokitten, as its references.json says (what
each clip is, which events it guides, which part of it). Guide clips are reference only: never
shipped, never edited into a sound. Body sounds without a cat guide use library clips found by text
search, as before. `--show-guides` lists which clips guide which sound (no GPU). Played in game by MadScience.dll Audio::Play("<event>", pos, loop),
which reads Data/Sound/ArcaneConduit/<event>.wav. Wiring the events to the kitten's
clips and behaviour is a later step (docs/ROBO_KITTEN.md, "Sound").

Writes Build/Data/Sound/ArcaneConduit/robokitten_*.wav only (install_build.py installs).
An existing take is kept; delete it to re-roll. --only <event> limits the run.

    python tools/gen_robokitten_audio.py [--only robokitten_purr]
"""
from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

os.environ.setdefault("AAMT_AUDIO_UNIQUE", "1")
SHARED = sfpaths.location("aamt_shared")
LIBRARY = sfpaths.location("assets_audio")
DEST = sfpaths.STAGE / "Sound" / "ArcaneConduit"
sys.path.insert(0, str(SHARED))

# One voice for the whole set (user, 2026-12-07): "a unique sound that is robotic but also a
# kitten". Every vocal is a small kitten's own sound (mew, chirrup, trill, purr, hiss) run
# through robot processing (vocoder, servo whine, metallic ring, bit-crushed glitch). The
# library has no cat recordings (a "cat hiss" search returns the Farts pack), so the
# kitten comes from the prompt and the conditioning clips stay robotic: queries aim at the
# Cyborg / Robotic Steps / Metallic packs, all under the "mech" archetype.
NO = "no music, no human voice, no speech"
VOICE = "tiny kitten voice processed through a robotic vocoder with a thin metallic ring and faint servo whine"
JOBS = [
    # vocals: kitten first, robot second
    {"event": "robokitten_meow", "duration": 1.2, "archetype": "mech", "strength": 0.62,
     "query": "cyborg robotic voice short",
     "prompt": f"a small kitten's mew, {VOICE}, cute and clearly cat-like, short, {NO}"},
    {"event": "robokitten_chirp", "duration": 0.8, "archetype": "mech", "strength": 0.62,
     "query": "robotic beep chirp short",
     "prompt": f"a kitten's quick greeting chirrup, rising brrp sound, {VOICE}, friendly, very short, {NO}"},
    {"event": "robokitten_trill", "duration": 1.4, "archetype": "mech", "strength": 0.62,
     "query": "robotic modulated tone",
     "prompt": f"a kitten's rolling trill, curious and happy, {VOICE}, slight digital warble, {NO}"},
    {"event": "robokitten_purr", "duration": 6.0, "archetype": "mech", "strength": 0.6,
     "query": "cyborg engine hum loop",
     "prompt": f"a kitten's soft purr built from a tiny electric motor hum, rhythmic cat purring with a gentle mechanical rattle, seamless loop, {NO}"},
    {"event": "robokitten_hiss", "duration": 1.3, "archetype": "mech", "strength": 0.64,
     "query": "steam vent hiss robotic",
     "prompt": f"an angry kitten hiss and spit, made of a sharp pneumatic steam vent with digital crackle, unmistakably a cat, short, {NO}"},
    {"event": "robokitten_growl", "duration": 1.6, "archetype": "mech", "strength": 0.64,
     "query": "cyborg low robotic growl",
     "prompt": f"a small kitten's warning growl, low wavering cat yowl through a distorted robotic vocoder and grinding gears, {NO}"},
    {"event": "robokitten_taunt", "duration": 1.8, "archetype": "mech", "strength": 0.64,
     "query": "robotic chirp beep sequence",
     "prompt": f"a cheeky kitten taunting: rapid playful mews and chirps, {VOICE}, glitchy stutter between them, attention grabbing, {NO}"},
    {"event": "robokitten_hurt", "duration": 0.9, "archetype": "mech", "strength": 0.66,
     "query": "robotic damage spark glitch",
     "prompt": f"a kitten's pained yelp, {VOICE}, cut by a metal clang and an electric spark crackle, {NO}"},
    # body sounds: robot first, a touch of kitten where it fits
    {"event": "robokitten_step", "duration": 0.5, "archetype": "mech", "strength": 0.7,
     "query": "robotic steps light metal",
     "prompt": f"one tiny padded metal paw step, soft robotic tap with a small servo click, very light like a cat, very short, {NO}"},
    {"event": "robokitten_servo", "duration": 1.0, "archetype": "mech", "strength": 0.7,
     "query": "cyborg servo whir",
     "prompt": f"tiny fast servo whir of a small robot cat's joint, quick and high pitched, clean, {NO}"},
    {"event": "robokitten_swipe", "duration": 0.6, "archetype": "impact", "strength": 0.7,
     "query": "whoosh blade slash small metal",
     "prompt": f"a kitten's fast paw swipe with steel claws, short whoosh and a bright metal scrape, tiny hiss at the start, {NO}"},
    {"event": "robokitten_tailstab", "duration": 0.8, "archetype": "impact", "strength": 0.72,
     "query": "blade stab whoosh metal",
     "prompt": f"segmented metal scorpion tail whipping forward and stabbing, rattling links then a sharp blade thrust, {NO}"},
    {"event": "robokitten_pounce", "duration": 1.0, "archetype": "mech", "strength": 0.7,
     "query": "robotic jump servo launch landing",
     "prompt": f"a robot kitten pouncing: tiny battle mew through a vocoder, servo spring launch, short whoosh, light metal landing, {NO}"},
    {"event": "robokitten_powerdown", "duration": 2.8, "archetype": "mech", "strength": 0.68,
     "query": "robot power down wind down",
     "prompt": f"a robot kitten shutting down: a sad falling mew that slows and drops in pitch as the servos wind down, last spark, silence, {NO}"},
    {"event": "robokitten_reboot", "duration": 2.4, "archetype": "mech", "strength": 0.68,
     "query": "robot boot up power on",
     "prompt": f"a robot kitten rebooting: electric crackle, rising power-up tone, servo twitch, then a happy kitten chirrup through a vocoder, {NO}"},
    {"event": "robokitten_bat", "duration": 1.0, "archetype": "impact", "strength": 0.7,
     "query": "metal clatter small object knock",
     "prompt": f"a kitten playfully batting a dropped metal gun across the floor: light paw tap, the gun skittering and clinking, a delighted little chirp, {NO}"},
    {"event": "robokitten_splash", "duration": 1.0, "archetype": "impact", "strength": 0.7,
     "query": "water splash small object",
     "prompt": f"a small metal robot cat jumping into water: bright splash, metal plunk, a startled vocoder mew, {NO}"},
    {"event": "robokitten_paddle", "duration": 4.0, "archetype": "mech", "strength": 0.66,
     "query": "robotic motor hum water",
     "prompt": f"a small robot cat paddling through water: rhythmic gentle splashes, muffled servo hum, seamless loop, {NO}"},
    {"event": "robokitten_shake", "duration": 1.2, "archetype": "mech", "strength": 0.7,
     "query": "robotic servo rattle",
     "prompt": f"a wet robot kitten shaking off water: fast metal plate rattle, droplets spraying, a small huffy chirp, {NO}"},
    {"event": "robokitten_disarm", "duration": 1.2, "archetype": "impact", "strength": 0.72,
     "query": "metal clatter weapon drop grab",
     "prompt": f"a robot kitten snatching a gun: quick claw scrape and metal grab, the weapon clattering on the floor, a smug little chirp, {NO}"},
]


# CC0 kitten recordings that GUIDE the vocals (user, 2026-12-09): reference only, never shipped or
# edited into a sound. The sheet says what each clip is, which events it guides and which part of it
# (e.g. only the annoyed meow of kyles' clip, never its purr).
GUIDES = LIBRARY / "Sounds to use as base for robokitten"
GUIDE_SHEET = GUIDES / "references.json"


def guide_refs(event: str) -> list[dict]:
    """ref_files for generate_audio: every sheet segment whose clip guides `event`."""
    if not GUIDE_SHEET.is_file():
        return []
    import json

    sheet = json.loads(GUIDE_SHEET.read_text(encoding="utf-8"))
    refs = []
    for clip in sheet.get("clips", []):
        if event not in clip.get("use_for", []):
            continue
        path = GUIDES / clip["file"]
        if not path.is_file():
            print(f"    guide clip missing: {path.name}", flush=True)
            continue
        base = {"path": str(path), "label": clip["file"], "url": clip.get("url", ""), "license": "CC0-1.0"}
        segments = (clip.get("segments_by_use") or {}).get(event) or clip.get("segments")
        if segments:
            refs += [dict(base, start=s, end=e) for s, e in segments]
        else:
            refs.append(dict(base, pick=clip.get("pick", "")))
    return refs


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", action="append", default=[])
    ap.add_argument("--show-guides", action="store_true", help="list each event's guide clips and exit (no GPU)")
    args = ap.parse_args(argv)
    if args.show_guides:
        for job in JOBS:
            refs = guide_refs(job["event"])
            where = "library search (no cat guide)" if not refs else ", ".join(
                f"{r['label'].split('__')[0]}" + (f" {r['start']:.2f}-{r['end']:.2f}s" if "start" in r else
                                                  (" loudest window" if r.get("pick") == "loudest" else " whole"))
                for r in refs)
            print(f"{job['event']:22s} {where}")
        return 0
    from audio_pipeline import generate_audio, search, status  # noqa: E402

    info = status(library=LIBRARY)
    print(f"[audio] assets={info.get('assets')} clap={info.get('has_clap_index')} sa3={info.get('stable_audio')}", flush=True)
    if not info.get("has_clap_index") and not info.get("has_tag_index"):
        print("[audio] index missing: run audio_pipeline.py ingest --fast", flush=True)
        return 2
    DEST.mkdir(parents=True, exist_ok=True)
    failed = []
    for job in JOBS:
        if args.only and job["event"] not in args.only:
            continue
        out = DEST / f"{job['event']}.wav"
        if out.is_file():
            print(f"== {job['event']}: kept existing take", flush=True)
            continue
        print(f"\n== {job['event']}", flush=True)
        refs = guide_refs(job["event"])
        if not refs:
            hits = search(job["query"], k=8, archetype=job["archetype"], library=LIBRARY) or search(job["query"], k=8, library=LIBRARY)
            for hit in hits[:4]:
                print(f"    {hit.score:6.3f}  {hit.record.label()}", flush=True)
        try:
            # Vocals with a cat guide: the CC0 clips steer the render (unique mode: scrambled, noised,
            # checked); everything else keeps the library route.
            generate_audio(job["prompt"], out, duration=job["duration"], k=8, strength=job["strength"],
                           archetype=job["archetype"], library=LIBRARY, engine="stable-audio", unique=True,
                           ref_files=refs or None)
            print(f"   -> {out}", flush=True)
        except Exception as exc:  # noqa: BLE001
            failed.append(job["event"])
            print(f"   !! {job['event']}: {exc}", flush=True)
    print("AUDIO_DONE failed=" + ",".join(failed))
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
