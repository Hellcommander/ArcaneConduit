#!/usr/bin/env python3
"""One-shot: Flux fx_catalog rows → unique TRELLIS (drop school-clone flags)."""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(sfpaths.location("aamt_elin")))
from elin_starfield_rework import _elin_kit as _flux_kit, _load_paths, _solid_prompt  # noqa: E402

FX = (sfpaths.GAME_ROOT / r"ArcaneConduit\tools\fx_catalog.json")
JOBS = (sfpaths.GAME_ROOT / r"SFMAG\dist\jobs")


def main() -> int:
    spells = {
        s["id"]: s
        for s in json.loads(_load_paths().read_text(encoding="utf-8")).get("spells") or []
        if s.get("source") == "flux"
    }
    fx = json.loads(FX.read_text(encoding="utf-8"))
    n = 0
    kits: Counter[str] = Counter()
    missing_spell = 0
    for job in fx.get("jobs") or []:
        jid = str(job.get("id") or "")
        if not (job.get("flux") or "_flux_" in jid):
            continue
        spell = spells.get(job.get("spell"))
        job["unique_mesh"] = True
        job["flux"] = True
        job.pop("skip_generate", None)
        job.pop("model", None)
        if spell:
            kit = _flux_kit(spell)
            if kit:
                job["kit"] = kit
                kits[kit] += 1
            else:
                job.pop("kit", None)
            kind = "fx" if job.get("kind") == "fx" else "projectile"
            key = "fx_prompt" if kind == "fx" else "proj_prompt"
            job["prompt"] = spell.get(key) or _solid_prompt(spell, kind)
        else:
            missing_spell += 1
        n += 1
    FX.write_text(json.dumps(fx, indent=2) + "\n", encoding="utf-8")
    print(f"migrated {n} Flux jobs  kits={dict(kits)}  missing_spell={missing_spell}")

    dropped = 0
    refs = []
    for job in fx.get("jobs") or []:
        if not job.get("unique_mesh"):
            continue
        jdir = JOBS / job["id"]
        ref = jdir / "input" / "reference.png"
        if ref.is_file():
            refs.append(str(ref))
        hero = None
        hint = str(job.get("asset_hint") or "").strip()
        if hint:
            hero_p = Path(
                str(sfpaths.location("aamt_concept_meshes"))
            ) / f"{hint}.glb"
            if hero_p.is_file():
                hero = hero_p.stat().st_size
        for stale in (
            jdir / "input" / "model.glb",
            jdir / "prep" / "model_prep.glb",
            JOBS / f"_{job['id']}_resume.glb",
        ):
            if not stale.is_file():
                continue
            if stale.name == "model_prep.glb" or (
                hero is not None and stale.stat().st_size == hero
            ):
                stale.unlink()
                dropped += 1
    print(f"dropped {dropped} clone GLB(s); leftover reference.png={len(refs)}")
    for p in refs[:20]:
        print(f"  ref {p}")
    if len(refs) > 20:
        print(f"  ... {len(refs) - 20} more")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
