"""Starfield (Creation Engine 2) plugin reader/writer.

Since 2026-12-04 the reading, the subrecord coding, the compression and the validator of this
module are PluginForge's (PluginForge/pforge/container.py and validate.py), whose facts are measured
on the game's own files (PluginForge/docs/provenance/container.md). The notes below are this
module's history: they were first written down from the Creation Kit's error texts, the TES4 of
shipped masters and xEdit. The group builders further down (build_group, pack_world,
pack_interiors, build_tes4) are still this module's own code; every file they produce is read,
mended, validated and written again by PluginForge (pforge_gate.py).

  * Record header is 24 bytes:
        0  signature          char[4]
        4  dataSize           uint32   -- EXCLUDES the 24-byte header
        8  flags              uint32
       12  formID             uint32
       16  VCS1               uint32   -- version-control stamp
       20  formVersion        uint16   -- 581 on Starfield.esm, 582 on current CK
       22  VCS2               uint16
  * GRUP header is 24 bytes:
        0  'GRUP'
        4  groupSize          uint32   -- INCLUDES the 24-byte header
        8  label              4 bytes  -- signature (type 0) or FormID / packed coords
       12  groupType          int32    -- 0..10, same as Skyrim/FO4
       16  stamp / unknown    8 bytes  -- usually zero on Starfield.esm
  * Subrecord: tag char[4] + length uint16 + data. A tag of 'XXXX' carries a
    uint32 override length that applies to the *next* subrecord, whose own
    uint16 length field then reads 0.
  * Record flag 0x00040000 marks the payload zlib-compressed, prefixed with a
    uint32 decompressed size. CK: "TESFile Error inflating ZLib stream."
  * TES4 flag 0x80 Localized: FULL/DESC are uint32 string-table IDs, not text.
    CK: "Delocalized files must have 4-byte indices into the string table."
    A plugin we author is *not* localized -- cloned FULL/DESC must be inlined.
  * Starfield TES4 lists MAST alone. There is no per-master DATA/INTV chunk
    (that is Skyrim/FO4). CK plugins also write INCC (interior cell count,
    even when 0) and usually BNAM (Perforce branch, "Main" / "Dev_Main").
  * Small (0x100) plugins use FormID prefix 0xFE and 12-bit object IDs.
    Medium (0x400) plugins use prefix 0xFD and 16-bit object IDs.
    CK labels these "Master File (Light)" and "Master File (Mid)".

Note: this deliberately does NOT reuse the size arithmetic in
XEditAssist/tools/build_alchemist_bombs.py, which writes dataSize as
`len(payload) + 16` and rebuilds headers to 28 bytes. Both are wrong; see
validate_plugin() for the check that catches it.

CK-load semantic floors (validate_ck_load_safety): a plugin can walk clean
and still crash Creation Kit. 2026-09-05 CKPE dump showed PROJ.PROD of exactly
81 bytes (Layout prefix, no muzzle-flash trailer) causing
``BasicStream:: Read past end`` on Arc_Proj_MyconidraThorn.
"""
from __future__ import annotations

import mmap
import struct
import zlib
from collections import defaultdict
from collections.abc import Iterable, Sequence
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterator

HEADER_SIZE = 24
GRUP_HEADER_SIZE = 24

# HEDR.version is a float32; every measured plugin stores 0.96.
HEDR_VERSION = 0.96

# uint16 at record header +20. Starfield.esm is 581; Shattered Space, SFBGS003
# and the Unofficial Patch (current CK saves) are 582. 576 is an older CK.
HEADER_FORM_VERSION = 582

# Object IDs below this are hardcoded engine forms (player, etc.).
HARDCODED_OBJECT_LIMIT = 0x800

# Record flags (TwbMainRecordStructFlags / TESForm::FormFlags).
FLAG_MASTER = 0x00000001          # TES4: ESM
FLAG_DELETED = 0x00000020
FLAG_LOCALIZED = 0x00000080       # TES4: strings live in .STRINGS
FLAG_SMALL = 0x00000100           # TES4: light plugin (CK "Master File (Light)")
FLAG_UPDATE = 0x00000200          # TES4: update master (Starfield)
FLAG_MEDIUM = 0x00000400          # TES4: mid plugin (CK "Master File (Mid)")
FLAG_BLUEPRINT = 0x00000800       # TES4: ship blueprint
FLAG_PERSISTENT = 0x00000400      # records (CELL/REFR): persistent
FLAG_DISABLED = 0x00000800
FLAG_COMPRESSED = 0x00040000

# TES4-only aliases so callers do not have to remember the overlap with
# persistent/medium (bit 10 is TES4-Medium *or* record-Persistent).
TES4_FLAG_MASTER = FLAG_MASTER
TES4_FLAG_OPTIMIZED = 0x00000010
TES4_FLAG_LOCALIZED = FLAG_LOCALIZED
TES4_FLAG_SMALL = FLAG_SMALL
TES4_FLAG_UPDATE = FLAG_UPDATE
TES4_FLAG_MEDIUM = FLAG_MEDIUM
TES4_FLAG_BLUEPRINT = FLAG_BLUEPRINT

