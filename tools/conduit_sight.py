"""Give the Arcane Conduit a real optics slot: Conduit iron sights as a part,
and room for the game's own sights.

History: 2026-12-07 the user asked for a U-notch sight (after a slit cut,
conduit_slit.py, deformed the mesh). The first version was baked into the
receiver. Then: "trim the aim sight and make it a part that is used, make it
so the gun can use the game's aim sights". So now:

* Receiver (weap_conduit.nif): a slim SCOPE RAIL on top, and a P-Scope
  connect point at exactly the vanilla Big Bang's P-Scope (0, 0.3233, 0.1156).
  The Conduit plays the Big Bang's animations and its parts sit in the same
  frame as the Big Bang receiver (root at the Weapon node), so Big Bang optics
  (the Reflex Sight) sit where the game's zoom data (ZM_BigBang_*) expects them.
* Sights part (weap_conduit_sights.nif, C-Scope): the trimmed U-notch rear
  blade on the rail and a thin front post on the barrel, the post's tip level
  with the bottom of the U.
* Plugin (ArcaneConduit.esm, patched in place, staged):
    - OMOD Arc_OMOD_Sights_Iron: a clone of vanilla mod_Bigbang_Optics_IronSights
      (attach point ap_gun_Scope, its ZoomData ZM_BigBang_IronSights) with our
      model and the Conduit's mod keyword;
    - COBJ co_Arc_OMOD_Sights_Iron: bench recipe (like co_Arc_OMOD_Grip), so
      the irons can be put back after trying another sight;
    - Arc_Weap_Conduit: ap_gun_Scope back in its slots (conduit_slots.py removed
      it when there was no socket), and the irons in its default parts.
  With the slot back, the bench also offers the Big Bang's own optics
  (ma_BigBang is on the Conduit).

Meshes come from the Blender exporter (sgb_cli export-conduit-weapon, a
proper v2 .mesh); GLBs are written Y-up ((x, z, -y)). The archive gets the
new receiver and the new sights NIF (an added entry). Sources: the uncut
receiver NIF in <job>/mesh_source/. Everything is STAGED to Build/Data:

    python conduit_sight.py --plan
    python conduit_sight.py --stage
    python conduit_sight.py --files     # for install_build.py --only

Heights are first guesses at where the game's sight camera sits (Big Bang
frame: top line ~0.116, reflex reticle ~0.153); the constants below move them.
"""
from __future__ import annotations

import argparse
import json
import re
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path[:0] = [str(ROOT), str(HERE), str(ROOT / "SFMAG" / "tools")]
import sfpaths  # noqa: E402
from nif_collision import NifFile, Node  # noqa: E402

import conduit_slim  # noqa: E402
from conduit_weapon import parents_block, rename_root, set_sockets  # noqa: E402

JOB = conduit_slim.JOB
WORK = JOB / "sight_export"
ARCHIVE = "ArcaneConduit - Main.ba2"
PLUGIN = "ArcaneConduit.esm"
RECEIVER_KEY = "meshes/arcaneconduit/weap_conduit.nif"
SIGHTS_KEY = "meshes/arcaneconduit/weap_conduit_sights.nif"
SIGHTS_MODL = "ArcaneConduit\\weap_conduit_sights.nif"
MATERIAL = "Materials/ArcaneConduit/weap_conduit.mat"

# --- geometry (metres; receiver/gun frame: +Y forward, +Z up, bore z 0.06) ---
P_SCOPE = (0.0, 0.3233, 0.1156)            # vanilla Big Bang P-Scope
RAIL_X = 0.008                              # half width
RAIL_Y = (0.268, 0.372)
RAIL_Z0 = 0.086                             # sinks into the receiver/weave top (~0.091)
# Sights part, in C-Scope frame (origin = P-Scope)
REAR_Y = (-0.052, -0.045)                   # on the back of the rail
REAR_X = 0.011                              # trimmed: half width
REAR_Z = (-0.001, 0.016)
U_HALF = 0.004
U_BOTTOM = 0.007                            # bottom of the U (abs ~0.1226)
POST_Y = (0.274, 0.280)                     # abs y ~0.60, on the barrel
POST_X = 0.0018
POST_Z = (-0.030, 0.0075)                   # from the barrel top (abs ~0.086) to just above the U bottom

