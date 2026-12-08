"""Curate Conduit FX textures from TRELLIS jobs (sounds are Stable Audio).

Pack zips under the assets_audio library (sfpaths) are retrieval DNA only. Never extract them
into Data/Sound — that ships raw or lightly edited library files and breaks
the Noise Alchemy ToS. Unique masters come from:

  python ArcaneConduit/tools/gen_unique_banks.py

This script:

  1. Audits Data/Sound/ArcaneConduit (does not copy pack WAVs)
  2. Bakes delivery albedos from each FX job's TRELLIS GLB, overlays a
     spectrogram of the matching loop (and Vurt panels on hard-surface
     devices), converts DDS, and writes Materials/ArcaneConduit/*.mat
  3. Re-exports those FX NIFs so they point at the new materials, then
     installs them into Data/

  python tools/curate_assets.py              # sounds audit + textures + nif export
  python tools/curate_assets.py --sounds
  python tools/curate_assets.py --textures
  python tools/curate_assets.py --export-nifs
"""

from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import hashlib
import json
import os
import subprocess
import sys
import zipfile
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = sfpaths.GAME_ROOT
ASSETS = sfpaths.location("assets_audio")
ASSETS_FALLBACK = sfpaths.location("assets_root")
VURT = sfpaths.downloads() / "Vurt's Complex Textures 2-4398-1-1696147659"
CATALOG = Path(__file__).resolve().parent / "fx_catalog.json"
SOUND_DEST = ROOT / "Data" / "Sound" / "ArcaneConduit"
TEX_DEST = ROOT / "Data" / "Textures" / "ArcaneConduit"
MAT_DEST = ROOT / "Data" / "Materials" / "ArcaneConduit"
JOBS = ROOT / "SFMAG" / "dist" / "jobs"
PIPELINE = ROOT / "SFMAG" / "tools" / "asset_pipeline.py"
MAT_TPL = ROOT / "Data" / "Materials" / "SFMAG" / "MAG_standard_clean.mat"
MANIFEST = SOUND_DEST / "sources.json"
RATE = 48000

sys.path.insert(0, str(ROOT / "SFMAG" / "tools"))
sys.path.insert(0, str(Path(__file__).resolve().parent))

