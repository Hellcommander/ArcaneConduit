"""Status: Opt* spells in catalog vs ESM / INI / schools / picker."""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
import sys
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
sys.path.insert(0, str(ROOT / "ArcaneConduit" / "tools"))
from sfplugin import iter_records, read_tes4  # noqa: E402

cat = json.loads((ROOT / "ArcaneConduit" / "spells" / "catalog.json").read_text(encoding="utf-8"))
opts = [s for s in cat["spells"] if str(s.get("id") or "").startswith("Opt")]
want = {f"Arc_Spell_{s['id']}" for s in opts}
haz = {s["hazard"] for s in opts if s.get("hazard")}

esm = ROOT / "Data" / "ArcaneConduit.esm"
tes4 = read_tes4(esm)
eds = {r.editor_id for r in iter_records(esm) if r.editor_id}
print(f"ESM medium={tes4.medium} records={len(eds)}")
print(f"Opt catalog={len(opts)} in_esm={len(want & eds)} missing={len(want - eds)}")
if want - eds:
    print("  missing SPEL:", ", ".join(sorted(want - eds)[:12]))
miss_h = sorted(h for h in haz if h not in eds)
print(f"hazards missing={miss_h or 'none'}")

ini = (ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "ArcaneConduit.ini").read_text(encoding="utf-8")
print(f"ini Opt rows={sum(1 for ln in ini.splitlines() if 'Arc_Spell_Opt' in ln)}")

sch_path = ROOT / "Data" / "SFSE" / "Plugins" / "ArcaneConduit" / "schools.json"
sch = json.loads(sch_path.read_text(encoding="utf-8")) if sch_path.is_file() else {}
names = {s["name"] for s in opts}
print(f"schools.json Opt names={len(names & set(sch))}/{len(names)}")

picker = json.loads(
    (ROOT / "Data" / "SFSE" / "Plugins" / "OSFUI" / "views" / "arendeth.arcane-conduit" / "grid" / "catalog.json").read_text(encoding="utf-8")
)
print(f"picker form Opt={len(names & set(picker.get('form') or []))}")
print(f"picker trigger Opt={len(names & set(picker.get('trigger') or []))}")
