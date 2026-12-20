from pathlib import Path
import sys,os,struct,re,zipfile
os.environ['OPENBLAS_NUM_THREADS']='1'
root=Path(__file__).resolve().parents[3]
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools'),str(root/'SFMAG/tools/blender')]
import numpy as np, nif_collision as nc, ba2_pack as ba, kitten_gaits as g, anim_offsets_gen as off
from _robo_kitten_walk import rig_frames,rotation
w=root/'Build/FluxTraversal'
with zipfile.ZipFile(w/('FluxPact-MO2.zip' if '--pact' in sys.argv else 'FluxTraversal-MO2.zip')) as z:
    (w/'skin-audit.ba2').write_bytes(z.read('FluxSummons - Main.ba2'))
files={k.replace(chr(92),'/').lower():v for k,v in ba.read(w/'skin-audit.ba2')}
rig=w/'summon.rig'
api=off.api()
names,parents,bind,rest=rig_frames(api,rig)
bodies={Path(k).stem:v for k,v in files.items() if k.endswith('_body.nif')}
def skin(blob):
    n=nc.NifFile(blob)
    keys=dict(n.blocks)
    a=keys['SkinAttach']
    bones=re.findall(rb'[A-Za-z_]+',a)
    path='geometries/'+re.search(rb'[a-f0-9]{20}\\[a-f0-9]{20}',blob).group().decode().replace(chr(92),'/')+'.mesh'
    m=files[path]
    i=8+2*struct.unpack_from('<I',m,4)[0]
    scale,num,count=struct.unpack_from('<fII',m,i)
    xyz=np.frombuffer(m,'<i2',3*count,i+12).reshape(-1,3)*scale/32767.
    i+=12+6*count
    for _ in range(5):i+=4+struct.unpack_from('<I',m,i)[0]*4
    weights=np.frombuffer(m,'<u2',2*num*count,i+4).reshape(count,num,2)
    return bones,xyz,weights

import json,csv
from scipy.spatial.transform import Rotation
from scipy.spatial import ConvexHull
skeleton=nc.NifFile(next(v for k,v in files.items() if k.endswith('/skeleton.nif')))
node=skeleton.blocks[0][1]
orient=np.eye(4)
orient[:3,:3]=np.frombuffer(node,'<f4',9,28+4*struct.unpack_from('<I',node,4)[0]).reshape(3,3)
ci=names.index('COM')
bind[ci]=orient@bind[ci]
cloud={}
sole={}
for model,blob in bodies.items():
    bones,x,v=skin(blob)
    assert v.shape[1]==1 and np.all(v[:,0,1]==65535)
    data=dict(nc.NifFile(blob).blocks)['BSSkin::BoneData']
    rows=np.frombuffer(data,'<f4',offset=4).reshape(-1,17)
    for i,key in enumerate(bones):
        name=key.decode()
        inv=np.eye(4)
        inv[:3,:3]=rows[i,4:13].reshape(3,3)
        inv[:3,3]=rows[i,13:16]
        assert np.allclose(orient@rest[names.index(name)]@inv,np.eye(4),atol=.00001),(model,name)
        pts=x[v[:,0,0]==i]
        cloud.setdefault(name,[]).append(pts)
        if name.endswith('Foot'):sole[model,name]=pts[:,2].min()
assert len(bodies)==(16 if '--pact' in sys.argv else 12)
# All attachments are rigid, so the combined hull gives the exact minimum Z.
for name,parts in cloud.items():
    a=np.concatenate(parts)
    cloud[name]=a[ConvexHull(a).vertices]
def decode(k):
    af=w/'skin-audit.af'
    af.write_bytes(files['meshes/actors/fluxstonegolem/animations/'+k+'.af'])
    _,tr,n=g.read_clip(api,rig,af)
    channels={b.decode():c for b,_,c in tr}
    world=[]
    mats={}
    for i,name in enumerate(names):
        c=channels[name]
        m=np.tile(np.eye(4),(n+1,1,1))
        m[:,:3,:3]=Rotation.from_quat([q for _,q in c['Rotation']]).as_matrix()
        m[:,:3,3]=[p for _,p in c['Translation']]
        m=bind[i]@m
        if parents[i]>=0:m=world[parents[i]]@m
        world.append(m)
        if name in cloud:mats[name]=m@np.linalg.inv(orient@rest[i])
    return mats,world[names.index('Root')]
report=[]
preview={}
for r in json.loads((w/'comparison.json').read_text()):
    k=r['clip']
    mats,controller=decode(k)
    z={b:(mats[b][:,2,:3]@pts.T).min(axis=1)+mats[b][:,2,3] for b,pts in cloud.items()}
    worst=min(z,key=lambda b:z[b].min())
    feet=np.stack([z[b+'_Foot'] for b in 'LR'])
    slip=0
    for s in 'LR':
        m=mats[s+'_Foot']
        a=m[:,:3,:3]@(orient@rest[names.index(s+'_Foot')])[:3,3]+m[:,:3,3]
        down=z[s+'_Foot']<.0005
        if k in ('walkforward','walkbackward','jogforward','runforward'):
            mask=down[:-1]&down[1:]
            slip=max(slip,np.linalg.norm(np.diff(a,axis=0)[mask],axis=1).max(initial=0))
    report.append((k,worst,round(1000*z[worst].min(),2),round(1000*feet.min(),2),round(1000*feet.min(axis=0).max(),2),round(1000*slip,3)))
    if k in ('walkforward','runforward','meleeattack_claw01','idle','jumprunland','meleeattackpower_claw01'):
        preview[k]={b:(np.linalg.inv(controller)@m).round(7).tolist() for b,m in mats.items()}
with (w/'contact.csv').open('w',newline='') as f:
    writer=csv.writer(f)
    writer.writerow(['slot','lowest part','minimum mm','minimum sole mm','maximum gap under lower foot mm','max stance slip per frame mm'])
    writer.writerows(sorted(report))
(w/'skin-poses.json').write_text(json.dumps(preview))
print('Skins',len(bodies),'clips',len(report),'sole range mm',np.round([min(sole.values())*1000,max(sole.values())*1000],3))
print('Worst:',sorted(report,key=lambda row:row[2])[:10])
print('Gaits:',[r for r in report if r[0] in ('walkforward','walkbackward','jogforward','runforward')])

assert len(report)==102
assert min(r[2] for r in report)>=-1.0, "Skin penetrates ground by over 1 mm"
assert max(r[5] for r in report)<=1.0, "Stance foot slips over 1 mm per frame"

