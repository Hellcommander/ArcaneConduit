import os,sys,re,json,zipfile,struct,math,copy
from pathlib import Path
os.environ['OPENBLAS_NUM_THREADS']='1'
import numpy as np
from scipy.spatial.transform import Rotation as R
from xml.etree import ElementTree as ET
from beast_roster import beast_names
D=Path(__file__).resolve().parent
root=D.parents[2]
w=root/'Build/FluxConstruct'
out=w/'Sculpt'
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools'),str(root/'SFMAG/tools/blender')]
import ba2_pack as ba,anim_offsets_gen as off,kitten_gaits as g
from _robo_kitten_walk import rig_frames
main='FluxSummons - Main.ba2'
with zipfile.ZipFile(w/'FluxRebound-MO2.zip') as z: payload={k:z.read(k) for k in z.namelist()}
(out/'base.ba2').write_bytes(payload[main])
bank=dict(ba.read(out/'base.ba2'))
api=off.api()
rig=out/'summon.rig'
rig.write_bytes(next(v for k,v in bank.items() if k.lower().endswith('skeleton.rig')))
names,parents,bind,rest=rig_frames(api,rig)

basis={name:R.from_matrix((np.diag([-1,-1,1,1])@m)[:3,:3].copy()) for name,m in zip(names,rest)}
def gesture(k,f,n,events):
    def ease(a,b):
        x=min(1,max(0,(f-a)/max(1,b-a)))
        return x*x*(3-2*x)
    def wave(a,b,c):return ease(a,b)*(1-ease(b,c))
    t=2*math.pi*f/n
    sin,cos=math.sin,math.cos
    pose={}
    if k.startswith(('fire','melee')):
        cast=k.startswith('fire')
        h=events['WeaponFire' if cast else 'HitFrame']
        active='L' if 'left' in k or k.endswith(('02','mouth2')) else 'R'
        both=any(i in k for i in ['power','head','tail'])
        sign=1 if active=='R' else -1
        load=wave(0,h*.62,h)
        reach=wave(h-6,h,min(n,h+10))
        recoil=wave(h,min(h+5,n-1),n)
        pose['Spine']=[2*load+3*recoil,sign*2*load,sign*(4*load-3*recoil)]
        pose['Head']=[-3*load-5*recoil,0,-sign*4*load]
        for s,m in [('L',-1),('R',1)]:
            lead=both or s==active
            snap=wave(h-3,min(h+2,n-1),min(n,h+12))
            lag=wave(h,min(h+9,n-1),n)
            pose[s+'_Arm']=[-4*load+4*recoil,m*(5*load+3*lag),m*(3*load-4*recoil)] if lead else [-7*reach,m*5*load,0]
            pose[s+'_Forearm']=[(12*load+8*lag) if lead else 9*reach,0,m*3*lag]
            pose[s+'_Hand']=[(19 if cast else 12)*snap-9*load-6*lag if lead else -6*reach,m*6*recoil,m*(10 if cast else 5)*reach]
    elif k.startswith(('critical','stagger')):
        m=-1 if 'left' in k else 1
        j=wave(0,n*.19,n*.55)
        r=wave(n*.22,n*.48,n)
        pose['Head']=[-8*j+5*r,m*5*j,-m*6*r]
        for s,a in [('L',-1),('R',1)]:
            pose[s+'_Forearm']=[10*r,a*6*j,0]
            pose[s+'_Hand']=[-10*j+8*r,0,a*8*r]
    elif 'idle' in k:
        look=wave(n*.14,n*.33,n*.71)-.55*wave(n*.54,n*.73,n*.96)
        ready='ready' in k
        pose['Head']=[1.8*(1-cos(2*t)),3*look,(7 if ready else 12)*look]
        pose['Spine']=[1.4*sin(t),0,2*look]
        for s,m in [('L',-1),('R',1)]:
            pose[s+'_Arm']=[-1.7*sin(t),m*1.2*(1-cos(t)),0]
            pose[s+'_Forearm']=[2.4*sin(t)+m*3*look,0,0]
            pose[s+'_Hand']=[3*sin(2*t),m*4*look,0]
    else:
        gain=1 if 'walk' in k else 1.55
        pose['Head']=[1.4*sin(2*t),-1.3*sin(t),2.5*sin(t)]
        for s,m in [('L',-1),('R',1)]:
            lag=m*gain*(sin(t-.47)+sin(.47))
            pose[s+'_Forearm']=[4*lag+2*(1-cos(2*t)),0,0]
            pose[s+'_Hand']=[-5*lag,m*2*sin(2*t),2*lag]
    return pose
