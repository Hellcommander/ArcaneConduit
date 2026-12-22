"""Extract the moving triangles of the installed living ship render meshes."""
import base64
import json
import re
import struct
from pathlib import Path

import numpy as np
from designer_hulls import ACTOR_FRAME, bodies, families, nc, out
from growth import STAGE
from skeleton_loads import catalogue

data = STAGE.parents[1] / 'Data'


def word(buf, offset):
    return struct.unpack_from('<I', buf, offset)[0]


def encode(a, dtype):
    return base64.b64encode(a.astype(dtype).tobytes()).decode('ascii')


def moving_shapes(actor, joints, bindings=None):
    path = actor / 'Mesh' / (actor.name+'_Body') / (actor.name+'_Body.nif')
    nif = nc.NifFile(path.read_bytes())
    for kind, b in nif.blocks:
        if kind != 'BSGeometry':
            continue
        extra = [nif.blocks[word(b, 8+4*i)] for i in range(word(b, 4))]
        attach = next((buf for k, buf in extra if k == 'SkinAttach'), None)
        if not attach:
            continue
        off = 8
        palette = [0]
        names = []
        for _ in range(word(attach, 4)):
            size = word(attach, off)
            name = bytes(attach[off+4:off+4+size]).decode('latin1')
            names.append(name)
            if bindings is not None:
                joints.setdefault(name, len(joints)+1)
            palette.append(joints.get(name, 0))
            off += 4+size
        if bindings is not None:
            # The skin instance follows the sphere and AABB. Take inverse
            # binds from the actual shape, including non-limb influences.
            kind, inst = nif.blocks[word(b, 112+4*word(b, 4))]
            assert kind == 'BSSkin::Instance'
            kind, buf = nif.blocks[word(inst, 4)]
            assert kind == 'BSSkin::BoneData' and word(buf, 0) == len(names)
            for name, row in zip(names, np.frombuffer(buf, '<f4', offset=4).reshape(-1,17)):
                inv = row[4:13].reshape(3,3) @ ACTOR_FRAME.T * row[16]
                matrix = np.r_[inv.T.flatten(), row[13:16]]
                assert np.isfinite(matrix).all() and np.allclose(bindings.setdefault(name, matrix), matrix, atol=.0001)
        if not any(palette):
            continue
        key = re.search(rb'[0-9a-f]{20}\\[0-9a-f]{20}', b)[0].decode()
        mesh = data / 'geometries' / (key+'.mesh')
        vertices, faces = nc.read_mesh(mesh)
        buf = mesh.read_bytes()
        off = 8+faces.size*2
        width = word(buf, off+4)
        off += 12+6*len(vertices)
        # UV1, UV2, colours, normals and tangents.
        for _ in range(5):
            off += 4+4*word(buf, off)
        assert word(buf, off) == len(vertices)*width and 1 <= width <= 4
        pairs = np.frombuffer(buf, '<u2', len(vertices)*width*2, off+4).reshape(-1,width,2)
        ids = np.array(palette)[pairs[:,:,0]+1]
        weights = pairs[:,:,1]
        assert np.allclose(weights.sum(1),65535,atol=4)
        # Leave the non-moving portion at bind pose, including shared edges.
        skin = np.zeros((len(vertices),4,2),dtype=np.int32)
        skin[:,:width,0] = ids
        skin[:,:width,1] = weights
        active = ((ids>0)&(weights>0)).any(1)
        faces = faces[active[faces].any(1)]
        if len(faces):
            yield np.column_stack((vertices@ACTOR_FRAME.T, skin.reshape(-1,8))), faces


def export(actor, profile, complete=False):
    names = [] if complete else [j[0] for j in profile['joints']]
    joints = {name:i+1 for i,name in enumerate(names)}
    bindings = {} if complete else None
    vertices, faces, count = [], [], 0
    for v,t in moving_shapes(actor, joints, bindings):
        vertices.append(v)
        faces.append(t+count)
        count += len(v)
    t = np.concatenate(faces)
    # Weld only identical positions with identical weights across UV seams.
    v,remap = np.unique(np.concatenate(vertices)[t.ravel()],axis=0,return_inverse=True)
    t = remap.reshape(-1,3)
    xyz = v[:,:3]
    # Morton order keeps the bounds of each 64-face batch small.
    centers = xyz[t].mean(1)
    cell = ((centers-centers.min(0))/np.maximum(np.ptp(centers,axis=0),1e-6)*1023).astype(np.uint32)
    code = sum(((cell[:,j]>>i)&1)<<(3*i+j) for i in range(10) for j in range(3))
    t = t[np.argsort(code)]
    print(actor.name, len(v), len(t),flush=True)
    assert len(joints) <= 255
    return dict(names=list(joints),bind=encode(np.stack(list(bindings.values())), '<f4') if complete else None,xyz=encode(xyz,'<f4'),ids=encode(v[:,3::2],'u1'),
                weights=encode(v[:,4::2],'<u2'),wide=len(v)>65535,
                faces=encode(t,'<u4' if len(v)>65535 else '<u2'))


if __name__ == '__main__':
    rigs = json.loads(catalogue.read_text(encoding='utf8'))['skeletons']
    skins = {}
    for file in bodies():
        actor = data/file.parents[1].relative_to(STAGE)
        label = next(f for f in families if f.replace(' ','').endswith(actor.name[6:]))
        skins[label] = export(actor, rigs[label])
        skins[label]['complete'] = export(actor, rigs[label], True)
    assert set(skins)==set(families)
    out.with_name('motionSkin.js').write_text('// Generated by tools/living_ships/motion_skin.py\nglobalThis.motionSkins='+
        json.dumps(skins,separators=(',',':'))+';\n',encoding='utf8')
