"""Organize the Shark armor model without changing any render buffers."""
import struct
from growth import nc


def skin_materials(nif, repair=False):
    # The exporter can share a Blender material between duplicated panels.
    # Resolve both the shader and MaterialID from the final NIF, by shape.
    records = {}
    for kind, block in nif.blocks:
        if kind != 'BSGeometry':
            continue
        index, count, extra = struct.unpack_from('<III', block)
        if count != 2:
            continue
        inner = nif.strings[index] == 'Cabin_Deck' or nif.strings[index].startswith('View_Front_Inner')
        # An unbonded actor must spawn with its exterior visible. Native
        # camera handling switches these flags while a pilot is aboard.
        flag = 12+4*count
        if repair:
            block[flag] = (block[flag] & ~1) | int(inner)
        elif bool(block[flag] & 1) != inner:
            raise ValueError('Wrong default visibility on '+nif.strings[index])
        shader = struct.unpack_from('<I', block, 116+4*count)[0]
        records[nif.strings[index]] = (nif.blocks[shader][1], nif.blocks[extra][1])
    def material(name):
        shader, extra = records[name]
        return bytes(shader[:4]), bytes(extra[4:8])
    skin = material('Cabin_Deck')
    film = material('View_Front_Inner')
    for pair, suffix in [(skin, 'hull_scSpaceShark.mat'), (film, 'SharkFilm.mat')]:
        if not nif.strings[struct.unpack('<I', pair[0])[0]].endswith(suffix):
            raise ValueError('Missing Shark material '+suffix)
    for name, (shader, extra) in records.items():
        target = film if name.startswith('View_Front_Inner') else skin
        if repair:
            shader[:4], extra[4:8] = target
        elif material(name) != target:
            raise ValueError('Wrong exterior or window material on '+name)


def validate_actor(data):
    """Reject flattened or incomplete exports before replacing a working archive."""
    nif = nc.NifFile(data)
    skin_materials(nif)
    root = nc.Node.parse(nif.blocks[0][1])

    def name(i):
        return nif.strings[struct.unpack_from('<I', nif.blocks[i][1])[0]]

    def check_shape(i, skinned):
        kind, block = nif.blocks[i]
        if kind != 'BSGeometry':
            raise ValueError(f'Expected geometry at block {i}')
        count = struct.unpack_from('<I', block, 4)[0]
        instance = struct.unpack_from('<i', block, 112+4*count)[0]
        if skinned:
            if instance < 0 or nif.blocks[instance][0] != 'BSSkin::Instance':
                raise ValueError(f'{name(i)} missing skin instance')
        elif instance != -1:
            raise ValueError(f'{name(i)} should be rigid')

    if len(root.children) != 14 or name(root.children[-1]) != 'Living_Tether':
        raise ValueError('Expected 13 skinned sections and a separate Living_Tether node. Run stage_shark_skin.py')
    *parts, holder = root.children
    expected = ['LivingShark_Body'] + [f'LivingShark_Body_Part{i:02}' for i in range(1,4)]
    if list(map(name, parts[:4])) != expected:
        raise ValueError('The four exterior sections must lead the Shark model')
    cabin = {'Cabin_Deck', 'KittenPod_Membrane', 'Pads', 'Pod_Cradle', 'Pod_Cushion',
             'View_Front', 'View_Front_Part01', 'View_Front_Inner', 'View_Front_Inner_Part01'}
    if set(map(name, parts[4:])) != cabin:
        raise ValueError('Missing or duplicate Shark cabin, pod or window section')
    for i in parts:
        check_shape(i, True)
    group = nc.Node.parse(nif.blocks[holder][1])
    if group.middle != nc.IDENTITY_NODE[:60] or sorted(map(name, group.children)) != [f'Cord_{i:02}' for i in range(24)]:
        raise ValueError('Expected 24 independent cord segments in the actor frame')
    for i in group.children:
        check_shape(i, False)
    if set(parts + group.children) != {i for i,(kind,_) in enumerate(nif.blocks) if kind == 'BSGeometry'}:
        raise ValueError('Unattached Shark geometry')


