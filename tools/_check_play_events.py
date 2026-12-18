"""Check every ArcaneConduit Audio::Play event has a usable WAV.

A file that merely exists is not enough: the 2026-09 archive wipe left
same-size NUL-filled files, and an aborted generation leaves 0-byte ones.
Both play as silence (or not at all) with no error in game.

  python ArcaneConduit/tools/_check_play_events.py      # exit 1 on any problem
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import re
import sys
import wave
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
src = ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "src"
sound = ROOT / "Data" / "Sound" / "ArcaneConduit"


def wav_problem(path: Path) -> str | None:
    """Return why a WAV cannot play, or None if it looks fine."""
    data = path.read_bytes()
    if not data:
        return "0 bytes"
    if data.count(0) == len(data):
        return f"all NUL ({len(data)} bytes)"
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        return "not a RIFF/WAVE file"
    try:
        with wave.open(str(path), "rb") as w:
            frames = w.getnframes()
            if frames == 0:
                return "no audio frames"
            pcm = w.readframes(frames)
    except (wave.Error, EOFError) as e:
        # Float/extensible WAVs are valid for the plugin but not for `wave`.
        return None if "unknown format" in str(e) else f"unreadable: {e}"
    if pcm.count(0) == len(pcm):
        return "digital silence"
    return None


wavs = {p.stem: p for p in sound.glob("*.wav")}
events: set[str] = set()
for p in src.rglob("*.cpp"):
    text = p.read_text(encoding="utf-8", errors="replace")
    events |= set(re.findall(r'Audio::Play\(\s*"([^"]+)"', text))
    events |= set(re.findall(r'\.event\s*=\s*"([^"]+)"', text))
    events |= set(re.findall(r'event:\s*"([^"]+)"', text))
events.discard("")

missing = sorted(e for e in events if e not in wavs)
broken = {e: why for e in sorted(events) if e in wavs and (why := wav_problem(wavs[e]))}

print(f"play/layer events: {len(events)}")
print(f"missing wav: {missing}")
print(f"broken wav: {len(broken)}")
for e, why in broken.items():
    print(f"  {e}.wav: {why}")
print(f"covered: {len(events) - len(missing) - len(broken)}/{len(events)}")
print("events:", ", ".join(sorted(events)))
sys.exit(1 if missing or broken else 0)
