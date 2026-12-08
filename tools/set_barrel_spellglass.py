"""Ensure Crystal Channel barrel .mat is semi-transparent spellglass.

Safe to re-run after a material re-export that resets Opacity to 1.

    python set_barrel_spellglass.py
    python set_barrel_spellglass.py --opacity 0.4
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
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
MAT = ROOT / "Data" / "Materials" / "ArcaneConduit" / "weap_conduit_barrel.mat"


def ensure_has_opacity(root_obj: dict) -> bool:
    comps = root_obj.setdefault("Components", [])
    for c in comps:
        if c.get("Type") == "BSMaterial::AlphaSettingsComponent":
            data = c.setdefault("Data", {})
            changed = data.get("HasOpacity") != "true"
            data["HasOpacity"] = "true"
            data.setdefault("AlphaTestThreshold", "0")
            return changed
    comps.append(
        {
            "Data": {"AlphaTestThreshold": "0", "HasOpacity": "true"},
            "Index": 0,
            "Type": "BSMaterial::AlphaSettingsComponent",
        }
    )
    return True


def set_opacity_summary(summary: dict, opacity: float) -> bool:
    layer = summary.get("Layer1") or {}
    tex = layer.get("Textures") or {}
    changed = False
    for key in ("Opacity", "SecondaryOpacity"):
        slot = tex.get(key)
        if not isinstance(slot, dict):
            continue
        rep = slot.setdefault("Replacement", {})
        for ch in ("x", "y", "z"):
            if float(rep.get(ch, 1)) != opacity:
                changed = True
            rep[ch] = opacity
        rep.setdefault("w", 1)
        if not slot.get("UseReplacement"):
            changed = True
        slot["UseReplacement"] = True
        slot.setdefault("File", "")
    return changed


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--opacity", type=float, default=0.4)
    ap.add_argument("--mat", type=Path, default=MAT)
    args = ap.parse_args()
    path: Path = args.mat
    if not path.is_file():
        print(f"missing {path}")
        return 1
    data = json.loads(path.read_text(encoding="utf-8"))
    changed = False
    for obj in data.get("Objects") or []:
        comps = obj.get("Components") or []
        names = [
            c.get("Data", {}).get("Name")
            for c in comps
            if c.get("Type") == "BSComponentDB::CTName"
        ]
        if "weap_conduit_barrel" in names and not any(
            n and n.endswith(("_Layer1", "_Material1", "_TextureSet1", "_UVStream1"))
            for n in names
        ):
            if ensure_has_opacity(obj):
                changed = True
            break
    if set_opacity_summary(data.setdefault("Summary", {}), float(args.opacity)):
        changed = True
    if changed:
        path.write_text(json.dumps(data, indent="\t") + "\n", encoding="utf-8")
        print(f"wrote {path}  opacity={args.opacity}  HasOpacity=true")
    else:
        print(f"ok {path}  already spellglass opacity={args.opacity}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