# Each event tries sources in order: (zip, needles, skip_rev).
PORTAL_ZIP = "Dark Fantasy Studio- Dimensional portal.zip"
MAGIC_ZIP = "magicspellssfxbundle_audio.zip"
EVENTS: dict[str, list[tuple[str, tuple[str, ...], bool]]] = {
    "portal_open": [
        (PORTAL_ZIP, ("portal 1.wav",), True),
        ("protocolchaos.zip", ("48k", " 1 48k"), True),
    ],
    "portal_loop": [
        (PORTAL_ZIP, ("portal 10.wav",), True),
        ("texturesnoisealchemy.zip", ("textures 1 10.wav",), True),
    ],
    "portal_collapse": [
        (PORTAL_ZIP, ("portal 1 reverse.wav",), False),
        ("protocolchaos.zip", ("48k", " 6 rev 48k"), False),
    ],
    "portal_eject": [
        (PORTAL_ZIP, ("portal 8.wav",), True),
        ("cynetic.zip", ("48k", " 5 48k"), True),
    ],
    "portal_flux": [
        ("Dark Fantasy Studio- Chaos.zip", ("chaos 1.wav",), True),
        (PORTAL_ZIP, ("portal 22.wav",), True),
    ],
    "portal_snap": [
        (PORTAL_ZIP, ("portal 12.wav",), True),
        ("warhorn.zip", ("horn 1.wav",), True),
    ],
    "portal_echo": [
        (PORTAL_ZIP, ("portal 18.wav",), True),
        ("hybrid.zip", ("hybrid 12.wav",), True),
    ],
    "portal_scream": [
        ("Dark Fantasy Studio- Agony.zip", ("agony 1.wav",), True),
        ("unseencreatures.zip", ("creatures_1.wav",), True),
    ],
    "portal_surge": [
        ("Dark Fantasy Studio- Electric spell.zip", ("electric spell 1.wav",), True),
        ("cynetic.zip", ("48k", " 6 48k"), True),
    ],
    "portal_rift": [
        (PORTAL_ZIP, ("portal 5.wav",), True),
        ("protocolchaos.zip", ("48k", " 4 48k"), True),
    ],
    "portal_void": [
        (PORTAL_ZIP, ("portal 20.wav",), True),
        ("breathingdarkness.zip", ("darkness 1.wav",), True),
    ],
    "portal_temporal": [
        (PORTAL_ZIP, ("portal 15.wav",), True),
        ("hybrid.zip", ("hybrid 18.wav",), True),
    ],
    "portal_plasma": [
        (PORTAL_ZIP, ("portal 25.wav",), True),
        ("Ice Sound FX Pack Vol. 1.zip", ("magic", ".wav"), True),
    ],
    "portal_nanite": [
        (PORTAL_ZIP, ("portal 30.wav",), True),
        ("Dark Fantasy Studio- Cyborg.zip", ("cyborg 1.wav",), True),
    ],
    "horror_open": [
        ("Dark Fantasy Studio- Agony.zip", ("agony 2.wav",), True),
        ("unseencreatures.zip", ("creatures_2.wav",), True),
    ],
    "horror_loop": [
        ("Dark Fantasy Studio- Crawler.zip", ("crawler_5 (seamless)",), False),
        ("slimytexture.zip", ("distant 1_loop",), False),
    ],
    "horror_collapse": [
        ("Dark Fantasy Studio- Agony.zip", ("agony 10.wav",), True),
        ("breathingdarkness.zip", ("darkness 8.wav",), True),
    ],
    "horror_bite": [
        ("Dark Fantasy Studio- Zombie voices.zip", ("zombies-1.wav",), True),
        ("Microscale Bugs Sound FX Pack Vol. 1.zip", ("eating", ".wav"), True),
    ],
    "horror_snap": [
        ("NOISE ALCHEMY- DRAGON WINGS.zip", ("dragon wings 2.wav",), True),
        ("Ice Sound FX Pack Vol. 1.zip", ("cracks and hits", ".wav"), True),
    ],
    "mine_arm": [
        ("Dark Fantasy Studio- Gun reload and shot.zip", ("reload 3.wav",), True),
        ("ancientmechanisms.zip", ("mechanisms 1.wav",), True),
    ],
    "mine_loop": [
        ("Dark Fantasy Studio- Steam.zip", ("steam 1.wav",), True),
        ("ancientmechanisms.zip", ("mechanisms 4.wav",), True),
    ],
    "mine_blast": [
        ("Dark Fantasy Studio- Gun reload and shot.zip", ("shot 1.wav",), True),
        ("hostile.zip", ("hostile 3 48k",), True),
    ],
    "turret_arm": [
        ("Dark Fantasy Studio- Cyborg.zip", ("cyborg 1.wav",), True),
        ("Robotic Beings Sound FX Pack Vol. 1.zip", ("screechy bot 001",), True),
    ],
    "turret_tick": [
        ("Dark Fantasy Studio- Cyborg.zip", ("cyborg 17.wav",), True),
        ("flashlight.zip", ("flickering_light_1.wav",), True),
    ],
    "turret_loop": [
        ("Dark Fantasy Studio- Steam.zip", ("steam 3.wav",), True),
        ("Robotic Beings Sound FX Pack Vol. 1.zip", ("movement", ".wav"), True),
    ],
    "drone_launch": [
        ("Dark Fantasy Studio- Gun reload and shot.zip", ("shot 5.wav",), True),
        ("cynetic.zip", ("48k", " 87 48k"), True),
    ],
    "drone_loop": [
        ("Dark Fantasy Studio- Cyborg.zip", ("cyborg 43.wav",), True),
        ("futurgun.zip", ("listening 1.wav",), True),
    ],
    "drone_blast": [
        ("Dark Fantasy Studio- Gun reload and shot.zip", ("shot 13.wav",), True),
        ("hostile.zip", ("hostile 9 48k",), True),
    ],
    "field_open": [
        ("Dark Fantasy Studio- Earth spell.zip", ("earth spell 1.wav",), True),
        ("Ice Sound FX Pack Vol. 1.zip", ("cinematic", ".wav"), True),
    ],
    "field_loop": [
        ("Dark Fantasy Studio- Electric spell.zip", ("electric spell 10.wav",), True),
        ("Ice Sound FX Pack Vol. 1.zip", ("ice singing loop",), True),
    ],
    "construct_dump": [
        ("Dark Fantasy Studio- Chaos.zip", ("chaos 20.wav",), True),
        ("Dark Fantasy Studio- Broken glass.zip", ("broken glass 1.wav",), True),
        ("protocolchaos.zip", ("48k", " 70 48k"), True),
    ],
    # Biblical-accurate constructs: uncanny, not human, not choir. Horror beds
    # plus unseen-creature and cyborg telemetry for the alien read.
    "angel_summon": [
        ("unseencreatures.zip", ("creatures_1.wav",), True),
        ("Dark Fantasy Studio- Agony.zip", ("agony 2.wav",), True),
    ],
    "angel_loop": [
        ("Dark Fantasy Studio- Crawler.zip", ("crawler_5 (seamless)",), False),
        ("slimytexture.zip", ("distant 1_loop",), False),
    ],
    "angel_dive": [
        ("NOISE ALCHEMY- DRAGON WINGS.zip", ("dragon wings 2.wav",), True),
        ("hostile.zip", ("hostile 3 48k",), True),
    ],
    "angel_beam": [
        ("unseencreatures.zip", ("creatures_3.wav",), True),
        ("Dark Fantasy Studio- Cyborg.zip", ("cyborg 17.wav",), True),
    ],
    "angel_break": [
        ("Dark Fantasy Studio- Agony.zip", ("agony 10.wav",), True),
        ("Dark Fantasy Studio- Broken glass.zip", ("broken glass 1.wav",), True),
    ],
    "angel_sanctify": [
        ("breathingdarkness.zip", ("darkness 1.wav",), True),
        ("slimytexture.zip", ("distant 1_loop",), False),
    ],
    "angel_chain": [
        ("NOISE ALCHEMY- DRAGON WINGS.zip", ("dragon wings 2.wav",), True),
        ("ancientmechanisms.zip", ("mechanisms 4.wav",), True),
    ],
    "angel_wheel": [
        ("ancientmechanisms.zip", ("mechanisms 1.wav",), True),
        ("Dark Fantasy Studio- Steam.zip", ("steam 3.wav",), True),
    ],
    "angel_wrath": [
        ("protocolchaos.zip", ("48k", " 6 rev 48k"), False),
        ("Dark Fantasy Studio- Agony.zip", ("agony 1.wav",), True),
    ],
    "chaos_spawn": [
        ("Dark Fantasy Studio- Gun reload and shot.zip", ("shot 5.wav",), True),
        ("Dark Fantasy Studio- Gun reload and shot.zip", ("shot 13.wav",), True),
    ],
    "chaos_hit": [
        ("Dark Fantasy Studio- Gun reload and shot.zip", ("shot 1.wav",), True),
        ("Dark Fantasy Studio- Gun reload and shot.zip", ("shot 3.wav",), True),
    ],
    "chaos_break": [
        ("Dark Fantasy Studio- Agony.zip", ("agony 10.wav",), True),
        ("Dark Fantasy Studio- Chaos.zip", ("chaos 20.wav",), True),
    ],
    "lightning_spawn": [
        (MAGIC_ZIP, ("stereo", "electric 1.mp3"), True),
        ("Dark Fantasy Studio- Electric spell.zip", ("electric spell 3.wav",), True),
    ],
    "lightning_loop": [
        (MAGIC_ZIP, ("stereo", "electric (loop).mp3"), False),
        ("Dark Fantasy Studio- Electric spell.zip", ("electric spell 10.wav",), True),
    ],
    "lightning_arc": [
        (MAGIC_ZIP, ("stereo", "electric 5.mp3"), True),
        ("Dark Fantasy Studio- Electric spell.zip", ("electric spell 8.wav",), True),
    ],
    "lightning_hit": [
        ("Dark Fantasy Studio- Lightgun.zip", ("studio-lightgun-4.wav",), True),
        (MAGIC_ZIP, ("stereo", "electric 2.mp3"), True),
    ],
    "lightning_collapse": [
        (MAGIC_ZIP, ("stereo", "thunder 3.mp3"), True),
        ("Dark Fantasy Studio- Thunder.zip", ("thunder 7.wav",), True),
        ("Dark Fantasy Studio- Electric spell.zip", ("electric spell 30.wav",), True),
    ],
    "meteor_spawn": [
        ("Dark Fantasy Studio- Fire spell.zip", ("fire spell 3.wav",), True),
        (MAGIC_ZIP, ("stereo", "fire 1.mp3"), True),
    ],
    "meteor_hit": [
        ("Dark Fantasy Studio- Rocks and boulders.zip", ("rocks and boulders 4.wav",), True),
        ("Dark Fantasy Studio- Earth spell.zip", ("earth spell 2.wav",), True),
    ],
    "meteor_break": [
        ("Dark Fantasy Studio- Fire spell.zip", ("fire spell 8.wav",), True),
        ("Dark Fantasy Studio- Earth spell.zip", ("earth spell 6.wav",), True),
    ],
    "meteor_shatter": [
        ("Dark Fantasy Studio- Broken glass.zip", ("broken glass 3.wav",), True),
        ("Dark Fantasy Studio- Rocks and boulders.zip", ("rocks and boulders 12.wav",), True),
    ],
    "meteor_crater": [
        ("Dark Fantasy Studio- Fire spell.zip", ("fire spell 12.wav",), True),
        ("Dark Fantasy Studio- Earth spell.zip", ("earth spell 10.wav",), True),
    ],
    "spiral_spawn": [
        ("Dark Fantasy Studio- Ice spell.zip", ("ice spell 1.wav",), True),
        ("Dark Fantasy Studio- Wind spell.zip", ("wind spell-1.wav",), True),
    ],
    "spiral_loop": [
        ("Ice Sound FX Pack Vol. 1.zip", ("ice scrape loop a",), False),
        ("Dark Fantasy Studio- Wind.zip", ("wind",), False),
    ],
    "spiral_icicle": [
        ("Dark Fantasy Studio- Ice spell.zip", ("ice spell 4.wav",), True),
        ("Ice Sound FX Pack Vol. 1.zip", ("falling through ice c",), True),
    ],
    "spiral_hit": [
        ("Dark Fantasy Studio- Ice spell.zip", ("ice spell 6.wav",), True),
        ("Ice Sound FX Pack Vol. 1.zip", ("falling through ice f",), True),
    ],
    "spiral_crack": [
        ("Dark Fantasy Studio- Ice spell.zip", ("ice spell 8.wav",), True),
        ("Dark Fantasy Studio- Broken glass.zip", ("broken glass 1.wav",), True),
    ],
    "spiral_break": [
        ("Dark Fantasy Studio- Ice spell.zip", ("ice spell 11.wav",), True),
        ("Dark Fantasy Studio- Wind spell.zip", ("wind spell-8.wav",), True),
    ],
    "spiral_vortex": [
        ("Dark Fantasy Studio- Wind spell.zip", ("wind spell-5.wav",), True),
        ("Dark Fantasy Studio- Whooshes vol 2.zip", ("whoosh",), True),
    ],
    "spiral_overload": [
        ("Dark Fantasy Studio- Ice spell.zip", ("ice spell 12.wav",), True),
        ("Dark Fantasy Studio- Sub boom.zip", ("sub boom",), True),
    ],
    "orbit_loop": [
        ("Dark Fantasy Studio- Electric spell.zip", ("electric spell 16.wav",), True),
        ("Dark Fantasy Studio- Electric spell.zip", ("electric spell 18.wav",), True),
    ],
    "orbit_charge": [
        ("Dark Fantasy Studio- Interface.zip", ("interface-12.wav",), True),
        ("Dark Fantasy Studio- Interface.zip", ("interface-8.wav",), True),
    ],
    "orbit_burst": [
        ("Dark Fantasy Studio- Whooshes vol 2.zip", ("whooshes vol 2 18.wav",), True),
        ("Dark Fantasy Studio- Whooshes vol 2.zip", ("whooshes vol 2 22.wav",), True),
    ],
    "orbit_release": [
        ("Dark Fantasy Studio- Wind spell.zip", ("wind spell-3.wav",), True),
        ("Dark Fantasy Studio- Wind spell.zip", ("wind spell-6.wav",), True),
    ],
    "rift_open": [
        (PORTAL_ZIP, ("portal 3.wav",), True),
        ("protocolchaos.zip", ("48k", " 3 48k"), True),
    ],
    "rift_loop": [
        (PORTAL_ZIP, ("portal 7.wav",), True),
        ("breathingdarkness.zip", ("darkness 3.wav",), True),
    ],
    "rift_warn": [
        (PORTAL_ZIP, ("portal 9.wav",), True),
        ("warhorn.zip", ("horn 3.wav",), True),
    ],
    "rift_collapse": [
        (PORTAL_ZIP, ("portal 11.wav",), True),
        ("protocolchaos.zip", ("48k", " 8 48k"), True),
    ],
    "rift_transfer": [
        (PORTAL_ZIP, ("portal 14.wav",), True),
        ("hybrid.zip", ("hybrid 6.wav",), True),
    ],
    "rift_shard": [
        (PORTAL_ZIP, ("portal 16.wav",), True),
        ("Dark Fantasy Studio- Broken glass.zip", ("broken glass 5.wav",), True),
    ],
    "repair_open": [
        (MAGIC_ZIP, ("stereo", "heal"), True),
        ("Dark Fantasy Studio- Earth spell.zip", ("earth spell 1.wav",), True),
    ],
    "repair_loop": [
        ("Ice Sound FX Pack Vol. 1.zip", ("ice singing loop",), False),
        ("Dark Fantasy Studio- Electric spell.zip", ("electric spell 10.wav",), True),
    ],
    "repair_pulse": [
        ("Dark Fantasy Studio- Interface.zip", ("interface-8.wav",), True),
        (MAGIC_ZIP, ("stereo", "heal"), True),
    ],
    "repair_beam": [
        ("Dark Fantasy Studio- Lightgun.zip", ("studio-lightgun-4.wav",), True),
        (MAGIC_ZIP, ("stereo", "electric 2.mp3"), True),
    ],
    "repair_drone": [
        ("Dark Fantasy Studio- Cyborg.zip", ("cyborg 1.wav",), True),
        ("cynetic.zip", ("48k", " 87 48k"), True),
    ],
    "repair_overflow": [
        ("Dark Fantasy Studio- Chaos.zip", ("chaos 1.wav",), True),
        ("slimytexture.zip", ("distant 1_loop",), False),
    ],
    "repair_corrupt": [
        ("Dark Fantasy Studio- Agony.zip", ("agony 2.wav",), True),
        ("breathingdarkness.zip", ("darkness 1.wav",), True),
    ],
    "repair_dump": [
        ("Dark Fantasy Studio- Broken glass.zip", ("broken glass 1.wav",), True),
        ("Dark Fantasy Studio- Earth spell.zip", ("earth spell 6.wav",), True),
    ],
    "biometal_pulse": [
        ("Dark Fantasy Studio- Cyborg.zip", ("cyborg 1.wav",), True),
        (MAGIC_ZIP, ("stereo", "electric 1"), True),
    ],
    "biometal_overload": [
        ("Dark Fantasy Studio- Chaos.zip", ("chaos 20.wav",), True),
        ("Dark Fantasy Studio- Agony.zip", ("agony 10.wav",), True),
    ],
    "biometal_hop": [
        ("Dark Fantasy Studio- Whooshes vol 2.zip", ("whooshes vol 2 18.wav",), True),
        (PORTAL_ZIP, ("portal 14.wav",), True),
    ],
}