# GRUP types -- confirmed 0..10 only in Starfield.esm (101,341 groups).
GROUP_TOP = 0
GROUP_WORLD_CHILDREN = 1
GROUP_INTERIOR_CELL_BLOCK = 2
GROUP_INTERIOR_CELL_SUBBLOCK = 3
GROUP_EXTERIOR_CELL_BLOCK = 4
GROUP_EXTERIOR_CELL_SUBBLOCK = 5
GROUP_CELL_CHILDREN = 6
GROUP_TOPIC_CHILDREN = 7
GROUP_CELL_PERSISTENT = 8
GROUP_CELL_TEMPORARY = 9
GROUP_CELL_VISIBLE_DISTANT = 10

GROUP_TYPE_NAMES = {
    GROUP_TOP: "Top",
    GROUP_WORLD_CHILDREN: "World Children",
    GROUP_INTERIOR_CELL_BLOCK: "Interior Cell Block",
    GROUP_INTERIOR_CELL_SUBBLOCK: "Interior Cell Sub-Block",
    GROUP_EXTERIOR_CELL_BLOCK: "Exterior Cell Block",
    GROUP_EXTERIOR_CELL_SUBBLOCK: "Exterior Cell Sub-Block",
    GROUP_CELL_CHILDREN: "Cell Children",
    GROUP_TOPIC_CHILDREN: "Topic Children",
    GROUP_CELL_PERSISTENT: "Cell Persistent Children",
    GROUP_CELL_TEMPORARY: "Cell Temporary Children",
    GROUP_CELL_VISIBLE_DISTANT: "Cell Visible Distant Children",
}

# On-disk prefix when the TES4 Small / Medium flag is set.
SMALL_FILE_PREFIX = 0xFE
MEDIUM_FILE_PREFIX = 0xFD
SMALL_OBJECT_MASK = 0xFFF
MEDIUM_OBJECT_MASK = 0xFFFF

# Localized plugins store these as uint32 string-table IDs. DNAM is *not*
# universally an lstring (AACT uses it as notes).
LSTRING_TAGS = (b"FULL", b"DESC")


class PluginError(Exception):
    pass


def pack_version(*, vcs1: int = 0, form_version: int = HEADER_FORM_VERSION, vcs2: int = 0) -> bytes:
    """The trailing 8 bytes of a record/TES4 header."""
    return struct.pack("<IHH", vcs1, form_version, vcs2)


def unpack_version(blob: bytes) -> tuple[int, int, int]:
    """Return (VCS1, formVersion, VCS2) from an 8-byte header tail."""
    if len(blob) < 8:
        return 0, 0, 0
    return struct.unpack_from("<IHH", blob, 0)


def tes4_flags(
    *,
    is_esm: bool = True,
    localized: bool = False,
    small: bool = False,
    medium: bool = False,
    blueprint: bool = False,
    update: bool = False,
    optimized: bool = False,
) -> int:
    flags = 0
    if is_esm:
        flags |= TES4_FLAG_MASTER
    if optimized:
        flags |= TES4_FLAG_OPTIMIZED
    if localized:
        flags |= TES4_FLAG_LOCALIZED
    if small:
        flags |= TES4_FLAG_SMALL
    if update:
        flags |= TES4_FLAG_UPDATE
    if medium:
        flags |= TES4_FLAG_MEDIUM
    if blueprint:
        flags |= TES4_FLAG_BLUEPRINT
    return flags


def local_form_id(
    master_count: int,
    object_id: int,
    *,
    small: bool = False,
    medium: bool = False,
) -> int:
    """FormID for a record this plugin defines.

    Full files use (master_count << 24) | object_id, matching a plugin that
    lists `master_count` masters. Small/medium files use the FE/FD prefixes
    CK writes, with 12-bit / 16-bit object IDs.
    """
    if small and medium:
        raise PluginError("a plugin cannot be both small and medium")
    if small:
        return (SMALL_FILE_PREFIX << 24) | (object_id & SMALL_OBJECT_MASK)
    if medium:
        return (MEDIUM_FILE_PREFIX << 24) | (object_id & MEDIUM_OBJECT_MASK)
    return (master_count << 24) | (object_id & 0xFFFFFF)


def zstring(text: str) -> bytes:
    return text.encode("utf-8") + b"\x00"


def read_zstring(data: bytes) -> str:
    return data.split(b"\x00", 1)[0].decode("utf-8", "replace")


def is_lstring(data: bytes) -> bool:
    """True when a FULL/DESC looks like a localized string-table ID."""
    return len(data) == 4


