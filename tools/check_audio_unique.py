"""Check that every shipped sound is new, not a raw or lightly edited pack clip.

Each generated master in Data/Sound/ArcaneConduit has a .meta.json listing the
pack clips that guided it ("references"). This compares the shipped WAV with
every one of those raw clips (Tools/Shared/audio_similarity.py: waveform and
spectral-shape correlation, tolerant of trims, EQ, reverb, pitch, speed and
reversal). A reference fails the sound only when its score reaches the limit
and also stands clearly above the sound's chance level: its best score against
16 random pack clips it was not made from (hisses, hums and other noise-like
or tonal sounds resemble unrelated clips too).

  python ArcaneConduit/tools/check_audio_unique.py              # audit, report, exit 1 on a fail
  python ArcaneConduit/tools/check_audio_unique.py --only portal
  python ArcaneConduit/tools/check_audio_unique.py --calibrate 40
        # light edits of 40 pack clips (must fail) vs different clips of the
        # same pack (must pass): shows where the thresholds sit

Clips in the library's own tier (our exports) are skipped unless --include-own.
Report: Build/reports/audio_unique.json.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import json
import random
import sys
from pathlib import Path
from typing import Any

import numpy as np
import soundfile as sf
from scipy.signal import butter, sosfilt, resample_poly, stft, istft

sys.path.insert(0, str(sfpaths.location("aamt_shared")))
import audio_similarity as sim  # noqa: E402
from audio_asset_library import AssetRecord, AudioLibrary, ai_allowed, license_tier, load_asset_audio  # noqa: E402

DEST = sfpaths.DATA / "Sound" / "ArcaneConduit"
# Sealed sounds ship in Data/SealedAudio/ArcaneConduit.mtsa (read in game by SealedAudio.dll); their clear
# sources stay on the author's machine here. A loose WAV in DEST wins, as it does in game.
SEALED_SOURCES = sfpaths.location("assets_audio") / "_sealed_sources" / "Starfield" / "ArcaneConduit"
REPORT = sfpaths.STAGE.parent / "reports" / "audio_unique.json"

# A reference fails a sound when its score reaches the limit AND stands MARGIN
# above the best score of CONTROLS random pack clips the sound was not made from
# (its chance level: noise-like or tonal sounds match unrelated clips too).
# Limits from --calibrate (2026-12-09).
WAVE_MAX = 0.50
SPEC_MAX = 0.80
CONTROLS = 16
MARGIN = 0.10


# ---------------------------------------------------------------- loading

class Sources:
    """Raw pack clips by catalogue id, decoded once."""

    def __init__(self) -> None:
        self.lib = AudioLibrary()
        self.lib.load()
        self.cache: dict[str, np.ndarray | None] = {}
        self.errors: dict[str, str] = {}

    def record(self, ref: dict[str, Any]) -> AssetRecord:
        rec = self.lib.get(str(ref.get("id", "")))
        if rec is not None:
            return rec
        pack, inner = str(ref.get("pack", "")), str(ref.get("inner", ""))
        # Packs get renamed or moved (nerve.zip -> NOISE ALCHEMY- NERVE.zip, Ovani packs -> Omni/):
        # find the clip by its path inside the pack, then by file name (as audio_rebuild.py does).
        if not hasattr(self, "_by_inner"):
            self._by_inner = {r.inner.replace("\\", "/"): r for r in self.lib.records}
            self._by_tail: dict[str, AssetRecord] = {}
            for r in self.lib.records:
                self._by_tail.setdefault(r.inner.replace("\\", "/").split("/")[-1].lower(), r)
        key = inner.replace("\\", "/")
        rec = self._by_inner.get(key) or self._by_tail.get(key.split("/")[-1].lower())
        if rec is not None:
            return rec
        low = pack.lower()
        source = "zip" if low.endswith(".zip") else "7z" if low.endswith(".7z") else "file"
        return AssetRecord(id=str(ref.get("id", "")), pack=pack, inner=inner, name=inner, source=source)

    def controls(self, name: str, archetype: str, exclude: set[str], k: int) -> list[dict[str, Any]]:
        """k pack clips the sound was not made from, same archetype first, fixed per sound name."""
        if not hasattr(self, "_pool"):
            pool = []
            for r in self.lib.records:
                if r.license_tier() == "own" or r.source not in ("zip", "file"):
                    continue
                if not (self.lib.library / (r.pack if r.source == "zip" else r.inner)).exists():
                    continue
                pool.append(r)
            self._pool = pool
        rng = random.Random(name)
        same = [r for r in self._pool if archetype and archetype in r.archetypes and r.id not in exclude]
        rest = [r for r in self._pool if r.id not in exclude]
        picked = rng.sample(same, min(k, len(same)))
        if len(picked) < k:
            ids = {r.id for r in picked}
            rest = [r for r in rest if r.id not in ids]
            picked += rng.sample(rest, min(k - len(picked), len(rest)))
        return [{"id": r.id, "pack": r.pack, "inner": r.inner} for r in picked]

    def mono(self, ref: dict[str, Any]) -> np.ndarray | None:
        key = str(ref.get("id") or f"{ref.get('pack')}::{ref.get('inner')}")
        if key not in self.cache and ref.get("path"):
            # Guide clip given by file (generate_audio ref_files): compare against the segment it used.
            try:
                data, sr = sf.read(str(ref["path"]), always_2d=True, dtype="float32")
                seg = ref.get("segment") or [0.0, data.shape[0] / sr]
                self.cache[key] = sim.to_mono(data[int(seg[0] * sr): int(seg[1] * sr)], sr)
            except Exception as exc:
                self.cache[key] = None
                self.errors[key] = str(exc)
        if key not in self.cache:
            try:
                rec = self.record(ref)
                audio, sr = load_asset_audio(rec, self.lib.library, max_seconds=30.0, sr=48000)
                self.cache[key] = sim.to_mono(audio, sr)
            except Exception as exc:  # cannot prove distinct -> reported as an error
                self.cache[key] = None
                self.errors[key] = str(exc)
        return self.cache[key]


def read_wav(path: Path) -> np.ndarray:
    data, sr = sf.read(str(path), always_2d=True, dtype="float32")
    return sim.to_mono(data, sr)


# ------------------------------------------------------------------ audit

def audit(args: argparse.Namespace) -> int:
    folder = Path(args.dir)
    metas = sorted(folder.glob("*.meta.json"))
    if args.only:
        metas = [m for m in metas if args.only.lower() in m.name.lower()]
    srcs = Sources()
    rows: list[dict[str, Any]] = []
    fails = errors = no_refs = barred_n = 0
    for meta_path in metas:
        wav = meta_path.with_name(meta_path.name[: -len(".meta.json")] + ".wav")
        where = "loose"
        if not wav.is_file():
            wav = Path(args.sealed_dir) / wav.name
            where = "sealed"
            if not wav.is_file():
                continue
        meta = json.loads(meta_path.read_text(encoding="utf-8"))
        refs = [r for r in meta.get("references", []) if isinstance(r, dict)]
        # Licence, not likeness: the meta lists clips whose terms bar AI inputs (audio_asset_library.ai_allowed:
        # group 2 "direct" and group 3 "restricted"). That is a provenance question, not proof: some metas were
        # written after their sound (2026-08-31 WAVs, 2026-09-14 metas), so they may not show what made it.
        # Such sounds stay out of the package until the author confirms how they were made.
        barred = sorted({str(r.get("pack", "")) for r in refs
                         if not ai_allowed(str(r.get("pack", "")), str(r.get("inner", "")))})
        ai_made = str(meta.get("engine", "")) == "stable-audio"
        if not args.include_own:
            refs = [r for r in refs if license_tier(str(r.get("pack", "")), str(r.get("inner", ""))) != "own"]
        row: dict[str, Any] = {"sound": wav.name, "where": where, "engine": meta.get("engine", ""), "refs": len(refs)}
        if not refs:
            row["verdict"] = "no-refs"
            no_refs += 1
            rows.append(row)
            print(f"  ----  {wav.name:40s} no pack references in its meta")
            continue
        shipped = read_wav(wav)
        # Chance level: the best scores against clips this sound was not made from.
        exclude = {str(r.get("id", "")) for r in refs}
        base_wave = base_spec = 0.0
        for ctl in srcs.controls(wav.stem, str(meta.get("archetype", "")), exclude, args.controls):
            src = srcs.mono(ctl)
            if src is not None:
                sc = sim.compare_mono(shipped, src)
                base_wave, base_spec = max(base_wave, sc.wave), max(base_spec, sc.spec)

        best: tuple[float, dict[str, Any], sim.Score] | None = None
        worst_wave, worst_spec = 0.0, 0.0
        fail = False
        missing = []
        for ref in refs:
            src = srcs.mono(ref)
            if src is None:
                missing.append(str(ref.get("inner", ref.get("id"))))
                continue
            sc = sim.compare_mono(shipped, src)
            worst_wave, worst_spec = max(worst_wave, sc.wave), max(worst_spec, sc.spec)
            hit = ((sc.wave >= args.wave_max and sc.wave >= base_wave + args.margin) or
                   (sc.spec >= args.spec_max and sc.spec >= base_spec + args.margin))
            fail = fail or hit
            key = max(sc.wave - base_wave, sc.spec - base_spec)
            if best is None or key > best[0]:
                best = (key, ref, sc)
        row.update({"wave": round(worst_wave, 4), "spec": round(worst_spec, 4),
                    "chance_wave": round(base_wave, 4), "chance_spec": round(base_spec, 4)})
        if best is not None:
            _, ref, sc = best
            row["closest"] = {"pack": ref.get("pack"), "inner": ref.get("inner"), "wave": round(sc.wave, 4),
                              "spec": round(sc.spec, 4), "shift": sc.shift, "stretch": sc.stretch, "reversed": sc.reversed}
        if missing:
            row["unreadable"] = missing
        if barred and ai_made:
            row["barred_packs"] = barred
        if barred and ai_made:
            row["verdict"] = "barred"
            barred_n += 1
        elif fail:
            row["verdict"] = "FAIL"
            fails += 1
        elif missing:
            row["verdict"] = "error"  # fails closed: an unread source cannot be proven distinct
            errors += 1
        else:
            row["verdict"] = "pass"
        rows.append(row)
        flag = {"FAIL": "FAIL", "error": "ERR ", "pass": "ok  ", "barred": "LIC "}[row["verdict"]]
        print(f"  {flag}  {wav.name:40s} wave {worst_wave:.3f} (chance {base_wave:.3f})  "
              f"spec {worst_spec:.3f} (chance {base_spec:.3f})  refs {len(refs)}"
              + (f"  unreadable {len(missing)}" if missing else "")
              + (f"  meta lists AI-barred clips from: {', '.join(barred)}" if barred and ai_made else ""))

    checked = sum(1 for r in rows if r["verdict"] != "no-refs")
    missing_packs: dict[str, int] = {}
    for err in srcs.errors.values():
        if "No such file" in err:
            pack = err.split("'")[-2] if "'" in err else err
            missing_packs[pack] = missing_packs.get(pack, 0) + 1
    summary = {"checked": checked, "pass": checked - fails - errors - barred_n, "fail": fails, "error": errors,
               "barred": barred_n, "no_refs": no_refs, "wave_max": args.wave_max, "spec_max": args.spec_max,
               "margin": args.margin, "controls": args.controls, "include_own": args.include_own,
               "missing_packs": missing_packs}
    for pack, n in sorted(missing_packs.items()):
        print(f"[unique] pack not in the library (clips cannot be checked): {pack} ({n} clip(s))")
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    out = Path(args.report) if args.report else REPORT
    out.write_text(json.dumps({"summary": summary, "sounds": rows}, indent=1), encoding="utf-8")
    print(f"[unique] {summary['pass']} pass, {fails} fail, {barred_n} whose meta lists AI-barred clips,"
          f" {errors} unreadable source, {no_refs} without references"
          f" (wave < {args.wave_max}, spec < {args.spec_max}). Report: {out}")
    if barred_n:
        print("[unique] those are held out of the package until their provenance is confirmed"
              " (check the meta date against the WAV: a meta written later may not show what made the sound).")
    return 1 if fails or errors or barred_n else 0


# -------------------------------------------------------------- calibrate

def _lowpass(y: np.ndarray, hz: float) -> np.ndarray:
    return sosfilt(butter(4, hz, "low", fs=sim.SR, output="sos"), y)


def _highpass(y: np.ndarray, hz: float) -> np.ndarray:
    return sosfilt(butter(4, hz, "high", fs=sim.SR, output="sos"), y)


def _reverb(y: np.ndarray, rng: np.random.Generator, wet: float = 0.35) -> np.ndarray:
    n = int(0.45 * sim.SR)
    ir = rng.standard_normal(n) * np.exp(-np.arange(n) / (0.12 * sim.SR))
    tail = np.convolve(y, ir)[: y.size]
    tail *= np.linalg.norm(y) / (np.linalg.norm(tail) + 1e-12)
    return (1 - wet) * y + wet * tail


def _varispeed(y: np.ndarray, semitones: float) -> np.ndarray:
    ratio = 2 ** (semitones / 12)
    up, down = 1000, int(round(1000 * ratio))
    return resample_poly(y, up, down)


def _phase_scramble(y: np.ndarray, rng: np.random.Generator) -> np.ndarray:
    _, _, z = stft(y, fs=sim.SR, nperseg=1024)
    z = np.abs(z) * np.exp(1j * rng.uniform(0, 2 * np.pi, z.shape))
    _, out = istft(z, fs=sim.SR, nperseg=1024)
    return out[: y.size]


def light_edits(y: np.ndarray, other: np.ndarray, rng: np.random.Generator) -> dict[str, np.ndarray]:
    n = y.size
    o = np.resize(other, n) if other.size else np.zeros(n)
    o = o * (np.linalg.norm(y) / (np.linalg.norm(o) + 1e-12))
    return {
        "gain-6dB": y * 0.5,
        "trim20%": y[int(0.2 * n):],
        "lowpass3k": _lowpass(y, 3000),
        "highpass400": _highpass(y, 400),
        "reverb35%": _reverb(y, rng),
        "pitch+2st": _varispeed(y, 2),
        "pitch-2st": _varispeed(y, -2),
        "noise-20dB": y + rng.standard_normal(n) * np.linalg.norm(y) / np.sqrt(n) * 0.1,
        "mix-6dB": y + 0.5 * o,
        "phase-scramble": _phase_scramble(y, rng),
        "reversed": y[::-1].copy(),
        "combo": _reverb(_varispeed(_lowpass(y, 4000), 1.5), rng, 0.25),
    }


def calibrate(args: argparse.Namespace) -> int:
    rng = np.random.default_rng(7)
    random.seed(7)
    refs: dict[str, dict[str, Any]] = {}
    for meta_path in sorted(Path(args.dir).glob("*.meta.json")):
        meta = json.loads(meta_path.read_text(encoding="utf-8"))
        for r in meta.get("references", []):
            if isinstance(r, dict) and license_tier(str(r.get("pack", "")), str(r.get("inner", ""))) != "own":
                refs.setdefault(str(r.get("id") or r.get("inner")), r)
    pool = list(refs.values())
    random.shuffle(pool)
    srcs = Sources()
    clips: list[tuple[dict[str, Any], np.ndarray]] = []
    for r in pool:
        m = srcs.mono(r)
        if m is not None and m.size >= 0.3 * sim.SR:
            clips.append((r, m))
        if len(clips) >= args.calibrate:
            break
    print(f"[calibrate] {len(clips)} pack clips")

    pos: dict[str, list[tuple[float, float]]] = {}
    neg: list[tuple[float, float]] = []
    for i, (ref, y) in enumerate(clips):
        other = clips[(i + 1) % len(clips)][1]
        for name, edit in light_edits(y, other, rng).items():
            sc = sim.compare_mono(sim._trim(np.asarray(edit, dtype=np.float64)), y)
            pos.setdefault(name, []).append((sc.wave, sc.spec))
        # Different clips of the same pack: alike in kind, not copies.
        same = [m for r2, m in clips if r2 is not ref and r2.get("pack") == ref.get("pack")]
        for m in same[:3]:
            sc = sim.compare_mono(m, y)
            neg.append((sc.wave, sc.spec))

    def caught(w: float, s: float) -> bool:
        return w >= args.wave_max or s >= args.spec_max

    print(f"\nlight edits (must FAIL)            wave: min   med  | spec: min   med  | caught at wave>={args.wave_max} or spec>={args.spec_max}")
    total = hit = 0
    for name, vals in pos.items():
        w = np.array([v[0] for v in vals])
        s = np.array([v[1] for v in vals])
        c = sum(caught(a, b) for a, b in vals)
        total += len(vals)
        hit += c
        print(f"  {name:32s}  {w.min():.3f} {np.median(w):.3f} | {s.min():.3f} {np.median(s):.3f} | {c}/{len(vals)}")
    if neg:
        w = np.array([v[0] for v in neg])
        s = np.array([v[1] for v in neg])
        fp = sum(caught(a, b) for a, b in neg)
        print(f"\nsame-pack different clips (must PASS)  wave: med {np.median(w):.3f} p95 {np.percentile(w, 95):.3f} max {w.max():.3f}"
              f" | spec: med {np.median(s):.3f} p95 {np.percentile(s, 95):.3f} max {s.max():.3f} | wrongly caught {fp}/{len(neg)}")
    print(f"\n[calibrate] light edits caught: {hit}/{total}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dir", default=str(DEST), help="folder of shipped .wav + .meta.json")
    ap.add_argument("--sealed-dir", default=str(SEALED_SOURCES),
                    help="clear sources of the sealed sounds, used when a meta has no loose WAV")
    ap.add_argument("--only", help="only sounds whose name contains this")
    ap.add_argument("--include-own", action="store_true", help="also compare against own-tier library clips")
    ap.add_argument("--wave-max", type=float, default=WAVE_MAX)
    ap.add_argument("--spec-max", type=float, default=SPEC_MAX)
    ap.add_argument("--margin", type=float, default=MARGIN, help="how far above chance a reference must score to fail")
    ap.add_argument("--controls", type=int, default=CONTROLS, help="random unrelated pack clips per sound (chance level)")
    ap.add_argument("--report", help=f"report path (default {REPORT})")
    ap.add_argument("--calibrate", type=int, metavar="N", help="threshold calibration on N pack clips")
    args = ap.parse_args()
    return calibrate(args) if args.calibrate else audit(args)


if __name__ == "__main__":
    sys.exit(main())
