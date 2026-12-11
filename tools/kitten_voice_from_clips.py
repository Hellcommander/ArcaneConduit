"""Build the Robo-Kitten's voice from real cat recordings (no AI), with a light robot layer.

The Stable Audio takes from gen_robokitten_audio.py did not sound like a cat (user, 2026-12-08).
This tool rebuilds the vocal events from the user's CC0 clips in
"<game>/Sounds to use as base for robokitten":

    877612 "tiny meow 2"  by Ineedfreesoundeffectspls  (CC0, freesound.org/s/877612)
    813113 "Cat Meowing"  by qubodup                    (CC0, freesound.org/s/813113)

Every vocal stays a recognisable meow: pitch, length and order are changed with plain DSP
(resampling, a phase vocoder, gain envelopes); the robot part is a quiet metallic comb, a
little bit-crush and a faint servo whine mixed underneath (ROBOT_MIX). Events that are mostly
body or machine noise keep their Stable Audio take; a few of those get a short kitten call
laid over the take (LAYERED).

Writes Build/Data/Sound/ArcaneConduit/robokitten_<event>.wav (install_build.py installs).
The first run copies the replaced takes to Build/kept/robokitten_sa3_takes/ (outside staging) so they
can be restored. Audio files are never committed to git.

    python -B ArcaneConduit/tools/kitten_voice_from_clips.py [--only meow] [--robot 0.25]
"""
from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly, stft, istft, butter, sosfilt

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path.insert(0, str(ROOT))
import sfpaths  # noqa: E402

SR = 44100
SRC_DIR = ROOT / "Sounds to use as base for robokitten"
TINY = "877612__ineedfreesoundeffectspls__tiny-meow-2.wav"
MEOW = "813113__qubodup__cat-meowing.flac"
DEST = sfpaths.STAGE / "Sound" / "ArcaneConduit"
KEEP = sfpaths.STAGE.parent / "kept" / "robokitten_sa3_takes"  # outside Data staging: never installed
ROBOT_MIX = 0.22
RNG = np.random.default_rng(813877)


# ---------- basics ----------

def load(name: str) -> np.ndarray:
    x, sr = sf.read(SRC_DIR / name, dtype="float64", always_2d=True)
    x = x.mean(axis=1)
    if sr != SR:
        x = resample_poly(x, SR, sr)
    x = trim(x)
    return x / (np.abs(x).max() + 1e-9)


def trim(x: np.ndarray, thresh: float = 0.02) -> np.ndarray:
    idx = np.flatnonzero(np.abs(x) > thresh * np.abs(x).max())
    return x[max(idx[0] - 200, 0): idx[-1] + 400] if idx.size else x


