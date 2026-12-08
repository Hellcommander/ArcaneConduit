"""Dump Creation Kit + vanilla ESM pieces that drive the world/cell map GUI.

CK's Cell View / Render Window / World Map are the model for an AI-visible
top-down map. This script pulls:

  * ASCII / UTF-16 UI strings from CreationKit.exe and CKPE.Starfield.dll
  * Cell View column names and World Map / Planet Editor labels
  * Vanilla PNDT CNAM (master worldspaces), PPBD biomes, unique-cell DNAM
  * A sample overlay landing WRLD (PCMShipLanding01) plus a Houdini planet

    python ArcaneConduit/tools/dump_ck_map.py
    python ArcaneConduit/tools/dump_ck_map.py --exe-only
    python ArcaneConduit/tools/dump_ck_map.py --esm-only
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import re
import struct
import sys
import zipfile
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import load_index, read_record  # noqa: E402
from sfplugin import parse_subs  # noqa: E402

ROOT = sfpaths.GAME_ROOT
CK = ROOT / "CreationKit.exe"
CKPE = ROOT / "CKPE.Starfield.dll"
DIALOGS = ROOT / "CreationKitPlatformExtended_SF_Dialogs.pak"
QRES = ROOT / "CreationKitPlatformExtended_SF_QResources.pak"
MASTER = ROOT / "Data" / "Starfield.esm"
OUT = Path(__file__).resolve().parent / "_ck_map_dump.txt"

IDENT = re.compile(rb"[\x20-\x7e]{6,180}")
UTF16 = re.compile(rb"(?:[\x20-\x7e]\x00){6,120}")

# Keep only map / world / cell / planet / houdini / surface UI.
NEEDLES = (
    b"Cell View",
    b"CellView",
    b"World Map",
    b"WorldMap",
    b"Local Map",
    b"Render Window",
    b"RenderWindow",
    b"Region Editor",
    b"Planet Editor",
    b"PlanetData",
    b"Houdini",
    b"Surface Tree",
    b"SurfaceBlock",
    b"Surface Pattern",
    b"Biome",
    b"Worldspace",
    b"World Space",
    b"Overlay",
    b"Landing",
    b"XCLC",
    b"PPBD",
    b"SFTR",
    b"SFBK",
    b"BTD",
    b"Master Worldspace",
    b"Edited Worldspace",
    b"Unique Cell",
    b"Space Cell",
    b"Ship Cell",
    b"Interior Type",
    b"Grid X",
    b"Grid Y",
    b"Cell X",
    b"Cell Y",
    b"Persistent Cell",
    b"Temporary",
    b"Visible Distant",
    b"Object List",
    b"Cell List",
    b"Go to cell",
    b"Load Cell",
    b"View Cell",
    b"Show/Hide",
    b"Layers",
    b"Reference",
    b"Placed",
    b"Coordinate",
    b"Latitude",
    b"Longitude",
    b"Scan Worldspace",
    b"Allow ProcGen",
    b"Allow Cell Content",
    b"No Landscape",
    b"Small World",
    b"Fixed Dimensions",
    b"Default Land Height",
    b"Default Water Height",
    b"Cell Size",
    b"100 overlay",
    b"houdiniplanet",
    b"PlanetContent",
    b"PCM_",
    b"Block Creation",
    b"SurfaceTree",
    b"TESWorldSpace",
    b"TESObjectCELL",
    b"BGSPlanet",
    b"BGSSurface",
    b"BGSBiome",
    b"WorldSpaceOverlay",
    b"CGen",
    b"SPlanetData",
)


def _decode_ascii(blob: bytes) -> list[str]:
    out: list[str] = []
    for m in IDENT.finditer(blob):
        raw = m.group()
        if any(n.lower() in raw.lower() for n in NEEDLES):
            try:
                out.append(raw.decode("ascii"))
            except UnicodeDecodeError:
                continue
    return out


def _decode_utf16(blob: bytes) -> list[str]:
    out: list[str] = []
    for m in UTF16.finditer(blob):
        try:
            s = m.group().decode("utf-16le")
        except UnicodeDecodeError:
            continue
        b = s.encode("ascii", "ignore")
        if any(n.lower() in b.lower() for n in NEEDLES):
            out.append(s)
    return out


def dump_binary(path: Path, limit: int = 400) -> list[str]:
    data = path.read_bytes()
    seen: set[str] = set()
    rows: list[str] = []
    for s in _decode_ascii(data) + _decode_utf16(data):
        s = re.sub(r"\s+", " ", s).strip()
        if len(s) < 6 or s in seen:
            continue
        seen.add(s)
        rows.append(s)
    rows.sort(key=lambda x: (x.lower(), x))
    return rows[:limit]


def dump_pak_names(path: Path) -> list[str]:
    if not path.is_file():
        return [f"(missing {path.name})"]
    names: list[str] = []
    try:
        with zipfile.ZipFile(path) as z:
            names = sorted(z.namelist())
    except zipfile.BadZipFile:
        # CKPE paks are not always ZIP. Fall back to ASCII filenames inside.
        blob = path.read_bytes()
        names = sorted({m.group().decode("ascii") for m in IDENT.finditer(blob)
                        if b"." in m.group() and b"/" in m.group()})
    keep = [n for n in names if re.search(
        r"cell|world|map|planet|render|layer|region|surface|houdini|biome",
        n, re.I)]
    return keep or names[:40]


def _zstr(data: bytes) -> str:
    return data.split(b"\x00", 1)[0].decode("utf-8", "replace")


def _formid(data: bytes) -> int:
    if len(data) < 4:
        return 0
    return struct.unpack_from("<I", data, 0)[0]


def _len_string_at(data: bytes, off: int = 0) -> tuple[str, int]:
    if off + 4 > len(data):
        return "", off
    n = struct.unpack_from("<I", data, off)[0]
    off += 4
    if n <= 0:
        return "", off
    raw = data[off : off + n]
    off += n
    return raw.split(b"\x00", 1)[0].decode("utf-8", "replace"), off


def dump_pndt(rec, by_id: dict) -> dict:
    tags = [(s.tag.decode("latin1"), len(s.data)) for s in rec.subs]
    cnam_ws: list[tuple[float, float, int, str]] = []
    for s in rec.subs:
        if s.tag == b"CNAM" and len(s.data) >= 12 and rec.signature == b"PNDT":
            # Header-level CNAM is master worldspaces: (lat, lon, WRLD)*
            # Body CNAM is 1-byte body type. Distinguish by size.
            if len(s.data) == 1:
                continue
            i = 0
            while i + 12 <= len(s.data):
                lat, lon, fid = struct.unpack_from("<ffI", s.data, i)
                edid = by_id.get(fid, "?")
                cnam_ws.append((lat, lon, fid, edid))
                i += 12
    ppbd = []
    for s in rec.subs:
        if s.tag == b"PPBD":
            biom = _formid(s.data[:4]) if len(s.data) >= 4 else 0
            chance = struct.unpack_from("<f", s.data, 4)[0] if len(s.data) >= 8 else 0.0
            ppbd.append({
                "size": len(s.data),
                "biome": f"{biom:08X} {by_id.get(biom, '')}",
                "chance": chance,
                "head": s.data[:32].hex(),
            })
    fnam_tree = 0
    dnam_cell = ""
    unique = False
    body_type = None
    name = ""
    for s in rec.subs:
        if s.tag == b"FNAM" and len(s.data) == 4:
            fnam_tree = _formid(s.data)
        elif s.tag == b"ANAM":
            name = _zstr(s.data)
        elif s.tag == b"CNAM" and len(s.data) == 1:
            body_type = s.data[0]
        elif s.tag == b"DNAM":
            dnam_cell, off = _len_string_at(s.data, 0)
            if off < len(s.data):
                unique = bool(s.data[off])
    return {
        "edid": rec.editor_id,
        "form_id": rec.form_id,
        "name": name,
        "body_type": body_type,
        "space_cell": dnam_cell,
        "unique_cell": unique,
        "surface_tree": f"{fnam_tree:08X} {by_id.get(fnam_tree, '')}".strip(),
        "master_worldspaces": [
            f"lat={lat:.4f} lon={lon:.4f} {fid:08X} {edid}"
            for lat, lon, fid, edid in cnam_ws
        ],
        "ppbd": ppbd,
        "tags": tags,
    }


def dump_wrld(rec, by_id: dict) -> dict:
    d: dict = {"edid": rec.editor_id, "form_id": rec.form_id, "tags": []}
    for s in rec.subs:
        tag = s.tag.decode("latin1")
        d["tags"].append((tag, len(s.data)))
        if tag == "FULL":
            d["full"] = _zstr(s.data)
        elif tag == "XLCN" and len(s.data) == 4:
            fid = _formid(s.data)
            d["location"] = f"{fid:08X} {by_id.get(fid, '')}"
        elif tag == "BNAM" and len(s.data) == 4:
            fid = _formid(s.data)
            d["biome"] = f"{fid:08X} {by_id.get(fid, '')}"
        elif tag == "WNAM" and len(s.data) == 4:
            fid = _formid(s.data)
            d["parent"] = f"{fid:08X} {by_id.get(fid, '')}"
        elif tag == "DATA" and s.data:
            d["flags"] = f"0x{s.data[0]:02X}"
        elif tag == "FNAM" and s.data:
            d["world_flags"] = f"0x{s.data[0]:02X}"
        elif tag == "DNAM" and len(s.data) >= 8:
            land, water = struct.unpack_from("<ff", s.data, 0)
            d["land_water"] = (land, water)
        elif tag == "MNAM" and len(s.data) >= 16:
            ux, uy, nwx, nwy, sex, sey = struct.unpack_from("<iihhhh", s.data, 0)
            d["map"] = {
                "usable": (ux, uy),
                "nw": (nwx, nwy),
                "se": (sex, sey),
            }
        elif tag == "NAM0" and len(s.data) >= 8:
            d["min"] = struct.unpack_from("<ff", s.data, 0)
        elif tag == "NAM9" and len(s.data) >= 8:
            d["max"] = struct.unpack_from("<ff", s.data, 0)
        elif tag == "GNAM" and len(s.data) >= 4:
            d["gravity"] = struct.unpack_from("<f", s.data, 0)[0]
        elif tag == "ONAM" and len(s.data) >= 16:
            d["map_offset"] = struct.unpack_from("<ffff", s.data, 0)
    return d


def dump_cell(rec, by_id: dict) -> dict:
    d: dict = {"edid": rec.editor_id, "form_id": rec.form_id, "flags_hdr": rec.flags}
    for s in rec.subs:
        tag = s.tag.decode("latin1")
        if tag == "FULL":
            d["full"] = _zstr(s.data)
        elif tag == "DATA" and len(s.data) >= 4:
            d["data"] = f"0x{struct.unpack_from('<I', s.data, 0)[0]:08X}"
        elif tag == "XCLC" and len(s.data) >= 8:
            x, y = struct.unpack_from("<ii", s.data, 0)
            land = s.data[8] if len(s.data) > 8 else 0
            d["grid"] = (x, y, land)
        elif tag == "XLCN" and len(s.data) == 4:
            fid = _formid(s.data)
            d["location"] = f"{fid:08X} {by_id.get(fid, '')}"
        elif tag == "XCLL" and len(s.data) >= 108:
            grav, itype = struct.unpack_from("<f", s.data, 28)[0], s.data[104]
            d["gravity"] = grav
            d["interior_type"] = itype
    return d


def dump_esm(lines: list[str]) -> None:
    entries = load_index(MASTER)
    by_edid = {e.edid: e for e in entries if e.edid}
    by_id = {e.form_id: e.edid for e in entries}

    want_pndt = [
        "JemisonPlanetData",
        "AkilaPlanetData",
        "NesoiPlanetData",
        "_RL082OrbitalPlanetData",
        "CharybdisIIIPlanetData",
    ]
    # Unique-cell planets: DNAM unique flag. Sample a few by name.
    extra = [e for e in entries if e.sig == "PNDT" and (
        "Unique" in e.edid or "Landing" in e.edid or e.edid.startswith("_Test")
        or "PCM" in e.edid
    )]
    for e in extra[:12]:
        if e.edid not in want_pndt:
            want_pndt.append(e.edid)

    lines.append("=== vanilla PNDT ===")
    unique_hits = 0
    cnam_hits = 0
    ppbd_hits = 0
    tree_hits = 0
    scanned = 0
    for e in entries:
        if e.sig != "PNDT":
            continue
        scanned += 1
        if scanned > 80 and e.edid not in want_pndt:
            continue
        rec = read_record(MASTER, e)
        info = dump_pndt(rec, by_id)
        if info["unique_cell"]:
            unique_hits += 1
        if info["master_worldspaces"]:
            cnam_hits += 1
        if info["ppbd"]:
            ppbd_hits += 1
        if not info["surface_tree"].startswith("00000000"):
            tree_hits += 1
        if e.edid in want_pndt or info["unique_cell"] or info["master_worldspaces"]:
            lines.append(f"\nPNDT {info['form_id']:08X} {info['edid']}  name={info['name']!r}")
            lines.append(f"  body={info['body_type']} unique={info['unique_cell']} space_cell={info['space_cell']!r}")
            lines.append(f"  surface_tree={info['surface_tree']}")
            if info["master_worldspaces"]:
                for w in info["master_worldspaces"][:8]:
                    lines.append(f"  CNAM {w}")
            if info["ppbd"]:
                lines.append(f"  PPBD x{len(info['ppbd'])} first={info['ppbd'][0]}")
            # Tag histogram for the first few named planets.
            if e.edid in want_pndt:
                counts = Counter(t for t, _ in info["tags"])
                lines.append(f"  tags {dict(counts)}")

    lines.append(f"\nPNDT sample scanned={scanned} unique_cell={unique_hits} "
                 f"with_CNAM={cnam_hits} with_PPBD={ppbd_hits} with_SFTR={tree_hits}")

    want_wrld = [
        "PCMShipLanding01",
        "NewAtlantisWorld",
        "AkilaCityWorld",
        "CydoniaWorld",
        "DefaultWorld",
    ]
    # Also grab a few overlay / planet surface worlds.
    for e in entries:
        if e.sig == "WRLD" and (
            "Overlay" in e.edid or e.edid.endswith("World") or "oebb" in e.edid.lower()
        ):
            if e.edid not in want_wrld and len(want_wrld) < 18:
                want_wrld.append(e.edid)

    lines.append("\n=== vanilla WRLD ===")
    for name in want_wrld:
        e = by_edid.get(name)
        if not e:
            lines.append(f"missing {name}")
            continue
        rec = read_record(MASTER, e)
        info = dump_wrld(rec, by_id)
        lines.append(f"\nWRLD {info['form_id']:08X} {info['edid']}")
        for k, v in info.items():
            if k in {"edid", "form_id", "tags"}:
                continue
            lines.append(f"  {k}={v}")
        counts = Counter(t for t, _ in info["tags"])
        lines.append(f"  tags {dict(counts)}")

    # SFTR / SFBK samples
    lines.append("\n=== SFTR (first 8) ===")
    n = 0
    for e in entries:
        if e.sig != "SFTR":
            continue
        rec = read_record(MASTER, e)
        tags = [(s.tag.decode("latin1"), len(s.data)) for s in rec.subs]
        dnam = next((s.data for s in rec.subs if s.tag == b"DNAM"), b"")
        edge = struct.unpack("<I", dnam)[0] if len(dnam) == 4 else None
        lines.append(f"  {e.form_id:08X} {e.edid} edge={edge} tags={tags[:8]}")
        n += 1
        if n >= 8:
            break

    lines.append("\n=== SFBK (first 8 overlay-ish) ===")
    n = 0
    overlay = []
    for e in entries:
        if e.sig != "SFBK":
            continue
        rec = read_record(MASTER, e)
        anam = ""
        dnam = None
        nam1 = ""
        for s in rec.subs:
            if s.tag == b"ANAM":
                anam = _zstr(s.data)
            elif s.tag == b"DNAM" and len(s.data) >= 8:
                dnam = struct.unpack_from("<II", s.data, 0)
            elif s.tag == b"NAM1":
                nam1 = _zstr(s.data)
        row = f"  {e.form_id:08X} {e.edid} grid={dnam} nam1={nam1!r} btd={anam}"
        if "overlay" in nam1.lower() or "overlay" in e.edid.lower():
            overlay.append(row)
        if n < 8:
            lines.append(row)
        n += 1
    lines.append("overlay SFBK:")
    for row in overlay[:12]:
        lines.append(row)

    # PCMShipLanding01 persistent + a couple of exterior cells via index walk
    # is expensive; dump the WRLD record only and count cells that mention it
    # in their editor IDs.
    landing = [e for e in entries if e.sig == "CELL" and "PCMShipLanding" in e.edid]
    lines.append(f"\n=== CELL EDIDs containing PCMShipLanding: {len(landing)} ===")
    for e in landing[:20]:
        rec = read_record(MASTER, e)
        lines.append(f"  {dump_cell(rec, by_id)}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe-only", action="store_true")
    ap.add_argument("--esm-only", action="store_true")
    args = ap.parse_args()

    lines: list[str] = []
    if not args.esm_only:
        lines.append(f"=== {CK.name} ({CK.stat().st_size:,} bytes) ===")
        ck_rows = dump_binary(CK, limit=500)
        lines.extend(ck_rows)
        lines.append(f"\n=== {CKPE.name} ({CKPE.stat().st_size:,} bytes) ===")
        lines.extend(dump_binary(CKPE, limit=250))
        lines.append(f"\n=== dialogs pak names ===")
        lines.extend(dump_pak_names(DIALOGS))
        lines.append(f"\n=== qresources pak names ===")
        lines.extend(dump_pak_names(QRES))

    if not args.exe_only:
        dump_esm(lines)

    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {OUT}  ({len(lines)} lines)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
