"""Spot-check Opt catalog vs bridge, NIFs, WAV events, and SFSE Audio::Play names."""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
import re
import sys
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
sys.path.insert(0, str(ROOT / "ArcaneConduit" / "tools"))
from _opt_wire_catalog import OPT  # noqa: E402

CAT = json.loads((ROOT / "ArcaneConduit" / "spells" / "catalog.json").read_text(encoding="utf-8"))
BRIDGE = (ROOT / "ArcaneConduit" / "tools" / "humble_starfield_spell_bridge.py").read_text(encoding="utf-8")
MESH = ROOT / "Data" / "Meshes" / "ArcaneConduit"
SND = ROOT / "Data" / "Sound" / "ArcaneConduit"
SRC = ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "src"

# Map stem -> expected Audio::Play prefixes used in generated modules (stem-based).
STEM_AUDIO = {
    "furnacebreath": "furnacebreath",
    "ratchet": "ratchet",
    "glyphlatch": "glyph",
    "watchbeam": "watchrune",
    "breachmark": "breachmark",
    "coverfan": "lane",  # Lane module may share lane_* — check C++
    "suppresslane": "lane",
    "umbrapool": "umbra",
    "starnail": "starspike",
    "eclipseshutter": "umbra",
    "hardlightfence": "lane",
    "mirrorshard": "prism",
    "ionshear": "lane",
    "cograil": "cograil",
    "mainspring": "horology",
    "pilotseal": "pilotseal",
    "sigilnest": "glyph",
    "oathwire": "watchrune",
    "killbox": "lane",
    "lumenspike": "starspike",
    "shadowhinge": "umbra",
    "prismward": "prism",
    "beaconstake": "stake",
    "pressurelid": "lane",
    "cryotooth": "cryocrust",
    "gravtether": "gravtether",
    "staticlattice": "lattice",
}

by_id = {s["id"]: s for s in CAT["spells"]}
issues: list[str] = []

for sid, spec in OPT.items():
    spell = by_id.get(sid)
    if not spell:
        issues.append(f"catalog missing {sid}")
        continue
    if spell.get("behaviors") != list(spec["behaviors"]):
        issues.append(f"{sid} catalog behaviors {spell.get('behaviors')} != OPT {spec['behaviors']}")
    ch = spell.get("hazard") or ""
    oh = spec.get("hazard") or ""
    if ch != oh:
        issues.append(f"{sid} catalog hazard {ch!r} != OPT {oh!r}")

    m = re.search(rf'S\(\s*"{sid}"\s*,(?P<body>.*?)\n\s*\)', BRIDGE, re.DOTALL)
    if not m:
        issues.append(f"bridge missing S({sid})")
        continue
    body = m.group("body")
    bh = re.search(r"behaviors\s*=\s*(\[[^\]]*\])", body)
    if not bh:
        issues.append(f"bridge {sid} no behaviors=")
    else:
        try:
            blist = eval(bh.group(1), {}, {})  # noqa: S307 — local trusted source
        except Exception as e:
            issues.append(f"bridge {sid} behaviors parse: {e}")
            blist = None
        if blist is not None and blist != list(spec["behaviors"]):
            issues.append(f"bridge {sid} behaviors {blist} != OPT {spec['behaviors']}")
    if oh:
        if f'hazard="{oh}"' not in body:
            issues.append(f"bridge {sid} missing hazard={oh}")
    elif re.search(r'hazard\s*=\s*"Arc_Hazd_', body):
        issues.append(f"bridge {sid} still has hazard but OPT clears it")

    stem = spec.get("stem") or ""
    kind = spec.get("kind") or ""
    if stem and kind:
        # fx_catalog / install naming: proj_* or fx_*
        for prefix in (("proj", "fx") if kind == "proj" else ("fx", "proj")):
            nif = MESH / f"{prefix}_{stem}.nif"
            if nif.is_file():
                break
        else:
            # some stems installed without prefix? check bare
            nif2 = MESH / f"fx_{stem}.nif"
            nif3 = MESH / f"proj_{stem}.nif"
            if not nif2.is_file() and not nif3.is_file():
                issues.append(f"NIF missing for {sid} stem={stem} kind={kind}")

    audio_key = STEM_AUDIO.get(stem)
    if audio_key:
        for suffix in ("spawn", "loop", "hit", "break"):
            wav = SND / f"{audio_key}_{suffix}.wav"
            if not wav.is_file():
                issues.append(f"WAV missing {wav.name} ({sid})")

# Ensure new behavior keywords exist in Targeting.h
th = (SRC / "Targeting.h").read_text(encoding="utf-8", errors="replace")
for key, bspec in __import__("_opt_wire_catalog", fromlist=["BEHAVIORS"]).BEHAVIORS.items():
    kw = bspec["keyword"]
    if kw not in th:
        issues.append(f"Targeting.h missing {kw}")

print(f"checked {len(OPT)} Opt rows")
if issues:
    print(f"{len(issues)} issues:")
    for i in issues[:60]:
        print(" -", i)
    if len(issues) > 60:
        print(f" ... +{len(issues)-60} more")
    raise SystemExit(1)
print("OK")
