"""Build shared Blender/game surface data with the installed twelve-seat whip rig."""
from pathlib import Path
import sys, json, struct, math, zlib
import numpy as np
import trimesh as tm
tools=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(tools/'d2_native'),str(tools)]
import meshes as m
import nif_collision as nc

out=tools.parents[1]/'Build/Aetherguard-Whip'
m.STAGE=out/'Data'
rel=Path('Meshes/ArcaneConduit/weap_magitech_whip.nif')
doc=nc.NifFile((m.ROOT/'Data'/rel).read_bytes())
root=nc.Node.parse(doc.blocks[0][1])
assert doc.strings[2:14]==[f'Seg_{i:02}' for i in range(12)] and len(root.children)==23
assert 'AW_Edge_01' not in doc.strings
surfaces=[]
def material(mat):
    stem='aw_whip_'+mat
    path='Materials\\ArcaneConduit\\'+stem+'.mat'
    dst=m.STAGE/path
    dst.parent.mkdir(exist_ok=True,parents=True)
    if dst.exists() and mat in built: return path
    source='conduit_v3_'+mat
    raw=(m.ROOT/'Data/Materials/ArcaneConduit'/(source+'.mat')).read_text(encoding='utf-8-sig')
    for index,obj in enumerate(json.loads(raw)['Objects']):
        key=obj.get('ID','')
        if key.startswith('res:'):
            raw=raw.replace(key,'res:%08X:'%zlib.crc32((stem+str(index)).encode())+key.split(':',2)[2])
    docmat=json.loads(raw.replace(source,stem))
    color={'crystal':(.56,.075,1),'energy':(.01,.85,1),'solid':(.63,.72,.88),'enamel':(.73,.58,.94),'smoked':(.065,.045,.095)}[mat]
    for obj in docmat['Objects']:
        for comp in obj.get('Components',[]):
            a=comp.get('Data',{})
            if 'FirstLayerTint' in a:
                a['FirstLayerTint']['Data']['Value']['Data'].update(dict(zip('xyz',map(str,color))))
    dst.write_text(json.dumps(docmat,indent=2))
    built.add(mat)
    return path
built=set()
def emit(kind,mat,*pieces):
    mesh=tm.util.concatenate(pieces)
    name=f'{kind}_{i:02}' if kind=='Seg' else f'AW_{kind}_{i:02}'
    v=np.array(mesh.vertices)*.001
    faces=np.array(mesh.faces)
    if kind in ('Edge','Point','Hook') or (kind=='Core' and i):
        # Preserve the planar crystal facets and blade bevels on export.
        n=np.repeat(mesh.face_normals,3,axis=0)
        v=v[faces.ravel()]
        faces=np.arange(len(v)).reshape(-1,3)
    else:
        n=np.array(mesh.vertex_normals)
    t=m.unit(np.cross(np.eye(3)[np.argmin(abs(n),axis=1)],n))
    uv=np.column_stack((np.arctan2(v[:,2],v[:,0])/(2*np.pi)+.5,v[:,1]*5+.5))
    key,bounds,count,num=m.export_geo((v,uv,n,np.c_[t,np.full(len(v),3)]),faces)
    geom=bytearray(doc.blocks[2+i][1])
    if kind=='Seg':
        g=2+i; s=16+2*i
    else:
        g=len(doc.blocks); s=g+1
        doc.blocks.extend([('BSGeometry',geom),('BSLightingShaderProperty',b''),('NiIntegerExtraData',b'')])
        root.children.append(g)
    path=material(mat)
    struct.pack_into('<I',geom,0,doc.string(name))
    struct.pack_into('<I',geom,8,s+1)
    struct.pack_into('<I',geom,120,s)
    struct.pack_into('<3f',geom,20,*(center if kind!='Link' else (center[0],center[1]-.046,center[2])))
    if kind in ('Edge','Point','Hook'): struct.pack_into('<f',geom,68,.0001)
    struct.pack_into('<10f',geom,76,*bounds)
    struct.pack_into('<II',geom,129,count,num)
    geom[145:186]=key.encode()
    doc.blocks[g]=('BSGeometry',geom)
    doc.blocks[s]=('BSLightingShaderProperty',struct.pack('<IIi',doc.string(path),0,-1))
    doc.blocks[s+1]=('NiIntegerExtraData',struct.pack('<II',doc.string('MaterialID'),m.material_links.material_id(path)))
    surfaces.append(dict(name=name,kind=kind,index=i,material=mat,vertices=v.round(7).tolist(),faces=faces.tolist(),center=center))
# Source of truth is the keyed Blender mesh. The original rig supplies only
# seat transforms and physical attachments. Every render surface is replaced.
rows=json.loads((out/'designer-surfaces.json').read_text())
assert len(rows)==59 and len({x['name'] for x in rows})==59
for row in rows:
    i=row['index']
    center=struct.unpack_from('<3f',doc.blocks[39+i][1],16) if i else (0,0,0)
    assert np.allclose(row['center'],center)
    authored=tm.Trimesh(np.asarray(row['vertices'])*1000,row['faces'],process=False)
    assert authored.is_watertight and authored.is_winding_consistent, row['name']
    emit(row['kind'],row['material'],authored)
    assert surfaces[-1]['name']==row['name']
# A persistent empty sibling, outside the solver's twelve physical seats.
# sgoKeep prevents model optimisation from discarding the casting socket.
keep=len(doc.blocks)
token=doc.string('sgoKeep')
doc.blocks.append(('NiStringExtraData',struct.pack('<II',token,token)))
socket=bytearray(nc.IDENTITY_NODE[:60])
tip=next(row for row in rows if row['name']=='Seg_11')
exit_at=np.asarray(tip['center'])+[0,.074,0]
struct.pack_into('<3f',socket,8,*exit_at)
root.children.append(len(doc.blocks))
doc.blocks.append(('NiNode',struct.pack('<IIi',doc.string('ProjectileNode'),1,keep)+socket+struct.pack('<iI',-1,0)))
doc.blocks[0]=('NiNode',root.encode())
data=doc.encode()
assert nc.NifFile(data).encode()==data
target=m.STAGE/rel
target.parent.mkdir(exist_ok=True,parents=True)
target.write_bytes(data)
(out/'surfaces.json').write_text(json.dumps(surfaces,separators=(',',':')))
print(len(surfaces),'surfaces',sum(len(x['faces']) for x in surfaces),'triangles')