# Which loop WAV feeds the spectrogram overlay for each delivery mesh.
TEX_LOOPS = {
    "fx_portal_rift": "portal_loop",
    "fx_portal_void": "portal_void",
    "fx_portal_temporal": "portal_temporal",
    "fx_portal_plasma": "portal_plasma",
    "fx_portal_nanite": "portal_nanite",
    "fx_horror_maw": "horror_loop",
    "fx_horror_tendril": "horror_loop",
    "fx_horror_eye": "horror_open",
    "fx_horror_mass": "horror_loop",
    "fx_horror_weave": "horror_loop",
    "fx_horror_wraith": "horror_collapse",
    "fx_horror_seed": "horror_open",
    "fx_horror_flesh": "horror_bite",
    "fx_horror_rift": "portal_void",
    "fx_horror_parasite": "horror_bite",
    "fx_mine": "mine_loop",
    "fx_turret": "turret_loop",
    "fx_angel_seraph": "horror_loop",
    "fx_angel_cherub": "horror_open",
    "fx_angel_ophanim": "angel_wheel",
    "fx_lightning_orb": "lightning_loop",
    "fx_meteorite": "meteor_break",
    "fx_magmaorb": "magmaorb_rupture",
    "fx_cold_spiral": "spiral_loop",
    "fx_dim_rift": "rift_loop",
    "fx_repair_sphere": "repair_loop",
    "fx_repair_corrupt": "repair_corrupt",
    "fx_repair_drone": "repair_drone",
}