# --- plugin ---
VANILLA_IRONS = 0x00044586                  # mod_Bigbang_Optics_IronSights
AP_GUN_SCOPE = 0x00022499
MA_CONDUIT = 0xFE000271
OMOD_EDID = "Arc_OMOD_Sights_Iron"
COBJ_EDID = "co_Arc_OMOD_Sights_Iron"
RECIPE_TEMPLATE = "co_Arc_OMOD_Grip"
NAME = "Conduit Iron Sights"
DESC = ("A U-notch rear blade on the Conduit's scope rail and a thin front post: "
        "set the post in the notch and the shot goes where you look. "
        "The rail also takes the game's own sights.")


# ----------------------------------------------------------------- geometry --

def ear_clip(poly):
    idx = list(range(len(poly)))
    tris = []

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    def inside(p, a, b, c):
        return cross(a, b, p) >= 0 and cross(b, c, p) >= 0 and cross(c, a, p) >= 0

    while len(idx) > 3:
        for k in range(len(idx)):
            i0, i1, i2 = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
            a, b, c = poly[i0], poly[i1], poly[i2]
            if cross(a, b, c) <= 1e-12:
                continue
            if any(inside(poly[j], a, b, c) for j in idx if j not in (i0, i1, i2)):
                continue
            tris.append((i0, i1, i2))
            idx.pop(k)
            break
        else:
            raise SystemExit("profile triangulation failed")
    tris.append(tuple(idx))
    return tris


def extrude(profile, y0, y1, dx=0.0, dz=0.0):
    """Flat-shaded prism of a counter-clockwise (x, z) profile from y0 to y1."""
    v, f = [], []
    tris = ear_clip(profile)
    base = len(v)
    v.extend([(x + dx, y0, z + dz) for x, z in profile])
    f.extend([(base + a, base + c, base + b) for a, b, c in tris])
    base = len(v)
    v.extend([(x + dx, y1, z + dz) for x, z in profile])
    f.extend([(base + a, base + b, base + c) for a, b, c in tris])
    for i in range(len(profile)):
        (xa, za), (xb, zb) = profile[i], profile[(i + 1) % len(profile)]
        n = len(v)
        v.extend([(xa + dx, y0, za + dz), (xb + dx, y0, zb + dz), (xb + dx, y1, zb + dz), (xa + dx, y1, za + dz)])
        f.extend([(n, n + 1, n + 2), (n, n + 2, n + 3)])
    return np.array(v, float), np.array(f, int)


def box(x, z0, z1, y0, y1):
    return extrude([(-x, z0), (x, z0), (x, z1), (-x, z1)], y0, y1)


def u_profile(n_arc=10):
    z0, z1 = REAR_Z
    cz = U_BOTTOM + U_HALF
    pts = [(-REAR_X, z0), (REAR_X, z0), (REAR_X, z1), (U_HALF, z1)]
    for i in range(n_arc + 1):
        a = -np.pi * i / n_arc
        pts.append((U_HALF * np.cos(a), cz + U_HALF * np.sin(a)))
    pts += [(-U_HALF, z1), (-REAR_X, z1)]
    out = []
    for p in pts:
        if not out or abs(out[-1][0] - p[0]) + abs(out[-1][1] - p[1]) > 1e-7:
            out.append((float(p[0]), float(p[1])))
    return out


def join(*parts):
    vs, fs, n = [], [], 0
    for v, f in parts:
        vs.append(v)
        fs.append(f + n)
        n += len(v)
    return np.vstack(vs), np.vstack(fs)


def rail():
    """Receiver frame."""
    return box(RAIL_X, RAIL_Z0, P_SCOPE[2], *RAIL_Y)


def sights():
    """C-Scope frame (origin at P-Scope)."""
    return join(extrude(u_profile(), *REAR_Y), box(POST_X, POST_Z[0], POST_Z[1], *POST_Y))


# ------------------------------------------------------------------ export --

def metal_uv():
    rel, key, tz, s = conduit_slim.ALL_PARTS["spine"]
    m = conduit_slim.Mesh(conduit_slim.source(rel).read_bytes())
    p = m.positions() * s
    p[:, 2] += tz
    i = int(np.argmin(np.linalg.norm(p - np.array([0.0, 0.12, 0.095]), axis=1)))
    u, v = m.uvs()[i]
    return float(u), float(v)


def write_glb(path, verts, faces, uv):
    import trimesh
    from PIL import Image

    gl = np.column_stack([verts[:, 0], verts[:, 2], -verts[:, 1]])   # glTF is Y-up
    mesh = trimesh.Trimesh(gl, faces, process=False)
    mesh.visual = trimesh.visual.TextureVisuals(uv=np.tile(np.array(uv), (len(verts), 1)),
                                                image=Image.new("RGB", (4, 4), (40, 42, 46)))
    path.parent.mkdir(parents=True, exist_ok=True)
    mesh.export(path)