def _pforge():
    """PluginForge's container module (PluginForge/pforge/container.py): the reader, writer and validator
    this module now rests on. Its facts are measured on the game's own files (PluginForge/docs/provenance/container.md)."""
    import sys
    forge = str(next(p for p in Path(__file__).resolve().parents if (p / "pforge_gate.py").is_file()) / "PluginForge")
    if forge not in sys.path:
        sys.path.insert(0, forge)
    from pforge import container
    return container


def decompress(flags: int, payload: bytes) -> bytes:
    if not (flags & FLAG_COMPRESSED):
        return payload
    if len(payload) < 4:
        raise PluginError("compressed payload shorter than its size prefix")
    return zlib.decompress(payload[4:])


def compress(payload: bytes) -> bytes:
    return struct.pack("<I", len(payload)) + zlib.compress(payload, _pforge().ZLIB_LEVEL)


@dataclass(slots=True)
class Sub:
    """A single subrecord."""

    tag: bytes
    data: bytes

    def encode(self) -> bytes:
        c = _pforge()
        return c.encode_subs([c.Sub(self.tag, self.data)])


def parse_subs(payload: bytes) -> list[Sub]:
    """A record payload as an ordered subrecord list (PluginForge's parser; oversized subrecords included)."""
    return [Sub(x.tag, x.data) for x in _pforge().parse_subs(payload)]


def encode_subs(subs: list[Sub]) -> bytes:
    c = _pforge()
    return c.encode_subs([c.Sub(x.tag, x.data) for x in subs])


@dataclass(slots=True)
class Record:
    signature: bytes
    form_id: int
    flags: int
    version: bytes  # the trailing 8 header bytes (VCS1 + formVersion + VCS2)
    payload: bytes  # always decompressed

    _subs: list[Sub] | None = field(default=None, repr=False)
    # Compressed body as read from disk, and the payload it decompressed to.
    # An unchanged compressed record is written back with these exact bytes:
    # recompressing gives a different (if equivalent) zlib stream, so an
    # untouched plugin would not round-trip byte for byte.
    _raw: bytes | None = field(default=None, repr=False)
    _raw_payload: bytes | None = field(default=None, repr=False)

    @property
    def vcs1(self) -> int:
        return unpack_version(self.version)[0]

    @property
    def form_version(self) -> int:
        return unpack_version(self.version)[1]

    @property
    def vcs2(self) -> int:
        return unpack_version(self.version)[2]

    @property
    def compressed(self) -> bool:
        return bool(self.flags & FLAG_COMPRESSED)

    @property
    def subs(self) -> list[Sub]:
        if self._subs is None:
            self._subs = parse_subs(self.payload)
        return self._subs

    def sub(self, tag: bytes) -> bytes | None:
        for s in self.subs:
            if s.tag == tag:
                return s.data
        return None

    def set_sub(self, tag: bytes, data: bytes) -> None:
        for s in self.subs:
            if s.tag == tag:
                s.data = data
                self.payload = encode_subs(self.subs)
                return
        self.subs.append(Sub(tag, data))
        self.payload = encode_subs(self.subs)

    def sync(self) -> None:
        """Re-encode payload from the (possibly mutated) subrecord list."""
        if self._subs is not None:
            self.payload = encode_subs(self._subs)

    @property
    def editor_id(self) -> str:
        raw = self.sub(b"EDID")
        if not raw:
            return ""
        return read_zstring(raw)

    @property
    def sig(self) -> str:
        return self.signature.decode("latin1")

    def encode(self, *, keep_compressed: bool = False) -> bytes:
        self.sync()
        body = self.payload
        flags = self.flags
        if keep_compressed and (flags & FLAG_COMPRESSED):
            if self._raw is not None and self.payload == self._raw_payload:
                body = self._raw
            else:
                body = compress(self.payload)
        else:
            flags &= ~FLAG_COMPRESSED
        version = self.version if len(self.version) == 8 else pack_version()
        return (
            self.signature
            + struct.pack("<I", len(body))
            + struct.pack("<I", flags)
            + struct.pack("<I", self.form_id)
            + version
            + body
        )


def encode_written(rec: Record) -> bytes:
    """Serialize a record for a plugin file.

    Vanilla SFTR grids are zlib-compressed (flag 0x00040000). Authored
    trees keep that; clones stay decompressed so they remain editable.
    """
    if rec.signature == b"SFTR" and (rec.flags & FLAG_COMPRESSED):
        return rec.encode(keep_compressed=True)
    return rec.encode()


def new_record(
    signature: bytes,
    form_id: int,
    payload: bytes,
    *,
    flags: int = 0,
    form_version: int = HEADER_FORM_VERSION,
    vcs1: int = 0,
    vcs2: int = 0,
) -> Record:
    """A record that was not cloned from a donor, so it needs a fresh header."""
    return Record(
        signature,
        form_id,
        flags,
        pack_version(vcs1=vcs1, form_version=form_version, vcs2=vcs2),
        payload,
    )