TINTS = {
    "fx_portal_rift": (0.45, 0.22, 0.95),
    "fx_portal_void": (0.28, 0.04, 0.42),
    "fx_portal_temporal": (0.35, 0.75, 0.95),
    "fx_portal_plasma": (1.00, 0.45, 0.12),
    "fx_portal_nanite": (0.35, 0.95, 0.55),
    "fx_horror_maw": (0.55, 0.05, 0.08),
    "fx_horror_tendril": (0.50, 0.12, 0.10),
    "fx_horror_eye": (0.85, 0.15, 0.20),
    "fx_horror_mass": (0.40, 0.08, 0.10),
    "fx_horror_weave": (0.70, 0.10, 0.18),
    "fx_horror_wraith": (0.25, 0.18, 0.28),
    "fx_horror_seed": (0.35, 0.45, 0.12),
    "fx_horror_flesh": (0.62, 0.14, 0.12),
    "fx_horror_rift": (0.20, 0.05, 0.22),
    "fx_horror_parasite": (0.30, 0.55, 0.18),
    "fx_mine": (0.55, 0.55, 0.50),
    "fx_turret": (0.45, 0.55, 0.65),
    "fx_angel_seraph": (0.82, 0.68, 0.38),
    "fx_angel_cherub": (0.62, 0.38, 0.48),
    "fx_angel_ophanim": (0.72, 0.68, 0.52),
    "fx_lightning_orb": (0.40, 0.82, 1.00),
    "fx_meteorite": (1.00, 0.42, 0.10),
    "fx_magmaorb": (1.00, 0.38, 0.08),
    "fx_cold_spiral": (0.55, 0.82, 1.00),
    "fx_dim_rift": (0.62, 0.28, 0.95),
    "fx_repair_sphere": (0.42, 0.92, 0.62),
    "fx_repair_corrupt": (0.48, 0.18, 0.55),
    "fx_repair_drone": (0.38, 0.88, 0.58),
}