def export(name, verts, faces, uv):
    glb = WORK / f"{name}.glb"
    write_glb(glb, verts, faces, uv)
    out = WORK / "out" / f"{name}.nif"
    done = subprocess.run(
        [sys.executable, str(sfpaths.SFMAG_TOOLS / "blender_runner.py"), "export-conduit-weapon",
         "--model", str(glb), "--output", str(out), "--piece", "focus", "--keep-transform",
         "--target-tris", "0", "--material", MATERIAL, "--smooth-angle", "20", "--weld", "0"],
        capture_output=True, text=True, check=False)
    if done.returncode or not out.is_file():
        print(done.stdout[-3000:], done.stderr[-2000:])
        raise SystemExit(f"Blender export of {name} failed")
    nif = NifFile(out.read_bytes())
    meshes = {}
    for rel in mesh_paths(nif):
        src = next((h for h in WORK.rglob(Path(rel).name) if h.parent.name == Path(rel).parent.name), None)
        if src is None:
            raise SystemExit(f"{name}: {rel} not found under {WORK}")
        meshes[rel] = src
    return nif, meshes


def geometry_blocks(nif):
    for i, (t, b) in enumerate(nif.blocks):
        if t == "BSGeometry":
            yield i, nif.strings[struct.unpack_from("<i", b, 0)[0]], b


def mesh_paths(nif, render_only=False):
    out = []
    for _, name, b in geometry_blocks(nif):
        if render_only and name.lower().startswith("collision"):
            continue
        out += [f"geometries/{a.decode()}/{c.decode()}.mesh"
                for a, c in re.findall(rb"([0-9a-f]{20})[^0-9a-f]([0-9a-f]{20})", bytes(b))]
    return out


def mesh_slots_at(b):
    (n,) = struct.unpack_from("<I", b, 4)
    return 8 + 4 * n + 8 + 52 + 4 + 40 + 12


def graft(nif, exported, verts, name):
    """Add exported's render geometry to nif as a new BSGeometry (geometry_0's material), identity transform."""
    src = next(b for _, n, b in geometry_blocks(exported) if not n.lower().startswith("collision"))
    _, _, geo = next(x for x in geometry_blocks(nif) if x[1] == "geometry_0")
    geo = bytearray(geo)
    if geo[mesh_slots_at(geo)] != 1 or src[mesh_slots_at(src)] != 1:
        raise SystemExit("unexpected BSGeometry layout")
    g = geo[:mesh_slots_at(geo)] + bytes(src[mesh_slots_at(src):])
    struct.pack_into("<i", g, 0, nif.string(name))
    (n,) = struct.unpack_from("<I", g, 4)
    o = 8 + 4 * n + 8
    struct.pack_into("<3f9ff", g, o, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1.0)
    lo, hi = verts.min(0), verts.max(0)
    c = (lo + hi) / 2
    struct.pack_into("<10f", g, o + 56, *c, float(np.linalg.norm(hi - c)), *c, *((hi - lo) / 2))
    root = Node.parse(nif.blocks[0][1])
    root.children.append(len(nif.blocks))
    nif.blocks.append(("BSGeometry", g))
    nif.blocks[0] = (nif.blocks[0][0], root.encode())


def read_parents(nif):
    """{name: [x, y, z]} of the model's BSConnectPoint::Parents."""
    b = next((bytes(b) for t, b in nif.blocks if t == "BSConnectPoint::Parents"), None)
    out = {}
    if b is None:
        return out
    (n,) = struct.unpack_from("<I", b, 4)
    o = 8
    for _ in range(n):
        for k in range(2):
            (ln,) = struct.unpack_from("<I", b, o)
            if k == 1:
                name = b[o + 4:o + 4 + ln].decode("latin1")
            o += 4 + ln
        out[name] = list(struct.unpack_from("<3f", b, o + 16))
        o += 32
    return out


# ------------------------------------------------------------------ archive --

T = []
for _n in range(256):
    _c = _n
    for _ in range(8):
        _c = (_c >> 1) ^ 0xEDB88320 if _c & 1 else _c >> 1
    T.append(_c)


def bhash(s: bytes) -> int:
    h = 0
    for ch in s:
        h = T[(h ^ ch) & 0xFF] ^ (h >> 8)
    return h


