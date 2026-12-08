"""Second-pass CK map dump: overlay component, CNAM doubles, Cell View UI, landing refs."""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import re
import struct
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import load_index, read_record  # noqa: E402

ROOT = sfpaths.GAME_ROOT
MASTER = ROOT / "Data" / "Starfield.esm"
OUT = Path(__file__).resolve().parent / "_ck_map_dump2.txt"

IDENT = re.compile(rb"[\x20-\x7e]{8,120}")
UTF16 = re.compile(rb"(?:[\x20-\x7e]\x00){8,80}")
NEEDLES = (
    b"Cell View",
    b"Worldspace",
    b"World Space",
    b"Render Window",
    b"Go to Cell",
    b"Load Cell",
    b"Editor ID",
    b"Form ID",
    b"Grid X",
    b"Grid Y",
    b"Persistent",
    b"Temporary",
    b"Overlay",
    b"Surface Tree",
    b"Planet Data",
    b"Houdini",
    b"Master Worldspace",
    b"Latitude",
    b"Longitude",
    b"Show/Hide",
    b"Layers",
    b"Object Window",
    b"Cell List",
    b"Object List",
)


def zstr(data: bytes) -> str:
    return data.split(b"\x00", 1)[0].decode("utf-8", "replace")


def keep_ui(s: str) -> bool:
    if s.startswith(".?") or "std@@" in s:
        return False
    if s.startswith("!") or s.startswith("%s") or s.startswith("%u"):
        return False
    return True


