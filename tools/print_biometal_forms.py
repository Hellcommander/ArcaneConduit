"""Print resolved FormIDs for MadScience_Biometal.esm (Small master, FE prefix).

    python ArcaneConduit/tools/print_biometal_forms.py
    python ArcaneConduit/tools/print_biometal_forms.py --json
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
import sys
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
TOOLS = ROOT / "ArcaneConduit" / "tools"
PLUGINS = Path.home() / "AppData" / "Local" / "Starfield" / "Plugins.txt"

sys.path.insert(0, str(TOOLS))
from biometal_names import BIOMETAL_ESM  # noqa: E402
from index import load_index  # noqa: E402
from sfplugin import TES4_FLAG_SMALL, read_tes4  # noqa: E402


def enabled(plugins: Path, name: str) -> bool:
    if not plugins.is_file():
        return False
    want = name.lower()
    for line in plugins.read_text(encoding="utf-8").splitlines():
        raw = line.strip()
        if raw.startswith("*") and raw.lstrip("*").strip().lower() == want:
            return True
    return False


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args()

    path = ROOT / "Data" / BIOMETAL_ESM
    if not path.is_file():
        print(f"missing {path}", file=sys.stderr)
        return 1
    if not enabled(PLUGINS, BIOMETAL_ESM):
        print(f"{BIOMETAL_ESM} not enabled in {PLUGINS}", file=sys.stderr)
        return 1

    tes4 = read_tes4(path)
    idx = load_index(path)
    recs = []
    rows: list[str] = []
    for e in idx:
        local = e.form_id & 0x00FFFFFF
        sig = e.sig if isinstance(e.sig, str) else e.sig.decode()
        recs.append(
            {
                "sig": sig,
                "edid": e.edid,
                "formId": f"{e.form_id:08X}",
                "objectId": f"{local:03X}",
            }
        )
        rows.append(f"{e.form_id:08X}  {sig:4s}  {e.edid}")

    out = {
        "plugin": BIOMETAL_ESM,
        "small": bool(tes4.flags & TES4_FLAG_SMALL),
        "masters": tes4.masters,
        "records": recs,
    }

    if args.json:
        print(json.dumps(out, indent=2))
    else:
        flags = "Small+Master" if tes4.flags & TES4_FLAG_SMALL else "flags missing Small"
        print(f"{BIOMETAL_ESM}  {flags}  MAST={', '.join(tes4.masters)}\n")
        for line in rows:
            print(line)
        print(
            "\nConsole: help \"Arc_GBFM_BiometalVoidSharkShip_Oracle\" 4"
            "\nPapyrus: swp_shipweaponbridge.DbgRunBiometalSmoke(\"voidShark\")"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
