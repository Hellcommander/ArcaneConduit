"""Decode the Conduit's inherited mod slots and the OMODs that fill them.

Two things have to line up before we can author spell mods:

  1. The weapon's OBTE/OBTS object-template block, which declares the attach
     points (as keywords) the engine will offer at a workbench.
  2. The OMOD records themselves, whose DATA block names the attach-point
     keyword, the target weapon, and the property edits the mod applies.

    python probe_omod.py slots        # attach points on the Big Bang / Conduit
    python probe_omod.py omods        # OMODs targeting the Big Bang
    python probe_omod.py omod <EDID>  # decode one OMOD in detail
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import load_index, read_record  # noqa: E402

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

ROOT = sfpaths.GAME_ROOT
MASTER = ROOT / "Data" / "Starfield.esm"

INFLICTOR = "BigBang"


def hexdump(blob: bytes, base: int = 0, limit: int = 256) -> str:
    lines = []
    for off in range(0, min(len(blob), limit), 16):
        chunk = blob[off : off + 16]
        hexpart = " ".join(f"{b:02X}" for b in chunk)
        asc = "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)
        lines.append(f"    {base + off:04X}  {hexpart:<47}  {asc}")
    return "\n".join(lines)


def slots(by_edid, by_fid) -> None:
    """Dump the weapon's template block and resolve every FormID we see."""
    rec = read_record(MASTER, by_edid[INFLICTOR])
    print(f"{rec.sig} {rec.form_id:08X} {rec.editor_id}\n")

    for i, s in enumerate(rec.subs):
        if s.tag not in (b"OBTE", b"OBTS", b"OBTF", b"STOP", b"FULL", b"KWDA",
                         b"KSIZ", b"ETYP", b"INRD", b"MODS"):
            continue
        print(f"  [{i:3d}] {s.tag.decode()}  {len(s.data)} bytes")
        if s.tag in (b"OBTS", b"MODS", b"INRD"):
            print(hexdump(s.data, limit=96))
            # Any 4-byte window that resolves to a known record is worth naming.
            named = []
            for off in range(0, len(s.data) - 3, 4):
                fid = struct.unpack_from("<I", s.data, off)[0]
                hit = by_fid.get(fid)
                if hit and hit.sig in ("KYWD", "OMOD", "WEAP", "AMMO", "PROJ"):
                    named.append(f"+{off}={hit.sig}:{hit.edid}")
            if named:
                print(f"      resolves: {'  '.join(named[:12])}")
        if s.tag == b"KWDA":
            for off in range(0, len(s.data), 4):
                fid = struct.unpack_from("<I", s.data, off)[0]
                hit = by_fid.get(fid)
                print(f"      keyword {fid:08X}  {hit.edid if hit else '?'}")


def omods(by_edid, by_fid, entries) -> None:
    """List OMODs whose DATA references the Inflictor."""
    target = by_edid[INFLICTOR].form_id
    found = 0
    for e in entries:
        if e.sig != "OMOD":
            continue
        rec = read_record(MASTER, e)
        data = rec.sub(b"DATA")
        if not data or struct.pack("<I", target) not in data:
            continue
        # Attach point keyword: scan DATA for a KYWD reference.
        kws = []
        for off in range(0, len(data) - 3, 4):
            fid = struct.unpack_from("<I", data, off)[0]
            hit = by_fid.get(fid)
            if hit and hit.sig == "KYWD":
                kws.append(f"+{off}:{hit.edid}")
        print(f"  OMOD {rec.form_id:08X}  {rec.editor_id}")
        print(f"       DATA {len(data)}B  keywords: {'  '.join(kws[:6]) or 'none'}")
        found += 1
        if found >= 25:
            break
    if not found:
        print(f"  no OMOD DATA references {INFLICTOR} ({target:08X})")


def one_omod(name: str, by_edid, by_fid) -> None:
    if name not in by_edid:
        print(f"no such record: {name}")
        return
    rec = read_record(MASTER, by_edid[name])
    print(f"{rec.sig} {rec.form_id:08X} {rec.editor_id}\n")
    for s in rec.subs:
        print(f"  {s.tag.decode()}  {len(s.data)} bytes")
        if s.tag in (b"DATA", b"MNAM", b"FLTR", b"DMDL"):
            print(hexdump(s.data, limit=320))
            for off in range(0, len(s.data) - 3, 4):
                fid = struct.unpack_from("<I", s.data, off)[0]
                hit = by_fid.get(fid)
                if hit:
                    print(f"      +{off:3d} -> {hit.sig}:{hit.edid}")
        elif len(s.data) <= 64 and s.tag != b"EDID":
            print(hexdump(s.data, limit=64))
        elif s.tag == b"EDID":
            print(f"    {s.data[:-1].decode('utf-8', 'replace')}")


