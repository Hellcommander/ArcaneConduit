"""Dump Houdini PSI_PRESET opvalues from vanilla and ArcaneConduit PNDT PCCC.

Focus: keys that exist on the LinnaeusIV-b compact donor (78 parms) and
whether they vary. Fat presets (Jemison 1000+) keep extra biome folders
we do not invent on the compact donor.

  python dump_pccc_preset.py
"""
from __future__ import annotations

import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import DATA, load_index, read_record  # noqa: E402
from sfform import (  # noqa: E402
    _beth_read_pstr,
    _read_psi_preset,
    iter_beth_chunks,
    unpack_houdini_preset,
)

OUT = Path(__file__).resolve().parent / "_planet_pccc_preset_dump.txt"

NAMED = (
    "LinnaeusIV-bPlanetData",
    "JemisonPlanetData",
    "KreetPlanetData",
    "VecteraPlanetData",
    "VenusPlanetData",
    "MarsPlanetData",
    "AkilaPlanetData",
    "HuygensIIIPlanetData",
    "BohrVI-bPlanetData",
    "PlutoPlanetData",
)

LINNAEUS_FOCUS = (
    "planet_name",
    "biomecount",
    "folder3_1",
    "terrain_name",
    "terrain_name_secondary",
    "terrain_name_surface_A",
    "terrain_name_surface_B",
    "preset_gp_ocean",
    "preset_gp_surface",
    "has_ocean",
    "ocean_multiparm_index",
    "ocean_order_index",
    "sea_level",
    "coast_depth",
    "coast_depth2",
    "coast_color",
    "sea_preerosion_blend",
    "ocean_landmass_add",
    "height_smooth",
    "detail_layer_count",
    "terrain_erosion_type",
    "terrain_erosion_type_secondary",
    "global_color_hue_shift",
    "global_color_saturation_shift",
    "global_color_value_shift",
    "terrain_mask_intensity",
    "terrain_mask_intensity_secondary",
    "terrain_normal_intensity",
    "terrain_normal_intensity_secondary",
    "resolution",
    "ck_using_houdini",
    "surface_mask_A_auto_pick_texture",
    "surface_mask_A_color_hue_shift",
    "surface_mask_A_texture_pick",
    "surface_mask_A_tiling",
    "surface_mask_single_biome_color_A",
    "surface_mask_single_biome_mask_A",
    "terrain_secondary_color",
    "terrain_secondary_color_hue_shift",
    "terrain_secondary_color_saturation_shift",
    "terrain_secondary_color_value_shift",
    "terrain_secondary_mask",
    "terrain_secondary_mask_contrast",
    "terrain_secondary_mask_position",
    "terrain_secondary_use_color",
    "terrain_secondary_use_mask",
    "use_checkpoints",
)

# Compact-donor keys still donor leftovers after ocean/rock/ice names.
SURFACE_PACK_KEYS = (
    "terrain_erosion_type",
    "terrain_erosion_type_secondary",
    "global_color_hue_shift",
    "global_color_saturation_shift",
    "global_color_value_shift",
    "resolution",
    "terrain_mask_intensity_secondary",
    "terrain_normal_intensity",
    "terrain_normal_intensity_secondary",
    "surface_mask_A_auto_pick_texture",
    "surface_mask_A_color_hue_shift",
    "surface_mask_A_texture_pick",
    "surface_mask_A_tiling",
    "surface_mask_single_biome_color_A",
    "surface_mask_single_biome_mask_A",
    "terrain_secondary_color",
    "terrain_secondary_color_hue_shift",
    "terrain_secondary_color_saturation_shift",
    "terrain_secondary_color_value_shift",
    "terrain_secondary_mask",
    "terrain_secondary_mask_contrast",
    "terrain_secondary_mask_position",
    "terrain_secondary_use_color",
    "terrain_secondary_use_mask",
    "use_checkpoints",
)


def preset_from_pccc(blob: bytes) -> dict[str, str]:
    lists = [d for s, d in iter_beth_chunks(blob) if s == b"LIST"]
    if not lists:
        return {}
    _path, pos = _beth_read_pstr(lists[0], 8)
    _name, pos = _beth_read_pstr(lists[0], pos)
    text, _ = _read_psi_preset(lists[0], pos)
    if not text:
        return {}
    return unpack_houdini_preset(text)


def list0_after_names(blob: bytes) -> bytes:
    lists = [d for s, d in iter_beth_chunks(blob) if s == b"LIST"]
    if not lists:
        return b""
    _path, pos = _beth_read_pstr(lists[0], 8)
    _name, pos = _beth_read_pstr(lists[0], pos)
    return lists[0][pos:]


