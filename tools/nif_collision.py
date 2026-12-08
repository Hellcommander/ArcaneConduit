"""Give this mod's exported NIFs real collision (Havok bodies the player stands on and bumps into).

The Blender export writes render geometry only, so the player walks through
every hull, Rift piece and prop. A walkable base-game NIF carries a
bhkNPCollisionObject on a node and a bhkPhysicsSystem block holding a Havok
2019.2 tagfile. This tool builds both from the NIF's own .mesh geometry:

  1. read the triangles of the NIF's external .mesh files (the export's
     `collision_geometry_*` shape when there is one, else every shape);
  2. cut them into convex pieces (see `convex_pieces`);
  3. write each piece as a static hknpConvexShape body in its own tagfile, on
     an identity child node of the root.

The tagfile's TYPE section (type layouts), physics system, material and body
are taken at run time from a base-game template NIF in the user's own
archives (Bethesda's collision test mesh), never shipped. Only DATA, ITEM and
PTCH are generated.

    python ArcaneConduit/tools/nif_collision.py --plan  hull_sc*.nif
    python ArcaneConduit/tools/nif_collision.py --stage hull_scSpaceShark.nif --mode solid
    python ArcaneConduit/tools/nif_collision.py --stage "RiftLevels/*/*.nif" --mode shell
    python ArcaneConduit/tools/nif_collision.py --strip --stage hull_scSpaceShark.nif

Reads a NIF from Build/Data when staged there, else from Data; always writes
to Build/Data. Run it after the export and before the archive is packed
(anim_textdata.py --stage). Running it again replaces its own earlier blocks.

The tagfile layout, the convex hull record and the body fields follow the
MIT-licensed fo4sf/fo4-to-starfield (hktagfile.py, meshcollision.py), whose
static convex bodies are reported working on 1.16.244.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import heapq
import re
import struct
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

if str(sfpaths.SFMAG_TOOLS) not in _sfp_sys.path:
    _sfp_sys.path.append(str(sfpaths.SFMAG_TOOLS))
import ba2  # noqa: E402

TEMPLATE_NIF = "meshes/test/fbx_export/test_fbx_collision_same_node01.nif"
TEMPLATE_ARCHIVES = ("Starfield - Meshes01.ba2", "Starfield - Meshes02.ba2")
NODE_NAME = "ArcCollision"      # name of every node this tool adds; also how it finds its own blocks again
LAYER_STATIC = 1                # collisionFilterInfo of 35,339 of 35,367 base-game static bodies
BSX_HAVOK = 0x2
MAX_HULL_VERTS = 48             # indices are u8; small hulls keep the narrow phase cheap
CONVEX_RADIUS = 0.01


class CollisionError(ValueError):
    pass


# --------------------------------------------------------------------------- #
# Havok tagfile: reader
# --------------------------------------------------------------------------- #

def _varint(b: bytes, p: int) -> tuple[int, int]:
    x = b[p]
    if x & 0x80 == 0:
        return x, p + 1
    if x & 0xC0 == 0x80:
        return ((x & 0x3F) << 8) | b[p + 1], p + 2
    if x & 0xE0 == 0xC0:
        return ((x & 0x1F) << 16) | (b[p + 1] << 8) | b[p + 2], p + 3
    if x & 0xF8 == 0xE0:
        return ((x & 0x07) << 24) | (b[p + 1] << 16) | (b[p + 2] << 8) | b[p + 3], p + 4
    if x & 0xF8 == 0xE8:
        return ((x & 0x07) << 32) | int.from_bytes(b[p + 1:p + 5], "big"), p + 5
    if x & 0xF8 == 0xF0:
        return ((x & 0x07) << 56) | int.from_bytes(b[p + 1:p + 8], "big"), p + 8
    if x == 0xF8:
        return int.from_bytes(b[p + 1:p + 9], "big"), p + 9
    raise CollisionError(f"unsupported varint prefix {x:#x} at {p}")


@dataclass
class HkField:
    name: str
    flags: int
    offset: int
    type: int


@dataclass
class HkType:
    name: str = ""
    params: list = field(default_factory=list)
    parent: int = 0
    size: int = 0
    fields: list = field(default_factory=list)


def _sections(b: bytes, off: int, end: int) -> list[tuple[str, int, int]]:
    out = []
    while off < end:
        size = struct.unpack_from(">I", b, off)[0] & 0x3FFFFFFF
        if size < 8:
            raise CollisionError(f"bad tagfile section size at {off}")
        out.append((b[off + 4:off + 8].decode("latin-1"), off + 8, off + size))
        off += size
    return out


class Tagfile:
    """A parsed tagfile: type layouts, items and pointer patch offsets."""

    def __init__(self, blob: bytes):
        self.blob = blob
        top = _sections(blob, 0, len(blob))
        if not top or top[0][0] != "TAG0":
            raise CollisionError("not a TAG0 tagfile")
        secs = {t: (s, e) for t, s, e in _sections(blob, top[0][1], top[0][2])}
        self.sdk = blob[secs["SDKV"][0]:secs["SDKV"][1]]
        self.data_start, self.data_end = secs["DATA"]
        self.type_section = blob[secs["TYPE"][0] - 8:secs["TYPE"][1]]
        tsec = {t: (s, e) for t, s, e in _sections(blob, *secs["TYPE"])}
        isec = {t: (s, e) for t, s, e in _sections(blob, *secs["INDX"])}
        tstr = [s.decode("latin-1") for s in blob[tsec["TST1"][0]:tsec["TST1"][1]].split(b"\0")]
        fstr = [s.decode("latin-1") for s in blob[tsec["FST1"][0]:tsec["FST1"][1]].split(b"\0")]
        self.types: list[HkType] = [HkType("<none>")]
        n, p = _varint(blob, tsec["TNA1"][0])
        for _ in range(1, n):
            name, p = _varint(blob, p)
            count, p = _varint(blob, p)
            t = HkType(tstr[name])
            for _ in range(count):
                k, p = _varint(blob, p)
                v, p = _varint(blob, p)
                t.params.append((tstr[k], v))
            self.types.append(t)
        p, end = tsec["TBDY"]
        while p < end:
            ti, p = _varint(blob, p)
            if ti == 0:
                break
            t = self.types[ti]
            t.parent, p = _varint(blob, p)
            opt, p = _varint(blob, p)
            for bit in (0x1, 0x2, 0x4):                 # format, subtype, version
                if opt & bit:
                    _, p = _varint(blob, p)
            if opt & 0x8:
                t.size, p = _varint(blob, p)
                _, p = _varint(blob, p)                 # alignment
            if opt & 0x10:
                _, p = _varint(blob, p)
            if opt & 0x20:
                nf, p = _varint(blob, p)
                for _ in range(nf):
                    fn, p = _varint(blob, p)
                    ff, p = _varint(blob, p)
                    if ff & 0x80:
                        _, p = _varint(blob, p)         # fixed array count
                    fo, p = _varint(blob, p)
                    ft, p = _varint(blob, p)
                    t.fields.append(HkField(fstr[fn], ff, fo, ft))
            if opt & 0x40:
                ni, p = _varint(blob, p)
                for _ in range(2 * ni):
                    _, p = _varint(blob, p)
            if opt & 0x80:
                _, p = _varint(blob, p)
        self.items = [(0, 0, 0, 0)]                      # (type, flags, offset, count); item 0 is null
        s, e = isec["ITEM"]
        for q in range(s + 12, e, 12):
            ft, off, cnt = struct.unpack_from("<III", blob, q)
            self.items.append((ft & 0xFFFFFF, ft >> 24, off, cnt))
        self.patch_offsets: set[int] = set()
        p, e = isec["PTCH"]
        while p < e:
            _ti, k = struct.unpack_from("<II", blob, p)
            self.patch_offsets.update(struct.unpack_from(f"<{k}I", blob, p + 8))
            p += 8 + 4 * k

    def type_name(self, ti: int) -> str:
        t = self.types[ti]
        if not t.params:
            return t.name
        return t.name + "<" + ", ".join(self.type_name(v) if k.startswith("t") else str(v) for k, v in t.params) + ">"

    def type(self, name: str) -> int:
        for i in range(1, len(self.types)):
            if self.type_name(i) == name:
                return i
        raise CollisionError(f"template has no type {name}")

    def field(self, ti: int, name: str) -> HkField:
        chain = []
        while ti:
            chain.append(ti)
            ti = self.types[ti].parent
        for t in reversed(chain):
            for f in self.types[t].fields:
                if f.name == name:
                    return f
        raise CollisionError(f"type {self.type_name(chain[0])} has no field {name}")

    def size_of(self, ti: int) -> int:
        while ti and not self.types[ti].size:
            ti = self.types[ti].parent
        return self.types[ti].size if ti else 0

    def element(self, array_type: int) -> int:
        """Element type of an hkArray / hkRelArray type."""
        return dict(self.types[array_type].params)["tT"]

    def item_bytes(self, name: str, count: int | None = None) -> bytearray:
        """Bytes of the first item of this type, with every pointer slot cleared.

        A copied pointer slot would hold the template's item number and no
        patch entry; the caller patches the ones it fills.
        """
        for ti, _flags, off, cnt in self.items[1:]:
            if self.type_name(ti) == name:
                size = self.size_of(ti) * (cnt if count is None else count)
                out = bytearray(self.blob[self.data_start + off:self.data_start + off + size])
                for at in self.patch_offsets:
                    if off <= at < off + size:
                        out[at - off:at - off + 8] = bytes(8)
                return out
        raise CollisionError(f"template has no item of type {name}")


# --------------------------------------------------------------------------- #
# Havok tagfile: writer
# --------------------------------------------------------------------------- #

class TagWriter:
    """Items laid out into DATA; pointers are item numbers listed in PTCH."""

    def __init__(self) -> None:
        self.items: list[tuple[int, int, bytearray, int]] = []
        self.ptrs: list[tuple[int, int, int, int]] = []

    def add(self, type_idx: int, flags: int, payload: bytes, count: int) -> int:
        self.items.append((type_idx, flags, bytearray(payload), count))
        return len(self.items)                           # item numbers start at 1

    def ptr(self, ptr_type: int, item: int, offset: int, target: int) -> None:
        self.ptrs.append((ptr_type, item, offset, target))

    def build(self, sdk: bytes, type_section: bytes) -> bytes:
        data, offsets = bytearray(), []
        for _t, _f, payload, _c in self.items:
            data += bytes(-len(data) % 16)
            offsets.append(len(data))
            data += payload
        data += bytes(-len(data) % 16)
        patches: dict[int, list[int]] = {}
        for ptype, item, off, target in self.ptrs:
            at = offsets[item - 1] + off
            struct.pack_into("<Q", data, at, target)
            patches.setdefault(ptype, []).append(at)
        table = bytearray(12)
        for (ti, fl, _p, cnt), off in zip(self.items, offsets):
            table += struct.pack("<III", (fl << 24) | ti, off, cnt)
        ptch = bytearray()
        for ptype in sorted(patches):
            offs = sorted(patches[ptype])
            ptch += struct.pack("<II", ptype, len(offs)) + struct.pack(f"<{len(offs)}I", *offs)

        def sec(tag: bytes, payload: bytes, leaf: bool = True) -> bytes:
            return struct.pack(">I", ((1 if leaf else 0) << 30) | (len(payload) + 8)) + tag + payload

        indx = sec(b"ITEM", bytes(table)) + sec(b"PTCH", bytes(ptch))
        body = sec(b"SDKV", sdk) + sec(b"DATA", bytes(data)) + type_section + sec(b"INDX", indx, leaf=False)
        return sec(b"TAG0", body, leaf=False)


# --------------------------------------------------------------------------- #
# NIF container
# --------------------------------------------------------------------------- #

class NifFile:
    """A NIF split into header fields and blocks, so blocks can be added."""

    def __init__(self, data: bytes) -> None:
        o = data.index(b"\n") + 1 + 4 + 1 + 4
        self.prefix = data[:o]
        blocks, self.bs_version = struct.unpack_from("<II", data, o)
        start = o + 8
        o = start
        o += 1 + data[o]
        if self.bs_version > 130:
            o += 4
        o += 1 + data[o]
        o += 1 + data[o]
        self.export_info = data[start:o]
        (ntypes,) = struct.unpack_from("<H", data, o)
        o += 2
        self.types: list[str] = []
        for _ in range(ntypes):
            (n,) = struct.unpack_from("<I", data, o)
            self.types.append(data[o + 4:o + 4 + n].decode("latin1"))
            o += 4 + n
        index = struct.unpack_from(f"<{blocks}H", data, o)
        o += 2 * blocks
        sizes = struct.unpack_from(f"<{blocks}I", data, o)
        o += 4 * blocks
        nstr, _longest = struct.unpack_from("<II", data, o)
        o += 8
        self.strings: list[str] = []
        for _ in range(nstr):
            (n,) = struct.unpack_from("<I", data, o)
            self.strings.append(data[o + 4:o + 4 + n].decode("latin1"))
            o += 4 + n
        (groups,) = struct.unpack_from("<I", data, o)
        self.groups = data[o:o + 4 + 4 * groups]
        o += 4 + 4 * groups
        self.blocks: list[tuple[str, bytearray]] = []
        for ti, size in zip(index, sizes):
            self.blocks.append((self.types[ti], bytearray(data[o:o + size])))
            o += size
        self.footer = data[o:]

    def string(self, text: str) -> int:
        if text not in self.strings:
            self.strings.append(text)
        return self.strings.index(text)

    def encode(self) -> bytes:
        types: list[str] = []
        for name, _ in self.blocks:
            if name not in types:
                types.append(name)
        out = bytearray(self.prefix)
        out += struct.pack("<II", len(self.blocks), self.bs_version) + self.export_info
        out += struct.pack("<H", len(types))
        for name in types:
            raw = name.encode("latin1")
            out += struct.pack("<I", len(raw)) + raw
        out += struct.pack(f"<{len(self.blocks)}H", *(types.index(name) for name, _ in self.blocks))
        out += struct.pack(f"<{len(self.blocks)}I", *(len(body) for _, body in self.blocks))
        out += struct.pack("<II", len(self.strings), max((len(s) for s in self.strings), default=0))
        for s in self.strings:
            raw = s.encode("latin1")
            out += struct.pack("<I", len(raw)) + raw
        out += self.groups
        for _, body in self.blocks:
            out += body
        return bytes(out + self.footer)


@dataclass
class Node:
    """The variable part of a NiNode block: extra data refs, collision ref, children."""
    head: bytes                 # name
    extra: list[int]
    middle: bytes               # controller, flags, translation, rotation, scale
    collision: int
    children: list[int]

    @classmethod
    def parse(cls, body: bytes) -> "Node":
        (n,) = struct.unpack_from("<I", body, 4)
        extra = list(struct.unpack_from(f"<{n}i", body, 8))
        o = 8 + 4 * n
        middle = bytes(body[o:o + 60])
        collision, count = struct.unpack_from("<iI", body, o + 60)
        children = list(struct.unpack_from(f"<{count}i", body, o + 68))
        if o + 68 + 4 * count != len(body):
            raise CollisionError("root block is not a plain NiNode")
        return cls(bytes(body[:4]), extra, middle, collision, children)

    def encode(self) -> bytearray:
        return bytearray(self.head + struct.pack(f"<I{len(self.extra)}i", len(self.extra), *self.extra) + self.middle
                         + struct.pack(f"<iI{len(self.children)}i", self.collision, len(self.children), *self.children))


IDENTITY_NODE = struct.pack("<iI3f9ff", -1, 0x0E, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1.0)


def strip(nif: NifFile) -> int:
    """Remove the blocks an earlier run added. Returns the number of bodies removed."""
    if NODE_NAME not in nif.strings:
        return 0
    name = struct.pack("<I", nif.strings.index(NODE_NAME))
    first = next((i for i, (t, b) in enumerate(nif.blocks) if t == "NiNode" and i and bytes(b[:4]) == name), None)
    if first is None:
        return 0
    if any(t not in ("NiNode", "bhkNPCollisionObject", "bhkPhysicsSystem") for t, _ in nif.blocks[first:]):
        raise CollisionError("blocks follow the collision nodes; cannot strip safely")
    removed = (len(nif.blocks) - first) // 3
    del nif.blocks[first:]
    root = Node.parse(nif.blocks[0][1])
    root.children = [c for c in root.children if c < first]
    nif.blocks[0] = ("NiNode", root.encode())
    return removed


def attach(nif: NifFile, blobs: list[bytes]) -> None:
    """Add one identity child node + collision object + physics system per blob."""
    if nif.blocks[0][0] != "NiNode":
        raise CollisionError("first block is not a NiNode")
    root = Node.parse(nif.blocks[0][1])
    name = struct.pack("<I", nif.string(NODE_NAME))
    for blob in blobs:
        node = len(nif.blocks)
        nif.blocks.append(("NiNode", bytearray(name + struct.pack("<I", 0) + IDENTITY_NODE[:60]
                                               + struct.pack("<iI", node + 1, 0))))
        nif.blocks.append(("bhkNPCollisionObject", bytearray(struct.pack("<iHii", node, 0x0080, node + 2, 0))))
        nif.blocks.append(("bhkPhysicsSystem", bytearray(struct.pack("<I", len(blob)) + blob)))
        root.children.append(node)
    nif.blocks[0] = ("NiNode", root.encode())
    bsx = next((b for t, b in nif.blocks if t == "BSXFlags"), None)
    if bsx is None:
        root.extra.append(len(nif.blocks))
        nif.blocks.append(("BSXFlags", bytearray(struct.pack("<II", nif.string("BSX"), BSX_HAVOK))))
        nif.blocks[0] = ("NiNode", root.encode())
    else:
        struct.pack_into("<I", bsx, 4, struct.unpack_from("<I", bsx, 4)[0] | BSX_HAVOK)


# --------------------------------------------------------------------------- #
# Geometry
# --------------------------------------------------------------------------- #

def _asset(rel: str) -> Path | None:
    for root in (sfpaths.STAGE, sfpaths.DATA):
        if (root / rel).is_file():
            return root / rel
    return None


def read_mesh(path: Path) -> tuple[np.ndarray, np.ndarray]:
    """(vertices in metres, triangles) of a Starfield .mesh file."""
    buf = path.read_bytes()
    (nidx,) = struct.unpack_from("<I", buf, 4)
    tris = np.frombuffer(buf, "<u2", nidx, 8).astype(np.int64).reshape(-1, 3)
    off = 8 + 2 * nidx
    scale, _weights, count = struct.unpack_from("<fII", buf, off)
    verts = np.frombuffer(buf, "<i2", 3 * count, off + 12).astype(np.float64).reshape(-1, 3) * (scale / 32767.0)
    return verts, tris


def nif_triangles(nif: NifFile, render: bool = False) -> tuple[np.ndarray, str]:
    """Triangles (n, 3, 3) of the shapes to collide with, and which shapes were used.

    render=True skips the export's coarse `collision_geometry_*` stand-in and uses
    the render shapes (the stand-in does not keep a hull's inner floors)."""
    shapes: list[tuple[str, np.ndarray]] = []
    for kind, body in nif.blocks:
        if kind != "BSGeometry":
            continue
        (name,) = struct.unpack_from("<i", body, 0)
        label = nif.strings[name] if 0 <= name < len(nif.strings) else ""
        pair = re.search(rb"([0-9a-f]{20})[^0-9a-f]([0-9a-f]{20})", bytes(body))   # first = highest detail
        path = pair and _asset(f"geometries/{pair.group(1).decode()}/{pair.group(2).decode()}.mesh")
        if path:
            verts, tris = read_mesh(path)
            shapes.append((label, verts[tris]))
    if not shapes:
        raise CollisionError("no .mesh geometry found for this NIF")
    proxy = [s for s in shapes if s[0].lower().startswith("collision")]
    if render:
        used = [s for s in shapes if not s[0].lower().startswith("collision")] or shapes
    else:
        used = proxy or shapes
    return np.concatenate([t for _, t in used]), ", ".join(label or "?" for label, _ in used)


def _hull(points: np.ndarray):
    from scipy.spatial import ConvexHull, QhullError
    try:
        return ConvexHull(points)
    except (QhullError, ValueError):
        return None


def _thicken(points: np.ndarray, normal: np.ndarray, depth: float) -> np.ndarray:
    return np.concatenate([points, points - normal * depth])


@dataclass(order=True)
class _Part:
    priority: float
    order: int
    tris: np.ndarray = field(compare=False)
    points: np.ndarray = field(compare=False)       # hull input (thickened when the part is a sheet)
    error: float = field(compare=False, default=0.0)


def convex_pieces(tris: np.ndarray, mode: str, tolerance: float, max_pieces: int, thickness: float = 0.25,
                  min_size: float = 0.4) -> tuple[list[np.ndarray], float]:
    """Cut a triangle soup into convex point sets. Returns (pieces, worst remaining error in metres).

    The part with the largest error is split in two across its longest axis
    until every part is within `tolerance` or `max_pieces` is reached.

    mode "solid": for closed objects seen from outside (hulls, props). A part's
        error is how far its surface lies inside its own convex hull, so
        concave areas get split and the interior stays filled.
    mode "shell": for things the player walks inside (level pieces, rooms).
        Each part is a sheet of surface given `thickness` behind its mean
        normal; its error is how far it bulges from a plane, so the hull
        never bridges open space.
    """
    import trimesh

    counter = 0

    def measure(part_tris: np.ndarray) -> _Part | None:
        nonlocal counter
        pts = part_tris.reshape(-1, 3)
        if len(pts) < 3:
            return None
        cross = np.cross(part_tris[:, 1] - part_tris[:, 0], part_tris[:, 2] - part_tris[:, 0])
        area = np.linalg.norm(cross, axis=1)
        if area.sum() < 1e-8:
            return None
        counter += 1
        if mode == "shell":
            normal = cross.sum(axis=0)
            length = np.linalg.norm(normal)
            if length < 1e-6 * area.sum():               # folded sheet: no net facing, split on
                normal, error = np.array([0.0, 0.0, 1.0]), float(np.ptp(pts, axis=0).max())
            else:
                normal = normal / length
                # facing spread: a part whose triangles face apart is not one sheet
                facing = (cross @ normal) / np.maximum(area, 1e-12)
                error = float(np.ptp(pts @ normal)) + float(np.ptp(pts, axis=0).max()) * float((facing < 0.5).any())
            return _Part(-error, counter, part_tris, _thicken(pts, normal, thickness), error)
        hull = _hull(pts)
        if hull is None:                                 # flat or degenerate: a thin sheet is all it can be
            normal = cross.sum(axis=0)
            normal = normal / (np.linalg.norm(normal) or 1.0)
            return _Part(0.0, counter, part_tris, _thicken(pts, normal, max(thickness * 0.2, 0.05)), 0.0)
        samples = np.concatenate([part_tris.mean(axis=1), pts])
        depth = -(samples @ hull.equations[:, :3].T + hull.equations[:, 3]).max(axis=1)
        error = float(depth.max())
        return _Part(-error, counter, part_tris, pts, error)

    first = measure(tris)
    if first is None:
        raise CollisionError("geometry has no area")
    heap, done = [first], []
    while heap and len(heap) + len(done) < max_pieces:
        part = heapq.heappop(heap)
        size = np.ptp(part.tris.reshape(-1, 3), axis=0)
        if part.error <= tolerance or size.max() <= min_size:
            done.append(part)
            continue
        axis = int(size.argmax())
        pts = part.tris.reshape(-1, 3)
        origin = np.zeros(3)
        origin[axis] = (pts[:, axis].min() + pts[:, axis].max()) / 2
        normal = np.zeros(3)
        normal[axis] = 1.0
        verts, faces = pts, np.arange(len(pts)).reshape(-1, 3)
        halves = []
        for sign in (1.0, -1.0):
            v, f = trimesh.intersections.slice_faces_plane(verts, faces, normal * sign, origin)[:2]
            sub = measure(v[f]) if len(f) else None
            if sub is not None:
                halves.append(sub)
        if len(halves) < 2:                              # the cut did not divide it
            done.append(part)
            continue
        for sub in halves:
            heapq.heappush(heap, sub)
    parts = done + heap
    return [p.points for p in parts], max((p.error for p in parts), default=0.0)


def hull_faces(points: np.ndarray) -> tuple[np.ndarray, list[list[int]]] | None:
    """(vertices, triangular faces wound counter-clockwise seen from outside) of a point set's convex hull."""
    hull = _hull(points)
    if hull is None:
        return None
    if len(hull.vertices) > MAX_HULL_VERTS:              # keep the extreme points: farthest-point selection
        pts = points[hull.vertices]
        keep = [int(np.argmax(np.linalg.norm(pts - pts.mean(axis=0), axis=1)))]
        dist = np.linalg.norm(pts - pts[keep[0]], axis=1)
        while len(keep) < MAX_HULL_VERTS:
            keep.append(int(dist.argmax()))
            dist = np.minimum(dist, np.linalg.norm(pts - pts[keep[-1]], axis=1))
        hull = _hull(pts[keep])
        if hull is None:
            return None
        points = pts[keep]
    remap = {int(v): i for i, v in enumerate(hull.vertices)}
    verts = points[hull.vertices]
    # Qhull returns triangles; base-game hulls store one polygon per plane, so coplanar triangles are merged.
    planes: dict[tuple, set[int]] = {}
    scale = float(np.ptp(verts, axis=0).max()) or 1.0
    for simplex, eq in zip(hull.simplices, hull.equations):
        key = (*np.round(eq[:3], 4), round(float(eq[3]) / scale, 4))
        planes.setdefault(key, set()).update(remap[int(i)] for i in simplex)
    faces = []
    for key, members in planes.items():
        normal = np.array(key[:3], float)
        idx = sorted(members)
        centre = verts[idx].mean(axis=0)
        u = verts[idx[0]] - centre
        u = u / (np.linalg.norm(u) or 1.0)
        v = np.cross(normal, u)
        rel = verts[idx] - centre
        order = np.argsort(np.arctan2(rel @ v, rel @ u))    # angle rising around +normal = counter-clockwise outside
        faces.append([idx[i] for i in order])
    try:
        _links(faces, len(verts))
    except CollisionError:                                   # merge left a gap (near-coplanar fan): keep the triangles
        faces = []
        for simplex, eq in zip(hull.simplices, hull.equations):
            tri = [remap[int(i)] for i in simplex]
            a, b, c = verts[tri]
            if np.dot(np.cross(b - a, c - a), eq[:3]) < 0:
                tri = [tri[0], tri[2], tri[1]]
            faces.append(tri)
    return verts, faces


# --------------------------------------------------------------------------- #
# Body
# --------------------------------------------------------------------------- #

_template_cache: Tagfile | None = None


def template() -> Tagfile:
    global _template_cache
    if _template_cache is None:
        for name in TEMPLATE_ARCHIVES:
            archive = sfpaths.DATA / name
            if not archive.is_file():
                continue
            for _index, path, offset, packed, unpacked in ba2.iter_names(archive, (TEMPLATE_NIF,)):
                if path.lower().replace("\\", "/") == TEMPLATE_NIF:
                    nif = NifFile(ba2.extract_one(archive, offset, packed, unpacked))
                    blob = next(bytes(b) for t, b in nif.blocks if t == "bhkPhysicsSystem")
                    _template_cache = Tagfile(blob[4:4 + struct.unpack_from("<I", blob)[0]])
                    return _template_cache
        raise CollisionError(f"template {TEMPLATE_NIF} not found in {', '.join(TEMPLATE_ARCHIVES)}")
    return _template_cache


def _links(faces: list[list[int]], nverts: int) -> tuple[list[tuple[int, int]], list[tuple[int, int]]]:
    where = {}
    for f, idx in enumerate(faces):
        for e in range(len(idx)):
            where[(idx[e], idx[(e + 1) % len(idx)])] = (f, e)
    links = []
    for idx in faces:
        for e in range(len(idx)):
            opposite = where.get((idx[(e + 1) % len(idx)], idx[e]))
            if opposite is None:
                raise CollisionError("convex hull is not closed")
            links.append(opposite)
    edges: list = [None] * nverts
    for f, idx in enumerate(faces):
        for e, v in enumerate(idx):
            edges[v] = (f, e)
    if any(e is None for e in edges):
        raise CollisionError("convex hull has unused vertices")
    return links, edges


def convex_body_blob(verts: np.ndarray, faces: list[list[int]], layer: int = LAYER_STATIC) -> bytes:
    """A tagfile holding one static body with one hknpConvexShape."""
    t = template()
    links, edges = _links(faces, len(verts))
    centre = verts.mean(axis=0)
    planes = b""
    for f in faces:
        a, b, c = verts[f[0]], verts[f[1]], verts[f[2]]
        n = np.cross(b - a, c - a)
        n = n / (np.linalg.norm(n) or 1.0)
        if np.dot(n, centre - a) > 0:
            n = -n
        planes += struct.pack("<4f", *n, -float(np.dot(n, a)))          # n.x + d = 0

    w = TagWriter()
    t_sys = t.type("hknpPhysicsSystemData")
    t_body = t.type("hknpPhysicsSystemData::bodyCinfoWithAttachment")
    t_shape = t.type("hknpConvexShape")
    i_sys = w.add(t_sys, 0x10, t.item_bytes("hknpPhysicsSystemData"), 1)
    i_mat = w.add(t.type("hknpMaterial"), 0x20, t.item_bytes("hknpMaterial", count=1), 1)
    body = t.item_bytes("hknpPhysicsSystemData::bodyCinfoWithAttachment", count=1)
    struct.pack_into("<H", body, t.field(t_body, "materialId").offset, 0)
    struct.pack_into("<4f", body, t.field(t_body, "position").offset, 0.0, 0.0, 0.0, 0.0)
    struct.pack_into("<4f", body, t.field(t_body, "orientation").offset, 0.0, 0.0, 0.0, 1.0)
    struct.pack_into("<I", body, t.field(t_body, "collisionFilterInfo").offset, layer)
    i_body = w.add(t_body, 0x20, body, 1)
    for name, target in (("materials", i_mat), ("bodyCinfos", i_body)):
        f = t.field(t_sys, name)
        w.ptr(f.type, i_sys, f.offset, target)

    shape = t.item_bytes("hknpConvexShape")
    struct.pack_into("<f", shape, t.field(t_shape, "convexRadius").offset, CONVEX_RADIUS)
    i_shape = w.add(t_shape, 0x10, shape, 1)
    hull = t.field(t_shape, "hull")
    edge = lambda fe: struct.pack("<HBB", fe[0], fe[1], 0)
    first, face_raw = 0, b""
    for f in faces:
        face_raw += struct.pack("<HBB", first, len(f), 127)             # minHalfAngle as on base-game boxes
        first += len(f)
    arrays = {
        "vertices": (b"".join(struct.pack("<3f", *v) for v in verts), len(verts)),
        "planes": (planes, len(faces)),
        "faces": (face_raw, len(faces)),
        "indices": (bytes(v for f in faces for v in f), first),
        "faceLinks": (b"".join(edge(x) for x in links), len(links)),
        "vertexEdges": (b"".join(edge(x) for x in edges), len(verts)),
    }
    for name, (raw, count) in arrays.items():
        f = t.field(hull.type, name)
        w.ptr(f.type, i_shape, hull.offset + f.offset, w.add(t.element(f.type), 0x20, raw, count))
    f = t.field(t_body, "shape")
    w.ptr(f.type, i_body, f.offset, i_shape)
    return w.build(t.sdk, t.type_section)


SHEET = 0.25   # thickness given to a lone open sheet in an odd column (column_boxes)


def column_boxes(tris: np.ndarray, cell: float, ztol: float = 0.15,
                 min_height: float = 0.05) -> tuple[list[tuple[np.ndarray, np.ndarray]], dict]:
    """Exact solid of a closed mesh as axis-aligned boxes; hollows (rooms, decks) stay open.

    A vertical ray through each grid column (`cell` m) crosses the surface an
    even number of times; crossings 0-1, 2-3, ... bound solid material, so a
    hull's walls, floors and ceilings become solid and the space between them
    stays walkable. Columns whose intervals match within `ztol` are merged into
    boxes along x, then along y. Error is at most half a cell sideways and
    `ztol` vertically. Returns ([(min corner, max corner)], stats).
    """
    lo, hi = tris.reshape(-1, 3).min(axis=0), tris.reshape(-1, 3).max(axis=0)
    nx = max(1, int(np.ceil((hi[0] - lo[0]) / cell)))
    ny = max(1, int(np.ceil((hi[1] - lo[1]) / cell)))
    cx = lo[0] + (np.arange(nx) + 0.5) * cell
    cy = lo[1] + (np.arange(ny) + 0.5) * cell
    hits: dict[tuple[int, int], list[float]] = {}
    a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
    for t in range(len(tris)):
        xs = (a[t, 0], b[t, 0], c[t, 0]); ys = (a[t, 1], b[t, 1], c[t, 1])
        i0 = int(np.searchsorted(cx, min(xs))); i1 = int(np.searchsorted(cx, max(xs), side="right"))
        j0 = int(np.searchsorted(cy, min(ys))); j1 = int(np.searchsorted(cy, max(ys), side="right"))
        if i0 >= i1 or j0 >= j1:
            continue
        v0 = b[t, :2] - a[t, :2]; v1 = c[t, :2] - a[t, :2]
        d = v0[0] * v1[1] - v1[0] * v0[1]
        if abs(d) < 1e-12:
            continue                                     # edge-on triangle: never crossed by a vertical ray
        gx, gy = np.meshgrid(cx[i0:i1] - a[t, 0], cy[j0:j1] - a[t, 1], indexing="ij")
        u = (gx * v1[1] - v1[0] * gy) / d
        v = (v0[0] * gy - gx * v0[1]) / d
        inside = (u >= 0) & (v >= 0) & (u + v <= 1)
        if not inside.any():
            continue
        z = a[t, 2] + u * (b[t, 2] - a[t, 2]) + v * (c[t, 2] - a[t, 2])
        up = 1 if d > 0 else -1                          # facing: +1 up (leaves solid going up), -1 down
        for (di, dj) in zip(*np.nonzero(inside)):
            hits.setdefault((i0 + di, j0 + dj), []).append((float(z[di, dj]), up))
    # solid intervals per column
    columns: dict[tuple[int, int], list[tuple[float, float]]] = {}
    odd = 0
    for key, zs in hits.items():
        zs.sort()
        merged: list[tuple[float, int]] = []
        for z in zs:
            if not merged or z[0] - merged[-1][0] > 1e-3:
                merged.append(z)
            else:
                merged.pop()                             # a ray through a shared edge or vertex counts twice
        if len(merged) % 2:
            # Open surface (TRELLIS skins are often single sheets). Parity cannot tell
            # inside from outside here, and dropping the top crossing turned the open
            # air over a grown deck solid (Fauna Research, 2026-12-05). The winding can
            # (it agrees with parity on 98-100% of crossings in even columns): a
            # down-facing surface starts solid going up, an up-facing one ends it; a
            # lone sheet is given SHEET metres of thickness on its solid side.
            odd += 1
            spans, start = [], None
            for z, up in merged:
                if up < 0:
                    if start is None:
                        start = z
                elif start is not None:
                    spans.append((start, z))
                    start = None
                else:
                    spans.append((z - SHEET, z))         # lone floor sheet
            if start is not None:
                spans.append((start, start + SHEET))     # lone ceiling sheet
            spans = [sp for sp in spans if sp[1] - sp[0] >= min_height]
        else:
            zz = [z for z, _up in merged]
            spans = [(zz[k], zz[k + 1]) for k in range(0, len(zz), 2) if zz[k + 1] - zz[k] >= min_height]
        if spans:
            columns[key] = spans
    q = lambda z: round(z / ztol)
    # run-length along x per (j, span)
    runs: dict[tuple[int, int, int, int], list[list[int]]] = {}  # (j, zq0, zq1) -> list of [i0, i1]
    spans_z: dict[tuple[int, int], tuple[float, float]] = {}
    for (i, j), spans in sorted(columns.items(), key=lambda kv: (kv[0][1], kv[0][0])):
        for z0, z1 in spans:
            key = (j, q(z0), q(z1))
            zk = (q(z0), q(z1))
            prev = spans_z.get(zk)
            spans_z[zk] = (min(z0, prev[0]), max(z1, prev[1])) if prev else (z0, z1)
            row = runs.setdefault(key, [])
            if row and row[-1][1] == i:
                row[-1][1] = i + 1
            else:
                row.append([i, i + 1])
    # merge identical x-runs across consecutive rows
    by_run: dict[tuple[int, int, int, int], list[list[int]]] = {}   # (i0, i1, zq0, zq1) -> [[j0, j1]]
    for (j, zq0, zq1), row in sorted(runs.items(), key=lambda kv: kv[0][0]):
        for i0, i1 in row:
            lst = by_run.setdefault((i0, i1, zq0, zq1), [])
            if lst and lst[-1][1] == j:
                lst[-1][1] = j + 1
            else:
                lst.append([j, j + 1])
    boxes = []
    for (i0, i1, zq0, zq1), lst in by_run.items():
        z0, z1 = spans_z[(zq0, zq1)]
        for j0, j1 in lst:
            boxes.append((np.array([lo[0] + i0 * cell, lo[1] + j0 * cell, z0]),
                          np.array([lo[0] + i1 * cell, lo[1] + j1 * cell, z1])))
    stats = {"columns": len(columns), "grid": (nx, ny), "odd": odd, "boxes": len(boxes)}
    return boxes, stats


def _box_hull(mn: np.ndarray, mx: np.ndarray) -> tuple[np.ndarray, list[list[int]]]:
    verts = np.array([[x, y, z] for z in (mn[2], mx[2]) for y in (mn[1], mx[1]) for x in (mn[0], mx[0])], dtype=float)
    # quads wound outward: -z, +z, -y, +y, -x, +x
    faces = [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]]
    return verts, faces


