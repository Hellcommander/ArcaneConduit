"""Replace pack copies in Data/Sound/ArcaneConduit with transformed Stable Audio.

Noise Alchemy / Dark Fantasy Studio zips under the assets_audio library (sfpaths) are
reference DNA: mix and regenerate. Shipped WAVs must be altered enough,
not raw or near copies.

  python ArcaneConduit/tools/gen_unique_banks.py              # copies + missing
  python ArcaneConduit/tools/gen_unique_banks.py --all        # also redo close SA3
  python ArcaneConduit/tools/gen_unique_banks.py --only portal_open
  python ArcaneConduit/tools/gen_unique_banks.py --force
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
import re
import sys
from pathlib import Path
from typing import Any

os.environ.setdefault("TORCHDYNAMO_DISABLE", "1")
os.environ.setdefault("TORCH_COMPILE_DISABLE", "1")
os.environ.setdefault("AAMT_STABLE_AUDIO_DEVICE", "cuda")
os.environ.setdefault("AAMT_STABLE_AUDIO_OFFLOAD_AE", "0")
os.environ.setdefault("AAMT_STABLE_AUDIO_GPU_FRACTION", "0.90")
os.environ.setdefault("AAMT_STABLE_AUDIO_MODEL", "medium")
os.environ.setdefault("AAMT_AUDIO_UNIQUE", "1")

SHARED = sfpaths.location("aamt_shared")
LIBRARY = sfpaths.location("assets_audio")
DEST = (sfpaths.DATA / r"Sound\ArcaneConduit")
MANIFEST = DEST / "sources.json"

sys.path.insert(0, str(SHARED))

from audio_pipeline import generate_audio, status  # noqa: E402


def J(
    event: str,
    duration: float,
    archetype: str,
    tags: tuple[str, ...],
    query: str,
    prompt: str,
) -> dict[str, Any]:
    return {
        "event": event,
        "duration": duration,
        "archetype": archetype,
        "tags": tags,
        "query": query,
        "prompt": prompt,
        "strength": 0.40,
    }


JOBS: list[dict[str, Any]] = [
    J("portal_open", 1.6, "magic", ("portal", "spell"), "dimensional portal aperture open whoosh",
      "original dimensional aperture blooming open, spatial fabric rip and sub whoosh, short game magic sfx, no music, no voice"),
    J("portal_loop", 3.2, "ambience", ("portal",), "stable portal hum drone loop",
      "loopable dimensional aperture drone, low warped-space hum with slow pulse, seamless game loop, no music, no voice"),
    J("portal_collapse", 1.8, "impact", ("portal",), "portal collapse snap boom",
      "dimensional aperture snapping shut, tearing collapse with a tight boom, punchy game impact, no music, no voice"),
    J("portal_eject", 1.1, "magic", ("portal", "whoosh"), "portal eject spit whoosh",
      "object spat from a portal mouth, short spatial whoosh and flutter, game sfx, no music, no voice"),
    J("portal_flux", 1.2, "magic", ("portal", "chaos"), "portal flux wobble unstable",
      "unstable portal flux wobble, pitch flutter and spatial smear, short game sfx, no music, no voice"),
    J("portal_snap", 0.75, "impact", ("portal",), "teleport snap blink",
      "hard teleport snap, compact spatial blink click, short game sfx, no music, no voice"),
    J("portal_echo", 1.4, "magic", ("portal",), "portal echo delay trail",
      "delayed portal echo trail, hollow spatial repeat, short game sfx, no music, no voice"),
    J("portal_scream", 1.6, "horror", ("portal", "agony"), "inhuman portal scream rift",
      "inhuman rift scream, not a human voice, metallic dimensional wail, short game sfx, no music, no lyrics"),
    J("portal_surge", 1.3, "magic", ("electric", "portal"), "portal energy surge zap",
      "portal energy surge, voltaic bloom through an aperture, short game sfx, no music, no voice"),
    J("portal_rift", 1.5, "magic", ("portal",), "rift tear violet aperture",
      "violet rift tear opening beside a caster, fabric-of-space rip, short game magic sfx, no music, no voice"),
    J("portal_void", 1.7, "horror", ("portal",), "void portal dark swallow",
      "void-black portal swallow, subharmonic gulp and dark whoosh, short game sfx, no music, no voice"),
    J("portal_temporal", 1.5, "magic", ("portal",), "time portal shimmer tick",
      "temporal portal shimmer with clock-skip ticks, short game magic sfx, no music, no voice"),
    J("portal_plasma", 1.4, "magic", ("fire", "portal"), "plasma portal roar heat",
      "plasma-mouthed portal roar, hot ionized whoosh, short game sfx, no music, no voice"),
    J("portal_nanite", 1.4, "mech", ("portal", "cyborg"), "nanite portal swarm hiss",
      "nanite swarm pouring through a portal, metallic insect hiss, short game sfx, no music, no voice"),
    J("horror_open", 1.6, "horror", ("agony",), "horror maw open wet flesh",
      "horror maw unhinging, wet organic open with uncanny overtone, short game sfx, no music, no voice"),
    J("horror_loop", 3.4, "horror", ("crawler",), "horror drone wet crawl loop",
      "loopable uncanny flesh drone, distant crawler texture, seamless game horror bed, no music, no voice"),
    J("horror_collapse", 1.7, "horror", ("agony",), "horror collapse wet slam",
      "horror mass collapsing inward, wet slam and bone creak, punchy game impact, no music, no voice"),
    J("horror_bite", 0.85, "organic", ("flesh",), "horror bite chomp wet",
      "horror bite chomp, wet snap not a cartoon, short game impact, no music, no voice"),
    J("horror_snap", 0.9, "impact", ("flesh",), "tendril snap whip",
      "horror tendril snap-whip, leathery crack, short game impact, no music, no voice"),
    J("mine_arm", 0.9, "mech", ("gun",), "mine arm click servo",
      "arcane mine arming click, compact servo latch, short game sfx, no music, no voice"),
    J("mine_loop", 2.6, "mech", ("steam",), "armed mine tick hum loop",
      "loopable armed mine bed, faint steam tick and crystal fuse, seamless game loop, no music, no voice"),
    J("mine_blast", 1.3, "impact", ("explosion",), "mine explosion dirt boom",
      "planted mine blast, dirt and metal burst, punchy game explosion, no music, no voice"),
    J("turret_arm", 1.0, "mech", ("cyborg",), "turret deploy servo unfold",
      "spell turret unfolding, hydraulic servo deploy, short game sfx, no music, no voice"),
    J("turret_tick", 0.45, "mech", ("cyborg",), "turret tick click",
      "tiny turret tracking tick, dry mechanical click, short game sfx, no music, no voice"),
    J("turret_loop", 2.6, "mech", ("steam",), "turret idle servo loop",
      "loopable turret idle, soft servo hunt and steam, seamless game loop, no music, no voice"),
    J("drone_launch", 1.05, "mech", ("whoosh",), "drone launch whoosh",
      "repair drone launching, compact whoosh and rotor spin-up, short game sfx, no music, no voice"),
    J("drone_loop", 2.6, "mech", ("cyborg",), "drone hover rotor loop",
      "loopable hovering drone bed, small rotor and telemetry chirp, seamless game loop, no music, no voice"),
    J("drone_blast", 1.2, "impact", ("explosion",), "drone explode pop",
      "small drone detonating, tight metallic pop, punchy game impact, no music, no voice"),
    J("field_open", 1.4, "magic", ("earth", "spell"), "magic field dome raise",
      "protective magic field raising, stone-and-energy dome whoosh, short game sfx, no music, no voice"),
    J("field_loop", 3.0, "magic", ("electric", "spell"), "magic field sustain drone",
      "loopable magic field sustain, electric lattice hum, seamless game loop, no music, no voice"),
    J("field_burst", 1.15, "impact", ("spell",), "magic field burst pop",
      "magic field bursting outward, energy pop and grit, punchy game impact, no music, no voice"),
    J("construct_dump", 1.6, "impact", ("chaos", "glass"), "construct dump shatter",
      "conjured construct dumping mass, glass-and-stone shatter burst, punchy game impact, no music, no voice"),
    J("angel_summon", 1.8, "horror", ("agony",), "uncanny angel summon not choir",
      "biblical-accurate construct arriving, uncanny non-human overtone, not a choir, short game sfx, no music, no voice"),
    J("angel_loop", 3.2, "horror", ("crawler",), "angel construct drone loop",
      "loopable ophanim construct drone, metallic wheels and distant flesh, seamless game bed, no music, no voice"),
    J("angel_dive", 1.2, "impact", ("whoosh",), "angel dive wing rush",
      "construct dive, heavy wing-rush whoosh not a bird, short game sfx, no music, no voice"),
    J("angel_beam", 1.4, "laser", ("spell",), "angel beam lance",
      "searing construct beam lance, focused holy-wrong energy, short game sfx, no music, no voice"),
    J("angel_break", 1.5, "impact", ("agony", "glass"), "angel shatter collapse",
      "construct collapsing, glass bone and metal shatter, punchy game impact, no music, no voice"),
    J("angel_sanctify", 1.6, "horror", ("darkness",), "sanctify blight pulse",
      "wrong sanctify pulse, dark blessing bloom, short game sfx, no music, no voice"),
    J("angel_chain", 1.2, "mech", ("whoosh",), "chain lash metallic",
      "living chain lash, heavy metallic links, short game sfx, no music, no voice"),
    J("angel_wheel", 2.2, "mech", ("mechanisms",), "ophanim wheel grind loop",
      "ophanim wheel grinding, nested rings of metal, loopable game drone, no music, no voice"),
    J("angel_wrath", 1.7, "impact", ("agony", "chaos"), "angel wrath boom",
      "construct wrath dump, reverse-whoosh into a boom, punchy game impact, no music, no voice"),
    J("chaos_spawn", 1.0, "magic", ("chaos",), "chaos orb spawn unstable",
      "unstable chaos orb igniting, jittering magic whoosh, short game sfx, no music, no voice"),
    J("chaos_hit", 0.8, "impact", ("chaos",), "chaos hit crackle",
      "chaos orb strike, crackling unstable hit, short game impact, no music, no voice"),
    J("chaos_break", 1.3, "impact", ("chaos", "agony"), "chaos orb rupture",
      "chaos orb rupturing, wild energy dump, punchy game impact, no music, no voice"),
    J("lightning_spawn", 1.15, "magic", ("electric", "spell"), "ball lightning ignite zap",
      "ball lightning sphere igniting, contained voltaic whoosh, original game magic sfx, no music, no voice"),
    J("lightning_loop", 2.8, "magic", ("electric",), "ball lightning corona loop",
      "loopable ball lightning corona, high-frequency crackle hum, seamless game loop, no music, no voice"),
    J("lightning_arc", 0.85, "impact", ("electric",), "lightning arc snap branch",
      "branching lightning arc snap from a hovering orb, punchy game zap, no music, no voice"),
    J("lightning_hit", 0.75, "impact", ("electric",), "lightning body hit zap",
      "lightning body hit, tight electric punch, short game impact, no music, no voice"),
    J("lightning_collapse", 1.5, "impact", ("thunder", "electric"), "lightning collapse thunder",
      "ball lightning collapsing, compressed thunder crack, punchy game impact, no music, no voice"),
    J("meteor_spawn", 1.3, "magic", ("fire", "spell"), "meteor spawn fire whoosh",
      "summoned meteor lighting, fire-rock whoosh, short game magic sfx, no music, no voice"),
    J("meteor_hit", 1.05, "impact", ("rocks", "fire"), "meteor stone impact",
      "meteor stone slamming a body, rock thud with ember, punchy game impact, no music, no voice"),
    J("meteor_break", 1.25, "impact", ("fire", "earth"), "meteor break fire rock",
      "meteor cracking apart, fire and stone split, punchy game impact, no music, no voice"),
    J("meteor_shatter", 1.15, "impact", ("glass", "rocks"), "meteor shatter crystal",
      "meteor core shattering, crystal-rock burst, punchy game impact, no music, no voice"),
    J("meteor_crater", 1.7, "impact", ("fire", "earth"), "meteor crater boom",
      "meteor cratering the ground, fire dump and earth boom, punchy game explosion, no music, no voice"),
    J("spiral_spawn", 1.2, "magic", ("ice", "wind"), "ice spiral spawn whoosh",
      "cold spiral vortex forming, icy wind whoosh, original game magic sfx, no music, no voice"),
    J("spiral_loop", 3.0, "magic", ("ice",), "ice spiral scrape loop",
      "loopable ice spiral scrape, frozen wind circling, seamless game loop, no music, no voice"),
    J("spiral_icicle", 0.9, "impact", ("ice",), "icicle launch shard",
      "icicle shard launching, sharp ice projectile, short game sfx, no music, no voice"),
    J("spiral_hit", 0.8, "impact", ("ice",), "ice hit crack",
      "ice strike on a body, brittle crack, short game impact, no music, no voice"),
    J("spiral_crack", 0.95, "impact", ("ice", "glass"), "ice crack spreading",
      "spreading ice crack, glassy freeze, short game sfx, no music, no voice"),
    J("spiral_break", 1.25, "impact", ("ice", "wind"), "ice spiral shatter",
      "ice spiral shattering, frozen wind dump, punchy game impact, no music, no voice"),
    J("spiral_vortex", 1.5, "magic", ("wind", "ice"), "ice vortex whoosh",
      "cold vortex pull, circling wind and ice grit, short game sfx, no music, no voice"),
    J("spiral_overload", 1.6, "impact", ("ice",), "ice overload boom",
      "overloaded ice spiral bursting, sub boom with freeze spray, punchy game impact, no music, no voice"),
    J("orbit_loop", 2.8, "magic", ("electric",), "orbiting charge hum loop",
      "loopable orbiting charge hum, circling electric beads, seamless game loop, no music, no voice"),
    J("orbit_charge", 0.85, "ui", ("interface", "electric"), "orbit charge tick",
      "orbit bead charging, bright interface tick, short game sfx, no music, no voice"),
    J("orbit_burst", 1.05, "impact", ("whoosh",), "orbit burst whoosh",
      "orbit bead bursting, compact whoosh bloom, short game impact, no music, no voice"),
    J("orbit_release", 1.1, "magic", ("wind",), "orbit release fling",
      "orbit bead flinging outward, wind-electric release, short game sfx, no music, no voice"),
    J("saw_spawn", 1.0, "mech", ("metallic",), "magic saw spawn spin",
      "conjured saw blade spinning up, metal teeth whoosh, short game sfx, no music, no voice"),
    J("saw_loop", 2.6, "mech", ("metallic",), "saw blade spin loop",
      "loopable spinning saw blade, grinding teeth whir, seamless game loop, no music, no voice"),
    J("saw_hit", 0.7, "impact", ("metallic",), "saw bite metal flesh",
      "saw teeth biting, harsh metallic slice, short game impact, no music, no voice"),
    J("saw_break", 1.15, "impact", ("metallic",), "saw shatter teeth",
      "saw blade shattering, stripped teeth scatter, punchy game impact, no music, no voice"),
    J("saw_overspin", 1.2, "mech", ("metallic",), "saw overspin scream",
      "saw overspinning, rising metallic scream not a voice, short game sfx, no music, no lyrics"),
    J("saw_echo", 1.1, "magic", ("metallic",), "saw echo afterimage",
      "saw afterimage echo, delayed metal whir, short game sfx, no music, no voice"),
    J("impact_soft", 0.55, "impact", ("spell",), "soft magic impact tap",
      "soft magic impact tap, muted body hit, short game sfx, no music, no voice"),
    J("biometal_rankup", 1.35, "organic", ("cyborg",), "biometal rank up pulse",
      "living hull rank-up pulse, organic metal swell and chime, short game sfx, no music, no voice"),
]


_ND_KINDS: tuple[tuple[str, float, str, str], ...] = (
    (
        "spatial_loop",
        3.0,
        "ambience",
        "loopable living-weapon spatial drone, organic metal presence bed, seamless game loop, no music, no voice",
    ),
    (
        "proximity",
        1.1,
        "ui",
        "living-weapon proximity alert, compact organic-metal warning chirp, short game sfx, no music, no voice",
    ),
    (
        "fire",
        0.85,
        "impact",
        "living-weapon fire discharge, organic metal shot with a tight attack, punchy game sfx, no music, no voice",
    ),
    (
        "idle",
        2.4,
        "mech",
        "loopable living-weapon idle bed, vascular metal hum, seamless game loop, no music, no voice",
    ),
)


def _humanize_nd(stem: str) -> str:
    body = re.sub(r"^(lw|sc)", "", stem)
    body = re.sub(r"([a-z0-9])([A-Z])", r"\1 \2", body)
    return body.replace("_", " ").strip().lower() or "living weapon"


def _wav_seconds(wav: Path, default: float) -> float:
    try:
        import soundfile as sf

        info = sf.info(str(wav))
        dur = float(info.duration or 0.0)
        if dur > 0.05:
            return min(dur, 8.0)
    except Exception:
        pass
    return default


def _nd_job(event: str, wav: Path | None = None) -> dict[str, Any] | None:
    if not event.startswith("nd_"):
        return None
    rest = event[3:]
    for suffix, duration, archetype, tail in _ND_KINDS:
        token = f"_{suffix}"
        if rest.endswith(token):
            body = rest[: -len(token)]
            theme = _humanize_nd(body)
            if wav is not None:
                duration = _wav_seconds(wav, duration)
            return J(
                event,
                duration,
                archetype,
                ("cyborg", "organic"),
                f"{theme} {suffix.replace('_', ' ')}",
                f"original {theme} {tail}",
            )
    return None


def _is_unique_master(wav: Path) -> bool:
    meta_path = wav.with_suffix(".meta.json")
    if not wav.is_file() or not meta_path.is_file():
        return False
    try:
        meta = json.loads(meta_path.read_text(encoding="utf-8"))
    except json.JSONDecodeError:
        return False
    return (
        meta.get("engine") == "stable-audio"
        and bool(meta.get("unique", False))
        and bool(meta.get("used_ids"))
    )


def _is_sa3(wav: Path) -> bool:
    meta_path = wav.with_suffix(".meta.json")
    if not meta_path.is_file():
        return False
    try:
        return json.loads(meta_path.read_text(encoding="utf-8")).get("engine") == "stable-audio"
    except json.JSONDecodeError:
        return False


def _job_from_meta(wav: Path) -> dict[str, Any] | None:
    meta_path = wav.with_suffix(".meta.json")
    if not meta_path.is_file():
        return None
    try:
        meta = json.loads(meta_path.read_text(encoding="utf-8"))
    except json.JSONDecodeError:
        return None
    prompt = str(meta.get("prompt") or "").strip()
    if not prompt:
        return None
    tags = tuple(str(t) for t in (meta.get("tags") or [])[:6])
    return J(
        wav.stem,
        float(meta.get("duration") or 1.2),
        str(meta.get("archetype") or "magic"),
        tags,
        prompt,
        prompt,
    )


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
    sources[event] = f"stable-audio :: {dest.name} :: assets_audio"
    MANIFEST.write_text(json.dumps(sources, indent=2) + "\n", encoding="utf-8")


def _collect(copies_only: bool, only: str | None, force: bool) -> list[dict[str, Any]]:
    by_event = {j["event"]: j for j in JOBS}
    work: list[dict[str, Any]] = []
    seen: set[str] = set()

    wavs = sorted(DEST.glob("*.wav")) if DEST.is_dir() else []
    copies: list[dict[str, Any]] = []
    stale: list[dict[str, Any]] = []
    for wav in wavs:
        event = wav.stem
        if only and only not in event and event != only:
            continue
        seen.add(event)
        if _is_unique_master(wav) and not force:
            continue
        job = by_event.get(event) or _job_from_meta(wav) or _nd_job(event, wav)
        if job is None:
            job = J(
                event,
                _wav_seconds(wav, 1.2),
                "magic",
                ("spell",),
                event.replace("_", " "),
                f"original game sound effect for {event.replace('_', ' ')}, punchy sfx, no music, no voice",
            )
        if not _is_sa3(wav):
            copies.append(job)
        else:
            stale.append(job)

    for job in JOBS:
        event = str(job["event"])
        if only and only not in event and event != only:
            continue
        if event in seen:
            continue
        copies.append(job)

    if copies_only:
        return copies
    return copies + stale


def main() -> int:
    info = status(library=LIBRARY)
    sa3 = info.get("stable_audio") or {}
    print(
        f"[audio] index {info.get('index_dir')}  assets={info.get('assets')}  "
        f"clap={info.get('has_clap_index')}  tag={info.get('has_tag_index')}  "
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
    copies_only = "--all" not in sys.argv
    only = None
    if "--only" in sys.argv:
        i = sys.argv.index("--only")
        if i + 1 < len(sys.argv):
            only = sys.argv[i + 1].strip()

    jobs = _collect(copies_only=copies_only, only=only, force=force)
    print(
        f"[audio] unique banks  jobs={len(jobs)}  copies_only={copies_only}  dest={DEST}",
        flush=True,
    )
    DEST.mkdir(parents=True, exist_ok=True)
    for n, job in enumerate(jobs, 1):
        name = str(job["event"])
        out = DEST / f"{name}.wav"
        print(f"\n== [{n}/{len(jobs)}] {name}  {job['duration']}s  {job['archetype']} ==", flush=True)
        generate_audio(
            job["prompt"],
            out,
            duration=float(job["duration"]),
            k=8,
            strength=float(job["strength"]),
            archetype=str(job["archetype"]),
            tags=list(job.get("tags") or []) or None,
            library=LIBRARY,
            engine="stable-audio",
            model_name=os.environ.get("AAMT_STABLE_AUDIO_MODEL", "medium"),
            unique=True,
        )
        _record_source(name)
        print(f"wrote {out}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
