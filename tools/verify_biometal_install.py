"""Verify biometal assets, plugins, and SFSE install before smoke test.

    python ArcaneConduit/tools/verify_biometal_install.py
    python ArcaneConduit/tools/verify_biometal_install.py --json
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
REGISTRY = ROOT / "ArcaneConduit" / "Assets" / "Transcendence" / "ship_registry.json"
SYNCED_BIOMETAL = ROOT / "Data" / "SFSE" / "Plugins" / "MadScience" / "Biometal" / "ship_registry.json"
SYNCED_LEGACY = ROOT / "Data" / "SFSE" / "Plugins" / "MadScience" / "Transcendence" / "ship_registry.json"
PLUGINS = Path.home() / "AppData" / "Local" / "Starfield" / "Plugins.txt"

sys.path.insert(0, str(TOOLS))
from biometal_names import (  # noqa: E402
    BIOMETAL_ESM,
    LEGACY_ESPS,
)
from sfplugin import TES4_FLAG_MASTER, TES4_FLAG_SMALL, read_tes4  # noqa: E402
from index import load_index  # noqa: E402

REQUIRED_PLUGINS = ("ArcaneConduit.esm", BIOMETAL_ESM)

MESH_STEMS = (
    "hull_scVoidShark",
    "hull_scVoidSharkWraith",
    "hull_scVoidSharkOracle",
    "hull_scVoidSharkSegment",
    "hull_scVoidSharkTail",
    "hull_scVoidSharkDrone",
    "hull_scSpaceSharkScout",
    "hull_scSpaceShark",
    "hull_scSpaceSharkApex",
    "hull_scSpaceSharkSegment",
    "hull_scSpaceSharkTail",
    "hull_scSpaceSharkDrone",
    "npc_void_squid",
    "fx_void_squid_tentacle",
    "hull_scLeviathanSegment",
    "hull_scSpaceManta",
    "hull_scCeratotitan",
    "hull_scSpaceWhale",
    "hull_scBiometalDragon",
)

BA2_NAMES = (
    "ArcaneConduitBiometal - Main.ba2",
    "ArcaneConduitBiometal - Textures.ba2",
)


def _enabled_plugin_order(path: Path) -> list[str]:
    out: list[str] = []
    if not path.is_file():
        return out
    for line in path.read_text(encoding="utf-8").splitlines():
        raw = line.strip()
        if raw.startswith("*"):
            out.append(raw[1:].strip().lower())
    return out


def _check(name: str, ok: bool, detail: str = "") -> dict:
    return {"name": name, "ok": ok, "detail": detail}


def _registry_synced() -> tuple[bool, str]:
    if not REGISTRY.is_file():
        return False, "source ship_registry.json missing"
    src = REGISTRY.read_bytes()
    hits: list[str] = []
    for label, path in (("Biometal", SYNCED_BIOMETAL), ("Transcendence (legacy)", SYNCED_LEGACY)):
        if path.is_file() and path.read_bytes() == src:
            hits.append(label)
    if hits:
        return True, f"synced: {', '.join(hits)}"
    missing = []
    if not SYNCED_BIOMETAL.is_file():
        missing.append("MadScience/Biometal/")
    if not SYNCED_LEGACY.is_file():
        missing.append("MadScience/Transcendence/")
    if missing:
        return False, f"no matching copy under {' or '.join(missing)}"
    return False, "Data/SFSE copies exist but are stale"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args()

    checks: list[dict] = []
    enabled = _enabled_plugin_order(PLUGINS)

    dll = ROOT / "Data" / "SFSE" / "Plugins" / "MadScience.dll"
    checks.append(_check("MadScience.dll", dll.is_file(), str(dll)))

    ini = ROOT / "Data" / "SFSE" / "Plugins" / "ShipWeaponPowers.ini"
    checks.append(_check("ShipWeaponPowers.ini", ini.is_file(), str(ini)))

    pex = ROOT / "Data" / "Scripts" / "swp_shipweaponbridge.pex"
    checks.append(_check("swp_shipweaponbridge.pex", pex.is_file(), str(pex)))

    for plug in REQUIRED_PLUGINS:
        path = ROOT / "Data" / plug
        en = plug.lower() in enabled
        checks.append(
            _check(
                f"plugin {plug}",
                path.is_file() and en,
                "missing file" if not path.is_file() else ("disabled in Plugins.txt" if not en else "ok"),
            )
        )

    retired = [n for n in LEGACY_ESPS if n.lower() in enabled]
    checks.append(
        _check(
            "retired split / Transcendence ESPs disabled",
            not retired,
            "remove: " + ", ".join(retired) if retired else "ok",
        )
    )

    biometal = ROOT / "Data" / BIOMETAL_ESM
    hull_ok = False
    hull_detail = f"{BIOMETAL_ESM} missing"
    if biometal.is_file():
        tes4 = read_tes4(biometal)
        eds = {e.edid for e in load_index(biometal)}
        small = bool(tes4.flags & TES4_FLAG_SMALL) and bool(tes4.flags & TES4_FLAG_MASTER)
        hull_ok = (
            small
            and tes4.masters == ["Starfield.esm"]
            and "Arc_GBFM_scVoidShark" in eds
            and "Arc_GBFM_BiometalSpaceSharkShip" in eds
        )
        hull_detail = (
            f"small={bool(tes4.flags & TES4_FLAG_SMALL)} MAST={tes4.masters} "
            f"hulls={'Arc_GBFM_scVoidShark' in eds} "
            f"ships={'Arc_GBFM_BiometalSpaceSharkShip' in eds}"
        )
    checks.append(_check(f"biometal GBFMs in {BIOMETAL_ESM}", hull_ok, hull_detail))

    sync_ok, sync_detail = _registry_synced()
    checks.append(_check("ship_registry sync", sync_ok, sync_detail))

    mesh_root = ROOT / "Data" / "Meshes" / "ArcaneConduit"
    missing_nifs = [s for s in MESH_STEMS if not (mesh_root / f"{s}.nif").is_file()]
    ba2_main = ROOT / "Data" / BA2_NAMES[0]
    ba2_tex = ROOT / "Data" / BA2_NAMES[1]
    mesh_ok = not missing_nifs or (ba2_main.is_file() and ba2_tex.is_file())
    detail = "all loose NIFs present" if not missing_nifs else (
        f"missing {len(missing_nifs)} loose NIF(s); BA2 fallback ok"
        if ba2_main.is_file() and ba2_tex.is_file()
        else f"missing NIFs: {', '.join(missing_nifs[:4])}{'...' if len(missing_nifs) > 4 else ''}"
    )
    checks.append(_check("meshes (loose or BA2)", mesh_ok, detail))

    ok_count = sum(1 for c in checks if c["ok"])
    report = {
        "ok": ok_count == len(checks),
        "passed": ok_count,
        "total": len(checks),
        "checks": checks,
        "smokeDoc": "SFCoreFixes/docs/SMOKE-TEST-Biometal.md",
    }

    if args.json:
        print(json.dumps(report, indent=2))
    else:
        for c in checks:
            mark = "OK" if c["ok"] else "FAIL"
            print(f"[{mark}] {c['name']}" + (f" — {c['detail']}" if c["detail"] else ""))
        print(f"\n{ok_count}/{len(checks)} passed")
        if report["ok"]:
            print("Ready for smoke test. See SFCoreFixes/docs/SMOKE-TEST-Biometal.md")
        else:
            print("Fix failures, then: python ArcaneConduit/tools/print_biometal_forms.py")

    return 0 if report["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