HARD_SURFACE = {
    "fx_mine", "fx_turret", "fx_portal_rift", "fx_portal_plasma", "fx_portal_nanite",
    "fx_angel_ophanim",
}


def _log(msg: str) -> None:
    print(msg, flush=True)


def _find_member(zf: zipfile.ZipFile, needles: tuple[str, ...], skip_rev: bool) -> str | None:
    hits: list[str] = []
    for name in zf.namelist():
        if name.endswith("/") or "__MACOSX" in name or "/." in name:
            continue
        low = name.replace("\\", "/").lower()
        if not low.endswith((".wav", ".mp3", ".ogg", ".flac")):
            continue
        if skip_rev:
            stem = Path(low).stem.lower()
            needles_joined = " ".join(needles).lower()
            if ("rev" in stem or "reverse" in stem) and "rev" not in needles_joined:
                continue
        if all(n.lower() in low for n in needles):
            hits.append(name)
    if not hits:
        return None
    exact = [h for h in hits if Path(h.replace("\\", "/")).name.lower() == needles[-1].lower()]
    pool = exact or hits
    pool.sort(key=lambda n: ("48k" not in n.lower(), len(n), n.lower()))
    return pool[0]


def _to_stereo_f32(rate: int, data: np.ndarray) -> np.ndarray:
    if data.ndim == 1:
        data = np.stack([data, data], axis=1)
    elif data.shape[1] > 2:
        data = data[:, :2]
    if np.issubdtype(data.dtype, np.floating):
        data = np.clip(data.astype(np.float64), -1.0, 1.0)
    elif data.dtype == np.int32:
        data = data.astype(np.float64) / 2147483648.0
    elif data.dtype == np.int16:
        data = data.astype(np.float64) / 32768.0
    elif data.dtype == np.uint8:
        data = (data.astype(np.float64) - 128.0) / 128.0
    else:
        peak = float(np.max(np.abs(data))) or 1.0
        data = data.astype(np.float64) / peak
    if rate != RATE and data.shape[0] > 1:
        n = int(data.shape[0] * RATE / rate)
        t_old = np.linspace(0.0, 1.0, data.shape[0], endpoint=False)
        t_new = np.linspace(0.0, 1.0, n, endpoint=False)
        out = np.empty((n, data.shape[1]), dtype=np.float64)
        for ch in range(data.shape[1]):
            out[:, ch] = np.interp(t_new, t_old, data[:, ch])
        data = np.clip(out, -1.0, 1.0)
    return np.ascontiguousarray(data, dtype=np.float32)


