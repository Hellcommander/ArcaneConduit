"""Bake the HD skewer and owned-game knife silhouettes as hollow spell carriers."""
from pathlib import Path
import sys, re, json, struct, hashlib
import numpy as np
from scipy import ndimage as nd
import trimesh
sys.path.insert(0,str(Path(__file__).parent/'d2_native'))
import meshes as m
from nif_collision import ba2
ROOT=m.ROOT
OUT=ROOT/'Build/D2KnifeArts/Voxel/Data'
m.STAGE=OUT
STEMS=('arborondagger','barrowknife','combatknife','painblade','tanto')
MATERIAL=r'Materials\ArcaneConduit\conduit_v3_energy.mat'


def sources():
    # Use the first (highest detail) mesh of each BSGeometry.
    archives=sorted((ROOT/'Data').glob('Starfield - Meshes*.ba2'))
    nifs={}
    for arc in archives:
        for _,name,*addr in ba2.iter_names(arc,tuple('meshes/weapons/'+k+'/' for k in STEMS)):
            key=Path(name).stem.lower()
            if key in STEMS and name.endswith('.nif'):
                nifs[key]=m.NifFile(ba2.extract_one(arc,*addr))
    links={}
    for key in STEMS:
        links[key]=['geometries/'+re.search(rb'[0-9a-f]{20}\\[0-9a-f]{20}',b)[0].decode().replace('\\','/')+'.mesh'
                    for t,b in nifs[key].blocks if 'Geometry' in str(t)]
    paths=tuple(k for row in links.values() for k in row)
    raw={}
    for arc in archives:
        for _,name,*addr in ba2.iter_names(arc,paths):
            raw[name]=ba2.extract_one(arc,*addr)
    for key,files in links.items():
        chunks=[]
        for file in files:
            buf=raw[file]
            num=struct.unpack_from('<I',buf,4)[0]
            f=np.frombuffer(buf,'<u2',num,8).astype(int).reshape(-1,3)
            scale,_,n=struct.unpack_from('<fII',buf,8+num*2)
            v=np.frombuffer(buf,'<i2',n*3,20+num*2).reshape(-1,3)*(scale/32767.)
            chunks.append(trimesh.Trimesh(v,f,process=False))
        yield key,trimesh.util.concatenate(chunks)
    src=m.D/'AssassinKnifeArts/hd'
    v,_,_,_,f=m.load_model(next(src.rglob('akn_knife_skewer_lod0.model')),'vfx')
    yield 'skewer',trimesh.Trimesh(v[:,[0,2,1]]*[1,-1,1],f,process=False)


def volume(mesh):
    # Preserve the blade silhouette. Give its thin edge a minimum wall and
    # core thickness, then discard disconnected specks and trapped cavities.
    mesh.apply_translation(-mesh.bounds.mean(0))
    mesh.apply_scale(84/mesh.extents[2])
    grid=mesh.voxelized(1.).matrix
    solid=np.pad(grid,4)
    solid=nd.binary_fill_holes(nd.binary_closing(solid))
    solid=nd.binary_dilation(solid,structure=np.ones((5,1,1),bool))
    solid=nd.binary_fill_holes(solid)
    def largest(a):
        labels,n=nd.label(a)
        assert n>0
        return labels==(np.argmax(np.bincount(labels.ravel())[1:])+1)
    solid=largest(solid)
    core=largest(nd.binary_erosion(solid))
    shell=solid & ~core
    assert core.sum()>50 and not (nd.binary_propagation(np.pad(np.ones((1,1,1),bool),
        [(0,n-1) for n in shell.shape]),mask=~shell)&core).any()
    return shell,core