def _read_record(buf, off: int) -> tuple[Record, int]:
    signature = bytes(buf[off : off + 4])
    data_size, flags, form_id = struct.unpack_from("<III", buf, off + 4)
    version = bytes(buf[off + 16 : off + 24])
    raw = bytes(buf[off + HEADER_SIZE : off + HEADER_SIZE + data_size])
    payload = decompress(flags, raw)
    rec = Record(signature, form_id, flags, version, payload)
    if flags & FLAG_COMPRESSED:
        rec._raw, rec._raw_payload = raw, payload
    return rec, off + HEADER_SIZE + data_size


def iter_records(path: Path, signatures: set[bytes] | None = None) -> Iterator[Record]:
    """Stream every record in a plugin, descending through all GRUPs."""
    with path.open("rb") as fh:
        mm = mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ)
        try:
            size = len(mm)
            # TES4
            if bytes(mm[0:4]) != b"TES4":
                raise PluginError(f"{path.name}: missing TES4 header")
            tes4_size = struct.unpack_from("<I", mm, 4)[0]
            pos = HEADER_SIZE + tes4_size

            stack: list[int] = []  # end offsets of open groups
            while pos + 8 <= size:
                while stack and pos >= stack[-1]:
                    stack.pop()
                sig = bytes(mm[pos : pos + 4])
                if sig == b"GRUP":
                    gsize = struct.unpack_from("<I", mm, pos + 4)[0]
                    if gsize < GRUP_HEADER_SIZE:
                        raise PluginError(f"{path.name}: bad GRUP size {gsize} at {pos:#x}")
                    stack.append(pos + gsize)
                    pos += GRUP_HEADER_SIZE
                    continue
                data_size = struct.unpack_from("<I", mm, pos + 4)[0]
                if signatures is None or sig in signatures:
                    rec, pos = _read_record(mm, pos)
                    yield rec
                else:
                    pos += HEADER_SIZE + data_size
        finally:
            mm.close()


# --------------------------------------------------------------------------
# TES4
# --------------------------------------------------------------------------


@dataclass(slots=True)
class Tes4:
    flags: int
    form_version: int
    vcs1: int
    vcs2: int
    hedr_version: float
    record_count: int
    next_object_id: int
    author: str
    description: str
    masters: list[str]
    interior_cell_count: int | None
    branch: str
    overridden_forms: list[int]
    extra: list[Sub]  # TNAM, CHGL, leftover DATA, ...

    @property
    def localized(self) -> bool:
        return bool(self.flags & TES4_FLAG_LOCALIZED)

    @property
    def is_esm(self) -> bool:
        return bool(self.flags & TES4_FLAG_MASTER)

    @property
    def small(self) -> bool:
        return bool(self.flags & TES4_FLAG_SMALL)

    @property
    def medium(self) -> bool:
        return bool(self.flags & TES4_FLAG_MEDIUM)


def parse_tes4(payload: bytes, *, flags: int = 0, version: bytes = b"") -> Tes4:
    vcs1, form_ver, vcs2 = unpack_version(version) if version else (0, 0, 0)
    hedr_version = HEDR_VERSION
    record_count = 0
    next_object_id = HARDCODED_OBJECT_LIMIT
    author = ""
    description = ""
    masters: list[str] = []
    interior_cell_count: int | None = None
    branch = ""
    overridden_forms: list[int] = []
    extra: list[Sub] = []
    for s in parse_subs(payload):
        if s.tag == b"HEDR" and len(s.data) >= 12:
            hedr_version, record_count, next_object_id = struct.unpack_from("<fiI", s.data, 0)
        elif s.tag == b"CNAM":
            author = read_zstring(s.data)
        elif s.tag == b"SNAM":
            description = read_zstring(s.data)
        elif s.tag == b"MAST":
            masters.append(read_zstring(s.data))
        elif s.tag == b"DATA":
            extra.append(s)
        elif s.tag == b"ONAM":
            overridden_forms = [
                struct.unpack_from("<I", s.data, i)[0] for i in range(0, len(s.data) - 3, 4)
            ]
        elif s.tag == b"BNAM":
            branch = read_zstring(s.data)
        elif s.tag == b"INCC" and len(s.data) >= 4:
            interior_cell_count = struct.unpack_from("<I", s.data, 0)[0]
        else:
            extra.append(s)
    return Tes4(
        flags=flags,
        form_version=form_ver,
        vcs1=vcs1,
        vcs2=vcs2,
        hedr_version=hedr_version,
        record_count=record_count,
        next_object_id=next_object_id,
        author=author,
        description=description,
        masters=masters,
        interior_cell_count=interior_cell_count,
        branch=branch,
        overridden_forms=overridden_forms,
        extra=extra,
    )


def read_tes4(path: Path) -> Tes4:
    with path.open("rb") as fh:
        header = fh.read(HEADER_SIZE)
        if header[:4] != b"TES4":
            raise PluginError(f"{path.name}: missing TES4 signature")
        data_size, flags = struct.unpack_from("<II", header, 4)
        version = header[16:24]
        payload = fh.read(data_size)
    return parse_tes4(payload, flags=flags, version=version)


