"""Write General (GNRL) BA2 archives with vanilla Starfield's per-file-type compression.

User rule (2026-12-08): use the same compression tags vanilla uses. Measured from every vanilla GNRL archive
(Starfield - *.ba2, Constellation, ShatteredSpace): a file type is zlib-compressed only when vanilla compresses most
files of that type; types vanilla stores raw (audio .wem/.bnk, face animation .ffx*, particles .psfx, interface
.swf/.gfx/.png, strings, .json, scripts .pex, terrain .btd, ...) are stored raw. Unknown types are stored raw (safe
side). As in vanilla, a file that would not get smaller is stored raw too.

Format (matches vanilla, checked against Starfield - Animations.ba2): "BTDX", version 2, "GNRL", file count, name
table offset; 8 bytes (1, 0); one 36-byte record per file (BSCRC32 of the stem, 4-byte extension, BSCRC32 of the
directory, flags 0x00100100, data offset, packed size or 0, unpacked size, 0xBAADF00D); file data in record order;
name table (u16 length + name) at the end.

    python -B ArcaneConduit/tools/ba2_pack.py repack <in.ba2> <out.ba2>     # re-tag an existing archive
    python -B ArcaneConduit/tools/ba2_pack.py check <file.ba2>              # report types vs the policy
Library: repack(path_in, path_out), write(entries, path_out), read(path) -> [(name, bytes)].
"""
from __future__ import annotations

import struct
import sys
import zlib
from pathlib import Path

BS = "\\"
# Types vanilla compresses (>= half of its files compressed). Everything else is stored raw.
COMPRESS = {
    "nif", "mesh", "mat", "rig", "af", "afx", "agx", "txt", "dat", "lod", "biom", "ma", "xtbl", "dds",
    "bgsdb", "blob",
}
ZLIB_LEVEL = 6


def _table() -> list[int]:
    t = []
    for n in range(256):
        c = n
        for _ in range(8):
            c = (c >> 1) ^ 0xEDB88320 if c & 1 else c >> 1
        t.append(c)
    return t


_T = _table()


def bscrc(s: str) -> int:
    c = 0
    for ch in s.encode("latin1"):
        c = _T[(c ^ ch) & 0xFF] ^ (c >> 8)
    return c


def ext_of(name: str) -> str:
    base = name.replace("/", BS).rsplit(BS, 1)[-1]
    return base.rsplit(".", 1)[-1].lower() if "." in base else ""


def read(path: Path) -> list[tuple[str, bytes]]:
    b = Path(path).read_bytes()
    magic, ver, typ, n, nto = struct.unpack_from("<4sI4sIQ", b)
    if magic != b"BTDX" or typ != b"GNRL":
        raise ValueError(f"{path}: not a General BA2")
    rec0 = 24 + (8 if ver == 2 else 12 if ver == 3 else 0)
    names, o = [], nto
    for _ in range(n):
        (ln,) = struct.unpack_from("<H", b, o)
        names.append(b[o + 2:o + 2 + ln].decode("latin1"))
        o += 2 + ln
    out = []
    for i, name in enumerate(names):
        _nh, _e, _dh, _fl, off, ps, us, _al = struct.unpack_from("<I4sIIQIII", b, rec0 + 36 * i)
        data = b[off:off + (ps or us)]
        out.append((name, zlib.decompress(data) if ps else bytes(data)))
    return out


def write(entries: list[tuple[str, bytes]], path: Path) -> dict:
    n = len(entries)
    recs, blobs, stats = [], [], {"files": n, "compressed": 0, "raw": 0}
    offset = 32 + 36 * n
    for name, data in entries:
        low = name.lower().replace("/", BS)
        d, _, fn = low.rpartition(BS)
        stem, _, ext = fn.rpartition(".")
        if not _:
            stem, ext = fn, ""
        packed = 0
        blob = data
        if ext in COMPRESS and data:
            z = zlib.compress(data, ZLIB_LEVEL)
            if len(z) < len(data):
                blob, packed = z, len(z)
        stats["compressed" if packed else "raw"] += 1
        recs.append(struct.pack("<I4sIIQIII", bscrc(stem), ext.encode("latin1")[:4].ljust(4, b"\0"), bscrc(d),
                                0x00100100, offset, packed, len(data), 0xBAADF00D))
        blobs.append(blob)
        offset += len(blob)
    names = b"".join(struct.pack("<H", len(nm.encode("latin1"))) + nm.encode("latin1") for nm, _ in entries)
    header = struct.pack("<4sI4sIQ", b"BTDX", 2, b"GNRL", n, offset) + struct.pack("<II", 1, 0)
    path = Path(path)
    tmp = path.with_suffix(path.suffix + ".tmp")
    with open(tmp, "wb") as f:
        f.write(header)
        f.writelines(recs)
        f.writelines(blobs)
        f.write(names)
    tmp.replace(path)
    # verify: same names, same bytes, same order
    back = read(path)
    if [nm for nm, _ in back] != [nm for nm, _ in entries] or any(a != b for (_, a), (_, b) in zip(back, entries)):
        raise RuntimeError(f"{path}: read-back mismatch")
    return stats


def repack(src: Path, dst: Path) -> dict:
    return write(read(src), dst)


def check(path: Path) -> list[str]:
    b = Path(path).read_bytes()
    _m, ver, _t, n, nto = struct.unpack_from("<4sI4sIQ", b)
    rec0 = 24 + (8 if ver == 2 else 12 if ver == 3 else 0)
    o, bad = nto, []
    for i in range(n):
        (ln,) = struct.unpack_from("<H", b, o)
        name = b[o + 2:o + 2 + ln].decode("latin1")
        o += 2 + ln
        ps = struct.unpack_from("<I", b, rec0 + 36 * i + 24)[0]
        if ps and ext_of(name) not in COMPRESS:
            bad.append(f"compressed but vanilla stores raw: {name}")
    return bad


def main(argv: list[str]) -> int:
    if len(argv) == 3 and argv[0] == "repack":
        print(argv[2], repack(Path(argv[1]), Path(argv[2])))
        return 0
    if len(argv) == 2 and argv[0] == "check":
        bad = check(Path(argv[1]))
        print("\n".join(bad) or "ok: matches vanilla's compression policy")
        return 1 if bad else 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
