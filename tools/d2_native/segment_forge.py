"""Stage fitted hardware on existing Magi-Tech and Chain NIFs. Never edits Data."""
from pathlib import Path
import struct
import numpy as np
import meshes as m
from chain_forge import X, Y, Z, components, fittings

FILES = ['weap_magitech_'+k for k in ('chain','flail','rope','whip','nunchaku','launcher')]
FILES += ['proj_magitech_shell','proj_hostofchains','fx_hostofchains','fx_chain_link',
          'fx_chain_span','fx_end_hook','fx_flail_core','fx_anchor_swing']


def read_geometry(block):
    path = m.ROOT/'Data/Geometries'/(block[145:186].decode()+'.mesh')
    v, f = m.read_mesh(path)
    data = path.read_bytes()
    offset = 20+2*f.size+6*len(v)
    attrs = []
    for count in (len(v),0,0,len(v),len(v)):
        assert struct.unpack_from('<I',data,offset)[0]==count
        offset += 4
        attrs.append(np.frombuffer(data,'<u4',count,offset))
        offset += 4*count
    uv = attrs[0].view('<f2').reshape(-1,2).astype(float)
    n,t = [((a[:,None]>>np.arange(0,30,10))&1023)/511.5-1 for a in attrs[3:]]
    return v,uv,n,np.c_[t,attrs[4]>>30],f


def frame(v):
    # Positive determinant for both frames so face winding survives the fit.
    axes = np.linalg.svd(v-v.mean(0), full_matrices=False)[2]
    axes[2] = np.cross(axes[0],axes[1])
    return axes


def link_template():
    p, = (m.D/'BarbarianChainMagic/hd').rglob('chm_lash_lod0.model')
    src = m.load_model(p,'vfx')
    fs = components(src)[11]
    assert len(fs)==480
    ix,idx = np.unique(fs.ravel(),return_inverse=True)
    v,uv,n,t = [a[ix] for a in src[:4]]
    axes = frame(v)
    v = v@axes.T
    v -= (v.min(0)+v.max(0))*.5
    return v,uv,n@axes.T,np.c_[t[:,:3]@axes.T,t[:,3]],idx.reshape(-1,3)


def open_eye(link):
    # Thin the wall without splitting coincident hard edges or UV islands.
    v,uv,n,t,f = link
    points, inv = np.unique(v.round(7),axis=0,return_inverse=True)
    normal = np.zeros_like(points)
    np.add.at(normal,inv.ravel(),n)
    carved = v - .0076*m.unit(normal)[inv.ravel()]
    return carved,uv,n,t,f


def fit(link, center, axes, size):
    v,uv,n,t,f = link
    scale = size/np.ptp(v,0)
    return (v*scale@axes+center,uv,m.unit(n/scale@axes),
            np.c_[m.unit(t[:,:3]*scale@axes),t[:,3]],f)


def merge(chunks):
    offsets = np.cumsum([0]+[len(c[0]) for c in chunks])
    return (*[np.vstack(col) for col in list(zip(*chunks))[:4]],
            np.vstack([c[4]+off for c,off in zip(chunks,offsets)]))