# --------------------------------------------------------------------------
# validation
# --------------------------------------------------------------------------


def validate_plugin(path: Path, *, max_errors: int = 20) -> list[str]:
    """Problems of a plugin file, as PluginForge's validator finds them (PluginForge/pforge/validate.py).

    The first line is a summary in square brackets, as it always was; the rest are the errors."""
    import sys
    c = _pforge()
    from pforge.validate import validate
    errors, _warnings = validate(path)
    n_grp = n_rec = 0
    with Path(path).open("rb") as fh:
        size = fh.seek(0, 2)
        if size:
            mm = mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ)
            try:
                for item in c.walk(mm):
                    if item[0] == "G":
                        n_grp += 1
                    elif item[2] != b"TES4":
                        n_rec += 1
            except Exception:
                pass
            finally:
                mm.close()
    del sys
    return [f"[walked {n_grp} groups, {n_rec} records, {size} bytes]"] + list(errors[:max_errors])


PROD_CK_PREFIX = 81
PROD_CK_MIN = 114


def validate_ck_load_safety(path: Path, *, max_errors: int = 40) -> list[str]:
    """Projectiles whose PROD is shorter than any the game has.

    Every PROJ of the game's own files has a PROD of at least 114 bytes (114, 121, 125 or 127 in
    PluginForge's survey): the 81 fixed bytes and a tail of texts. A bare 81-byte PROD has no tail.
    (The check was first added after such a record crashed an editor; it now rests on the measurement.)
    """
    errors: list[str] = []
    for rec in iter_records(path, {b"PROJ"}):
        if len(errors) >= max_errors:
            break
        edid = rec.editor_id or f"{rec.form_id:08X}"
        try:
            payload = rec.payload
        except Exception as exc:  # noqa: BLE001
            errors.append(f"PROJ {edid}: cannot read payload ({exc})")
            continue
        prod = None
        for sub in parse_subs(payload):
            if sub.tag == b"PROD":
                prod = sub.data
                break
        if prod is None:
            errors.append(f"PROJ {edid}: missing PROD (CK cannot load projectile)")
            continue
        if len(prod) < PROD_CK_MIN:
            errors.append(
                f"PROJ {edid}: PROD is {len(prod)} bytes "
                f"(CK needs >= {PROD_CK_MIN}; {PROD_CK_PREFIX}-byte prefix "
                f"alone causes BasicStream:: Read past end)"
            )
    if not errors:
        return [f"[ck-load-safety OK: all PROJ.PROD >= {PROD_CK_MIN} bytes]"]
    return errors


def _plausible_sig(sig: bytes) -> bool:
    """Record signatures are 4 chars of A-Z, 0-9 or '_' (e.g. NPC_, PACK, REFR)."""
    if len(sig) != 4:
        return False
    return all(0x41 <= b <= 0x5A or 0x30 <= b <= 0x39 or b == 0x5F for b in sig)


def _walk_subs(buf, start: int, data_size: int) -> int:
    """Walk subrecords; return bytes consumed. XXXX-aware.

    A malformed record can make a subrecord claim a length that runs past the
    stated dataSize; we stop there and report the overshoot rather than looping.
    """
    pos = start
    end = start + data_size
    override: int | None = None
    while pos + 6 <= end:
        tag = bytes(buf[pos : pos + 4])
        slen = struct.unpack_from("<H", buf, pos + 4)[0]
        pos += 6
        if tag == b"XXXX":
            override = struct.unpack_from("<I", buf, pos)[0]
            pos += slen
            continue
        if override is not None:
            slen = override
            override = None
        pos += slen
        if pos > end:
            break
    return pos - start


# --------------------------------------------------------------------------
# writing
# --------------------------------------------------------------------------


def build_tes4(
    *,
    masters: list[str],
    record_count: int,
    next_object_id: int,
    author: str = "",
    description: str = "",
    is_esm: bool = True,
    form_version: float = HEDR_VERSION,
    header_form_version: int = HEADER_FORM_VERSION,
    localized: bool = False,
    small: bool = False,
    medium: bool = False,
    blueprint: bool = False,
    interior_cell_count: int = 0,
    branch: str = "Main",
    overridden_forms: list[int] | None = None,
) -> bytes:
    """Write a TES4 header that matches current Creation Kit output.

    `form_version` is the HEDR float (0.96). `header_form_version` is the
    uint16 at byte 20 of the record header (582 on current CK).
    """
    if small and medium:
        raise PluginError("a plugin cannot be both small and medium")
    subs: list[Sub] = [
        Sub(b"HEDR", struct.pack("<fiI", form_version, record_count, next_object_id))
    ]
    if author:
        subs.append(Sub(b"CNAM", zstring(author)))
    if description:
        subs.append(Sub(b"SNAM", zstring(description)))
    for m in masters:
        # Starfield: MAST alone. Skyrim/FO4 appended DATA (file size); CK does
        # not, and neither do Starfield.esm / ShatteredSpace.esm / poisons.esm.
        subs.append(Sub(b"MAST", zstring(m)))
    if overridden_forms:
        packed = b"".join(struct.pack("<I", fid) for fid in overridden_forms)
        subs.append(Sub(b"ONAM", packed))
    if branch:
        subs.append(Sub(b"BNAM", zstring(branch)))
    # CK writes INCC even when it is 0 (Constellation.esm, OldMars.esm).
    subs.append(Sub(b"INCC", struct.pack("<I", interior_cell_count)))
    body = encode_subs(subs)
    flags = tes4_flags(
        is_esm=is_esm,
        localized=localized,
        small=small,
        medium=medium,
        blueprint=blueprint,
    )
    return (
        b"TES4"
        + struct.pack("<I", len(body))
        + struct.pack("<I", flags)
        + struct.pack("<I", 0)
        + pack_version(form_version=header_form_version)
        + body
    )