def actor_model(data):
    nif = nc.NifFile(data)
    skin_materials(nif, repair=True)
    root = nc.Node.parse(nif.blocks[0][1])
    skin, cord = [], []
    for i in root.children:
        kind, block = nif.blocks[i]
        name = nif.strings[struct.unpack_from('<I', block)[0]]
        if kind == 'NiNode' and name == 'Living_Tether':
            result = nif.encode()
            validate_actor(result)
            return result
        assert kind == 'BSGeometry'
        extras = struct.unpack_from('<I', block, 4)[0]
        instance = struct.unpack_from('<i', block, 112+4*extras)[0]
        if name.startswith('Cord_'):
            assert instance == -1
            cord.append(i)
        else:
            assert instance >= 0 and nif.blocks[instance][0] == 'BSSkin::Instance'
            skin.append((name, i))
    assert len(cord) == 24 and any(name == 'LivingShark_Body' for name, _ in skin)
    # Lead with the exterior skin. Keep the independent tether pieces under
    # one identity transform so the native driver retains all 24 local frames.
    skin.sort(key=lambda pair: (0, pair[0]) if pair[0].startswith('LivingShark_Body') else (1, ''))
    holder = nc.Node(struct.pack('<I', nif.string('Living_Tether')), [],
                     nc.IDENTITY_NODE[:60], -1, cord)
    root.children = [i for _, i in skin] + [len(nif.blocks)]
    nif.blocks.append(('NiNode', holder.encode()))
    nif.blocks[0] = ('NiNode', root.encode())
    result = nif.encode()
    validate_actor(result)
    return result


def recess_pads(model, source):
    """Fit the nine skinned collars just inside the actual ventral skin."""
    import re
    import numpy as np
    triangles = []
    for kind, block in model.blocks:
        if kind != 'BSGeometry':
            continue
        name = model.strings[struct.unpack_from('<I', block)[0]]
        if not (name.startswith('LivingShark_Body') or name in ('Pads','View_Front','View_Front_Part01')):
            continue
        key = re.search(rb'[0-9a-f]{20}\\[0-9a-f]{20}', block)[0].decode()
        path = source/'geometries'/(key+'.mesh')
        vertices, faces = nc.read_mesh(path)
        if name == 'Pads':
            pads, original, caps = vertices, path, faces
        else:
            triangles.append(vertices[faces])
    assert pads.shape == (9*112, 3)
    hull = np.concatenate(triangles)
    def cross(a,b):
        return a[:,0]*b[:,1]-a[:,1]*b[:,0]
    for index, ring in enumerate(np.split(pads,9)):
        centre = ring.mean(0)
        # Keep each mounting centre. Shorten wide flanges so cap triangles
        # cannot bridge a large change in curvature.
        ring[:,:2] = centre[:2]+(ring[:,:2]-centre[:2])*.30
        lo, hi = ring[:,:2].min(0), ring[:,:2].max(0)
        nearby = hull[((hull[:,:,:2].max(1)>=lo)&(hull[:,:,:2].min(1)<=hi)).all(1)]
        a,b,c = nearby.transpose(1,0,2)
        u,w = b-a,c-a
        det = cross(u,w)
        depths = (ring[:,2]-ring[:,2].min())/np.ptp(ring[:,2])
        def surface(point):
            d = point-a
            with np.errstate(divide='ignore',invalid='ignore'):
                r,s = cross(d,w)/det,cross(u,d)/det
                hits = (r>=0)&(s>=0)&(r+s<=1)&(abs(det)>1.e-10)
            z = np.sort(a[hits,2]+r[hits]*u[hits,2]+s[hits]*w[hits,2])
            if len(z)<2 or abs(z[0]-centre[2])>1.0:
                raise ValueError(f'Cannot fit pad at {point}, intersections {z}')
            return z[0]
        for point,depth in zip(ring,depths):
            point[2] = surface(point)+.035+.025*depth
        # The cap spans the curved skin. Sample the faces and edges too,
        # then move the entire collar inward to give the worst point 1 cm.
        faces = caps[caps[:,0]//112==index]
        assert len(faces)==220 and (faces//112==index).all()
        tri = pads[faces]
        samples = np.vstack((tri.mean(1), ((tri+np.roll(tri,1,axis=1))/2).reshape(-1,3)))
        lift = max(0.,max(surface(q)+.01-q[2] for q in samples))
        if lift>.12:
            raise ValueError(f'Excessive lift on pad {index}: {lift}')
        ring[:,2] += lift
    # Only packed positions change. Keep weights, topology and UVs.
    buf=bytearray(original.read_bytes())
    off=8+2*struct.unpack_from('<I',buf,4)[0]
    scale=struct.unpack_from('<f',buf,off)[0]
    assert np.max(np.abs(pads))<=scale
    np.frombuffer(buf,'<i2',pads.size,off+12)[:] = np.rint(pads.ravel()*32767/scale)
    return original.relative_to(source), bytes(buf)