def surface(region,occupied):
    # Emit exposed square faces only. Inner wall faces point into the cavity.
    arrays=[[],[],[],[]]
    for axis in range(3):
        for sign in (-1,1):
            where=region & ~np.roll(occupied,-sign,axis)
            cells=np.argwhere(where)
            if not len(cells):continue
            normal=np.eye(3)[axis]*sign
            u=np.eye(3)[(axis+1)%3]
            v=np.cross(normal,u)
            corners=np.array([-u-v,u-v,u+v,-u+v])*.5+normal*.5
            coords=(cells[:,None,:]+corners-(np.array(region.shape)-1)*.5)*(.82/84)
            arrays[0].append(coords.reshape(-1,3))
            arrays[1].append(np.tile([[0,0],[1,0],[1,1],[0,1]],(len(cells),1)))
            arrays[2].append(np.tile(normal,(len(cells)*4,1)))
            arrays[3].append(np.tile(np.r_[u,3.],(len(cells)*4,1)))
    arrays=[np.vstack(a) for a in arrays]
    f=(np.arange(len(arrays[0])//4)[:,None]*4+[0,1,2,0,2,3]).reshape(-1,3)
    return arrays,f


def bake(key,mesh):
    shell,core=volume(mesh)
    stem='voxel_'+key
    nif=m.NifFile(m.TEMPLATE)
    node,geo,bsx,shader,extra=nif.blocks
    nif.strings[3]=MATERIAL
    mid=m.material_links.material_id(MATERIAL)
    nif.blocks=[node,bsx]
    nodes=[]; segments=[]
    def add(name,region,mask,hidden=False):
        arr,f=surface(region,mask)
        path,bounds,ni,nv=m.export_geo(arr,f)
        i=len(nif.blocks);nodes.append(i)
        b=bytearray(geo[1])
        struct.pack_into('<I',b,0,len(nif.strings));nif.strings.append(name)
        struct.pack_into('<I',b,8,i+2)
        struct.pack_into('<10f',b,76,*bounds)
        struct.pack_into('<I',b,120,i+1)
        struct.pack_into('<II',b,129,ni,nv)
        b[145:186]=path.encode()
        if hidden:b[m._av_header(b)[1]]|=1
        nif.blocks.extend([(geo[0],b),shader,(extra[0],struct.pack('<II',4,mid))])
        r=dict(id=stem+'_'+name.lower(),node=name,group='hull',mat='plasma',hp=8,impulse=2.5)
        r['break']='detach'
        if name=='Core':r.update(hp=24,crack=.55,drip=.75,absorb='plasma',reveal='Internal_Plasma')
        if name=='Swell_Ring':r.update(group='ring',swell=.26,axis='all',absorb='plasma')
        if hidden:r.update(group='core',hidden=1,compress=.3,**{'break':'hide'})
        segments.append(r)
    z=np.indices(shell.shape)[2]
    cuts=np.quantile(z[shell],[.20,.36,.44,.63,.83])
    part=np.digitize(z,cuts)
    for j,name in enumerate(['Shell_00','Core','Swell_Ring','Shell_01','Shell_02','Shell_03']):
        add(name,shell & (part==j),shell)
    add('Internal_Plasma',core,core,True)
    root=bytearray(node[1][:76])
    struct.pack_into('<I',root,8,1)
    root+=struct.pack('<I',len(nodes))+struct.pack('<%dI'%len(nodes),*nodes)
    nif.blocks[0]=(node[0],root)
    raw=nif.encode()
    assert m.NifFile(raw).encode()==raw
    dest=OUT/'Meshes/ArcaneConduit'/f'{stem}.nif'
    dest.parent.mkdir(parents=True,exist_ok=True)
    dest.write_bytes(raw)
    folder=OUT/m.SEG
    folder.mkdir(parents=True,exist_ok=True)
    m.dump(folder/(stem+'.flp.json'),dict(segments=segments))
    return dict(weapon=key,wall=int(shell.sum()),cavity=int(core.sum()),nodes=[r['node'] for r in segments],
                sha256=hashlib.sha256(raw).hexdigest())


if __name__=='__main__':
    rows=[]
    for k,mesh in sources():
        r=bake(k,mesh)
        rows.append(r)
        print(k,r['wall'],r['cavity'],flush=True)
    out=m.AC/'assets/voxel_knives'
    out.mkdir(exist_ok=True)
    m.dump(out/'manifest.json',rows)
