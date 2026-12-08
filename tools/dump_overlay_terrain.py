"""Parse Starfield overlay BTD (BTDB v6) against the FO76 header and dump
OverlayHeightModifier / OverlayMerge engine names.

    python ArcaneConduit/tools/dump_overlay_terrain.py
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import math
import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

ROOT = sfpaths.GAME_ROOT
EXE = ROOT / "Starfield.exe"
TOOLS = Path(__file__).resolve().parent
DONORS = [TOOLS / f"_donor_pcmshiplanding0{i}.btd" for i in range(1, 5)]
OUT = TOOLS / "_overlay_terrain_dump.txt"


def btd_header(blob: bytes) -> dict:
    if blob[:4] != b"BTDB":
        raise ValueError("not BTDB")
    ver = struct.unpack_from("<I", blob, 4)[0]
    zmin, zmax = struct.unpack_from("<ff", blob, 8)
    rx, ry = struct.unpack_from("<II", blob, 16)
    cx0, cy0, cx1, cy1 = struct.unpack_from("<iiii", blob, 24)
    ntex = struct.unpack_from("<I", blob, 40)[0]
    return {
        "version": ver,
        "zmin": zmin,
        "zmax": zmax,
        "res": (rx, ry),
        "cell": (cx0, cy0, cx1, cy1),
        "ntex": ntex,
        "size": len(blob),
    }


def spatial_score(grid: list[int], w: int, h: int) -> float:
    """Mean |neighbor-diff| / mean |value|. Low = spatially smooth."""
    if not grid:
        return 0.0
    mean = sum(abs(v) for v in grid) / len(grid) or 1.0
    acc = 0.0
    n = 0
    for y in range(h):
        for x in range(w):
            v = grid[y * w + x]
            if x + 1 < w:
                acc += abs(v - grid[y * w + x + 1])
                n += 1
            if y + 1 < h:
                acc += abs(v - grid[(y + 1) * w + x])
                n += 1
    return (acc / n) / mean if n else 0.0


def try_u16_tail(blob: bytes, w: int, h: int) -> dict:
    n = w * h
    if len(blob) < n * 2:
        return {}
    raw = blob[-n * 2 :]
    vals = list(struct.unpack(f"<{n}H", raw))
    # also try as i16
    svals = list(struct.unpack(f"<{n}h", raw))
    return {
        "u16_min": min(vals),
        "u16_max": max(vals),
        "u16_mean": sum(vals) / n,
        "u16_spatial": spatial_score(vals, w, h),
        "i16_min": min(svals),
        "i16_max": max(svals),
        "i16_spatial": spatial_score(svals, w, h),
        "unique_u16": len(set(vals)),
    }


def try_cell_tiles(blob: bytes, edge: int = 128, cells: int = 3) -> dict:
    """FO76-style 128 samples per cell, 3x3 overlay = 9 tiles."""
    n = edge * edge * 2
    # search last 9*n bytes
    need = 9 * n
    if len(blob) < need:
        return {"ok": False}
    raw = blob[-need:]
    scores = []
    for i in range(9):
        tile = raw[i * n : (i + 1) * n]
        vals = list(struct.unpack(f"<{edge * edge}H", tile))
        scores.append(spatial_score(vals, edge, edge))
    return {"ok": True, "tile_spatial": scores, "mean": sum(scores) / 9}


def dump_btds(lines: list[str]) -> None:
    lines.append("=== overlay BTD donors (FO76-like BTDB v6 header) ===")
    for path in DONORS:
        if not path.is_file():
            lines.append(f"missing {path.name}")
            continue
        blob = path.read_bytes()
        hdr = btd_header(blob)
        lines.append(
            f"{path.name}  {hdr['size']} B  ver={hdr['version']} "
            f"z=[{hdr['zmin']:.1f},{hdr['zmax']:.1f}] res={hdr['res']} "
            f"cell={hdr['cell']} ntex={hdr['ntex']}"
        )
        lines.append(f"  head32 {blob[:64].hex()}")
        # LTEX-like formids after ntex
        tex_off = 44
        ntex = hdr["ntex"]
        if 0 < ntex < 64 and tex_off + ntex * 4 <= len(blob):
            ids = [
                struct.unpack_from("<I", blob, tex_off + i * 4)[0] for i in range(ntex)
            ]
            lines.append(f"  ids after ntex: {[f'{x:08X}' for x in ids[:16]]}")
        rest_off = tex_off + ntex * 4
        extra = blob[rest_off:]
        lines.append(f"  after-header {len(extra)} B  next64 {extra[:64].hex()}")
        # 1x1 FO76 cell min/max pair
        if len(extra) >= 8:
            a, b = struct.unpack_from("<ff", extra, 0)
            lines.append(f"  extra+0 as ff {a:.3f} {b:.3f}")
        if len(extra) >= 72:
            pairs = [struct.unpack_from("<ff", extra, i * 8) for i in range(9)]
            lines.append(f"  extra+0 as 3x3 ff {[(round(a,2), round(b,2)) for a,b in pairs]}")
        # zlib streams
        import zlib

        zhits = []
        start = 0
        while True:
            i = extra.find(b"\x78", start)
            if i < 0 or i + 2 > len(extra):
                break
            if extra[i + 1] not in (0x01, 0x9C, 0xDA):
                start = i + 1
                continue
            try:
                dec = zlib.decompress(extra[i:])
            except zlib.error:
                start = i + 1
                continue
            zhits.append((i, len(dec)))
            start = i + 1
        lines.append(f"  zlib count={len(zhits)} sizes={Counter(s for _, s in zhits)}")
        if zhits:
            off0, n0 = zhits[0]
            dec = zlib.decompress(extra[off0:])
            if n0 == 65536:
                for ti, (off, n) in enumerate(zhits):
                    dec = zlib.decompress(extra[off:])
                    h = list(struct.unpack("<16384H", dec[:32768]))
                    lines.append(
                        f"  tile{ti} h spatial={spatial_score(h, 128, 128):.4f} "
                        f"min={min(h)} max={max(h)} uniq={len(set(h))}"
                    )
            lines.append(f"  prefix before zlib {zhits[0][0]} B")
        # offset table at end? last 16 u32
        if len(extra) >= 64:
            tailu = struct.unpack_from("<16I", extra, len(extra) - 64)
            lines.append(f"  last 16 u32 {tailu}")
        rx, ry = hdr["res"]
        if rx and ry and rx * ry * 2 <= len(blob):
            tail = try_u16_tail(blob, rx, ry)
            lines.append(f"  tail {rx}x{ry} u16 {tail}")
        tiles = try_cell_tiles(blob)
        if tiles.get("ok"):
            lines.append(f"  3x3 tiles of 128² u16 spatial={tiles['tile_spatial']}")
        # zlib magic in body?
        zc = blob.count(b"\x78\x9c") + blob.count(b"\x78\x01") + blob.count(b"\x78\xda")
        lines.append(f"  zlib-ish markers {zc}")

    lines.append("")
    lines.append("=== measured overlay BTD layout ===")
    lines.append("  Height u16 is ENAM-linear: z = zmin + h/65535*(zmax-zmin).")
    lines.append("  PCM header zmin/zmax = -500/1000. h=0 is -500 m, not a pad.")
    lines.append("  h(0 m)=21845  h(4.5 m)=22042. Prefix 9 (min,max) pairs are")
    lines.append("  occupied cell extents in meters (culling), not the quantizer.")
    lines.append("  Tiles 6-14 = 3x3 LOD0 cells, row-major, center cell = Ext (0,0).")
    lines.append("  Tiles 0-5 = Starfield LOD3/LOD2/LOD1 (48, 96, 128, left-64, top-64, 64).")
    lines.append("  Prefix: 72 B cell min/max, 288 B quadrant ltexMap, 24^2 LOD4 height+ltex,")
    lines.append("  then 120 B zlib (rel_off, packed_size) for 15 tiles. Cell XY is 0,0,0,0.")
    lines.append("  Do not apply fo76utils Starfield *8 Z (their FIXME); overlay is ENAM-linear.")
    lines.append("  SFBK FNAM is 9xu16 of those cell heights in the same ENAM space.")
    lines.append("  Header ntex 6 is BIOM layer order Base/Flow/FlatOut/FlatIn/Talus/Solid.")
    lines.append("  Palettes are vanilla LTEX pointers (swamp/ocean/polar/mountain/desert).")
    lines.append("  Material u16: bit 15 unused; five 3-bit weights for slots 1–5.")
    lines.append("  0xE00 = Talus 7, 0x7E00 = Talus+Solid, 0xFC0 = FlatIn+Talus.")
    lines.append("  Zero material coincides with zero height (LOD occupancy), not Base.")
    lines.append("  BIOM BTPS is 7x8 floats (UV 5/6..0, then scale/contrast/coverage).")
    lines.append("  BDFS is 11 floats; NAM2/3/4 are PCM_BiomeDensity GLOB pointers.")
    lines.append("  ANAM is alternate LTEX per mask (BTPS alt min/max). Path is LNAM mask 6.")
    lines.append("  NNAM is PatternStyle; EFSD is Global Layer Material (vanilla path).")
    lines.append("  NAM1 is LMSW decals; RNAM is RSGD; FNAM DNAM is footprint scales.")
    lines.append("  Overlay GNAM is sparse Base rocks (vanilla PKIN), not donor trees.")
    lines.append("  KNAM is MarkerType shrub/rock/tree for landing-kit BMMOs (no vents).")
    lines.append("  PCM WRLD has no NAM2; DNAM water −200. Wet bowls write NAM2 WaterClear")
    lines.append("  and cut a moat under the pad so the water plane sits below z=4.5.")
    lines.append("  Kit REFR Z snaps to that sculpt (XMarker stays at 21.4).")
    lines.append("  COC/XHeading plant on the pad; wet-kit flora clamp to water+0.08.")
    lines.append("  BIOM BIAS/BIMT are donor AMBS/MUSC; climate ENAM is omitted.")
    lines.append("  Overlay WRLD ZNAM/WAMB pin the same MUSC/AMBS; PCM omits both.")
    lines.append("  Overlay WRLD CNAM is donor CLMT; BIOM ENAM stays omitted.")
    lines.append("  Overlay Ext XCGD/XCIB pin donor EFSD dirt + inherit LMSW;")
    lines.append("  PCM omits both. CELL DATA flag 20 stays unset.")
    lines.append("  BIOM WNAM/YNAM/UNAM are donor block/cell/scan density.")
    lines.append("  Ocean 0/1/0, polar scan 0.25, others 1. NAM0 TODD omitted.")
    lines.append("  BIOM BMC1/2/3 are donor BGRA land tints; CNAM stays survey.")
    lines.append("  Overlay WRLD LNAM Ordered Land Textures omitted (0/430 vanilla")
    lines.append("  overlay WRLDs); OverlayMerge uses BTD header LTEX + BIOM LNAM.")
    lines.append("  BIOM INAM/JNAM and wet NAM2/NAM7 are donor WATR + water mats.")
    lines.append("  OverlayHeightModifier vtable ID 408973; Apply slot 2 ID 54386 thiscall(this).")
    lines.append("  Apply 54386 is also Continental/Ocean/Rerange/HeightAdjustment slot 2.")
    lines.append("  AlignmentModifier slot 2 is ID 57925. Do not detour 54386.")
    lines.append("  OverlayGrid 408955, BGSPlanet::Overlays 402800, ProcGen 402910,")
    lines.append("  Landscape 402751, ContinentalModifier 408927, OceanBiome 408925.")
    lines.append("  BGSWorldSpaceOverlayComponent 396414, BGSTerrain::File 409047.")
    lines.append("  Planet INI: bAllowProcGenOnOverlays:ProcGen,")
    lines.append("  bDisableContinentalLayer:ContinentalLayer, uOverlayMergeZoneSize:Overlays.")
    lines.append("  PNDT body KNAM is Genesis biome noise. 1765/1765 vanilla have it.")
    lines.append("  Generic globe: empty file, freq 1/1, type 0, seed 0, max_h 0.")
    lines.append("  Unique worlds: filename ' NONE' + signed seed (Jemison/Akila).")
    lines.append("  Kreet is type=1. Venus is Crater1 + 11000 m. No other filenames.")
    lines.append("  PNDT RSCS is unique signed i32 on every vanilla body (1755/1755).")
    lines.append("  Runtime field is BGSPlanet::PlanetData.resourceCreationSpeed.")
    lines.append("  HNAM Random Seed is survey CSV (always present); not invented.")
    lines.append("  HoudiniDataComponent / PSI_PRESET / HDAFilePath are not in exe RTTI.")
    lines.append("  Game exe only has HoudiniPlanets nifs/mats. PCCC is CK reflection.")
    lines.append("  iBlendCurvePerlinNoiseSeed:Terrain is a global INI, not per PNDT.")


def dump_exe(lines: list[str]) -> None:
    import re

    data = EXE.read_bytes()
    rtti = re.compile(rb"\.\?A[UV]([A-Za-z0-9_@]+)@@")
    ascii_re = re.compile(rb"[\x20-\x7e]{10,180}")
    needles = (
        b"OverlayHeight",
        b"OverlayMerge",
        b"BtdData",
        b"BTDB",
        b".btd",
        b"HeightModifier",
        b"OverlayGrid",
        b"RerangeHeight",
        b"UpdateHeight",
        b"HeightAdjustment",
        b"LandscapeCutting",
        b"ComputeOverlays",
        b"AutoDirtOverlay",
        b"bDisableOverlay",
        b"bShowOverlay",
        b"bAllowProcGenOnOverlays",
        b"bDisableProcGen",
        b"bDisableContinentalLayer",
        b"bOverrideHeightRange",
        b"uOverlayMergeZoneSize",
        b"iSurfaceTreeGenerationSeed",
        b"ContinentalModifier",
        b"OceanBiomeModifier",
        b"AlignmentModifier",
        b"ProcGenRuntime",
        b"OrderedLandTextures",
        b"SurfaceBlock",
        b"BGSTerrainBlock",
        b"HoudiniPlanets",
        b"HoudiniData",
        b"HoudiniAsset",
        b"BSHoudini",
        b"PresetData",
        b"ParametersA",
        b"PSI_PRESET",
        b"HDAFilePath",
        b"Genesis_Planet",
        b"iBlendCurvePerlinNoiseSeed",
        b"iPlanetContentManagerSeed",
        b"iBlendCurveBlueNoise",
    )
    lines.append("")
    lines.append("=== RTTI (terrain overlay / BTD) ===")
    hits = []
    for m in rtti.finditer(data):
        raw = m.group(1).decode("ascii", "replace").replace("@", "::")
        low = raw.lower()
        if any(
            k in low
            for k in (
                "overlayheight",
                "btddata",
                "bgsterrain",
                "overlaymerge",
                "overlaygrid",
                "heightmod",
                "heightadjust",
                "rerangeheight",
                "updateheight",
                "continental",
                "oceanbiome",
                "alignmentmod",
                "bgsplanet",
                "bsprocgen",
                "densitymap",
                "patternstyle",
                "houdini",
                "bshoudini",
                "planetmodel",
            )
        ) and not any(
            s in low
            for s in ("lambda_", "logevent", "functornode", "nativefunction", "tentrytype")
        ):
            hits.append(raw)
    for name in sorted(set(hits)):
        lines.append(f"  {name}")
    lines.append("")
    lines.append("=== strings ===")
    seen: set[str] = set()
    for m in ascii_re.finditer(data):
        blob = m.group(0)
        if not any(n in blob for n in needles):
            continue
        text = blob.decode("ascii", "replace")
        if text in seen:
            continue
        seen.add(text)
        lines.append(f"  {text}")
        if len(seen) >= 400:
            break


def main() -> int:
    lines = ["Starfield overlay terrain dump", ""]
    dump_btds(lines)
    print("reading exe ...")
    dump_exe(lines)
    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {OUT} ({len(lines)} lines)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