def multi_body_blob(hulls: list[tuple[np.ndarray, list[list[int]]]], layer: int = LAYER_STATIC) -> bytes:
    """One tagfile, one physics system, one static body per convex hull (the TYPE section is written once)."""
    t = template()
    w = TagWriter()
    t_sys = t.type("hknpPhysicsSystemData")
    t_body = t.type("hknpPhysicsSystemData::bodyCinfoWithAttachment")
    t_shape = t.type("hknpConvexShape")
    n = len(hulls)
    i_sys = w.add(t_sys, 0x10, t.item_bytes("hknpPhysicsSystemData"), 1)
    i_mat = w.add(t.type("hknpMaterial"), 0x20, t.item_bytes("hknpMaterial", count=1), 1)
    one = t.item_bytes("hknpPhysicsSystemData::bodyCinfoWithAttachment", count=1)
    size = len(one)
    bodies = bytearray()
    for _ in range(n):
        body = bytearray(one)
        struct.pack_into("<H", body, t.field(t_body, "materialId").offset, 0)
        struct.pack_into("<4f", body, t.field(t_body, "position").offset, 0.0, 0.0, 0.0, 0.0)
        struct.pack_into("<4f", body, t.field(t_body, "orientation").offset, 0.0, 0.0, 0.0, 1.0)
        struct.pack_into("<I", body, t.field(t_body, "collisionFilterInfo").offset, layer)
        bodies += body
    i_body = w.add(t_body, 0x20, bytes(bodies), n)
    for name, target in (("materials", i_mat), ("bodyCinfos", i_body)):
        f = t.field(t_sys, name)
        w.ptr(f.type, i_sys, f.offset, target)
    f_shape = t.field(t_body, "shape")
    hull_f = t.field(t_shape, "hull")
    edge = lambda fe: struct.pack("<HBB", fe[0], fe[1], 0)
    for k, (verts, faces) in enumerate(hulls):
        links, edges = _links(faces, len(verts))
        centre = verts.mean(axis=0)
        planes = b""
        for fc in faces:
            a, b, c = verts[fc[0]], verts[fc[1]], verts[fc[2]]
            nrm = np.cross(b - a, c - a)
            nrm = nrm / (np.linalg.norm(nrm) or 1.0)
            if np.dot(nrm, centre - a) > 0:
                nrm = -nrm
            planes += struct.pack("<4f", *nrm, -float(np.dot(nrm, a)))
        shape = t.item_bytes("hknpConvexShape")
        struct.pack_into("<f", shape, t.field(t_shape, "convexRadius").offset, CONVEX_RADIUS)
        i_shape = w.add(t_shape, 0x10, shape, 1)
        first, face_raw = 0, b""
        for fc in faces:
            face_raw += struct.pack("<HBB", first, len(fc), 127)
            first += len(fc)
        arrays = {
            "vertices": (b"".join(struct.pack("<3f", *v) for v in verts), len(verts)),
            "planes": (planes, len(faces)),
            "faces": (face_raw, len(faces)),
            "indices": (bytes(v for fc in faces for v in fc), first),
            "faceLinks": (b"".join(edge(x) for x in links), len(links)),
            "vertexEdges": (b"".join(edge(x) for x in edges), len(verts)),
        }
        for name, (raw, count) in arrays.items():
            f = t.field(hull_f.type, name)
            w.ptr(f.type, i_shape, hull_f.offset + f.offset, w.add(t.element(f.type), 0x20, raw, count))
        w.ptr(f_shape.type, i_body, k * size + f_shape.offset, i_shape)
    return w.build(t.sdk, t.type_section)


