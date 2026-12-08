"""Probe the real Starfield record/group header layout.

build_alchemist_bombs.py rebuilds record headers as:

    rec.raw[:8] + pack(size+16) + pack(flags) + rec.raw[12:24]

which yields a 28-byte header if the source header is 24 bytes. Before reusing
any of that logic we need the ground truth, measured against Starfield.esm.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import mmap
import struct
import sys
import zlib
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
MASTER = ROOT / "Data" / "Starfield.esm"
GEN_ESP = ROOT / "Data" / "MadScience_AlchemistBombs.esp"

COMPRESSED = 0x00040000


def hexdump(blob: bytes, base: int = 0) -> str:
    lines = []
    for off in range(0, len(blob), 16):
        chunk = blob[off : off + 16]
        hexpart = " ".join(f"{b:02X}" for b in chunk)
        asc = "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)
        lines.append(f"  {base + off:08X}  {hexpart:<47}  {asc}")
    return "\n".join(lines)


def probe_tes4(mm: mmap.mmap, label: str) -> int:
    """Return the header size implied by the TES4 record."""
    sig = mm[0:4]
    size = struct.unpack_from("<I", mm, 4)[0]
    print(f"\n=== {label}: TES4 ===")
    print(f"  signature      : {sig!r}")
    print(f"  size field @4  : {size} (0x{size:X})")
    print(hexdump(mm[0:48]))

    # Find the first subrecord tag (HEDR) to deduce header length.
    hedr = mm.find(b"HEDR", 0, 128)
    print(f"  HEDR found at  : {hedr}")
    if hedr > 0:
        hedr_len = struct.unpack_from("<H", mm, hedr + 4)[0]
        version, num_records, next_id = struct.unpack_from("<fiI", mm, hedr + 6)
        print(f"  HEDR len       : {hedr_len}")
        print(f"  form version   : {version}")
        print(f"  record count   : {num_records}")
        print(f"  next object id : 0x{next_id:08X}")
    return hedr


def probe_first_grup(mm: mmap.mmap, tes4_total: int) -> None:
    print("\n=== first GRUP ===")
    print(hexdump(mm[tes4_total : tes4_total + 48], tes4_total))
    sig = mm[tes4_total : tes4_total + 4]
    if sig != b"GRUP":
        print(f"  !! expected GRUP at {tes4_total:#x}, got {sig!r}")
        return
    gsize = struct.unpack_from("<I", mm, tes4_total + 4)[0]
    label = mm[tes4_total + 8 : tes4_total + 12]
    gtype = struct.unpack_from("<i", mm, tes4_total + 12)[0]
    print(f"  size   : {gsize}")
    print(f"  label  : {label!r}")
    print(f"  type   : {gtype}")

    # First record inside the group, assuming a 24-byte GRUP header.
    for grup_hdr in (24,):
        rec_off = tes4_total + grup_hdr
        rsig = mm[rec_off : rec_off + 4]
        rsize = struct.unpack_from("<I", mm, rec_off + 4)[0]
        rflags = struct.unpack_from("<I", mm, rec_off + 8)[0]
        rfid = struct.unpack_from("<I", mm, rec_off + 12)[0]
        print(f"\n  -- assuming GRUP header {grup_hdr} bytes --")
        print(f"  record sig  : {rsig!r}")
        print(f"  size field  : {rsize}")
        print(f"  flags       : 0x{rflags:08X} (compressed={bool(rflags & COMPRESSED)})")
        print(f"  formID      : 0x{rfid:08X}")
        print(hexdump(mm[rec_off : rec_off + 64], rec_off))

        # Deduce payload start by locating the first plausible subrecord tag.
        for hdr_len in (20, 24):
            tag = mm[rec_off + hdr_len : rec_off + hdr_len + 4]
            sublen = struct.unpack_from("<H", mm, rec_off + hdr_len + 4)[0]
            ok = tag.isalpha() if tag else False
            print(
                f"    header={hdr_len}: first sub tag={tag!r} len={sublen} "
                f"plausible={ok}"
            )
            # Validate: walking subrecords should exactly consume dataSize.
            if ok and not (rflags & COMPRESSED):
                consumed = walk_subrecords(mm, rec_off + hdr_len, rsize)
                print(f"      walk consumed {consumed} of dataSize {rsize} -> "
                      f"{'MATCH' if consumed == rsize else 'mismatch'}")


def walk_subrecords(mm: mmap.mmap, start: int, data_size: int) -> int:
    """Walk subrecords from start; return bytes consumed (should == data_size)."""
    pos = start
    end = start + data_size
    override = 0
    while pos + 6 <= end:
        tag = mm[pos : pos + 4]
        slen = struct.unpack_from("<H", mm, pos + 4)[0]
        pos += 6
        if tag == b"XXXX":
            override = struct.unpack_from("<I", mm, pos)[0]
            pos += slen
            continue
        if override:
            slen = override
            override = 0
        pos += slen
    return pos - start


def probe_record_layout(path: Path, label: str) -> None:
    with path.open("rb") as fh:
        mm = mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ)
        try:
            hedr = probe_tes4(mm, label)
            # TES4 total length = header + dataSize
            size = struct.unpack_from("<I", mm, 4)[0]
            for hdr_len in (20, 24):
                total = hdr_len + size
                nxt = mm[total : total + 4]
                print(f"  TES4 header {hdr_len} -> next sig at {total:#x}: {nxt!r}"
                      f" {'<-- GRUP' if nxt == b'GRUP' else ''}")
            # Use whichever lands on GRUP
            for hdr_len in (20, 24):
                if mm[hdr_len + size : hdr_len + size + 4] == b"GRUP":
                    probe_first_grup(mm, hdr_len + size)
                    break
        finally:
            mm.close()


def main() -> int:
    probe_record_layout(MASTER, "Starfield.esm")
    if GEN_ESP.is_file():
        probe_record_layout(GEN_ESP, "MadScience_AlchemistBombs.esp (generated)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