def find_prop(want_sig: str, by_fid, entries) -> None:
    """Find OMODs whose DATA edits a property of the given record type.

    An OMOD that already swaps a PROJ is the ideal clone base for elemental
    spell variants: cloning it inherits a correct DATA property-edit layout,
    and we only have to patch the embedded FormID and MNAM keyword.
    """
    hits = []
    for e in entries:
        if e.sig != "OMOD":
            continue
        rec = read_record(MASTER, e)
        data = rec.sub(b"DATA")
        mnam = rec.sub(b"MNAM")
        if not data:
            continue
        refs = []
        for off in range(0, len(data) - 3, 4):
            fid = struct.unpack_from("<I", data, off)[0]
            hit = by_fid.get(fid)
            if hit and hit.sig == want_sig:
                refs.append((off, hit.edid))
        if not refs:
            continue
        ap = by_fid.get(struct.unpack_from("<I", mnam, 0)[0]) if mnam else None
        hits.append((rec, data, refs, ap))

    # Smallest DATA first: fewer property edits means less to understand.
    hits.sort(key=lambda h: len(h[1]))
    print(f"{len(hits)} OMOD(s) edit a {want_sig} property; showing smallest 10\n")
    for rec, data, refs, ap in hits[:10]:
        print(f"  OMOD {rec.form_id:08X}  {rec.editor_id}")
        print(f"       DATA {len(data)}B   attach point: "
              f"{ap.edid if ap else 'none'}")
        for off, edid in refs[:4]:
            print(f"       +{off:3d} -> {want_sig}:{edid}")


def tags(entries) -> None:
    """Enumerate the 4-char property tags that appear in OMOD DATA blocks.

    Vanilla OMODs turned out never to reference a PROJ record, so projectile
    swapping is not an OMOD property. The DATA block instead carries typed
    property edits tagged with 4-char codes (WKEY was the first one spotted).
    Enumerating them shows exactly which weapon properties are modifiable.
    """
    from collections import Counter

    counts: Counter[str] = Counter()
    types: Counter[str] = Counter()
    examples: dict[str, str] = {}
    scanned = 0
    for e in entries:
        if e.sig != "OMOD":
            continue
        rec = read_record(MASTER, e)
        data = rec.sub(b"DATA")
        if not data:
            continue
        scanned += 1
        # The instance-data type name is a length-prefixed string inside DATA.
        for probe in (b"TESObjectWEAP_InstanceData", b"TESObjectARMO_InstanceData"):
            if probe in data:
                types[probe.decode()] += 1
        for off in range(0, len(data) - 3):
            chunk = data[off : off + 4]
            if all(0x41 <= b <= 0x5A for b in chunk):
                counts[chunk.decode()] += 1
                examples.setdefault(chunk.decode(), rec.editor_id)

    print(f"scanned {scanned:,} OMOD records with a DATA block\n")
    print("instance-data types:")
    for t, n in types.most_common():
        print(f"  {n:6,}  {t}")
    print("\n4-char uppercase tags in DATA (candidate property codes):")
    for tag, n in counts.most_common(40):
        print(f"  {n:6,}  {tag}   e.g. {examples[tag]}")


def wkey(by_edid, by_fid, entries) -> None:
    """Test whether the u32 directly after a 'WKEY' tag is a keyword FormID.

    Fully decoding the DATA property list is a research project. But if every
    WKEY tag is followed by a resolvable KYWD reference, then authoring a
    keyword-adding OMOD reduces to: clone a template, patch MNAM, and patch the
    4 bytes after each WKEY. That is a small, verifiable edit which needs no
    understanding of the surrounding layout.

    Checking across many records is what makes this trustworthy -- one lucky
    match would not.
    """
    ok = 0
    bad = 0
    samples = []
    for e in entries:
        if e.sig != "OMOD":
            continue
        rec = read_record(MASTER, e)
        data = rec.sub(b"DATA")
        if not data or b"WKEY" not in data:
            continue
        pos = 0
        while True:
            pos = data.find(b"WKEY", pos)
            if pos < 0:
                break
            val_off = pos + 4
            if val_off + 4 > len(data):
                break
            fid = struct.unpack_from("<I", data, val_off)[0]
            hit = by_fid.get(fid)
            if hit and hit.sig == "KYWD":
                ok += 1
                if len(samples) < 12:
                    samples.append(
                        f"    {rec.editor_id[:44]:44s} +{val_off:3d} -> {hit.edid}")
            else:
                bad += 1
                if len(samples) < 12:
                    samples.append(
                        f"    {rec.editor_id[:44]:44s} +{val_off:3d} -> "
                        f"{fid:08X} {'(' + hit.sig + ')' if hit else 'UNRESOLVED'}")
            pos = val_off

    total = ok + bad
    print(f"WKEY tags examined: {total:,}")
    print(f"  followed by a KYWD reference : {ok:,}")
    print(f"  not a KYWD                   : {bad:,}")
    if total:
        print(f"  hit rate                     : {100.0 * ok / total:.1f}%")
    print("\nsamples:")
    for s in samples:
        print(s)


def main() -> int:
    mode = sys.argv[1] if len(sys.argv) > 1 else "slots"
    entries = load_index(MASTER)
    by_edid = {e.edid: e for e in entries if e.edid}
    by_fid = {e.form_id: e for e in entries}

    if mode == "slots":
        slots(by_edid, by_fid)
    elif mode == "omods":
        omods(by_edid, by_fid, entries)
    elif mode == "omod":
        one_omod(sys.argv[2], by_edid, by_fid)
    elif mode == "tags":
        tags(entries)
    elif mode == "findprop":
        find_prop(sys.argv[2].upper() if len(sys.argv) > 2 else "PROJ",
                  by_fid, entries)
    else:
        print(__doc__)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
