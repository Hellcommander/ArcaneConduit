"""Third-pass CK map dump: Cell View columns, dialog index, landing NAME bases.

    python ArcaneConduit/tools/dump_ck_map3.py
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
import re
import struct
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import load_index, read_record  # noqa: E402

ROOT = sfpaths.GAME_ROOT
CK = ROOT / "CreationKit.exe"
CKPE = ROOT / "CKPE.Starfield.dll"
DIALOGS = ROOT / "CreationKitPlatformExtended_SF_Dialogs.pak"
MASTER = ROOT / "Data" / "Starfield.esm"
OUT = Path(__file__).resolve().parent / "_ck_map_dump3.txt"

IDENT = re.compile(rb"[\x20-\x7e]{4,80}")
UTF16 = re.compile(rb"(?:[\x20-\x7e]\x00){4,60}")

COLUMN_NEEDLES = (
    "Editor ID",
    "EditorID",
    "Form ID",
    "FormID",
    "Grid X",
    "Grid Y",
    "Cell X",
    "Cell Y",
    "World Space",
    "Object List",
    "Cell List",
    "Loaded at top",
    "Show only active",
    "Filtered Only",
    "Visible Only",
    "Active Layer",
    "Show Navmesh",
    "Local Map",
    "World Map",
    "Preview Window",
    "Render Window",
    "Location",
    "Persistent",
    "Temporary",
    "Distant",
    "XCLC",
    "Small World",
    "No Landscape",
    "Can't Wait",
    "Fixed Dimensions",
    "Use LOD Data",
    "Cell Size",
    "wbCellSize",
    "4096",
    "overlay",
)


def decode_strings(blob: bytes) -> list[str]:
    seen: set[str] = set()
    rows: list[str] = []
    for m in IDENT.finditer(blob):
        s = m.group().decode("ascii", "ignore").strip()
        if s and s not in seen:
            seen.add(s)
            rows.append(s)
    for m in UTF16.finditer(blob):
        try:
            s = m.group().decode("utf-16le").strip()
        except UnicodeDecodeError:
            continue
        if s and s not in seen:
            seen.add(s)
            rows.append(s)
    return rows


def near_needles(rows: list[str]) -> list[str]:
    keep = []
    for s in rows:
        low = s.lower()
        if any(n.lower() in low for n in COLUMN_NEEDLES):
            if s.startswith(".?") or "std@@" in s or "lambda" in low:
                continue
            keep.append(s)
    return sorted(keep, key=str.lower)


def main() -> int:
    lines: list[str] = []

    lines.append("=== CKPE dialog titles ===")
    with zipfile.ZipFile(DIALOGS) as zf:
        titles = []
        for name in zf.namelist():
            raw = zf.read(name).decode("utf-8", "replace")
            m = re.search(r'"Title"\s*:\s*"([^"]+)"', raw)
            title = m.group(1) if m else "(untitled)"
            titles.append(f"  {name:12} {title}")
        lines.extend(titles)

    lines.append("\n=== CKPE.Starfield.dll map-ish strings ===")
    ckpe_rows = near_needles(decode_strings(CKPE.read_bytes()))
    lines.extend(ckpe_rows[:250])

    lines.append("\n=== CreationKit.exe Cell View / Local Map strings ===")
    ck_rows = near_needles(decode_strings(CK.read_bytes()))
    # Prefer short UI labels over RTTI.
    ui = [s for s in ck_rows if len(s) < 80 and not s.startswith("%") and "@@" not in s]
    lines.extend(ui[:300])

    entries = load_index(MASTER)
    by_edid = {e.edid: e for e in entries if e.edid}
    by_id = {e.form_id: e.edid for e in entries}

    rec = read_record(MASTER, by_edid["PCMShipLanding01"])
    lines.append("\n=== PCMShipLanding01 WRLD map fields ===")
    for sub in rec.subs:
        tag = sub.tag.decode("latin1")
        if tag == "MNAM" and len(sub.data) >= 16:
            ux, uy, nwx, nwy, sex, sey = struct.unpack_from("<iihhhh", sub.data, 0)
            lines.append(f"  MNAM usable=({ux},{uy}) nw=({nwx},{nwy}) se=({sex},{sey}) raw={sub.data.hex()}")
        elif tag == "ONAM" and len(sub.data) >= 16:
            lines.append(f"  ONAM {struct.unpack_from('<ffff', sub.data)} raw={sub.data.hex()}")
        elif tag == "NAMA" and len(sub.data) >= 4:
            lines.append(f"  NAMA {struct.unpack_from('<f', sub.data)[0]}")
        elif tag == "DATA":
            lines.append(f"  DATA flags=0x{sub.data[0]:02X} len={len(sub.data)}")
        elif tag == "FNAM":
            lines.append(f"  FNAM world_flags=0x{sub.data[0]:02X}")
        elif tag in ("NAM0", "NAM9") and len(sub.data) >= 8:
            lines.append(f"  {tag} {struct.unpack_from('<ff', sub.data)}")
        elif tag == "HNAM":
            lines.append(f"  HNAM {sub.data.hex()}")

    # Resolve NAME bases on PCMShipLanding01Ext refs via the already-dumped JSON
    # plus a live walk of the Ext cell record's following GRUP is heavy; use
    # world_map JSON if present, else skip.
    json_path = Path(__file__).resolve().parent / "map_PCMShipLanding01.json"
    if json_path.is_file():
        payload = json.loads(json_path.read_text(encoding="utf-8"))
        lines.append("\n=== PCMShipLanding01 cells (from world_map JSON + NAME resolve) ===")
        for world in payload.get("worlds") or []:
            for cell in world.get("cells") or []:
                bases = {}
                for ref in cell.get("refs") or []:
                    fid = int(ref["base"])
                    bases[fid] = bases.get(fid, 0) + 1
                top = sorted(bases.items(), key=lambda kv: -kv[1])[:12]
                lines.append(
                    f"  CELL {cell.get('edid') or '(unnamed)'} grid={cell.get('grid')} "
                    f"refs={len(cell.get('refs') or [])}"
                )
                for fid, n in top:
                    lines.append(f"    x{n} {fid:08X} {by_id.get(fid, '?')}")

    # DefaultWorld NAM0/NAM9 vs overlay landing — cell size check.
    lines.append("\n=== WRLD bounds sample (NAM0/NAM9 span / 100) ===")
    for name in (
        "PCMShipLanding01",
        "DefaultWorld",
        "NewAtlantis",
        "AkilaCity",
        "Cydonia",
        "OverlayPOIBiomeDenVolcanicRough01",
    ):
        e = by_edid.get(name) or by_edid.get(name + "World")
        if not e:
            # fuzzy
            hits = [x for x in entries if x.sig == "WRLD" and name.lower() in (x.edid or "").lower()]
            e = hits[0] if hits else None
        if not e:
            lines.append(f"  missing {name}")
            continue
        rec = read_record(MASTER, e)
        mn = mx = None
        flags = 0
        for sub in rec.subs:
            if sub.tag == b"NAM0" and len(sub.data) >= 8:
                mn = struct.unpack_from("<ff", sub.data)
            elif sub.tag == b"NAM9" and len(sub.data) >= 8:
                mx = struct.unpack_from("<ff", sub.data)
            elif sub.tag == b"DATA" and sub.data:
                flags = sub.data[0]
        span = None
        cells = None
        if mn and mx:
            span = (mx[0] - mn[0], mx[1] - mn[1])
            cells = (span[0] / 100.0, span[1] / 100.0)
        lines.append(
            f"  {e.edid} flags=0x{flags:02X} min={mn} max={mx} span={span} cells@100={cells}"
        )

    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {OUT} ({len(lines)} lines)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
