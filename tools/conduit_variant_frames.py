"""Build an offline overlay from the current installation. No live writes."""
import hashlib
from pathlib import Path
import re
import struct
import sys

import numpy as np

root = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(root/'PluginForge'), str(root/'ArcaneConduit/assets/spell_meshes/original_jobs')]
from pforge.container import Plugin, Record
from pforge.validate import validate
from conduit_records import defaults, _ids
from nif_collision import NifFile, Node, IDENTITY_NODE, read_mesh
import ba2_pack

data = root/'Data'
out = root/'Build/VariantCheck/repair/Data'
compact = root/'Build/Weave/Compact/package/Data'
geo = re.compile(rb'[0-9a-f]{20}\\[0-9a-f]{20}')
models = Path('Meshes/ArcaneConduit')
changed = {}


def emit(rel, raw):
    path = out/rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(raw)
    changed[rel.as_posix().lower()] = raw


def name(doc, i):
    return doc.strings[struct.unpack_from('<i', doc.blocks[i][1])[0]]


def put(doc, i, node):
    doc.blocks[i] = ('NiNode', node.encode())


def move(node, xyz):
    node.middle = node.middle[:8]+struct.pack('<3f', *xyz)+node.middle[20:]


def dedicated(key):
    doc = NifFile((data/models/'weap_conduit.nif').read_bytes())
    def node(i):
        return Node.parse(doc.blocks[i][1])
    top = node(0)
    children = {name(doc, i): i for i in top.children if i >= 0}
    group = 'ArcKit_'+key
    marker, frame, kit = [children[k] for k in ('ProjectileNode', 'ArcStock_frame', group)]
    top.children = [marker, frame, kit]
    put(doc, 0, top)
    anchor = node(frame)
    anchor.children = []
    put(doc, frame, anchor)
    body = node(kit)
    body.middle = body.middle[:4]+bytes([body.middle[4] & 254])+body.middle[5:]
    put(doc, kit, body)
    exit_points = []
    def visit(i, offset):
        if doc.blocks[i][0] != 'NiNode':
            return
        n = node(i)
        xyz = offset+struct.unpack_from('<3f', n.middle, 8)
        if name(doc, i) == group+'_ProjectileNode':
            exit_points.append(xyz)
            return
        for j in n.children:
            if j >= 0:
                visit(j, xyz)
    visit(kit, np.zeros(3))
    tip, = exit_points
    assert .1 < tip[1] < 1
    m = node(marker)
    move(m, tip)
    put(doc, marker, m)
    raw = doc.encode()
    check = NifFile(raw)
    assert Node.parse(check.blocks[0][1]).children == [marker, frame, kit]
    assert not Node.parse(check.blocks[frame][1]).children
    assert not Node.parse(check.blocks[kit][1]).middle[4] & 1
    print(group, 'exit mm', np.round(1000*tip, 2))
    rel = models/('weap_conduit_'+key+'.nif')
    emit(rel, raw)
    return str(rel.relative_to('Meshes')).encode()+b'\0'


def grip(block, axis):
    # Preserve link pitch, pivot, collision seats and UV seams. Regenerate
    # meshlets, normals, tangents and bounds after the radial fit.
    from base import convert
    block = bytearray(block)
    assert geo.fullmatch(block[145:186])
    src = data/'Geometries'/(block[145:186].decode()+'.mesh')
    v, faces = read_mesh(src)
    v = v.astype(float)
    raw = src.read_bytes()
    off = 20+2*faces.size+6*len(v)
    attrs = []
    for count in (len(v), 0, 0, len(v), len(v)):
        assert struct.unpack_from('<I', raw, off)[0] == count
        attrs.append(np.frombuffer(raw, '<u4', count, off+4))
        off += 4+4*count
    uv = attrs[0].view('<f2').reshape(-1, 2).astype(float)
    n, t = [((a[:, None] >> np.arange(0, 30, 10)) & 1023)/511.5-1 for a in attrs[3:]]
    radius = np.linalg.norm(np.delete(v, axis, axis=1), axis=1).max()
    assert .025 < radius < .12
    scale = np.full(3, .021/radius)
    scale[axis] = 1.
    v *= scale
    n /= scale
    n /= np.linalg.norm(n, axis=1)[:, None]
    t *= scale
    t /= np.linalg.norm(t, axis=1)[:, None]
    key = hashlib.sha256(raw+scale.tobytes()).hexdigest()
    key = key[:20]+'\\'+key[20:40]
    rel = Path('Geometries')/(key+'.mesh')
    path = out/rel
    path.parent.mkdir(exist_ok=True, parents=True)
    info = convert(path, v, faces, uv, n, np.c_[t, attrs[4] >> 30])
    assert info.ok and info.triangle_count == len(faces) and info.vertex_count == len(v)
    pts, idx = read_mesh(path)
    assert idx.max() < len(pts)
    lo, hi = pts.min(0), pts.max(0)
    assert max(abs(hi-v.max(0)).max(), abs(lo-v.min(0)).max()) < .0001
    center = (lo+hi)*.5
    r = np.linalg.norm(pts-center, axis=1).max()+.0005
    struct.pack_into('<10f', block, 76, *center, r, *center, *((hi-lo)*.5+.0002))
    block[145:186] = key.encode()
    emit(rel, path.read_bytes())
    print('grip diameter mm', round(radius*2000, 2), '-> 42')
    return block