def ba2_rebuild(src: Path, replace: dict, add: dict) -> bytes:
    """GNRL v2/v3 archive with entries replaced and new ones added (stored, not packed)."""
    buf = src.read_bytes()
    if buf[:4] != b"BTDX" or buf[8:12] != b"GNRL":
        raise SystemExit(f"{src.name}: not a GNRL archive")
    ver, count = struct.unpack_from("<II", buf, 4)[0], struct.unpack_from("<I", buf, 12)[0]
    hsz = {2: 32, 3: 36}.get(ver, 24)
    names_at = struct.unpack_from("<Q", buf, 16)[0]
    names, p = [], names_at
    for _ in range(count):
        (ln,) = struct.unpack_from("<H", buf, p)
        names.append(buf[p + 2:p + 2 + ln])
        p += 2 + ln
    recs = [bytearray(buf[hsz + 36 * i:hsz + 36 * i + 36]) for i in range(count)]
    blobs = []
    for i, rec in enumerate(recs):
        off, packed, size = struct.unpack_from("<QII", rec, 16)
        blobs.append(buf[off:off + (packed or size)])
    key = {n.decode().lower().replace("\\", "/"): i for i, n in enumerate(names)}
    for k, data in replace.items():
        i = key[k]
        blobs[i] = data
        struct.pack_into("<II", recs[i], 24, 0, len(data))
    for k, data in add.items():
        if k in key:
            raise SystemExit(f"{k} is already in {src.name}")
        name = k.replace("/", "\\")
        d, _, fn = name.lower().rpartition("\\")
        stem, _, ext = fn.rpartition(".")
        rec = bytearray(recs[0])
        struct.pack_into("<I4sI", rec, 0, bhash(stem.encode()), ext.encode()[:4].ljust(4, b"\0"), bhash(d.encode()))
        struct.pack_into("<II", rec, 24, 0, len(data))
        recs.append(rec)
        blobs.append(data)
        names.append(name.encode())
    head = bytearray(buf[:hsz])
    off = hsz + 36 * len(recs)
    for rec, blob in zip(recs, blobs):
        struct.pack_into("<Q", rec, 16, off)
        off += len(blob)
    struct.pack_into("<IQ", head, 12, len(recs), off)
    table = b"".join(struct.pack("<H", len(n)) + n for n in names)
    return bytes(head) + b"".join(recs) + b"".join(blobs) + table


# ------------------------------------------------------------------ plugin --

def zs(text: str) -> bytes:
    return text.encode("utf-8") + b"\0"


def sub(tag: bytes, data: bytes) -> bytes:
    return tag + struct.pack("<H", len(data)) + data


def subs_of(body: bytes):
    o, out = 0, []
    while o < len(body):
        tag, ln = body[o:o + 4], struct.unpack_from("<H", body, o + 4)[0]
        out.append([tag, body[o + 6:o + 6 + ln]])
        o += 6 + ln
    return out


def encode(subs) -> bytes:
    return b"".join(sub(t, d) for t, d in subs)


def vanilla_record(form_id: int) -> tuple[bytes, bytes]:
    """(24-byte header, body) of a Starfield.esm record."""
    from sfplugin import iter_records

    sig = b"OMOD"
    for r in iter_records(sfpaths.DATA / "Starfield.esm", {sig}):
        if r.form_id == form_id:
            return r.version, r.payload
    raise SystemExit(f"{form_id:08X} not in Starfield.esm")