def write_flat_plugin(
    path: Path,
    *,
    masters: list[str],
    records: Sequence[Record],
    author: str = "",
    description: str = "",
    next_object_id: int,
    is_esm: bool = False,
    small: bool = False,
    medium: bool = False,
    group_order: Sequence[str] | None = None,
    interior_cell_count: int = 0,
) -> int:
    """TES4 + one top-level GRUP per signature.

    Headers are the CK-measured layout in this module — never the old bombs
    writer (`len(payload)+16`, 28-byte headers, GRUP size +20, TES4 576
    without INCC/BNAM). Record dataSize excludes the 24-byte header; GRUP
    groupSize includes it; HEDR record_count is len(records)+1 for TES4.
    """
    if small:
        limit = SMALL_OBJECT_MASK
        prefix = SMALL_FILE_PREFIX
        kind = "small"
    elif medium:
        limit = MEDIUM_OBJECT_MASK
        prefix = MEDIUM_FILE_PREFIX
        kind = "medium"
    else:
        limit = prefix = kind = None
    if kind is not None:
        for rec in records:
            oid = rec.form_id & 0xFFFFFF
            got = rec.form_id >> 24
            if got != prefix or oid > limit:
                raise PluginError(
                    f"{kind} plugin record {rec.form_id:08X} must use prefix "
                    f"{prefix:02X} and a {limit.bit_length()}-bit object ID"
                )
    groups: dict[str, list[Record]] = {}
    for rec in records:
        groups.setdefault(rec.sig, []).append(rec)
    order = list(group_order or ())
    order += [sig for sig in groups if sig not in order]
    body = b""
    for sig in order:
        recs = groups.get(sig)
        if recs:
            body += build_group(
                sig.encode("latin1"), b"".join(r.encode() for r in recs)
            )
    tes4 = build_tes4(
        masters=masters,
        record_count=len(records) + 1,
        next_object_id=next_object_id,
        author=author,
        description=description,
        is_esm=is_esm,
        small=small,
        medium=medium,
        interior_cell_count=interior_cell_count,
    )
    blob = tes4 + body
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(blob)
    _pforge_finish(path)
    return path.stat().st_size


def _pforge_finish(path: Path) -> None:
    """PluginForge mends, checks and rewrites the file just written (<game>/pforge_gate.py)."""
    import sys
    root = str(next(p for p in Path(__file__).resolve().parents if (p / "pforge_gate.py").is_file()))
    if root not in sys.path:
        sys.path.append(root)
    from pforge_gate import finish
    finish(path)


def build_group(
    label: bytes | int,
    body: bytes,
    *,
    group_type: int = GROUP_TOP,
    stamp: int = 0,
    unknown: int = 0,
) -> bytes:
    """A GRUP. groupSize INCLUDES this 24-byte header.

    Top-level groups pass a 4-byte record signature. Nested groups (CELL/WRLD/
    DIAL children) pass a FormID or packed coordinates as `label`.
    """
    if isinstance(label, int):
        label_b = struct.pack("<I", label)
    else:
        label_b = (label + b"\x00\x00\x00\x00")[:4]
    return (
        b"GRUP"
        + struct.pack("<I", len(body) + GRUP_HEADER_SIZE)
        + label_b
        + struct.pack("<i", group_type)
        + struct.pack("<II", stamp, unknown)
        + body
    )


def pack_grid_label(x: int, y: int) -> int:
    """Exterior block / sub-block GRUP label: X in the high word, Y in the low word."""
    return ((x & 0xFFFF) << 16) | (y & 0xFFFF)


def unpack_grid_label(label: int) -> tuple[int, int]:
    x = struct.unpack("<h", struct.pack("<H", (label >> 16) & 0xFFFF))[0]
    y = struct.unpack("<h", struct.pack("<H", label & 0xFFFF))[0]
    return x, y


def interior_cell_block(form_id: int) -> tuple[int, int]:
    """Interior CELL GRUP (block, sub-block) from the object ID's last two decimal digits.

    Measured against xEdit TwbMainRecord.UpdateInteriorCellGroup: object 0x800
    (2048) lives in block 8, sub-block 4.
    """
    tens, ones = divmod((form_id & 0x00FFFFFF) % 100, 10)
    return ones, tens