def hardware():
    for stem in ('launcher', 'chain', 'flail', 'rope', 'nunchaku', 'whip'):
        rel = models/('weap_magitech_'+stem+'.nif')
        doc = NifFile((data/rel).read_bytes())
        if stem == 'launcher':
            # The actual backstrap sits at Y -300, Z -90 mm. Keep every
            # slab coaxial and bring that point onto the native P-Grip.
            scale = .67
            shift = np.array([0., .300, .090])*scale
            top = Node.parse(doc.blocks[0][1])
            for i in top.children:
                kind, b = doc.blocks[i]
                assert kind == 'BSGeometry'
                off = 16+4*struct.unpack_from('<I', b, 4)[0]
                assert struct.unpack_from('<f', b, off+48)[0] == 1.
                struct.pack_into('<3f', b, off, *(shift+np.array(struct.unpack_from('<3f', b, off))*scale))
                struct.pack_into('<f', b, off+48, scale)
            marker = Node(struct.pack('<i', doc.string('ProjectileNode')), [], IDENTITY_NODE, -1, [])
            move(marker, shift+np.array([0., .35, .092])*scale)
            top.children.append(len(doc.blocks))
            doc.blocks.append(('NiNode', marker.encode()))
            put(doc, 0, top)
        else:
            i, = [i for i, (k, _) in enumerate(doc.blocks) if k == 'BSGeometry' and name(doc, i) == 'Seg_00']
            doc.blocks[i] = ('BSGeometry', grip(doc.blocks[i][1], 0 if stem in ('rope', 'nunchaku') else 1))
        raw = doc.encode()
        assert NifFile(raw).encode() == raw
        emit(rel, raw)


def plugin():
    src = data/'ArcaneConduit.esm'
    p = Plugin.load(src)
    assert p.to_bytes() == src.read_bytes()
    old = {r.formid: r.to_bytes() for r in p.records()}
    w = p.by_edid('Arc_Weap_Conduit')
    adds = {}
    for fid, key in enumerate(('Launcher', 'Forearm', 'SMG', 'Bow'), 0x7B4):
        assert p.own(fid) not in old
        raw = bytearray(w.to_bytes())
        struct.pack_into('<I', raw, 12, p.own(fid))
        r = Record.from_raw(bytes(raw))
        edid = 'Arc_Weap_Conduit'+key
        r.set(b'EDID', edid.encode()+b'\0')
        r.set(b'FULL', ('Arcane Conduit '+key).encode()+b'\0')
        model = dedicated(key.lower())
        for field in (b'MODL', b'MOD4'):
            r.set(field, model)
        r.set(b'OBTS', defaults({}))
        r.set(b'APPR', _ids([0x329abc, 0x329abd, 0x3197c9, 0x3197e8]))
        r.set(b'OBND', struct.pack('<6f', -.35, -.85, -.95, .35, .85, .95))
        p.top(b'WEAP').children.append(r)
        adds[edid] = p.own(fid)
    p.structure_changed = True
    art = Plugin.load(compact/src.name)
    touched = set()
    for item in ('Wand', 'Staff', 'Orb', 'Device'):
        edid = 'Arc_Weap_Magitech'+item
        r, ref = p.by_edid(edid), art.by_edid(edid)
        for field in (b'MODL', b'MOD4', b'OBTS', b'APPR', b'OBND'):
            r.set(field, ref.get(field))
        touched.add(r.formid)
        rel = Path('Meshes')/r.get(b'MODL')[:-1].decode()
        raw = (compact/rel).read_bytes()
        emit(rel, raw)
        for path in geo.findall(raw):
            g = Path('Geometries')/(path.decode()+'.mesh')
            emit(g, (compact/g).read_bytes())
    dest = out/src.name
    p.save(dest)
    q = Plugin.load(dest)
    for edid, fid in adds.items():
        r = q.by_edid(edid)
        assert r.formid == fid and r.get(b'KWDA') == w.get(b'KWDA')
        assert r.get(b'MODL') == r.get(b'MOD4')
    current = {r.formid:r.to_bytes() for r in q.records()}
    assert current.keys()-old.keys() == set(adds.values())
    assert {i for i in old if old[i] != current[i]} == touched
    errors, warnings = validate(dest)
    print('ESM', len(current), 'records, 4 added, 4 model updates, errors', len(errors), 'warnings', len(warnings))
    assert not errors and not warnings, (errors[:3], warnings[:3])


def archive():
    src = data/'ArcaneConduit - Main.ba2'
    def key(s):
        return s.replace('\\', '/').lower()
    entries = ba2_pack.read(src)
    base = {key(k):v for k,v in entries}
    assert len(base) == len(entries)
    for k, v in changed.items():
        if k.endswith('.nif'):
            for path in geo.findall(v):
                g = Path('Geometries')/(path.decode()+'.mesh')
                assert g.as_posix().lower() in changed or g.as_posix().lower() in base or (data/g).is_file(), g
    result = [(k, changed.get(key(k), v)) for k,v in entries]
    result.extend((k, v) for k,v in changed.items() if k not in base)
    ba2_pack.write(result, out/src.name)
    assert {key(k):v for k,v in ba2_pack.read(out/src.name)} == base | changed
    print('BA2 verified', len(result), 'entries, overlay', len(changed))


if __name__ == '__main__':
    plugin()
    hardware()
    archive()

