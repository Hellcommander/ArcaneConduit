import math

def partition(o,duplicate):
    import bmesh
    # Starfield .mesh uses uint16 indices. UV and normal splits can produce
    # one vertex per corner. Keep faces intact and bound the worst case.
    limit=65535//3
    if len(o.data.loops)<=65535:
        return [o]
    assert all(f.loop_total==3 for f in o.data.polygons)
    import numpy as np
    centers=np.array([tuple(f.center) for f in o.data.polygons])
    order=np.argsort(centers[:,np.ptp(centers,axis=0).argmax()],kind='stable')
    chunks=np.array_split(order,math.ceil(len(order)/limit))
    parts=[o]+[duplicate(o,f'{o.name}_Part{i:02}') for i in range(1,len(chunks))]
    normals=[tuple(n.vector) for n in o.data.corner_normals]
    for part,ids in zip(parts,chunks):
        bm=bmesh.new()
        bm.from_mesh(part.data)
        corner=bm.loops.layers.int.new('source_corner')
        keep=set(ids.tolist())
        for f in bm.faces:
            for j,loop in enumerate(f.loops):
                loop[corner]=3*f.index+j
        bmesh.ops.delete(bm,geom=[f for f in bm.faces if f.index not in keep],context='FACES')
        original=[normals[loop[corner]] for f in bm.faces for loop in f.loops]
        bm.loops.layers.int.remove(corner)
        bm.to_mesh(part.data)
        bm.free()
        part.data.normals_split_custom_set(original)
        assert len(part.data.polygons)==len(ids) and len(part.data.loops)<=65535
    return parts


def verify_parts(skin,out,expected):
    import re,struct
    import numpy as np
    counts={}
    peak=0
    for tag,block in skin.blocks:
        if tag!='BSGeometry':continue
        label=skin.strings[struct.unpack_from('<i',block)[0]]
        path,=re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',block)
        raw=(out/'geometries'/(path.decode()+'.mesh')).read_bytes()
        version,n=struct.unpack_from('<II',raw)
        assert version==2 and n>0 and n%3==0
        vertices=struct.unpack_from('<I',raw,16+2*n)[0]
        indices=np.frombuffer(raw,'<u2',n,8)
        assert indices.max()<vertices<=65535,(label,vertices)
        assert label not in counts
        counts[label]=n
        peak=max(peak,vertices)
    front={k:v for k,v in counts.items() if k=='View_Front' or k.startswith('View_Front_Part')}
    inner={k.replace('View_Front_Inner','View_Front'):v for k,v in counts.items() if k.startswith('View_Front_Inner')}
    assert front==inner
    assert front
    for i,(section,triangles) in enumerate(expected.items()):
        exterior=sum(v for k,v in counts.items() if k.split('_Part')[0]==section)
        if not i:exterior+=sum(front.values())
        assert exterior==3*triangles,(section,exterior//3,triangles)
        print(section,triangles,'source triangles retained')
    print(len(counts),'shapes, peak vertices',peak)