def exterior_cell_blocks(grid_x: int, grid_y: int) -> tuple[tuple[int, int], tuple[int, int]]:
    """((block_x, block_y), (sub_x, sub_y)) for an exterior grid cell. Floor division."""
    sub = (grid_x // 8, grid_y // 8)
    block = (sub[0] // 4, sub[1] // 4)
    return block, sub


def build_cell_children(
    cell_id: int,
    *,
    persistent: Sequence[Record] = (),
    temporary: Sequence[Record] = (),
    visible_distant: Sequence[Record] = (),
) -> bytes:
    """Type-6 cell-children GRUP, or empty bytes when the cell has no refs.

    Child order matches PCMShipLanding01: persistent (8), visible-distant (10),
    temporary (9).
    """
    parts: list[bytes] = []
    if persistent:
        parts.append(build_group(
            cell_id,
            b"".join(r.encode() for r in persistent),
            group_type=GROUP_CELL_PERSISTENT,
        ))
    if visible_distant:
        parts.append(build_group(
            cell_id,
            b"".join(r.encode() for r in visible_distant),
            group_type=GROUP_CELL_VISIBLE_DISTANT,
        ))
    if temporary:
        parts.append(build_group(
            cell_id,
            b"".join(r.encode() for r in temporary),
            group_type=GROUP_CELL_TEMPORARY,
        ))
    if not parts:
        return b""
    return build_group(cell_id, b"".join(parts), group_type=GROUP_CELL_CHILDREN)


def _cell_grid(cell: Record) -> tuple[int, int] | None:
    raw = cell.sub(b"XCLC")
    if not raw or len(raw) < 8:
        return None
    return struct.unpack_from("<ii", raw, 0)


def pack_interiors(
    cells: Iterable[tuple[Record, Sequence[Record], Sequence[Record]]],
) -> bytes:
    """Interior CELL block / sub-block tree (body of a top-level CELL GRUP)."""
    buckets: dict[int, dict[int, list[tuple[Record, Sequence[Record], Sequence[Record]]]]] = defaultdict(
        lambda: defaultdict(list)
    )
    for cell, persist, temp in cells:
        block, sub = interior_cell_block(cell.form_id)
        buckets[block][sub].append((cell, persist, temp))
    out: list[bytes] = []
    for block in sorted(buckets):
        sub_body: list[bytes] = []
        for sub in sorted(buckets[block]):
            body = b""
            rows = sorted(buckets[block][sub], key=lambda t: t[0].form_id)
            for cell, persist, temp in rows:
                body += cell.encode() + build_cell_children(
                    cell.form_id, persistent=persist, temporary=temp
                )
            sub_body.append(build_group(sub, body, group_type=GROUP_INTERIOR_CELL_SUBBLOCK))
        out.append(build_group(block, b"".join(sub_body), group_type=GROUP_INTERIOR_CELL_BLOCK))
    return b"".join(out)


def pack_world(
    world: Record,
    *,
    persistent: Record | None = None,
    persistent_refs: Sequence[Record] = (),
    cells: Iterable[tuple[Record, Sequence[Record], Sequence[Record]]] = (),
) -> bytes:
    """WRLD record plus its type-1 children GRUP (PCMShipLanding01 layout).

    `cells` are exterior (cell, persistent_refs, temporary_refs) rows. The
    world persistent cell (XCLC = 0x7FFFFFFF) is passed separately.
    """
    children = b""
    if persistent is not None:
        children += persistent.encode()
        children += build_cell_children(
            persistent.form_id, persistent=persistent_refs
        )
    buckets: dict[tuple[int, int], dict[tuple[int, int], list]] = defaultdict(
        lambda: defaultdict(list)
    )
    for cell, persist, temp in cells:
        grid = _cell_grid(cell)
        if grid is None:
            raise PluginError(f"exterior CELL {cell.form_id:08X} has no XCLC")
        block, sub = exterior_cell_blocks(*grid)
        buckets[block][sub].append((cell, persist, temp, *grid))
    for block in sorted(buckets, key=lambda b: (b[1], b[0])):
        sub_body: list[bytes] = []
        for sub in sorted(buckets[block], key=lambda s: (s[1], s[0])):
            body = b""
            rows = sorted(buckets[block][sub], key=lambda t: (t[4], t[3], t[0].form_id))
            for cell, persist, temp, _x, _y in rows:
                body += cell.encode() + build_cell_children(
                    cell.form_id, persistent=persist, temporary=temp
                )
            sub_body.append(
                build_group(pack_grid_label(*sub), body, group_type=GROUP_EXTERIOR_CELL_SUBBLOCK)
            )
        children += build_group(
            pack_grid_label(*block),
            b"".join(sub_body),
            group_type=GROUP_EXTERIOR_CELL_BLOCK,
        )
    if not children:
        return world.encode()
    return world.encode() + build_group(
        world.form_id, children, group_type=GROUP_WORLD_CHILDREN
    )


# --------------------------------------------------------------------------
# self-test
# --------------------------------------------------------------------------


def self_test() -> list[str]:
    """Synthetic round-trips; no files required."""
    fails: list[str] = []

    def expect(ok: bool, msg: str) -> None:
        if not ok:
            fails.append(msg)

    tes4 = build_tes4(
        masters=["Starfield.esm"],
        record_count=10,
        next_object_id=0x01000800,
        author="MadScience",
        description="test",
        is_esm=True,
    )
    expect(tes4[:4] == b"TES4", "TES4 signature")
    flags = struct.unpack_from("<I", tes4, 8)[0]
    expect(flags == TES4_FLAG_MASTER, f"TES4 flags {flags:#x} (want Master, not Localized)")
    form_ver = struct.unpack_from("<H", tes4, 20)[0]
    expect(form_ver == HEADER_FORM_VERSION, f"TES4 formVersion {form_ver} != {HEADER_FORM_VERSION}")
    parsed = parse_tes4(tes4[HEADER_SIZE:], flags=flags, version=tes4[16:24])
    expect(parsed.masters == ["Starfield.esm"], f"masters {parsed.masters}")
    expect(parsed.author == "MadScience", f"author {parsed.author!r}")
    expect(parsed.interior_cell_count == 0, f"INCC {parsed.interior_cell_count}")
    expect(parsed.branch == "Main", f"BNAM {parsed.branch!r}")
    expect(not any(s.tag == b"DATA" for s in parsed.extra), "no DATA after MAST")
    expect(parsed.form_version == HEADER_FORM_VERSION, "parsed formVersion")

    # XXXX large subrecord
    big = Sub(b"DATA", b"\x00" * 0x10001)
    blob = big.encode()
    expect(blob[:4] == b"XXXX", "XXXX prefix")
    back = parse_subs(blob)
    expect(len(back) == 1 and back[0].tag == b"DATA" and len(back[0].data) == 0x10001, "XXXX round-trip")

    rec = new_record(b"KYWD", 0x01000800, encode_subs([Sub(b"EDID", zstring("Arc_Test"))]))
    encoded = rec.encode()
    expect(encoded[:4] == b"KYWD", "record sig")
    expect(struct.unpack_from("<H", encoded, 20)[0] == HEADER_FORM_VERSION, "record formVersion")
    decoded, end = _read_record(encoded, 0)
    expect(end == len(encoded), "record consumes itself")
    expect(decoded.editor_id == "Arc_Test", f"EDID {decoded.editor_id!r}")
    expect(decoded.form_version == HEADER_FORM_VERSION, "decoded formVersion")

    expect(local_form_id(1, 0x800) == 0x01000800, "full local FormID")
    expect(local_form_id(1, 2, small=True) == 0xFE000002, "small FormID")
    expect(local_form_id(1, 0x4F, medium=True) == 0xFD00004F, "medium FormID")

    grup = build_group(b"KYWD", encoded)
    expect(grup[:4] == b"GRUP", "GRUP sig")
    expect(struct.unpack_from("<I", grup, 4)[0] == len(encoded) + GRUP_HEADER_SIZE, "GRUP size includes header")
    expect(struct.unpack_from("<i", grup, 12)[0] == GROUP_TOP, "GRUP type Top")

    nested = build_group(0x00000859, b"", group_type=GROUP_CELL_CHILDREN)
    expect(struct.unpack_from("<I", nested, 8)[0] == 0x00000859, "nested GRUP label is FormID")
    expect(struct.unpack_from("<i", nested, 12)[0] == GROUP_CELL_CHILDREN, "nested GRUP type")
    expect(pack_grid_label(0, -1) == 0x0000FFFF, "grid label (0,-1)")
    expect(pack_grid_label(-1, 0) == 0xFFFF0000, "grid label (-1,0)")
    expect(unpack_grid_label(0xFFFFFFFF) == (-1, -1), "grid label (-1,-1)")
    expect(interior_cell_block(0x800) == (8, 4), "interior block 0x800")
    expect(exterior_cell_blocks(1, 1) == ((0, 0), (0, 0)), "exterior (1,1) in 0,0")

    from sfform import self_test as form_self_test  # noqa: PLC0415
    fails.extend(form_self_test())
    from plugin_doc import self_test as doc_self_test  # noqa: PLC0415
    fails.extend(doc_self_test())

    return fails


def main(argv: list[str] | None = None) -> int:
    import sys

    argv = list(sys.argv[1:] if argv is None else argv)
    if argv and argv[0] in ("--self-test", "self-test"):
        fails = self_test()
        if fails:
            print("FAIL")
            for f in fails:
                print(f"  - {f}")
            return 1
        print("self-test OK")
        return 0
    print(__doc__)
    print("usage: python sfplugin.py --self-test")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