def fade(x: np.ndarray, a: float = 0.004, b: float = 0.03) -> np.ndarray:
    x = x.copy()
    na, nb = min(int(a * SR), len(x) // 2), min(int(b * SR), len(x) // 2)
    if na:
        x[:na] *= np.linspace(0, 1, na)
    if nb:
        x[-nb:] *= np.linspace(1, 0, nb)
    return x


def pitch(x: np.ndarray, ratio: float) -> np.ndarray:
    """Resample: ratio > 1 is higher and shorter (a smaller cat)."""
    up, down = 1000, int(round(1000 * ratio))
    return resample_poly(x, up, down)


def glide(x: np.ndarray, r0: float, r1: float) -> np.ndarray:
    """Variable-rate read: pitch moves from r0 to r1 over the clip."""
    n_out = int(len(x) / ((r0 + r1) / 2))
    rates = np.linspace(r0, r1, n_out)
    pos = np.cumsum(rates)
    pos = pos[pos < len(x) - 1]
    return np.interp(pos, np.arange(len(x)), x)


def stretch(x: np.ndarray, factor: float) -> np.ndarray:
    """Phase-vocoder time stretch (factor > 1 is longer), pitch kept."""
    nper, hop = 1024, 256
    _, _, Z = stft(x, SR, nperseg=nper, noverlap=nper - hop)
    steps = np.arange(0, Z.shape[1] - 1, 1 / factor)
    phase = np.angle(Z[:, 0])
    expected = 2 * np.pi * hop * np.arange(Z.shape[0]) / nper
    out = np.empty((Z.shape[0], len(steps)), complex)
    for i, s in enumerate(steps):
        k = int(s)
        frac = s - k
        mag = (1 - frac) * np.abs(Z[:, k]) + frac * np.abs(Z[:, k + 1])
        out[:, i] = mag * np.exp(1j * phase)
        dphi = np.angle(Z[:, k + 1]) - np.angle(Z[:, k]) - expected
        dphi -= 2 * np.pi * np.round(dphi / (2 * np.pi))
        phase = phase + expected + dphi
    _, y = istft(out, SR, nperseg=nper, noverlap=nper - hop)
    return y


def segment(x: np.ndarray, t0: float, t1: float) -> np.ndarray:
    return fade(x[int(t0 * SR): int(t1 * SR)], 0.003, 0.02)


def concat(*parts, gap: float = 0.0) -> np.ndarray:
    g = np.zeros(int(gap * SR))
    out = []
    for p in parts:
        out += [p, g]
    return np.concatenate(out[:-1] if gap else out)


def am(x: np.ndarray, rate: float, depth: float) -> np.ndarray:
    t = np.arange(len(x)) / SR
    return x * (1 - depth * (0.5 + 0.5 * np.sin(2 * np.pi * rate * t)))


def env_curve(n: int, a: float, b: float) -> np.ndarray:
    return np.linspace(a, b, n)


# ---------- robot layer ----------

def comb(x: np.ndarray, ms: float = 2.3, fb: float = 0.55) -> np.ndarray:
    d = int(ms * SR / 1000)
    y = np.copy(x)
    for i in range(d, len(y)):
        y[i] += fb * y[i - d]
    return y / (np.abs(y).max() + 1e-9)


def crush(x: np.ndarray, bits: int = 7, hold: int = 3) -> np.ndarray:
    q = 2 ** (bits - 1)
    y = np.round(x * q) / q
    return np.repeat(y[::hold], hold)[: len(x)]


def servo(n: int, f0: float = 3100, f1: float = 3600) -> np.ndarray:
    f = np.linspace(f0, f1, n)
    ph = 2 * np.pi * np.cumsum(f) / SR
    return 0.5 * np.sin(ph) + 0.15 * np.sin(2 * ph)


def robotize(x: np.ndarray, amount: float) -> np.ndarray:
    if amount <= 0:
        return x
    sos = butter(2, 900, "highpass", fs=SR, output="sos")
    envelope = np.convolve(np.abs(x), np.ones(441) / 441, mode="same")
    metal = 0.6 * comb(sosfilt(sos, x)) + 0.4 * crush(x)
    whine = servo(len(x)) * envelope * 0.35
    y = (1 - amount) * x + amount * metal + amount * 0.5 * whine
    return y


def finish(x: np.ndarray, length: float | None = None, peak: float = 0.89) -> np.ndarray:
    if length:
        n = int(length * SR)
        x = np.pad(x, (0, max(0, n - len(x))))[:n]
    x = fade(x, 0.002, 0.04)
    x = x / (np.abs(x).max() + 1e-9) * peak
    # tiny stereo width: 0.4 ms offset on the right channel
    r = np.concatenate([np.zeros(18), x[:-18]])
    return np.stack([x, 0.92 * x + 0.08 * r], axis=1)


def mix_over(take: np.ndarray, voice: np.ndarray, at: float, voice_gain: float = 0.85,
             take_gain: float = 0.7) -> np.ndarray:
    base = take.mean(axis=1) * take_gain
    i = int(at * SR)
    n = max(len(base), i + len(voice))
    out = np.pad(base, (0, n - len(base)))
    out[i: i + len(voice)] += voice * voice_gain
    return out


# ---------- events ----------

def build(robot: float) -> dict[str, np.ndarray]:
    tiny, meow = load(TINY), load(MEOW)
    tiny_head = segment(tiny, 0.0, min(0.28, len(tiny) / SR))
    meow_head = segment(meow, 0.0, min(0.22, len(meow) / SR))
    R = lambda x, k=1.0: robotize(x, robot * k)  # noqa: E731
    v: dict[str, np.ndarray] = {}

    # plain mew: the tiny meow, a touch higher (small cat), robot underneath
    v["robokitten_meow"] = finish(R(pitch(tiny, 1.12)), 1.2)
    # chirp: the attack of the tiny meow, sliding up (brrp?)
    v["robokitten_chirp"] = finish(R(glide(tiny_head, 1.05, 1.45)), 0.8)
    # trill: chirp head rolled at 24 Hz, rising, then a short mew tail
    roll = am(stretch(glide(tiny_head, 1.0, 1.3), 1.8), 24, 0.75)
    v["robokitten_trill"] = finish(R(concat(roll, pitch(segment(tiny, 0.2, 0.6), 1.2), gap=0.02)), 1.4)
    # growl: the adult meow, low and drawn out, wavering, slight grit
    low = stretch(pitch(meow, 0.62), 1.6)
    low = am(low, 28, 0.55)
    low = np.tanh(2.2 * low) / np.tanh(2.2)
    v["robokitten_growl"] = finish(R(low, 1.3), 1.6)
    # taunt: four quick mews at different pitches with a glitch stutter between two of them
    mews = [pitch(tiny_head, r) for r in (1.25, 1.45, 1.1, 1.6)]
    stutter = np.tile(mews[1][: int(0.035 * SR)], 3)
    v["robokitten_taunt"] = finish(R(concat(mews[0], mews[1], stutter, mews[2], mews[3], gap=0.07), 1.2), 1.8)
    # hurt: sharp high yelp from the adult meow's attack, cut short
    yelp = glide(meow_head, 1.55, 1.25)
    v["robokitten_hurt_voice"] = fade(R(yelp, 1.2), 0.001, 0.05)
    # powerdown: a long mew that sinks as it slows
    sink = glide(stretch(meow, 1.8), 1.0, 0.45)
    v["robokitten_powerdown_voice"] = fade(R(sink, 1.4), 0.002, 0.4)
    # short calls laid over body-noise takes
    v["robokitten_happy_chirp"] = R(glide(tiny_head, 1.15, 1.5))
    v["robokitten_battle_mew"] = R(pitch(meow_head, 1.35), 1.2)
    v["robokitten_startled"] = R(glide(meow_head, 1.6, 1.2))
    v["robokitten_huff"] = R(pitch(segment(tiny, 0.0, 0.15), 1.35))
    return v


VOCAL = ["robokitten_meow", "robokitten_chirp", "robokitten_trill", "robokitten_growl", "robokitten_taunt"]
# event -> (voice key, seconds into the existing take, voice gain, take gain)
LAYERED = {
    "robokitten_hurt": ("robokitten_hurt_voice", 0.0, 1.0, 0.45),
    "robokitten_powerdown": ("robokitten_powerdown_voice", 0.05, 0.9, 0.5),
    "robokitten_pounce": ("robokitten_battle_mew", 0.0, 0.9, 0.7),
    "robokitten_reboot": ("robokitten_happy_chirp", 1.6, 0.9, 0.7),
    "robokitten_bat": ("robokitten_happy_chirp", 0.45, 0.8, 0.75),
    "robokitten_splash": ("robokitten_startled", 0.12, 0.85, 0.7),
    "robokitten_shake": ("robokitten_huff", 0.8, 0.8, 0.75),
    "robokitten_disarm": ("robokitten_happy_chirp", 0.7, 0.8, 0.75),
}


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", action="append", default=[], help="event without the robokitten_ prefix")
    ap.add_argument("--robot", type=float, default=ROBOT_MIX, help="robot layer amount 0..1 (default %(default)s)")
    args = ap.parse_args(argv)
    for name in (TINY, MEOW):
        if not (SRC_DIR / name).is_file():
            print(f"missing source clip: {SRC_DIR / name}")
            return 2
    want = lambda ev: not args.only or ev.removeprefix("robokitten_") in args.only  # noqa: E731
    voices = build(args.robot)
    KEEP.mkdir(parents=True, exist_ok=True)

    def keep_take(ev: str) -> Path | None:
        kept = KEEP / f"{ev}.wav"
        cur = DEST / f"{ev}.wav"
        if not kept.is_file() and cur.is_file():
            shutil.copy2(cur, kept)
        return kept if kept.is_file() else None

    for ev in VOCAL:
        if want(ev):
            keep_take(ev)
            sf.write(DEST / f"{ev}.wav", voices[ev], SR, subtype="PCM_16")
            print(f"voice   {ev}.wav  {len(voices[ev]) / SR:.2f}s")
    for ev, (key, at, vg, tg) in LAYERED.items():
        if not want(ev):
            continue
        kept = keep_take(ev)
        if kept is None:
            print(f"skip    {ev}: no Stable Audio take to lay the voice over")
            continue
        take, sr = sf.read(kept, dtype="float64", always_2d=True)
        if sr != SR:
            take = resample_poly(take, SR, sr, axis=0)
        out = finish(mix_over(take, voices[key], at, vg, tg), len(take) / SR)
        sf.write(DEST / f"{ev}.wav", out, SR, subtype="PCM_16")
        print(f"layered {ev}.wav  ({key} at {at:.2f}s)")
    print(f"kept takes: {KEEP}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