def _load_audio(path: Path) -> tuple[int, np.ndarray] | None:
    try:
        import soundfile as sf

        data, rate = sf.read(str(path), always_2d=True, dtype="float64")
        return int(rate), np.asarray(data)
    except Exception:
        pass
    try:
        from scipy.io import wavfile

        rate, data = wavfile.read(str(path))
        return int(rate), np.asarray(data)
    except Exception as exc:  # noqa: BLE001
        _log(f"  skip {path.name}: {exc}")
        return None


def _write_wav(path: Path, data: np.ndarray) -> None:
    import soundfile as sf

    path.parent.mkdir(parents=True, exist_ok=True)
    sf.write(str(path), data, RATE, subtype="PCM_24")


def curate_sounds(only: set[str] | None = None) -> dict[str, str]:
    """Audit sound masters. Never extract pack WAVs into Data/Sound."""
    SOUND_DEST.mkdir(parents=True, exist_ok=True)
    sources: dict[str, str] = {}
    if MANIFEST.is_file():
        try:
            sources = json.loads(MANIFEST.read_text(encoding="utf-8"))
        except json.JSONDecodeError:
            sources = {}
    kept = 0
    copies = 0
    missing = 0
    events = [e for e in EVENTS if not only or e in only]
    for event in events:
        dest = SOUND_DEST / f"{event}.wav"
        meta_path = dest.with_suffix(".meta.json")
        unique = False
        if meta_path.is_file():
            try:
                meta = json.loads(meta_path.read_text(encoding="utf-8"))
                unique = meta.get("engine") == "stable-audio" and bool(meta.get("unique", False))
            except json.JSONDecodeError:
                pass
        if unique:
            sources[event] = f"stable-audio :: {dest.name} :: assets_audio"
            kept += 1
            continue
        if dest.is_file():
            copies += 1
            _log(f"  COPY {event} — python ArcaneConduit/tools/gen_unique_banks.py --only {event}")
        else:
            missing += 1
            _log(f"  MISS {event}")
    MANIFEST.write_text(json.dumps(sources, indent=2) + "\n", encoding="utf-8")
    _log(
        f"sounds unique={kept} copies={copies} missing={missing} "
        f"(zip extract disabled; run gen_unique_banks.py)"
    )
    return sources