# --------------------------------------------------------------------------- #
# Driver
# --------------------------------------------------------------------------- #

MESH_ROOT = "Meshes"
DEFAULTS = {"solid": (0.20, 40), "shell": (0.12, 96),       # mode -> (tolerance m, most pieces)
            "columns": (0.15, 20000)}                       # columns: tolerance = vertical merge step; cell = --cell
COLUMN_CELL = 0.5                                           # m; grid of the columns mode (--cell)


def find(patterns: list[str]) -> list[tuple[str, Path]]:
    """(path relative to Meshes, source file) for each pattern; staged copies win over installed ones."""
    found: dict[str, Path] = {}
    for pattern in patterns:
        for root in (sfpaths.DATA, sfpaths.STAGE):
            base = root / MESH_ROOT
            hits = list(base.glob(pattern)) or list(base.glob(f"**/{pattern}"))
            for hit in hits:
                if hit.suffix.lower() == ".nif":
                    found[hit.relative_to(base).as_posix()] = hit
    return sorted(found.items())


def process(source: Path, mode: str, tolerance: float, max_pieces: int, strip_only: bool) -> tuple[bytes, str]:
    nif = NifFile(source.read_bytes())
    removed = strip(nif)
    if any(t == "bhkPhysicsSystem" for t, _ in nif.blocks):
        raise CollisionError("already has collision this tool did not write")
    if strip_only:
        return nif.encode(), f"removed {removed} bodies"
    if mode == "columns":
        tris, used = nif_triangles(nif, render=True)
        boxes, st = column_boxes(tris, COLUMN_CELL, tolerance)
        if not boxes:
            raise CollisionError("no solid columns (mesh not closed?)")
        if len(boxes) > max_pieces:
            raise CollisionError(f"{len(boxes)} boxes > --max-pieces {max_pieces}; raise --cell")
        attach(nif, [multi_body_blob([_box_hull(mn, mx) for mn, mx in boxes])])
        span = np.ptp(tris.reshape(-1, 3), axis=0)
        return nif.encode(), (f"{len(boxes)} boxes in one system from {len(tris)} triangles ({used}), "
                              f"{span[0]:.1f} x {span[1]:.1f} x {span[2]:.1f} m, cell {COLUMN_CELL} m, "
                              f"{st['columns']} solid columns, {st['odd']} open columns"
                              + (f", replaced {removed}" if removed else ""))
    tris, used = nif_triangles(nif)
    pieces, worst = convex_pieces(tris, mode, tolerance, max_pieces)
    blobs = []
    for points in pieces:
        hull = hull_faces(points)
        if hull is not None:
            blobs.append(convex_body_blob(*hull))
    if not blobs:
        raise CollisionError("no convex piece could be built")
    attach(nif, blobs)
    span = np.ptp(tris.reshape(-1, 3), axis=0)
    note = (f"{len(blobs)} bodies from {len(tris)} triangles ({used}), {span[0]:.1f} x {span[1]:.1f} x {span[2]:.1f} m, "
            f"worst error {worst:.2f} m" + (f", replaced {removed}" if removed else ""))
    return nif.encode(), note