def main() -> int:
    lines: list[str] = []

    pak = ROOT / "CreationKitPlatformExtended_SF_Dialogs.pak"
    try:
        with zipfile.ZipFile(pak) as zf:
            lines.append("=== CKPE dialogs ===")
            for name in zf.namelist():
                raw = zf.read(name).decode("utf-8", "replace")
                lines.append(f"--- {name} ({len(raw)} bytes) ---")
                lines.extend(raw.splitlines()[:100])
                lines.append("")
    except Exception as exc:  # noqa: BLE001
        lines.append(f"dialogs pak: {exc}")

    ck = (ROOT / "CreationKit.exe").read_bytes()
    seen: set[str] = set()
    rows: list[str] = []
    for match in IDENT.finditer(ck):
        raw = match.group()
        if any(n.lower() in raw.lower() for n in NEEDLES):
            text = raw.decode("ascii", "ignore").strip()
            if keep_ui(text) and text not in seen:
                seen.add(text)
                rows.append(text)
    for match in UTF16.finditer(ck):
        try:
            text = match.group().decode("utf-16le").strip()
        except UnicodeDecodeError:
            continue
        blob = text.encode("ascii", "ignore")
        if any(n.lower() in blob.lower() for n in NEEDLES) and keep_ui(text) and text not in seen:
            seen.add(text)
            rows.append(text)
    lines.append("=== CK UI strings (filtered) ===")
    lines.extend(sorted(rows, key=str.lower)[:300])

    entries = load_index(MASTER)
    by_edid = {e.edid: e for e in entries if e.edid}
    by_id = {e.form_id: e.edid for e in entries}

    def dump_overlay(edid: str) -> None:
        entry = by_edid.get(edid)
        if not entry:
            lines.append(f"missing {edid}")
            return
        rec = read_record(MASTER, entry)
        lines.append(f"\n=== WRLD {edid} {entry.form_id:08X} ===")
        in_comp = False
        for sub in rec.subs:
            tag = sub.tag.decode("latin1")
            if tag == "BFCB":
                in_comp = True
                lines.append(f"  BFCB {zstr(sub.data)}")
            elif tag == "BFCE":
                in_comp = False
                lines.append("  BFCE")
            elif tag in ("SNAM", "PNAM", "BNAM") and in_comp and len(sub.data) == 4:
                unsigned = struct.unpack("<I", sub.data)[0]
                signed = struct.unpack("<i", sub.data)[0]
                lines.append(
                    f"  {tag} u={unsigned:08X} i={signed} edid={by_id.get(unsigned, '')}"
                )
            elif tag in ("NAM0", "NAM9") and len(sub.data) >= 8:
                lines.append(f"  {tag} {struct.unpack_from('<ff', sub.data)}")
            elif tag == "BNAM" and not in_comp and len(sub.data) == 4:
                fid = struct.unpack("<I", sub.data)[0]
                lines.append(f"  biome BNAM {fid:08X} {by_id.get(fid, '')}")

    dump_overlay("PCMShipLanding01")
    dump_overlay("OverlayPOIBiomeDenVolcanicRough01")

    rec = read_record(MASTER, by_edid["JemisonPlanetData"])
    lines.append("\n=== Jemison PNDT header CNAM / PCCC / PPBD ===")
    for sub in rec.subs:
        tag = sub.tag.decode("latin1")
        if tag == "CNAM" and len(sub.data) != 1:
            lines.append(f"  CNAM len={len(sub.data)}")
            off = 0
            while off + 20 <= len(sub.data):
                lat, lon, fid = struct.unpack_from("<ddI", sub.data, off)
                lines.append(
                    f"    lat={lat:.8f} lon={lon:.8f} {fid:08X} {by_id.get(fid, '')}"
                )
                off += 20
            if off < len(sub.data):
                lines.append(f"    leftover {len(sub.data) - off} {sub.data[off:].hex()}")
        elif tag == "PCCC":
            lines.append(f"  PCCC len={len(sub.data)} head={sub.data[:48].hex()}")
        elif tag == "PPBD":
            biom = struct.unpack_from("<I", sub.data, 0)[0]
            chance = struct.unpack_from("<f", sub.data, 4)[0] if len(sub.data) >= 8 else 0.0
            lines.append(
                f"  PPBD len={len(sub.data)} biom={biom:08X} {by_id.get(biom, '')} chance={chance}"
            )
        elif tag == "MODL":
            lines.append(f"  MODL {zstr(sub.data)}")
        elif tag == "FNAM" and len(sub.data) == 4:
            fid = struct.unpack("<I", sub.data)[0]
            lines.append(f"  FNAM tree {fid:08X} {by_id.get(fid, '')}")

    entry = by_edid["PCMShipLanding01Ext"]
    rec = read_record(MASTER, entry)
    lines.append(f"\n=== CELL PCMShipLanding01Ext {entry.form_id:08X} flags={rec.flags:08X} ===")
    for sub in rec.subs:
        tag = sub.tag.decode("latin1")
        if tag in ("DATA", "LTMP", "XLCN") and len(sub.data) >= 4:
            lines.append(f"  {tag} {struct.unpack_from('<I', sub.data, 0)[0]:08X}")
        elif tag == "XCLC" and len(sub.data) >= 9:
            lines.append(f"  XCLC {struct.unpack_from('<iiB', sub.data)}")
        elif tag in ("EDID", "FULL", "XCLW"):
            lines.append(f"  {tag} {sub.data[:48]!r}")

    hits = [
        e
        for e in entries
        if e.sig in ("REFR", "ACHR") and "PCMShipLanding" in (e.edid or "")
    ]
    lines.append(f"\nREFR/ACHR EDIDs with PCMShipLanding: {len(hits)}")
    for hit in hits[:20]:
        rec = read_record(MASTER, hit)
        name = None
        pos = None
        for sub in rec.subs:
            if sub.tag == b"NAME" and len(sub.data) == 4:
                fid = struct.unpack("<I", sub.data)[0]
                name = f"{fid:08X} {by_id.get(fid, '')}"
            elif sub.tag == b"DATA" and len(sub.data) >= 24:
                pos = struct.unpack_from("<ffffff", sub.data)
        lines.append(f"  {hit.sig} {hit.form_id:08X} {hit.edid} base={name} pos={pos}")

    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {OUT} ({len(lines)} lines)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