def forge(stem,node,source,link):
    chunks = [source]
    def add(v,uv,n,t,f):
        chunks.append((v/1000,uv,n,np.c_[t,np.full(len(t),3)],f))
    turn,band,orbit = fittings(add)
    v = source[0]
    c = (v.min(0)+v.max(0))*500
    kind = stem.split('_')[-1]
    if kind=='chain':
        if node=='Seg_00':
            band([0,-478,0],Y,47,28)
        elif node=='Seg_02':
            # End the fixed socket before the first moving eye.
            v[:,1] = -.25 + (v[:,1]+.25)*.52
            source[2][:] = m.unit(source[2]/[1,.52,1])
            source[3][:,:3] = m.unit(source[3][:,:3]*[1,.52,1])
            band([0,-207,0],Y,48,43)
            turn([0,-192,0],Y,[(-12,31),(4,36),(14,31),(21,17),(21,6),(-12,6)])
            chunks.append(fit(open_eye(link),[0,-.172,0],np.array([Y,X,-Z]),[.145,.086,.018]))
        elif node!='Seg_01':
            # One complete detachable link per body. Adjacent eyes interleave.
            i = int(node[-2:])-3
            axes = np.array([Y,X,-Z] if i%2 else [Y,Z,X])
            chunks = [fit(open_eye(link),[0,-.060+i*.119,0],axes,[.164,.091,.019])]
            if i==4:
                for sign in [-1,1]:
                    band([0,416,sign*33],Y,16,33,12)
    elif kind=='flail':
        if node=='Seg_00':
            band([0,-391,0],Y,65,42,16)
            band([0,-245,0],Y,60,34,16)
        elif node=='Seg_Head':
            band([0,298,0],Y,135,64,32)
            orbit([0,343,0],Y,121,8)
    elif kind=='nunchaku':
        if node=='Joint_00':
            band([0,0,0],Z,16,31,12)
        else:
            for offset in (-69,69):
                band(c+X*offset,X,30,21,16)
    elif kind=='rope':
        if node=='Seg_00':
            band([-482,0,0],X,80,42,16)
        if node=='Seg_02':
            band([-238,0,0],X,75,38,16)
        if node=='Seg_09':
            band([473,0,0],X,83,51,16)
    elif kind=='whip':
        i = int(node[-2:])
        if i in (0,2,4,6,8,10):
            radius = [99,87,72,56,36,19][i//2]
            band(c,Y,radius,radius*.51,16)
        if i==11:
            turn(c,Y,[(-19,6),(-15,10),(-9,11),(41,2),(41,1),(-19,2)],10)
    elif kind=='launcher':
        if node=='Seg_Muzzle':
            for y,r,l in [(206,66,24),(319,76,41)]:
                band([0,y,94],Y,r,l,24)
    elif kind=='shell':
        band(c,Z,{'Seg_Base':46,'Seg_Chamber':45,'Seg_Nose':43}[node],
             12 if node=='Seg_Nose' else 20,20)
    elif kind=='hostofchains' and node.startswith('Chain_'):
        axes = frame(v)
        chunks = [fit(link,c*.001,axes,np.ptp(v@axes.T,0))]
    elif stem=='fx_chain_link' and node=='Link':
        chunks = [fit(link,[0,0,0],np.array([Z,X,Y]),[.160,.096,.022])]
    elif stem=='fx_flail_core' and node=='TetherEye':
        chunks = [fit(link,c*.001,np.array([Z,X,Y]),[.106,.104,.024])]
    elif stem=='fx_flail_core' and node=='Core':
        band([1,0,-28],Z,215,84,32)
    elif stem=='fx_anchor_swing' and node=='Flukes':
        band([0,0,-261],Z,77,87,16)
        band([0,0,-664],Z,84,87,16)
    elif stem=='fx_end_hook' and node=='Hook':
        band([0,0,-57],Z,22,27,16)
    return merge(chunks) if len(chunks)>1 else chunks[0]


def kind_has_overlay(stem):
    return stem in ('fx_chain_span','fx_chain_link','fx_end_hook','fx_flail_core','fx_anchor_swing')


def write_overlay(stem,bodies):
    rows = []
    for i,node in enumerate(bodies):
        hp = {'Core':48,'TetherEye':25,'Compress_Arcs':16,'Eye':26,'Hook':22,
              'Glow':10,'Flukes':38,'Link':24,'Keepers':12}.get(node,24-i)
        group = 'links' if 'chain' in stem else 'hull'
        energy = node in ('Glow','Compress_Arcs')
        row = dict(id=stem+'_'+node.lower(),node=node,group=group,hp=hp,
                   mat='plasma' if energy else 'iron',crack=.5,impulse=1.6,
                   **{'break':'hide' if energy else 'detach'})
        if not energy:
            row.update(weak='acid',resist='iron')
        if node=='Compress_Arcs':
            row.update(compress=.12)
        rows.append(row)
    (m.STAGE/m.SEG).mkdir(exist_ok=True,parents=True)
    m.dump(m.STAGE/m.SEG/(stem+'.flp.json'),dict(segments=rows))


def build(out):
    m.STAGE = out/'Data'
    link = link_template()
    for stem in FILES:
        rel = Path('Meshes/ArcaneConduit')/(stem+'.nif')
        # Preserve the original as a stable donor across rebuilds.
        donor = out/'donors'/rel
        donor.parent.mkdir(parents=True,exist_ok=True)
        if not donor.exists():
            donor.write_bytes((m.ROOT/'Data'/rel).read_bytes())
        raw = donor.read_bytes()
        doc = m.NifFile(raw)
        assert doc.encode()==raw
        bodies = {doc.strings[struct.unpack_from('<I',b)[0]]:b for k,b in doc.blocks
                  if k=='BSGeometry'}
        original = {name:read_geometry(b) for name,b in bodies.items()
                    if not name.startswith('collision_')}
        if stem=='weap_magitech_flail':
            # Source head is on the handle end. Turn the entire assembly,
            # preserving grip socket, segment order, and the four original cuts.
            keys = ['Seg_00','Seg_01','Seg_02','Seg_Head']
            original = dict(zip(keys,[original[k] for k in reversed(keys)]))
            for v,uv,n,t,f in original.values():
                for a in (v,n,t):
                    a[:,:2] *= -1
        if stem=='fx_chain_span':
            # Keep the original first child name for callers that address it directly.
            root = doc.blocks[0][1]
            children = [1]
            assert len(root)==84 and len(doc.blocks)==5
            original = {}
            for i in range(8):
                key = f'Chain_{i:02}' if i else 'geometry_0'
                if i:
                    index = len(doc.blocks)
                    children.append(index)
                    b = bytearray(bodies['geometry_0'])
                    struct.pack_into('<I',b,0,len(doc.strings))
                    doc.strings.append(key)
                    struct.pack_into('<I',b,8,index+2)
                    struct.pack_into('<I',b,120,index+1)
                    doc.blocks.extend([('BSGeometry',b),doc.blocks[3],doc.blocks[4]])
                    bodies[key] = b
                axes = np.array([Z,X,Y] if i%2 else [Z,Y,-X])
                original[key] = fit(open_eye(link),[0,0,(i-3.5)*.118],axes,[.158,.100,.018])
            root[76:] = struct.pack('<9I',8,*children)
        if stem.startswith('fx_') and kind_has_overlay(stem):
            write_overlay(stem, bodies)
        for name,src in original.items():
            arr = forge(stem,name,src,link)
            if arr is src and stem not in ('weap_magitech_flail','fx_chain_span'):
                continue
            key,bounds,indices,vertices = m.export_geo(arr,arr[-1])
            block = bodies[name]
            struct.pack_into('<10f',block,76,*bounds)
            struct.pack_into('<II',block,129,indices,vertices)
            block[145:186] = key.encode()
        new = doc.encode()
        assert new!=raw and m.NifFile(new).strings==doc.strings
        (m.STAGE/rel).parent.mkdir(exist_ok=True,parents=True)
        (m.STAGE/rel).write_bytes(new)


if __name__=='__main__':
    build(m.ROOT/'Build/ChainMagic/Forge')

