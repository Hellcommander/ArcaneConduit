"""Absorb MadScience companion plugins into ArcaneConduit.esm.

SFMAG (MAG apparel) stays a separate Small ESM. Everything else is authored
here so ArcaneConduit does not have to be mastered by Small plugins.

    from merge_content import merge_into
    merge_into(out)  # Built from build.py
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(r"F:\SteamLibrary\steamapps\common\Starfield")
XEDIT = ROOT / "XEditAssist" / "tools"
TOOLS = ROOT / "ArcaneConduit" / "tools"
DATA = ROOT / "Data"
PLUGINS = Path.home() / "AppData" / "Local" / "Starfield" / "Plugins.txt"
POISONS = DATA / "poisons.esm"
REGISTRY = ROOT / "ArcaneConduit" / "Assets" / "Transcendence" / "ship_registry.json"

sys.path.insert(0, str(XEDIT))
sys.path.insert(0, str(TOOLS))

from biometal_names import HULLS_ESP, SHIPS_ESP, SPINE_ESP, UNIQUE_ESP, migrate_plugins_txt  # noqa: E402
from build_biometal_ships import collect_records as collect_biometal  # noqa: E402
from build_biometal_hulls import _load_registry  # noqa: E402
from build_hydromeycel_alchemist_patch import (  # noqa: E402
    HYDRO_LIVE_EDIDS,
    collect_records as collect_hydro,
)
from sfplugin import MEDIUM_OBJECT_MASK  # noqa: E402

MERGED_PLUGINS = (
    "MadScience_AlchemistBombs.esp",
    "MadScience_AlchemistBombs_Hydromeycel.esp",
    "MadScience_FluidBombs.esp",
    "EchoIntercept.esp",
    "ShipWeaponPowers.esp",
    SHIPS_ESP,
    HULLS_ESP,
    SPINE_ESP,
    UNIQUE_ESP,
)


def _index(out) -> dict[str, object]:
    by: dict[str, object] = {}
    for recs in out.records.values():
        for rec in recs:
            if rec.editor_id:
                by[rec.editor_id] = rec
    return by


def _add(out, records: list) -> int:
    n = 0
    for rec in records:
        out.add(rec)
        n += 1
    return n


def merge_into(out) -> int:
    """Append companion records onto an in-progress ArcaneConduit build.

    Uses `out.next_id` / `out.add`. Returns the number of records added.
    """
    added = 0
    live = _index(out)

    if POISONS.is_file():
        from build_alchemist_bombs import collect_records as collect_alchemist
        print("\n--- Alchemist bombs (into ArcaneConduit) ---")
        recs, out.next_id = collect_alchemist(out.next_id)
        added += _add(out, recs)
        hydro_live = {edid: live[edid] for edid in HYDRO_LIVE_EDIDS if edid in live}
        missing = [e for e in HYDRO_LIVE_EDIDS if e not in hydro_live]
        if missing:
            print(f"WARN: hydromeycel bombs skipped, missing {missing}")
        else:
            print("\n--- Hydromeycel bombs (into ArcaneConduit) ---")
            recs, out.next_id = collect_hydro(out.next_id, live=hydro_live)
            added += _add(out, recs)
    else:
        print("WARN: poisons.esm missing; alchemist / hydromeycel bombs skipped")

    print("\n--- Fluid bombs (into ArcaneConduit) ---")
    from build_fluid_bombs import collect_records as collect_fluid
    recs, out.next_id = collect_fluid(out.next_id)
    added += _add(out, recs)

    print("\n--- Echo Intercept (into ArcaneConduit) ---")
    from build_projectiles import collect_records as collect_echo
    recs, out.next_id = collect_echo(out.next_id)
    added += _add(out, recs)

    print("\n--- Ship weapon mounts (into ArcaneConduit) ---")
    from build_ship_weapons import collect_records as collect_swp
    recs, out.next_id = collect_swp(out.next_id)
    added += _add(out, recs)

    kw_hull = live.get("KW_BiometalHull")
    kw_void = live.get("KW_BiometalVoidShark")
    kw_space = live.get("KW_BiometalShark")
    if kw_hull and kw_void and kw_space and REGISTRY.is_file():
        print("\n--- Biometal hulls + ships (into ArcaneConduit) ---")
        meshes = _load_registry().get("starfieldMeshes", {})
        recs, out.next_id, hull_map = collect_biometal(
            out.next_id,
            meshes,
            kw_hull=kw_hull.form_id,
            kw_void=kw_void.form_id,
            kw_space=kw_space.form_id,
        )
        added += _add(out, recs)
        if hull_map:
            import json
            reg = _load_registry()
            from build_biometal_hulls import patch_registry
            patch_registry(reg, hull_map)
            REGISTRY.write_text(json.dumps(reg, indent=2) + "\n", encoding="utf-8")
    else:
        print("WARN: biometal keywords missing; hull GBFMs skipped")

    last_oid = (out.next_id - 1) & 0xFFFFFF
    if last_oid > MEDIUM_OBJECT_MASK:
        raise SystemExit(
            f"Medium Master overflow: next object id {last_oid:#x} > 16-bit {MEDIUM_OBJECT_MASK:#x}"
        )
    print(f"\nmerged {added} companion records into ArcaneConduit")
    return added


def disable_merged_plugins() -> None:
    """Drop merged companions from Plugins.txt and archive leftover Data\\*.esp."""
    migrate_plugins_txt(PLUGINS, enable="ArcaneConduit.esm", disable=MERGED_PLUGINS)
    archive = ROOT / "Backup" / "merged_into_ArcaneConduit"
    archive.mkdir(parents=True, exist_ok=True)
    moved = 0
    for name in MERGED_PLUGINS:
        src = DATA / name
        if not src.is_file():
            continue
        dest = archive / name
        if dest.exists():
            dest.unlink()
        src.rename(dest)
        moved += 1
    print(
        f"Plugins.txt: *ArcaneConduit.esm, removed {len(MERGED_PLUGINS)} merged ESP lines; "
        f"archived {moved} files -> {archive}"
    )
