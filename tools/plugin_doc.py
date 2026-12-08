"""Load, inject, compact, and save a Starfield plugin without a factory remake.

The live CK file is the source of truth. Factories only *add* missing EditorIDs
(or compact FormIDs in place). A full rebuild is opt-in.

Small masters have a 12-bit object ID (0x001–0xFFF). Starting at 0x800 like a
full plugin wastes half that window and overflows once the roster passes 2048.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import struct
from collections import Counter
from dataclasses import dataclass, field
from pathlib import Path

from sfplugin import (
    GROUP_CELL_CHILDREN,
    GROUP_CELL_PERSISTENT,
    GROUP_CELL_TEMPORARY,
    GROUP_CELL_VISIBLE_DISTANT,
    GROUP_INTERIOR_CELL_BLOCK,
    GROUP_TOP,
    GROUP_WORLD_CHILDREN,
    GRUP_HEADER_SIZE,
    HARDCODED_OBJECT_LIMIT,
    MEDIUM_FILE_PREFIX,
    PluginError,
    Record,
    SMALL_FILE_PREFIX,
    SMALL_OBJECT_MASK,
    TES4_FLAG_MASTER,
    TES4_FLAG_MEDIUM,
    TES4_FLAG_SMALL,
    Tes4,
    Sub,
    _read_record,
    build_group,
    encode_subs,
    encode_written,
    pack_interiors,
    parse_tes4,
    zstring,
)

# Group types whose 4-byte label is a FormID (not a signature or grid).
_FORMID_LABELS = {
    GROUP_WORLD_CHILDREN,
    GROUP_CELL_CHILDREN,
    GROUP_CELL_PERSISTENT,
    GROUP_CELL_TEMPORARY,
    GROUP_CELL_VISIBLE_DISTANT,
}

DATA = sfpaths.GAME_ROOT / "Data"
DEFAULT_PLUGINS = ("ArcaneConduit.esp", "ArcaneConduit.esm")


def resolve_plugin(path: Path | str | None = None) -> Path:
    """Prefer the CK working copy (.esp) when both names exist."""
    if path:
        p = Path(path)
        if not p.is_absolute():
            p = DATA / p
        return p
    for name in DEFAULT_PLUGINS:
        p = DATA / name
        if p.is_file():
            return p
    return DATA / "ArcaneConduit.esm"


@dataclass
class Group:
    label: bytes
    group_type: int
    stamp: int = 0
    unknown: int = 0
    children: list = field(default_factory=list)  # Group | Record

    def iter_records(self):
        for child in self.children:
            if isinstance(child, Group):
                yield from child.iter_records()
            else:
                yield child

    def encode(self) -> bytes:
        body = b""
        for child in self.children:
            if isinstance(child, Group):
                body += child.encode()
            else:
                body += encode_written(child)
        if self.group_type == GROUP_TOP:
            label: bytes | int = self.label[:4]
        else:
            label = struct.unpack_from("<I", self.label, 0)[0]
        return build_group(
            label,
            body,
            group_type=self.group_type,
            stamp=self.stamp,
            unknown=self.unknown,
        )


class PluginDocument:
    """Parsed plugin: TES4 + top-level GRUP tree. Existing records stay put."""

    def __init__(self, tes4_rec: Record, tes4: Tes4, tops: list[Group], path: Path):
        self.tes4_rec = tes4_rec
        self.tes4 = tes4
        self.tops = tops
        self.path = path

    @classmethod
    def load(cls, path: Path) -> PluginDocument:
        data = path.read_bytes()
        if data[:4] != b"TES4":
            raise PluginError(f"{path.name}: missing TES4")
        tes4_rec, pos = _read_record(data, 0)
        tes4 = parse_tes4(tes4_rec.payload, flags=tes4_rec.flags, version=tes4_rec.version)
        tops: list[Group] = []
        while pos < len(data):
            if data[pos : pos + 4] != b"GRUP":
                raise PluginError(f"{path.name}: expected GRUP at {pos:#x}")
            group, pos = _parse_group(data, pos)
            tops.append(group)
        return cls(tes4_rec, tes4, tops, path)

    def iter_records(self):
        for top in self.tops:
            yield from top.iter_records()

    def by_edid(self) -> dict[str, Record]:
        return {r.editor_id: r for r in self.iter_records() if r.editor_id}

    def local_prefix(self) -> int:
        counts = Counter((r.form_id >> 24) & 0xFF for r in self.iter_records())
        counts.pop(0, None)
        if not counts:
            return len(self.tes4.masters)
        return counts.most_common(1)[0][0]

    def is_local(self, form_id: int) -> bool:
        prefix = (form_id >> 24) & 0xFF
        if prefix == 0:
            return False
        return prefix == self.local_prefix() or prefix in (
            SMALL_FILE_PREFIX,
            MEDIUM_FILE_PREFIX,
            len(self.tes4.masters),
        )

    def object_ids(self) -> list[int]:
        return [r.form_id & 0xFFFFFF for r in self.iter_records() if self.is_local(r.form_id)]

    def next_object_id(self) -> int:
        ids = self.object_ids()
        hedr = self.tes4.next_object_id & 0xFFFFFF
        if not ids:
            return max(hedr, 1)
        return max(max(ids) + 1, hedr, 1)

    def alloc(self) -> int:
        obj = self.next_object_id()
        prefix = self.local_prefix()
        if self.tes4.small or prefix == SMALL_FILE_PREFIX:
            if obj > SMALL_OBJECT_MASK:
                raise PluginError(
                    f"small master object ID {obj:#x} exceeds 0xFFF — "
                    "run: python ArcaneConduit/tools/edit_plugin.py compact --small"
                )
            prefix = SMALL_FILE_PREFIX
        elif self.tes4.medium or prefix == MEDIUM_FILE_PREFIX:
            prefix = MEDIUM_FILE_PREFIX
        fid = (prefix << 24) | obj
        self.tes4.next_object_id = obj + 1
        return fid

    def top(self, sig: bytes | str) -> Group | None:
        want = sig.encode("latin1") if isinstance(sig, str) else sig
        for g in self.tops:
            if g.group_type == GROUP_TOP and g.label[:4] == want:
                return g
        return None

    def inject_records(self, records: list[Record]) -> int:
        """Append records into existing top GRUPs (create the GRUP if needed)."""
        added = 0
        for rec in records:
            if rec.signature in (b"CELL", b"REFR", b"ACHR", b"WRLD"):
                continue
            group = self.top(rec.signature)
            if group is None:
                group = Group(rec.signature, GROUP_TOP)
                self._insert_top_before_worlds(group)
            group.children.append(rec)
            added += 1
        return added

    def _insert_top_before_worlds(self, group: Group) -> None:
        """New types must not land after CELL/WRLD. CK Sort Records freezes
        rewriting overlay landing worlds to splice a late ALCH/FURN GRUP."""
        for i, existing in enumerate(self.tops):
            if existing.group_type != GROUP_TOP:
                continue
            sig = existing.label[:4]
            if sig in (b"CELL", b"WRLD"):
                self.tops.insert(i, group)
                return
        self.tops.append(group)

    def sort_groups(self) -> None:
        """CK-safe GRUP order: FormID-sorted records, CELL then WRLD last.

        Does not remint FormIDs. CK Sort Records walks overlay WRLDs when a
        new type GRUP sits after them; that is the freeze.
        """
        cell_top = self.top(b"CELL")
        if cell_top is not None:
            self.tops[self.tops.index(cell_top)] = rebuild_interior_cells(cell_top)
        for top in self.tops:
            _sort_record_lists(top)
        rest: list[Group] = []
        cell = wrld = None
        for g in self.tops:
            sig = g.label[:4]
            if g.group_type == GROUP_TOP and sig == b"CELL":
                cell = g
            elif g.group_type == GROUP_TOP and sig == b"WRLD":
                wrld = g
            else:
                rest.append(g)
        self.tops = rest
        if cell is not None:
            self.tops.append(cell)
        if wrld is not None:
            self.tops.append(wrld)

    def sync_hedr(self) -> None:
        """Keep TES4 HEDR.count / nextObjectId in line with the live tree."""
        n_rec = sum(1 for _ in self.iter_records())
        nxt = self.next_object_id()
        self.tes4.record_count = n_rec + 1
        self.tes4.next_object_id = nxt
        prefix = self.local_prefix()
        hedr_next = (
            (prefix << 24) | (nxt & 0xFFFFFF)
            if prefix in (SMALL_FILE_PREFIX, MEDIUM_FILE_PREFIX)
            else nxt
        )
        _patch_hedr(self.tes4_rec, self.tes4.record_count, hedr_next)

    def inject_cell_refs(
        self,
        cell_edid: str,
        *,
        persistent: list[Record] | None = None,
        temporary: list[Record] | None = None,
    ) -> int:
        cell, parent, idx = self._find_cell(cell_edid)
        children = _cell_children_group(parent, idx, cell.form_id)
        n = 0
        if persistent:
            persist = _ensure_child_group(children, cell.form_id, GROUP_CELL_PERSISTENT)
            persist.children.extend(persistent)
            n += len(persistent)
        if temporary:
            temp = _ensure_child_group(children, cell.form_id, GROUP_CELL_TEMPORARY)
            temp.children.extend(temporary)
            n += len(temporary)
        return n

    def compact(
        self,
        *,
        small: bool = False,
        medium: bool = False,
        start: int | None = None,
    ) -> dict[int, int]:
        """Pack local FormIDs densely and rewrite every in-file reference.

        Small starts at 0x001 so the whole 12-bit window is usable. Medium
        keeps the conventional 0x800 origin (16-bit IDs).
        """
        if small and medium:
            raise PluginError("a plugin cannot be both small and medium")
        local = [r for r in self.iter_records() if self.is_local(r.form_id)]
        local.sort(key=lambda r: (r.signature, r.form_id))
        if start is None:
            start = 0x001 if small else HARDCODED_OBJECT_LIMIT
        last = start + len(local) - 1
        if small and last > SMALL_OBJECT_MASK:
            raise PluginError(
                f"{len(local)} local records from {start:#x} end at {last:#x}; "
                "small masters cap at 0xFFF"
            )
        if small:
            prefix = SMALL_FILE_PREFIX
        elif medium:
            prefix = MEDIUM_FILE_PREFIX
        else:
            prefix = self.local_prefix()
        remap = {
            rec.form_id: (prefix << 24) | (start + i)
            for i, rec in enumerate(local)
        }
        apply_remap(self.tes4_rec, remap)
        for top in self.tops:
            _remap_tree(top, remap)
        cell_top = self.top(b"CELL")
        if cell_top is not None:
            self.tops[self.tops.index(cell_top)] = rebuild_interior_cells(cell_top)
        flags = self.tes4_rec.flags
        flags |= TES4_FLAG_MASTER
        flags &= ~(TES4_FLAG_SMALL | TES4_FLAG_MEDIUM)
        if small:
            flags |= TES4_FLAG_SMALL
        if medium:
            flags |= TES4_FLAG_MEDIUM
        self.tes4_rec.flags = flags
        self.tes4.flags = flags
        next_obj = start + len(local)
        self.tes4.next_object_id = next_obj
        self.tes4.record_count = sum(1 for _ in self.iter_records()) + 1
        _patch_hedr(self.tes4_rec, self.tes4.record_count, next_obj if not small and not medium else (prefix << 24) | next_obj)
        self.sort_groups()
        return remap

    def set_tes4(
        self,
        *,
        small: bool | None = None,
        medium: bool | None = None,
        author: str | None = None,
        is_esm: bool | None = None,
    ) -> None:
        flags = self.tes4_rec.flags
        if is_esm is True:
            flags |= TES4_FLAG_MASTER
        if is_esm is False:
            flags &= ~TES4_FLAG_MASTER
        if small or medium:
            flags &= ~(TES4_FLAG_SMALL | TES4_FLAG_MEDIUM)
        if small:
            flags |= TES4_FLAG_SMALL | TES4_FLAG_MASTER
        if medium:
            flags |= TES4_FLAG_MEDIUM | TES4_FLAG_MASTER
        self.tes4_rec.flags = flags
        self.tes4.flags = flags
        if author is not None:
            _set_zstring(self.tes4_rec, b"CNAM", author)
            self.tes4.author = author

    def save(self, path: Path | None = None) -> Path:
        dest = path or self.path
        blob = encode_written(self.tes4_rec) + b"".join(g.encode() for g in self.tops)
        dest.write_bytes(blob)
        self.path = dest
        if sfpaths.DATA.resolve() not in dest.resolve().parents:
            from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
            _pforge_finish(dest)
        return dest

    def _find_cell(self, edid: str) -> tuple[Record, Group, int]:
        for top in self.tops:
            found = _find_cell_in(top, edid)
            if found:
                return found
        raise PluginError(f"CELL {edid!r} not in {self.path.name}")


def _parse_group(data: bytes, pos: int) -> tuple[Group, int]:
    gsize = struct.unpack_from("<I", data, pos + 4)[0]
    label = data[pos + 8 : pos + 12]
    gtype = struct.unpack_from("<i", data, pos + 12)[0]
    stamp, unknown = struct.unpack_from("<II", data, pos + 16)
    end = pos + gsize
    pos += GRUP_HEADER_SIZE
    children: list = []
    while pos < end:
        if data[pos : pos + 4] == b"GRUP":
            child, pos = _parse_group(data, pos)
            children.append(child)
        else:
            rec, pos = _read_record(data, pos)
            children.append(rec)
    return Group(label, gtype, stamp, unknown, children), end


# BETH reflection metadata. Compact must not treat CLAS type sentinels
# (0xFFFFFF10 Bool, etc.) plus the next offset/size as a FormID — that is
# how 0xFFFFFF10 + offset 8 + size 1 becomes 0x010008FF and CK then dies
# with Illegal stored type 0xC0FFFF10 (table size = STRT length).
_BETH_META_CHUNKS = {b"STRT", b"TYPE", b"CLAS"}


def _rewrite_aligned(payload: bytes, remap: dict[int, int]) -> bytes:
    buf = bytearray(payload)
    for i in range(0, len(buf) - 3, 4):
        val = struct.unpack_from("<I", buf, i)[0]
        new = remap.get(val)
        if new is not None:
            struct.pack_into("<I", buf, i, new)
    return bytes(buf)


def _rewrite_beth(blob: bytes, remap: dict[int, int]) -> bytes:
    """Remap FormIDs in OBJT/LIST only. Leave header, sizes, STRT/TYPE/CLAS."""
    out = bytearray(blob[:16])
    pos = 16
    while pos + 8 <= len(blob):
        sig = blob[pos : pos + 4]
        size = struct.unpack_from("<I", blob, pos + 4)[0]
        data = blob[pos + 8 : pos + 8 + size]
        if len(data) < size:
            out.extend(blob[pos:])
            return bytes(out)
        if sig not in _BETH_META_CHUNKS:
            data = _rewrite_aligned(data, remap)
        out.extend(sig + struct.pack("<I", len(data)) + data)
        pos += 8 + size
    if pos < len(blob):
        out.extend(blob[pos:])
    return bytes(out)


def rewrite_blob(payload: bytes, remap: dict[int, int]) -> bytes:
    """Replace aligned uint32 FormIDs. Do not scan unaligned — that hits
    subrecord length fields and concatenates the next record into this one.
    BETH CLAS/STRT/TYPE are type metadata, not FormIDs.
    """
    if not remap:
        return payload
    if payload[:4] == b"BETH" and len(payload) >= 16:
        return _rewrite_beth(payload, remap)
    return _rewrite_aligned(payload, remap)


def apply_remap(rec: Record, remap: dict[int, int]) -> None:
    rec.form_id = remap.get(rec.form_id, rec.form_id)
    for sub in rec.subs:
        sub.data = rewrite_blob(sub.data, remap)
    rec.sync()


def _remap_tree(node: Group, remap: dict[int, int]) -> None:
    if node.group_type in _FORMID_LABELS:
        old = struct.unpack_from("<I", node.label, 0)[0]
        new = remap.get(old)
        if new is not None:
            node.label = struct.pack("<I", new)
    for i, child in enumerate(node.children):
        if isinstance(child, Group):
            _remap_tree(child, remap)
        else:
            apply_remap(child, remap)


def _patch_hedr(tes4_rec: Record, record_count: int, next_object_id: int) -> None:
    for sub in tes4_rec.subs:
        if sub.tag == b"HEDR" and len(sub.data) >= 12:
            ver = struct.unpack_from("<f", sub.data, 0)[0]
            sub.data = struct.pack("<fiI", ver, record_count, next_object_id)
            tes4_rec.sync()
            return
    raise PluginError("TES4 has no HEDR")


def _set_zstring(rec: Record, tag: bytes, text: str) -> None:
    rec.set_sub(tag, zstring(text))


def _cell_children_group(parent: Group, cell_idx: int, cell_id: int) -> Group:
    nxt = cell_idx + 1
    if nxt < len(parent.children):
        sib = parent.children[nxt]
        if isinstance(sib, Group) and sib.group_type == GROUP_CELL_CHILDREN:
            return sib
    kids = Group(struct.pack("<I", cell_id), GROUP_CELL_CHILDREN)
    parent.children.insert(nxt, kids)
    return kids


def _ensure_child_group(children: Group, cell_id: int, group_type: int) -> Group:
    for child in children.children:
        if isinstance(child, Group) and child.group_type == group_type:
            return child
    group = Group(struct.pack("<I", cell_id), group_type)
    children.children.append(group)
    return group


def _find_cell_in(node: Group, edid: str) -> tuple[Record, Group, int] | None:
    for i, child in enumerate(node.children):
        if isinstance(child, Record) and child.signature == b"CELL" and child.editor_id == edid:
            return child, node, i
        if isinstance(child, Group):
            found = _find_cell_in(child, edid)
            if found:
                return found
    return None


def _sort_record_lists(group: Group) -> None:
    """Sort homogeneous record GRUPs by FormID. Mixed CELL/WRLD trees recurse."""
    if group.children and all(isinstance(c, Record) for c in group.children):
        group.children.sort(key=lambda r: r.form_id)
        return
    for child in group.children:
        if isinstance(child, Group):
            _sort_record_lists(child)


def rebuild_interior_cells(cell_top: Group) -> Group:
    """Re-bucket interior CELLs after FormIDs change (block = last two decimals)."""
    rows: list[tuple[Record, list[Record], list[Record]]] = []
    leftover: list = []
    for child in cell_top.children:
        if not isinstance(child, Group) or child.group_type != GROUP_INTERIOR_CELL_BLOCK:
            leftover.append(child)
            continue
        for sub in child.children:
            if not isinstance(sub, Group):
                leftover.append(sub)
                continue
            cell: Record | None = None
            persist: list[Record] = []
            temp: list[Record] = []
            for item in sub.children:
                if isinstance(item, Record) and item.signature == b"CELL":
                    if cell is not None:
                        rows.append((cell, persist, temp))
                    cell = item
                    persist, temp = [], []
                elif isinstance(item, Group) and item.group_type == GROUP_CELL_CHILDREN:
                    for ch in item.children:
                        if not isinstance(ch, Group):
                            continue
                        refs = [c for c in ch.children if isinstance(c, Record)]
                        if ch.group_type == GROUP_CELL_PERSISTENT:
                            persist = refs
                        elif ch.group_type == GROUP_CELL_TEMPORARY:
                            temp = refs
            if cell is not None:
                rows.append((cell, persist, temp))
    packed = pack_interiors(rows)
    rebuilt, _ = _parse_group(
        build_group(b"CELL", packed) if packed else build_group(b"CELL", b""),
        0,
    )
    rebuilt.children.extend(leftover)
    rebuilt.stamp = cell_top.stamp
    rebuilt.unknown = cell_top.unknown
    return rebuilt


def inject_factory_records(
    doc: PluginDocument,
    factory_records: list[Record],
    *,
    cell_refs: list[tuple[str, list[Record], list[Record]]] | None = None,
) -> tuple[int, int]:
    """Map factory FormIDs onto the live plugin; write only new EditorIDs."""
    live = doc.by_edid()
    remap: dict[int, int] = {}
    new_flat: list[Record] = []
    new_by_edid: dict[str, Record] = {}
    for rec in factory_records:
        edid = rec.editor_id
        if not edid:
            continue
        existing = live.get(edid)
        if existing is not None:
            remap[rec.form_id] = existing.form_id
            continue
        new_id = doc.alloc()
        remap[rec.form_id] = new_id
        rec.form_id = new_id
        new_flat.append(rec)
        new_by_edid[edid] = rec
    for rec in new_flat:
        apply_remap(rec, remap)
    added = doc.inject_records(new_flat)
    refs = 0
    for cell_edid, persist, temp in cell_refs or ():
        new_p = [r for r in persist if r.editor_id in new_by_edid]
        new_t = [r for r in temp if r.editor_id in new_by_edid]
        for rec in new_p + new_t:
            apply_remap(rec, remap)
        if new_p or new_t:
            refs += doc.inject_cell_refs(cell_edid, persistent=new_p, temporary=new_t)
    doc.sync_hedr()
    return added, refs


def self_test() -> list[str]:
    fails: list[str] = []

    def expect(ok: bool, msg: str) -> None:
        if not ok:
            fails.append(msg)

    from sfplugin import new_record  # noqa: PLC0415

    a = new_record(b"KYWD", 0x01000800, encode_subs([]))
    a.set_sub(b"EDID", zstring("Arc_A"))
    b = new_record(b"KYWD", 0x01000900, encode_subs([]))
    b.set_sub(b"EDID", zstring("Arc_B"))
    b.set_sub(b"KWDA", struct.pack("<I", 0x01000800))
    tes4 = new_record(
        b"TES4",
        0,
        encode_subs(
            [
                Sub(b"HEDR", struct.pack("<fiI", 0.96, 3, 0x901)),
                Sub(b"MAST", zstring("Starfield.esm")),
            ]
        ),
        flags=TES4_FLAG_MASTER,
    )
    tes4_parsed = parse_tes4(tes4.payload, flags=tes4.flags, version=tes4.version)
    kywd = Group(b"KYWD", GROUP_TOP, children=[a, b])
    doc = PluginDocument(tes4, tes4_parsed, [kywd], Path("mem.esm"))
    remap = doc.compact(small=True)
    expect(a.form_id == 0xFE000001, f"compact A {a.form_id:08X}")
    expect(b.form_id == 0xFE000002, f"compact B {b.form_id:08X}")
    kwda = b.sub(b"KWDA") or b""
    expect(struct.unpack("<I", kwda[:4])[0] == 0xFE000001, f"KWDA rewrite {kwda[:4].hex()}")
    expect(doc.tes4_rec.flags & TES4_FLAG_SMALL, "small flag set")
    expect(0x01000800 in remap and remap[0x01000800] == 0xFE000001, "remap table")

    # CLAS Bool 0xFFFFFF10 + offset 8 + size 1 is bytes FF 08 00 01.
    # A 681-byte STRT (same as ParticleProjectilePistol) 4-aligns that window
    # to 0x010008FF. Compact must leave CLAS and still rewrite OBJT FormIDs.
    clas = (
        struct.pack("<iiH", 0, 0, 0)
        + b"\x00\x00"
        + struct.pack("<IIHH", 0x205, 0xFFFFFF10, 8, 1)
    )
    expect(struct.pack("<I", 0x010008FF) in clas, "bool field packs 010008FF")
    strt = b"x" * 681
    typ = struct.pack("<I", 1)
    objt = struct.pack("<I", 0x01000800)
    beth = (
        b"BETH"
        + struct.pack("<III", 8, 4, 4)
        + b"STRT"
        + struct.pack("<I", len(strt))
        + strt
        + b"TYPE"
        + struct.pack("<I", len(typ))
        + typ
        + b"CLAS"
        + struct.pack("<I", len(clas))
        + clas
        + b"OBJT"
        + struct.pack("<I", len(objt))
        + objt
    )
    # Same collision compact hit on Arc_Proj_Fireburst PTCL.
    expect(
        struct.unpack_from("<I", beth, beth.find(clas) + 19)[0] == 0x010008FF,
        "STRT length 4-aligns 010008FF",
    )
    kw = new_record(b"KYWD", 0x01000800, encode_subs([Sub(b"EDID", zstring("Arc_K"))]))
    pr = new_record(b"PROJ", 0x010008FF, encode_subs([Sub(b"EDID", zstring("Arc_P"))]))
    pr.set_sub(b"PTCL", beth)
    tes4b = new_record(
        b"TES4",
        0,
        encode_subs(
            [
                Sub(b"HEDR", struct.pack("<fiI", 0.96, 3, 0x900)),
                Sub(b"MAST", zstring("Starfield.esm")),
            ]
        ),
        flags=TES4_FLAG_MASTER,
    )
    tes4b_parsed = parse_tes4(tes4b.payload, flags=tes4b.flags, version=tes4b.version)
    doc2 = PluginDocument(
        tes4b,
        tes4b_parsed,
        [
            Group(b"KYWD", GROUP_TOP, children=[kw]),
            Group(b"PROJ", GROUP_TOP, children=[pr]),
        ],
        Path("mem2.esm"),
    )
    doc2.compact(small=True)
    ptcl = pr.sub(b"PTCL") or b""
    fields = _test_parse_clas(_test_clas_payload(ptcl))[3]
    expect(fields, "CLAS fields present")
    if fields:
        expect(fields[0][1] == 0xFFFFFF10, f"CLAS Bool survived compact {fields[0][1]:08X}")
        expect(fields[0][2] == 8 and fields[0][3] == 1, f"CLAS offset/size {fields[0][2:4]}")
    objt_out = _test_objt_payload(ptcl)
    expect(
        struct.unpack_from("<I", objt_out, 0)[0] == 0xFE000001,
        f"OBJT FormID remapped {objt_out[:4].hex()}",
    )
    return fails


def _test_clas_payload(beth: bytes) -> bytes:
    pos = 16
    while pos + 8 <= len(beth):
        sig = beth[pos : pos + 4]
        size = struct.unpack_from("<I", beth, pos + 4)[0]
        data = beth[pos + 8 : pos + 8 + size]
        if sig == b"CLAS":
            return data
        pos += 8 + size
    return b""


def _test_objt_payload(beth: bytes) -> bytes:
    pos = 16
    while pos + 8 <= len(beth):
        sig = beth[pos : pos + 4]
        size = struct.unpack_from("<I", beth, pos + 4)[0]
        data = beth[pos + 8 : pos + 8 + size]
        if sig == b"OBJT":
            return data
        pos += 8 + size
    return b""


def _test_parse_clas(data: bytes) -> tuple:
    name, form, flags = struct.unpack_from("<iiH", data, 0)
    pos = 10
    if pos % 4:
        pos += 2
    fields = []
    while pos + 12 <= len(data):
        fname, ftype, foff, fsize = struct.unpack_from("<iiHH", data, pos)
        fields.append((fname, ftype & 0xFFFFFFFF, foff, fsize))
        pos += 12
    return name, form, flags, fields