def plugin_patch(buf: bytes, ids: tuple[int, int]) -> tuple[bytes, list[str]]:
    import patch_record as pr

    omod_id, cobj_id = ids
    notes = []
    # The new OMOD: vanilla iron sights (attach ap_gun_Scope, ZoomData), our model/name/keyword.
    _, vbody = vanilla_record(VANILLA_IRONS)
    vs = dict((t, d) for t, d in subs_of(vbody))
    omod = encode([[b"EDID", zs(OMOD_EDID)], [b"FULL", zs(NAME)], [b"DESC", zs(DESC)],
                   [b"MODL", zs(SIGHTS_MODL)], [b"FLLD", vs[b"FLLD"]], [b"DATA", vs[b"DATA"]],
                   [b"MNAM", struct.pack("<I", MA_CONDUIT)], [b"FNAM", vs[b"FNAM"]]])
    if struct.unpack_from("<I", vs[b"DATA"], 43)[0] != AP_GUN_SCOPE:
        raise SystemExit("vanilla iron sights DATA layout changed (attach point not at +43)")
    holder = {}

    def edit(sig, fid, body):
        if sig == b"COBJ" and zs(RECIPE_TEMPLATE) in body[:64]:
            holder["cobj"] = body
        if sig == b"OMOD" and zs(OMOD_EDID) in body[:64]:
            raise SystemExit(f"{OMOD_EDID} is already in the plugin")
        if sig != b"WEAP" or zs("Arc_Weap_Conduit") not in body[:64]:
            return None
        ss = subs_of(body)
        for s in ss:
            if s[0] == b"APPR":
                ids_ = list(struct.unpack(f"<{len(s[1]) // 4}I", s[1]))
                if AP_GUN_SCOPE not in ids_:
                    s[1] += struct.pack("<I", AP_GUN_SCOPE)
                    notes.append("APPR + ap_gun_Scope")
            if s[0] == b"OBTS":
                d = bytearray(s[1])
                (n,) = struct.unpack_from("<I", d, 0)
                if len(d) != 18 + 7 * n:
                    raise SystemExit(f"OBTS layout not as expected ({len(d)} bytes for {n} parts)")
                d += struct.pack("<I", omod_id) + b"\0\0\x01"
                struct.pack_into("<I", d, 0, n + 1)
                s[1] = bytes(d)
                notes.append(f"OBTS + {OMOD_EDID}")
        return encode(ss), notes

    out, changed = pr.rewrite(buf, edit)
    if not changed:
        raise SystemExit("Arc_Weap_Conduit not found / not changed")
    if "cobj" not in holder:
        raise SystemExit(f"{RECIPE_TEMPLATE} not found")
    cs = subs_of(holder["cobj"])
    for s in cs:
        if s[0] == b"EDID":
            s[1] = zs(COBJ_EDID)
        elif s[0] == b"DESC":
            s[1] = zs(DESC)
        elif s[0] == b"CNAM":
            s[1] = struct.pack("<I", omod_id)
    cobj = encode(cs)
    # Record headers: copy the template's flags/version bytes.
    tmpl_head = holder_header(buf, RECIPE_TEMPLATE)
    new = {b"OMOD": rec_bytes(b"OMOD", omod_id, tmpl_head, omod),
           b"COBJ": rec_bytes(b"COBJ", cobj_id, tmpl_head, cobj)}
    out = append_to_groups(out, new)
    # TES4 HEDR: record count + 2, next object id past ours.
    o = 24
    while out[o:o + 4] != b"HEDR":
        o += 6 + struct.unpack_from("<H", out, o + 4)[0]
    ver, nrec, nxt = struct.unpack_from("<fII", out, o + 6)
    out = bytearray(out)
    struct.pack_into("<II", out, o + 10, nrec + 2, max(nxt, 0xFE000000 | (max(ids) + 1)))
    notes += [f"+ OMOD {omod_id:08X} {OMOD_EDID}", f"+ COBJ {cobj_id:08X} {COBJ_EDID}",
              f"HEDR records {nrec} -> {nrec + 2}"]
    return bytes(out), notes


def holder_header(buf: bytes, edid: str) -> bytes:
    i = buf.index(zs(edid))
    o = buf.rindex(b"COBJ", 0, i)
    return buf[o + 8:o + 24]   # flags, form id, version (form id replaced later)


def rec_bytes(sig, form_id, head16, body) -> bytes:
    h = bytearray(head16)
    struct.pack_into("<I", h, 0, 0)          # not compressed, no flags
    struct.pack_into("<I", h, 4, form_id)
    return sig + struct.pack("<I", len(body)) + bytes(h) + body


def append_to_groups(buf: bytes, new: dict) -> bytes:
    """Append each record to the end of its top-level group."""
    o = 24 + struct.unpack_from("<I", buf, 4)[0]
    out = [buf[:o]]
    seen = set()
    while o < len(buf):
        size = struct.unpack_from("<I", buf, o + 4)[0]
        label = buf[o + 8:o + 12]
        if buf[o:o + 4] == b"GRUP" and struct.unpack_from("<I", buf, o + 12)[0] == 0 and label in new:
            body = buf[o + 24:o + size] + new[label]
            out.append(b"GRUP" + struct.pack("<I", len(body) + 24) + buf[o + 8:o + 24] + body)
            seen.add(label)
        else:
            out.append(buf[o:o + size])
        o += size
    missing = set(new) - seen
    if missing:
        raise SystemExit(f"no top-level group for {missing}")
    return b"".join(out)