def _spectrogram(wav: Path, size: int, tint: tuple[float, float, float]) -> Image.Image:
    loaded = _load_audio(wav)
    if not loaded:
        return Image.new("RGB", (size, size), (8, 8, 10))
    rate, data = loaded
    mono = data.astype(np.float32)
    if mono.ndim == 2:
        mono = mono.mean(axis=1)
    mono /= max(1.0, float(np.max(np.abs(mono))) or 1.0)
    nfft = 1024
    hop = 256
    window = np.hanning(nfft).astype(np.float32)
    frames = max(1, (mono.size - nfft) // hop)
    spec = np.empty((nfft // 2, frames), dtype=np.float32)
    for i in range(frames):
        chunk = mono[i * hop : i * hop + nfft]
        if chunk.size < nfft:
            chunk = np.pad(chunk, (0, nfft - chunk.size))
        mag = np.abs(np.fft.rfft(chunk * window))[: nfft // 2]
        spec[:, i] = mag
    spec = np.log1p(spec)
    spec -= spec.min()
    peak = spec.max() or 1.0
    spec /= peak
    img = Image.fromarray((spec * 255).astype(np.uint8), "L")
    img = img.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    img = img.resize((size, size), Image.Resampling.BICUBIC)
    arr = np.asarray(img).astype(np.float32) / 255.0
    rgb = np.stack(
        [
            np.clip(arr * tint[0] * 255.0, 0, 255),
            np.clip(arr * tint[1] * 255.0, 0, 255),
            np.clip(arr * tint[2] * 255.0, 0, 255),
        ],
        axis=-1,
    ).astype(np.uint8)
    return Image.fromarray(rgb, "RGB")


def _vurt_pngs() -> list[Path]:
    if not VURT.is_dir():
        return []
    return sorted(p for p in VURT.rglob("*.png") if p.is_file() and p.stat().st_size > 10_000)


def _blend(base: Image.Image, overlay: Image.Image, alpha: float) -> Image.Image:
    a = np.asarray(base.convert("RGB").resize(overlay.size, Image.Resampling.BICUBIC)).astype(np.float32)
    b = np.asarray(overlay.convert("RGB")).astype(np.float32)
    out = np.clip(a * (1.0 - alpha) + b * alpha, 0, 255).astype(np.uint8)
    return Image.fromarray(out, "RGB")


def bake_textures(only: set[str] | None = None) -> None:
    from sd_client import derive_normal
    from texture_pipeline import convert_pngs
    from weapon_assets import extract_pbr, write_mat

    vurt = _vurt_pngs()
    catalog = json.loads(CATALOG.read_text(encoding="utf-8"))
    TEX_DEST.mkdir(parents=True, exist_ok=True)
    MAT_DEST.mkdir(parents=True, exist_ok=True)

    jobs = [e for e in catalog["jobs"] if e.get("name") in TEX_LOOPS]
    if only:
        jobs = [e for e in jobs if e.get("name") in only or e.get("id") in only]
    for entry in jobs:
        stem = entry["name"]
        job = JOBS / entry["id"]
        glb = job / "input" / "model.glb"
        if not glb.is_file():
            glb = job / "prep" / "model_prep.glb"
        png_dir = job / "input" / "textures"
        png_dir.mkdir(parents=True, exist_ok=True)

        color_path = png_dir / f"{stem}_color.png"
        if glb.is_file():
            try:
                extract_pbr(glb, png_dir, stem)
            except Exception as exc:  # noqa: BLE001
                _log(f"  {stem}: GLB extract failed ({exc}); spectrogram only")
        if not color_path.is_file():
            Image.new("RGB", (1024, 1024), (20, 18, 22)).save(color_path)

        loop_event = TEX_LOOPS[stem]
        wav = SOUND_DEST / f"{loop_event}.wav"
        tint = TINTS.get(stem, (0.6, 0.6, 0.7))
        spec = _spectrogram(wav, 1024, tint) if wav.is_file() else Image.new("RGB", (1024, 1024), (10, 10, 12))
        base = Image.open(color_path).convert("RGB").resize((1024, 1024), Image.Resampling.BICUBIC)
        mixed = _blend(
            base,
            spec,
            0.38
            if stem.startswith(("fx_horror", "fx_angel", "fx_lightning", "fx_meteor"))
            else 0.28,
        )
        if stem in HARD_SURFACE and vurt:
            idx = int(hashlib.md5(stem.encode()).hexdigest(), 16) % len(vurt)
            panel = Image.open(vurt[idx]).convert("RGB").resize((1024, 1024), Image.Resampling.BICUBIC)
            mixed = _blend(mixed, panel, 0.22)
        mixed.save(color_path)

        rough_path = png_dir / f"{stem}_rough.png"
        if not rough_path.is_file():
            gray = mixed.convert("L")
            pixels = bytes(max(30, min(220, int(160 - (p - 128) * 0.4))) for p in gray.getdata())
            Image.frombytes("L", gray.size, pixels).save(rough_path)
        normal_path = png_dir / f"{stem}_normal.png"
        derive_normal(
            color_path,
            normal_path,
            strength=2.1 if stem.startswith(("fx_horror", "fx_angel", "fx_lightning", "fx_meteor")) else 1.6,
        )

        result = convert_pngs(png_dir, TEX_DEST, resize=1024, strict=False)
        write_mat(stem)
        _log(f"  {stem}: dds={result.get('converted')} mat ok")


def export_nifs(only: set[str] | None = None) -> None:
    catalog = json.loads(CATALOG.read_text(encoding="utf-8"))
    for entry in catalog["jobs"]:
        if entry.get("name") not in TEX_LOOPS:
            continue
        if only and entry.get("name") not in only and entry.get("id") not in only:
            continue
        mat = entry.get("material")
        if not mat:
            continue
        mat_path = ROOT / "Data" / mat.replace("/", os.sep)
        if not mat_path.is_file():
            _log(f"  skip export {entry['id']}: no mat {mat_path}")
            continue
        args = [
            sys.executable,
            str(PIPELINE),
            "export-fx",
            "--job",
            entry["id"],
            "--name",
            entry["name"],
            "--diameter",
            str(entry.get("diameter", 3.0)),
            "--anchor",
            entry.get("anchor", "center"),
            "--material",
            mat,
            "--output-folder",
            "Meshes/ArcaneConduit",
        ]
        if entry.get("surface") == "organic" or entry.get("organic"):
            args.append("--organic")
        elif entry.get("surface") == "molten":
            args.append("--molten")
        elif entry.get("surface") == "energy":
            args.append("--energy")
        _log(f"  export {entry['id']}")
        proc = subprocess.run(args, cwd=str(PIPELINE.parent), capture_output=True, text=True)
        if proc.returncode != 0:
            _log(f"  FAIL export {entry['id']}: {(proc.stdout or '')[-400:]} {(proc.stderr or '')[-400:]}")
            continue
        ins = subprocess.run(
            [sys.executable, str(PIPELINE), "install", "--job", entry["id"]],
            cwd=str(PIPELINE.parent),
            capture_output=True,
            text=True,
        )
        if ins.returncode != 0:
            _log(f"  FAIL install {entry['id']}: {(ins.stdout or '')[-400:]}")
        else:
            nif = ROOT / "Data" / "Meshes" / "ArcaneConduit" / f"{entry['name']}.nif"
            _log(f"  installed {nif} ({nif.stat().st_size if nif.is_file() else 0} bytes)")


def main(argv: list[str]) -> int:
    only: set[str] | None = None
    for arg in argv:
        if arg.startswith("--only="):
            only = {s.strip() for s in arg.split("=", 1)[1].split(",") if s.strip()}

    sounds = "--sounds" in argv or not any(a.startswith("--") for a in argv)
    textures = "--textures" in argv or not any(a.startswith("--") for a in argv)
    nifs = "--export-nifs" in argv or not any(a.startswith("--") for a in argv)
    if "--sounds" in argv or "--textures" in argv or "--export-nifs" in argv:
        sounds = "--sounds" in argv
        textures = "--textures" in argv
        nifs = "--export-nifs" in argv

    if sounds:
        _log("== sounds ==")
        curate_sounds(only)
    if textures:
        _log("== textures ==")
        bake_textures(only)
    if nifs:
        _log("== export nifs ==")
        export_nifs(only)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