def main(argv: list[str] | None = None) -> int:
    global COLUMN_CELL
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("patterns", nargs="+", help="NIF names or globs under Meshes (e.g. hull_sc*.nif)")
    go = ap.add_mutually_exclusive_group(required=True)
    go.add_argument("--plan", action="store_true", help="report only")
    go.add_argument("--stage", action="store_true", help="write the result to Build/Data")
    ap.add_argument("--mode", choices=sorted(DEFAULTS), default="solid")
    ap.add_argument("--tolerance", type=float, help="largest accepted error in metres")
    ap.add_argument("--max-pieces", type=int, help="most bodies per NIF")
    ap.add_argument("--strip", action="store_true", help="only remove collision written by an earlier run")
    ap.add_argument("--cell", type=float, help=f"columns mode: grid size in metres (default {COLUMN_CELL})")
    args = ap.parse_args(argv)
    tolerance, max_pieces = DEFAULTS[args.mode]
    tolerance = args.tolerance if args.tolerance is not None else tolerance
    max_pieces = args.max_pieces or max_pieces
    if args.cell:
        COLUMN_CELL = args.cell

    targets = find(args.patterns)
    if not targets:
        print("no NIF matches")
        return 1
    failed = 0
    for rel, source in targets:
        try:
            data, note = process(source, args.mode, tolerance, max_pieces, args.strip)
        except CollisionError as exc:
            failed += 1
            print(f"  FAIL  {rel}: {exc}")
            continue
        if args.stage:
            dest = sfpaths.STAGE / MESH_ROOT / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
        print(f"  {'staged' if args.stage else 'plan  '}  {rel}: {note}, {len(data):,} bytes")
    print(f"{len(targets) - failed} of {len(targets)} NIF(s) {'staged' if args.stage else 'planned'} ({args.mode})")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