clips={}
for member in list(bank):
    if not member.endswith('.af'):continue
    k=Path(member).stem.lower()
    if not (k.startswith(('melee','fire','critical','stagger','ready_idle','relaxed_idle')) or k in ['idle','walkforward','walkbackward','jogforward','runforward']):continue
    p=out/Path(member).name
    p.write_bytes(bank[member])
    title,tracks,n=g.read_clip(api,rig,p)
    before=copy.deepcopy(tracks)
    events={}
    for e in ET.fromstring(bank[member+'x']).iter('event'):
        events.setdefault(e.findtext('name'),int(e.findtext('frame')))
    poses=[gesture(k,f,n,events) if 0<f<n else {} for f in range(n+1)]
    changed=set()
    for b,idx,ch in tracks:
        name=b.decode()
        if name not in poses[n//2]:continue
        changed.add(name)
        base=basis[name]
        for j,(f,q) in enumerate(ch['Rotation']):
            if not 0<f<n:continue
            delta=R.from_euler('xyz',poses[f][name],degrees=True)
            v=(base.inv()*delta*base*R.from_quat(q)).as_quat()
            ch['Rotation'][j]=(f,tuple(v if v@q>=0 else -v))
    assert changed
    g.write_clip(api,rig,p,title,tracks,n)
    _,decoded,last=g.read_clip(api,rig,p)
    assert last==n and len(decoded)==len(names)
    for (b,i,ch),(b2,i2,ch2) in zip(before,decoded):
        assert (b,i)==(b2,i2)
        for key,rows in ch.items():
            assert len(rows)==len(ch2[key])
            for (f,x),(f2,y) in zip(rows,ch2[key]):
                assert f==f2 and np.isfinite(y).all()
                if key=='Rotation':
                    if f in [0,n] or b.decode() not in changed:assert abs(np.dot(x,y))>.99998,(k,b,f)
                else:assert max(abs(a-c) for a,c in zip(x,y))<.0001,(k,b,key,f)
    assert bank[member]!=p.read_bytes()
    bank[member]=p.read_bytes()
    clips[k]=n
print('Clips',len(clips),flush=True)

import sf_mesh_weights as sw
stats={}
def geometry(raw):
    h,=re.findall(rb'[a-f0-9]{20}\\[a-f0-9]{20}',raw)
    return h,'geometries\\'+h.decode()+'.mesh'
for name in beast_names:
    k,=[a for a in bank if a.lower().endswith('\\'+name.lower()+'_body.nif')]
    raw=(out/k).read_bytes()
    assert b'BSSkin::Instance' in raw
    old,path=geometry(bank[k])
    key,=[a for a in bank if a.lower()==path]
    h,dest=geometry(raw)
    mesh=(out/dest).read_bytes()
    s=sw.check(mesh)
    nv=s['n_verts']
    ni=struct.unpack_from('<I',mesh,4)[0]
    assert ni%3==0 and np.frombuffer(mesh,'<u2',ni,8).max()<nv<65536
    weights=np.frombuffer(mesh,'<u2',s['n_weights']*2,s['weights_at']+4).reshape(nv,-1,2)[:,:,1]
    assert np.max(np.abs(weights.sum(1,dtype=int)-65535))<=3
    stats[name]=dict(vertices=nv,triangles=ni//3,blended=int(((weights>0).sum(1)>1).sum()))
    assert stats[name]['blended']>10000
    bank[k]=raw
    assert not any(old in v for a,v in bank.items() if a.lower().endswith('.nif'))
    del bank[key]
    assert dest not in map(str.lower,bank)
    bank[dest]=mesh
ba.write(list(bank.items()),out/main)
assert dict(ba.read(out/main))==bank
payload[main]=(out/main).read_bytes()
report=out/'sculpt_qa.json'
report.write_text(json.dumps(dict(meshes=stats,clips_last_frame=clips),indent=2))
print(stats,flush=True)
def save(kind,entries):
    path=w/('FluxSculpt-'+kind+'.zip')
    with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED) as z:
        for k,v in entries.items():z.writestr(k,v)
    with zipfile.ZipFile(path) as z:assert z.testzip() is None
    print(path,path.stat().st_size)
save('MO2',payload)
with zipfile.ZipFile(w/'FluxRebound-Source.zip') as z:
    src={k:z.read(k) for k in z.namelist()}
for p in [*D.glob('sculpt*.py'),D/'Sculpt.png',report,*out.glob('Flux*.blend'),*out.glob('Flux*.glb'),*(w/'Wisps'/(n+'_skin.json') for n in beast_names)]:
    src[p.relative_to(root).as_posix()]=p.read_bytes()
src['SCULPT.md']="""# Sculpt revision

Use FluxSculpt-MO2 as a replacement for Rebound. The three current editable beasts are in Build/FluxConstruct/Sculpt. Earlier Wisps files supply the recipes and detail parts. The beasts retain the shared Burrowback animations. The biped animation changes are applied once to the Rebound archive, preserving graph events and root motion.

Extract this source overlay at the Starfield project root. Keep Build/FluxConstruct/FluxRebound-MO2.zip as the input. With project tools, installed rig, scipy, scikit-image and trimesh available, run sculpt.py from ArcaneConduit/assets/ArcaneConstructs. Run sculpt_skin.py then sculpt_preview.py using the project's Blender configuration and -b --factory-startup -t 3 --python-exit-code 1 -P. Run sculpt_pack.py with Python. See sculpt_qa.json for mesh and clip counts.
"""
save('Source',src)