def free_ids(buf_path: Path, n: int) -> list[int]:
    from sfplugin import iter_records

    used = {r.form_id & 0xFFF for r in iter_records(buf_path)}
    free = [i for i in range(0x741, 0x1000) if i not in used]
    return [0xFE000000 | i for i in free[:n]]


# ------------------------------------------------------------------- main --

def build_meshes():
    uv = metal_uv()
    rv, rf = rail()
    sv, sf = sights()
    rail_nif, rail_meshes = export("scope_rail", rv, rf, uv)
    sight_nif, sight_meshes = export("iron_sights", sv, sf, uv)
    # Receiver: the uncut one + rail + P-Scope.
    src = JOB / "mesh_source" / "weap_conduit.nif"
    if not src.is_file():
        raise SystemExit(f"missing {src} (made by the first conduit_sight run from the installed archive)")
    recv = NifFile(src.read_bytes())
    if "IronSights" in recv.strings or "ScopeRail" in recv.strings:
        raise SystemExit("the source receiver NIF already has sights/rail")
    graft(recv, rail_nif, rv, "ScopeRail")
    points = read_parents(recv)
    points["P-Scope"] = list(P_SCOPE)
    kids = next((bytes(b) for t, b in recv.blocks if t == "BSConnectPoint::Children"), None)
    child = None
    if kids:
        (n,) = struct.unpack_from("<I", kids, 5)
        if n:
            (ln,) = struct.unpack_from("<I", kids, 9)
            child = kids[13:13 + ln].decode("latin1")
    set_sockets(recv, child, points)
    # Sights part: C-Scope, its own root name.
    set_sockets(sight_nif, "C-Scope", {})
    rename_root(sight_nif, "weap_conduit_sights")
    meshes = {}
    for rel, path in list(rail_meshes.items()) + list(sight_meshes.items()):
        if rel in mesh_paths(rail_nif, True) + mesh_paths(sight_nif, True):
            meshes[rel] = path
    return recv.encode(), sight_nif.encode(), meshes, child, points


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    ap.add_argument("--files", action="store_true")
    a = ap.parse_args()
    if a.files:
        print(ARCHIVE)
        print(PLUGIN)
        for rel in json.loads((WORK / "staged.json").read_text())["meshes"]:
            print(rel)
        return 0
    if not (a.plan or a.stage):
        ap.error("--plan, --stage or --files")
    plug = sfpaths.DATA / PLUGIN
    if (sfpaths.STAGE / PLUGIN).is_file() and (sfpaths.STAGE / PLUGIN).read_bytes() != plug.read_bytes():
        raise SystemExit(f"staged {PLUGIN} differs from the installed one (another change pending): not touching it")
    ids = free_ids(plug, 2)
    esm, notes = plugin_patch(plug.read_bytes(), (ids[0], ids[1]))
    print("plugin:", "; ".join(notes))
    recv, sights_nif, meshes, child, points = build_meshes()
    print(f"receiver: Children {child}, Parents {sorted(points)}; P-Scope {P_SCOPE}")
    print(f"meshes: {sorted(meshes)}")
    if not a.stage:
        return 0
    from nif_proxy import hide_proxy

    recv, _ = hide_proxy(recv)
    sights_nif, _ = hide_proxy(sights_nif)
    arch = ba2_rebuild(sfpaths.DATA / ARCHIVE, {RECEIVER_KEY: recv}, {SIGHTS_KEY: sights_nif})
    import ba2

    out_arch = sfpaths.STAGE / ARCHIVE
    out_arch.write_bytes(arch)
    idx = {x[1].lower().replace("\\", "/"): x for x in ba2.iter_names(out_arch)}
    assert ba2.extract_one(out_arch, *idx[RECEIVER_KEY][2:5]) == recv
    assert ba2.extract_one(out_arch, *idx[SIGHTS_KEY][2:5]) == sights_nif
    for rel, path in meshes.items():
        (sfpaths.STAGE / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, sfpaths.STAGE / rel)
    dest = sfpaths.STAGE / PLUGIN
    dest.write_bytes(esm)
    from pforge_gate import finish as _pforge_finish

    _pforge_finish(dest)
    (WORK / "staged.json").write_text(json.dumps({"meshes": sorted(meshes), "ids": [hex(i) for i in ids]}, indent=1))
    print(f"staged {ARCHIVE}, {PLUGIN} and {len(meshes)} mesh(es)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
