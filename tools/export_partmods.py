"""Export conduit_parts.json numeric effects into ArcaneConduit.ini [PartMods].

Matches build.py EditorID naming (Arc_OMOD_Spine_*, Arc_OMOD_Rods_*, …) and the
SFSE PartModDef field order. Replaces the generated Conduit block between markers.

    python export_partmods.py
    python export_partmods.py --dry-run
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

from conduit_omod_ids import omod_edid

ROOT = sfpaths.GAME_ROOT
PARTS = Path(__file__).resolve().parent / "conduit_parts.json"
INI_PATHS = (
    ROOT / "Data" / "SFSE" / "Plugins" / "ArcaneConduit.ini",
    ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "ArcaneConduit.ini",
)

BEGIN = "; --- BEGIN conduit_parts.json (export_partmods.py) ---"
END = "; --- END conduit_parts.json ---"

# catalog key -> (ini slot, edid kind)
SLOT_MAP = {
    "spine": ("receiver", "spine"),
    "barrels": ("barrel", "barrel"),
    "focus": ("muzzle", "focus"),
    "rods": ("emitter", "rods"),
    "weave": ("receiver", "weave"),
    "energy_cell": ("cell", "cell"),
    "grip": ("grip", "grip"),
    "mag": ("cell", "mag"),  # mag well shares cell-ish slot in Parts::SlotOf
}


def _fmt(v: float) -> str:
    if abs(v - round(v)) < 1e-6:
        return str(int(round(v)))
    s = f"{v:.4f}".rstrip("0").rstrip(".")
    return s or "0"


def _row(edid: str, slot: str, item: dict) -> str | None:
    """Build one INI row, or None if the part has no numeric PartMods payload."""
    damage = float(item.get("projectile_damage") or 0)
    range_ = float(item.get("projectile_range") or 0)
    pierce = float(item.get("projectile_pierce") or 0)
    size = float(item.get("projectile_size") or 0)
    health = float(item.get("projectile_health") or 0)
    heat_add = float(item.get("heat_add") or 0)
    instability = float(item.get("instability_add") or 0)
    heat_ticks = float(item.get("heat_ticks") or 0)

    # Infer mechanical afterpulse from known ids / text.
    text = f"{item.get('mutates', '')} {item.get('cost', '')}".lower()
    vid = item.get("id") or ""
    if not heat_ticks and (
        vid in ("pulse", "echo_helix") or "second heat tick" in text
    ):
        heat_ticks = 1.0

    heat = (1.0 + heat_add) if heat_add > 0 else 0.0

    # Soft gun-feel fields from mutates (optional, keep sparse).
    recoil = 0.0
    vent = 0.0
    compile_ = 0.0
    complexity = 0.0
    if vid.startswith("lattice_mk"):
        try:
            mk = int(vid.replace("lattice_mk", ""))
            compile_ = 0.05 * (mk - 1)
            complexity = float(mk - 1)
        except ValueError:
            pass
    if "quiet" in text or vid in ("silence", "hush_rail", "null", "baffle"):
        vent = 0.10
    if vid == "gate":
        recoil = -0.10
    if vid == "vent_flare":
        vent = 0.0  # louder — use spread
    spread = 2.0 if vid == "vent_flare" else (-2.0 if vid == "null" else 0.0)
    if vid == "open_socket" and heat <= 0:
        heat = 1.5

    has_num = any(
        v != 0
        for v in (
            damage,
            range_,
            pierce,
            size,
            health,
            heat,
            heat_ticks,
            instability,
            recoil,
            vent,
            compile_,
            complexity,
            spread,
        )
    )
    if not has_num:
        return None

    # slot|cosmetic|spread|throughput|compile|complexity|transfer|oxygen|recoil|
    # pellets|vent|overcharge|instability|school|blacklist|
    # damage|range|pierce|size|health|heat|heatTicks
    fields = [
        slot,
        "0",
        _fmt(spread),
        "0",
        _fmt(compile_),
        _fmt(complexity),
        "0",
        "0",
        _fmt(recoil),
        "0",
        _fmt(vent),
        "0",
        _fmt(instability),
        "",  # school
        "",  # blacklist
        _fmt(damage),
        _fmt(range_),
        _fmt(pierce),
        _fmt(size),
        _fmt(health),
        _fmt(heat),
        _fmt(heat_ticks),
    ]
    return f"{edid}=" + "|".join(fields)


def build_block(catalog: dict) -> str:
    default_spine = "weave_bay"
    for s in catalog.get("spine") or []:
        if s.get("default_obts") or s.get("id") == "weave_bay":
            default_spine = s["id"]
            break

    lines = [
        BEGIN,
        "; Auto-generated from ArcaneConduit/tools/conduit_parts.json — do not hand-edit.",
        "; Re-run: python ArcaneConduit/tools/export_partmods.py",
    ]
    seen: set[str] = set()
    for cat_key, (slot, kind) in SLOT_MAP.items():
        items = catalog.get(cat_key) or []
        if not items:
            continue
        lines.append(f"; {cat_key}")
        for item in items:
            vid = item.get("id")
            if not vid or item.get("unequipped"):
                continue
            edid = omod_edid(kind, vid, default_spine=default_spine)
            if edid in seen:
                continue
            row = _row(edid, slot, item)
            if not row:
                continue
            seen.add(edid)
            lines.append(row)
    lines.append(END)
    return "\n".join(lines) + "\n"


def patch_ini(path: Path, block: str, dry_run: bool) -> str:
    if not path.is_file():
        return f"missing {path}"
    text = path.read_text(encoding="utf-8")
    if BEGIN in text and END in text:
        pre = text.split(BEGIN, 1)[0]
        post = text.split(END, 1)[1]
        # Drop a leading newline from post after END line.
        if post.startswith("\n"):
            post = post[1:]
        new = pre + block + post
    else:
        # Insert after existing Conduit gunkit comment block or at end of [PartMods].
        marker = "; Conduit gunkit rows"
        idx = text.find(marker)
        if idx < 0:
            idx = text.find("[PartMods]")
            if idx < 0:
                return f"no [PartMods] in {path}"
            # after section header line
            nl = text.find("\n", idx)
            idx = nl + 1 if nl >= 0 else idx
            new = text[:idx] + "\n" + block + text[idx:]
        else:
            # Replace from marker through the blank line before [Overheat] or next section.
            end = text.find("\n[", idx + 1)
            if end < 0:
                end = len(text)
            # Keep vanilla BigBang rows above marker; replace from marker onward in PartMods.
            new = text[:idx] + block + text[end:]
    if dry_run:
        return f"dry-run {path} ({block.count(chr(10))} lines)"
    path.write_text(new, encoding="utf-8", newline="\n")
    return f"wrote {path} ({len(seen_edids(block))} rows)"


def seen_edids(block: str) -> set[str]:
    out = set()
    for line in block.splitlines():
        if line.startswith("Arc_OMOD_") and "=" in line:
            out.add(line.split("=", 1)[0])
    return out


def main() -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()
    catalog = json.loads(PARTS.read_text(encoding="utf-8"))
    block = build_block(catalog)
    print(f"generated {len(seen_edids(block))} PartMods row(s)")
    for path in INI_PATHS:
        print(patch_ini(path, block, args.dry_run))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
