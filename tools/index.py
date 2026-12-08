"""Build and query a cached record index over Starfield plugins.

Starfield.esm holds ~3.8M records across 1.46 GB, so we index once
(signature, formID, editorID, file offset) and cache it, then query fast.

    python index.py build
    python index.py find WEAP laser
    python index.py find AVIF ""
    python index.py show WEAP_Laser_Pistol_Solstice
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import mmap
import pickle
import struct
import sys
import time
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from sfplugin import (  # noqa: E402
    FLAG_COMPRESSED,
    GRUP_HEADER_SIZE,
    HEADER_SIZE,
    Record,
    decompress,
    parse_subs,
)

ROOT = sfpaths.GAME_ROOT
DATA = ROOT / "Data"
CACHE_DIR = Path(__file__).resolve().parent / ".cache"

# Record strings are UTF-8 and routinely contain bytes the Windows console
# codepage cannot represent; never let that abort a dump.
if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")


@dataclass(slots=True)
class Entry:
    sig: str
    form_id: int
    edid: str
    offset: int
    size: int


def _edid_from_payload(payload: bytes) -> str:
    """Cheap EDID read: it is virtually always the first subrecord."""
    if len(payload) >= 6 and payload[0:4] == b"EDID":
        ln = struct.unpack_from("<H", payload, 4)[0]
        return payload[6 : 6 + ln].split(b"\x00", 1)[0].decode("utf-8", "replace")
    for s in parse_subs(payload):
        if s.tag == b"EDID":
            return s.data.split(b"\x00", 1)[0].decode("utf-8", "replace")
    return ""


def build_index(path: Path, *, verbose: bool = True) -> list[Entry]:
    entries: list[Entry] = []
    with path.open("rb") as fh:
        mm = mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ)
        try:
            size = len(mm)
            tes4_size = struct.unpack_from("<I", mm, 4)[0]
            pos = HEADER_SIZE + tes4_size
            t0 = time.perf_counter()
            n = 0
            while pos + 8 <= size:
                sig = bytes(mm[pos : pos + 4])
                if sig == b"GRUP":
                    gsize = struct.unpack_from("<I", mm, pos + 4)[0]
                    if gsize < GRUP_HEADER_SIZE:
                        break
                    pos += GRUP_HEADER_SIZE
                    continue
                data_size, flags, form_id = struct.unpack_from("<III", mm, pos + 4)
                body = bytes(mm[pos + HEADER_SIZE : pos + HEADER_SIZE + data_size])
                try:
                    payload = decompress(flags, body)
                    edid = _edid_from_payload(payload)
                except Exception:  # noqa: BLE001
                    edid = ""
                entries.append(
                    Entry(sig.decode("latin1"), form_id, edid, pos, data_size)
                )
                pos += HEADER_SIZE + data_size
                n += 1
                if verbose and n % 250_000 == 0:
                    print(
                        f"  {n:>9,} records  {pos / size:5.1%}  "
                        f"{time.perf_counter() - t0:5.1f}s",
                        flush=True,
                    )
        finally:
            mm.close()
    return entries


def cache_path(path: Path) -> Path:
    return CACHE_DIR / f"{path.stem}.idx"


CACHE_VERSION = 2


def load_index(path: Path, *, rebuild: bool = False) -> list[Entry]:
    """Load (or build) the record index.

    The cache stores plain tuples rather than Entry instances so it stays
    loadable no matter which module happens to be __main__.
    """
    cp = cache_path(path)
    if cp.is_file() and not rebuild:
        try:
            with cp.open("rb") as fh:
                version, stamp, rows = pickle.load(fh)
            if version == CACHE_VERSION and stamp == path.stat().st_mtime:
                return [Entry(*r) for r in rows]
        except Exception:  # noqa: BLE001 - stale/corrupt cache: just rebuild
            pass
    print(f"indexing {path.name} ...", flush=True)
    t0 = time.perf_counter()
    entries = build_index(path)
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    rows = [(e.sig, e.form_id, e.edid, e.offset, e.size) for e in entries]
    with cp.open("wb") as fh:
        pickle.dump((CACHE_VERSION, path.stat().st_mtime, rows), fh, protocol=5)
    print(
        f"indexed {len(entries):,} records in {time.perf_counter() - t0:.1f}s "
        f"-> {cp.name}",
        flush=True,
    )
    return entries


def read_record(path: Path, entry: Entry) -> Record:
    with path.open("rb") as fh:
        fh.seek(entry.offset)
        blob = fh.read(HEADER_SIZE + entry.size)
    signature = blob[0:4]
    data_size, flags, form_id = struct.unpack_from("<III", blob, 4)
    version = blob[16:24]
    payload = decompress(flags, blob[HEADER_SIZE : HEADER_SIZE + data_size])
    return Record(signature, form_id, flags, version, payload)


# --------------------------------------------------------------------------
# CLI
# --------------------------------------------------------------------------


def cmd_build(argv: list[str]) -> int:
    targets = [DATA / a for a in argv] if argv else [DATA / "Starfield.esm"]
    for t in targets:
        load_index(t, rebuild=True)
    return 0


def cmd_counts(argv: list[str]) -> int:
    src = DATA / (argv[0] if argv else "Starfield.esm")
    entries = load_index(src)
    counts: dict[str, int] = {}
    for e in entries:
        counts[e.sig] = counts.get(e.sig, 0) + 1
    for sig, n in sorted(counts.items(), key=lambda kv: -kv[1]):
        print(f"  {sig}  {n:>8,}")
    return 0


def cmd_find(argv: list[str]) -> int:
    if not argv:
        print("usage: index.py find SIG [substring] [--file X.esm] [--limit N]")
        return 2
    sig = argv[0].upper()
    needle = (argv[1] if len(argv) > 1 else "").lower()
    limit = 60
    src = DATA / "Starfield.esm"
    rest = argv[2:]
    for i, a in enumerate(rest):
        if a == "--file" and i + 1 < len(rest):
            src = DATA / rest[i + 1]
        if a == "--limit" and i + 1 < len(rest):
            limit = int(rest[i + 1])
    entries = load_index(src)
    hits = [
        e
        for e in entries
        if (sig == "*" or e.sig == sig) and (not needle or needle in e.edid.lower())
    ]
    print(f"{len(hits)} match(es) for {sig} ~ {needle!r} in {src.name}")
    for e in hits[:limit]:
        print(f"  {e.sig}  {e.form_id:08X}  {e.edid}")
    if len(hits) > limit:
        print(f"  ... {len(hits) - limit} more")
    return 0


def cmd_show(argv: list[str]) -> int:
    if not argv:
        print("usage: index.py show EDITORID [--file X.esm]")
        return 2
    want = argv[0].lower()
    src = DATA / "Starfield.esm"
    for i, a in enumerate(argv):
        if a == "--file" and i + 1 < len(argv):
            src = DATA / argv[i + 1]
    entries = load_index(src)
    for e in entries:
        if e.edid.lower() == want:
            rec = read_record(src, e)
            print(f"{rec.sig}  {rec.form_id:08X}  {rec.editor_id}   "
                  f"(flags 0x{rec.flags:08X}, {len(rec.payload)} bytes)")
            for s in rec.subs:
                data = s.data
                preview: str
                if s.tag in (b"EDID", b"FULL", b"DESC", b"MODL", b"ANAM"):
                    preview = data.split(b"\x00", 1)[0].decode("utf-8", "replace")
                elif len(data) == 4:
                    preview = (
                        f"u32={struct.unpack('<I', data)[0]} "
                        f"f32={struct.unpack('<f', data)[0]:.4g}"
                    )
                else:
                    preview = data[:48].hex(" ")
                    if len(data) > 48:
                        preview += " ..."
                print(f"    {s.tag.decode('latin1')} [{len(data):>5}]  {preview}")
            return 0
    print(f"not found: {argv[0]}")
    return 1


def cmd_resolve(argv: list[str]) -> int:
    """Look up records by FormID (hex), e.g. `resolve 002B558A 002B4B10`."""
    src = DATA / "Starfield.esm"
    ids: list[int] = []
    for i, a in enumerate(argv):
        if a == "--file" and i + 1 < len(argv):
            src = DATA / argv[i + 1]
        elif not a.startswith("--") and argv[i - 1 : i] != ["--file"]:
            try:
                ids.append(int(a, 16))
            except ValueError:
                pass
    entries = load_index(src)
    by_fid = {e.form_id: e for e in entries}
    for fid in ids:
        e = by_fid.get(fid)
        if e:
            print(f"  {fid:08X}  {e.sig}  {e.edid}")
        else:
            print(f"  {fid:08X}  <not found in {src.name}>")
    return 0


def cmd_links(argv: list[str]) -> int:
    """Show a record's subrecord, decoded as FormID lists where plausible."""
    if not argv:
        print("usage: index.py links EDITORID SUBTAG")
        return 2
    want, tag = argv[0].lower(), argv[1].encode() if len(argv) > 1 else None
    src = DATA / "Starfield.esm"
    entries = load_index(src)
    by_fid = {e.form_id: e for e in entries}
    for e in entries:
        if e.edid.lower() != want:
            continue
        rec = read_record(src, e)
        for s in rec.subs:
            if tag and s.tag != tag:
                continue
            print(f"  {s.tag.decode('latin1')} [{len(s.data)}]")
            for off in range(0, len(s.data) - 3, 4):
                fid = struct.unpack_from("<I", s.data, off)[0]
                hit = by_fid.get(fid)
                if hit and fid > 0xFF:
                    print(f"      +{off:<4} {fid:08X}  {hit.sig}  {hit.edid}")
        return 0
    print(f"not found: {argv[0]}")
    return 1


COMMANDS = {
    "build": cmd_build,
    "counts": cmd_counts,
    "find": cmd_find,
    "show": cmd_show,
    "resolve": cmd_resolve,
    "links": cmd_links,
}


def main(argv: list[str]) -> int:
    if not argv or argv[0] not in COMMANDS:
        print(__doc__)
        print("commands:", ", ".join(COMMANDS))
        return 2
    return COMMANDS[argv[0]](argv[1:])


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