def main() -> int:
    src = DATA / "Starfield.esm"
    print(f"indexing {src} ...")
    idx = load_index(src)
    by_edid = {e.edid: e for e in idx if e.edid}
    pndt = [e for e in idx if e.sig == "PNDT"]

    sizes: Counter[int] = Counter()
    parm_n: Counter[int] = Counter()
    compact: list[tuple[str, int, int]] = []
    named_lines: list[str] = []
    lin_keys: set[str] = set()
    lin_vals: dict[str, str] = {}
    vary: dict[str, Counter[str]] = {}
    present: Counter[str] = Counter()
    biome_presets: Counter[str] = Counter()
    by_surface: dict[str, dict[str, Counter[str]]] = {}
    surface_n: Counter[str] = Counter()
    fat_nbiome: dict[tuple[str, str, str, int, str], list[str]] = {}
    ice_biome1: Counter[str] = Counter()
    params_nonempty = 0
    parsed = 0

    lin_entry = by_edid.get("LinnaeusIV-bPlanetData")
    if lin_entry:
        rec = read_record(src, lin_entry)
        blob = next(s.data for s in rec.subs if s.tag == b"PCCC")
        lin_vals = preset_from_pccc(blob)
        lin_keys = set(lin_vals)
        named_lines.append(f"Linnaeus compact donor  PCCC={len(blob)} parms={len(lin_vals)}")
        for k in sorted(lin_keys):
            named_lines.append(f"  {k:40} {lin_vals[k][:90]}")

    for e in pndt:
        rec = read_record(src, e)
        blob = next((s.data for s in rec.subs if s.tag == b"PCCC"), None)
        if not blob:
            continue
        parsed += 1
        sizes[len(blob)] += 1
        tail = list0_after_names(blob)
        if tail and not tail.startswith((b"\x1f", b"#", b"\x18", b"r", b"F", b"2")):
            # empty ParametersA still starts with u16 + #PSI. Count odd tails.
            if not tail[2:13] == b"#PSI_PRESET" and not tail[:11] == b"#PSI_PRESET":
                if len(tail) >= 2:
                    n = int.from_bytes(tail[:2], "little")
                    if tail[2:2 + 11] != b"#PSI_PRESET":
                        params_nonempty += 1
        parms = preset_from_pccc(blob)
        parm_n[len(parms)] += 1
        if 60 <= len(parms) <= 90:
            compact.append((e.edid or "?", len(blob), len(parms)))
        for k, v in parms.items():
            if k in lin_keys:
                present[k] += 1
                vary.setdefault(k, Counter())[v] += 1
            if k.startswith("preset_gp_biome") and not k.startswith("preset_gp_biome_"):
                biome_presets[v] += 1
        surface = parms.get("preset_gp_surface", "")
        surface_n[surface] += 1
        pack = by_surface.setdefault(surface, {})
        for k in SURFACE_PACK_KEYS:
            if k in parms:
                pack.setdefault(k, Counter())[parms[k]] += 1
        folders = sorted(
            k for k in parms
            if k.startswith("preset_gp_biome") and k[len("preset_gp_biome"):].isdigit()
        )
        bc = parms.get("biomecount", "")
        b1 = parms.get("preset_gp_biome1", "")
        ocean = parms.get("has_ocean", "")
        if surface == "ice_colorful":
            ice_biome1[b1 or "<none>"] += 1
        if len(parms) > 90:
            keyn = (bc, surface, ocean, len(folders), b1)
            fat_nbiome.setdefault(keyn, []).append(e.edid or "?")
        if e.edid in NAMED:
            named_lines.append("")
            named_lines.append(f"{e.edid}  PCCC={len(blob)} parms={len(parms)}")
            for k in LINNAEUS_FOCUS:
                if k in parms:
                    named_lines.append(f"  {k:40} {parms[k][:90]}")
                else:
                    named_lines.append(f"  {k:40} <missing>")
            extra = [k for k in parms if k.startswith("preset_gp_biome") and "resource" not in k]
            extra.sort()
            for k in extra[:12]:
                named_lines.append(f"  {k:40} {parms[k][:90]}")

    lines = [
        "Starfield PNDT Houdini PSI_PRESET dump",
        "",
        *named_lines,
        "",
        f"=== {parsed} PNDT with PCCC ===",
        f"sizes {sizes.most_common(12)}",
        f"parm counts {parm_n.most_common(12)}",
        f"odd ParametersA tails {params_nonempty}",
        f"compact 60-90 parms: {len(compact)}",
        "",
    ]
    lines.append("=== compact presets ===")
    for edid, sz, n in compact[:40]:
        lines.append(f"  {edid:40} PCCC={sz} parms={n}")
    if len(compact) > 40:
        lines.append(f"  ... {len(compact) - 40} more")

    lines.append("")
    lines.append("=== Linnaeus keys: distinct values among planets that have the key ===")
    for k in sorted(lin_keys):
        c = vary.get(k, Counter())
        nuniq = len(c)
        if nuniq <= 1:
            continue
        top = c.most_common(6)
        lines.append(
            f"{k:40} present={present[k]} uniq={nuniq}  "
            + ", ".join(f"{v[:40]!r}x{n}" for v, n in top)
        )

    lines.append("")
    lines.append("=== remaining compact keys by preset_gp_surface ===")
    lines.append("uniq=1 is a surface pack. uniq>1 is per-planet, do not invent.")
    for surface, n in surface_n.most_common():
        lines.append(f"\n{surface}  n={n}")
        pack = by_surface.get(surface, {})
        for k in SURFACE_PACK_KEYS:
            c = pack.get(k, Counter())
            if not c:
                lines.append(f"  {k:40} <missing>")
                continue
            top = c.most_common(4)
            flag = "PACK" if len(c) == 1 else f"vary={len(c)}"
            lines.append(
                f"  {k:40} {flag}  "
                + ", ".join(f"{v[:36]!r}x{cnt}" for v, cnt in top)
            )

    lines.append("")
    lines.append("=== fat biome preset_gp_biome* values (top) ===")
    for v, n in biome_presets.most_common(40):
        lines.append(f"  {n:4} {v}")

    lines.append("")
    lines.append("=== ice_colorful preset_gp_biome1 ===")
    for v, n in ice_biome1.most_common():
        lines.append(f"  {n:4} {v}")

    lines.append("")
    lines.append("=== fat 1-biome-count donors (biomecount=1, parms>90) ===")
    lines.append("Do not invent folders. Switch polar to a measured ice_colorful fat donor.")
    for (bc, surface, ocean, nfold, b1), edids in sorted(
        fat_nbiome.items(), key=lambda kv: (-len(kv[1]), kv[0][0])
    ):
        if bc != "1":
            continue
        lines.append(
            f"  n={len(edids):4} surface={surface:16} ocean={ocean:6} "
            f"folders={nfold} biome1={b1 or '<none>':20}  e.g. {edids[0]}"
        )

    lines.append("")
    lines.append("=== fat donors biomecount + folders (top combos) ===")
    ranked = sorted(fat_nbiome.items(), key=lambda kv: -len(kv[1]))
    for (bc, surface, ocean, nfold, b1), edids in ranked[:30]:
        lines.append(
            f"  n={len(edids):4} biomecount={bc:3} surface={surface:16} "
            f"ocean={ocean:6} folders={nfold} biome1={b1 or '<none>':20}  "
            f"e.g. {edids[0]}"
        )

    our = DATA / "ArcaneConduit.esm"
    if our.is_file():
        lines.append("")
        lines.append("=== ArcaneConduit remaining Linnaeus keys ===")
        oidx = load_index(our)
        want = {
            "Arc_Pndt_VeilNursery",
            "Arc_Pndt_Pyrezero",
            "Arc_Pndt_Sandsea",
            "Arc_Pndt_Fluxmere",
            "Arc_Pndt_Holowake",
        }
        remaining_keys = (
            "preset_gp_surface",
            "has_ocean",
            "sea_level",
            "ocean_order_index",
            "terrain_name",
            *SURFACE_PACK_KEYS[:6],
        )
        for e in oidx:
            if (e.edid or "") not in want and not (
                (e.edid or "").startswith("Arc_Pndt_")
            ):
                continue
            if e.sig != "PNDT":
                continue
            rec = read_record(our, e)
            blob = next((s.data for s in rec.subs if s.tag == b"PCCC"), b"")
            parms = preset_from_pccc(blob)
            if not parms:
                continue
            if e.edid in want:
                lines.append(f"{e.edid} parms={len(parms)}")
                for k in LINNAEUS_FOCUS:
                    if k in parms:
                        lines.append(f"  {k:40} {parms[k][:90]}")
            else:
                bits = " ".join(f"{k}={parms.get(k, '')[:24]}" for k in remaining_keys)
                lines.append(f"  {e.edid}  {bits}")

    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {OUT} parsed={parsed} compact={len(compact)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
