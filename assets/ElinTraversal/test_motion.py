"""Exercise the runtime checker with packaged idle rotations and negative controls."""
from pathlib import Path
from copy import deepcopy
import os,sys
os.environ['OPENBLAS_NUM_THREADS']='1'
from check_motion import check,required,bones
import numpy as np
from scipy.spatial.transform import Rotation
d=Path(__file__).resolve().parent
root=d.parents[2]
w=root/'Build/ElinTraversal'
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools')]
import anim_offsets_gen as off,ba2_pack as ba,kitten_gaits as g
files=dict(ba.read(w/('Pact/ElinSummons - Main.ba2' if '--pact' in sys.argv else 'ElinSummons - Main.ba2')))
def member(name):
    return next(v for k,v in files.items() if Path(k).name.lower()==name)
rig=w/'probe.rig'
rig.write_bytes(member('skeleton.rig'))
api=off.api()
samples=[]
for key in ['idle','ready_idle','relaxed_idle','relaxed_idle_flavor01','relaxed_idle_flavor02','relaxed_idle_flavor03','relaxed_idle_flavor04']:
    p=w/'probe.af'
    p.write_bytes(member(key+'.af'))
    _,tracks,n=g.read_clip(api,rig,p)
    ch={b.decode():dict(c['Rotation']) for b,_,c in tracks}
    rows=[]
    for f in (15,24,35,51):
        rows.append([dict(name=b,t=[0,0,1],s=1.,lr=Rotation.from_quat(ch[b][f]).as_matrix().T.ravel().tolist()) for b in sorted(bones)])
    samples.append(rows)
result=dict(status='pass',steps=[])
names=sorted(set(required.values()))
for label,name in required.items():
    j=names.index(name)
    probe=dict(form=j+1,base_edid='Arc_NPC_'+name,pos=[0,0,0],found=True,has_3d=True,
               leaves=[dict(name=name+'_Body',hidden=False,hidden_path=False,bound_r=1.3,bound_c=[0,0,1])],
               bones=samples[j%len(samples)][int(label.split()[-1])])
    result['steps'].append(dict(status='pass',name=label,data=dict(probe=probe)))
errors=check(result)
assert not errors,errors
for failure in ('frozen','missing','hidden','zero_scale','nan','form','duplicate','skew'):
    bad=deepcopy(result)
    rows=bad['steps']
    a=rows[0]['data']['probe']
    if failure=='frozen':
        for i,row in enumerate(rows[:4]):
            p=row['data']['probe']
            p['bones']=deepcopy(a['bones'])
            for b in p['bones']:b['t'][0]+=i*.25
    elif failure=='missing':rows.pop()
    elif failure=='hidden':a['leaves'][0]['hidden_path']=True
    elif failure=='zero_scale':a['bones'][0]['s']=0
    elif failure=='nan':a['bones'][0]['lr'][0]=float('nan')
    elif failure=='form':a['form']=9999
    elif failure=='duplicate':rows.append(rows[0])
    elif failure=='skew':a['bones'][0]['lr'][0]=4.
    assert check(bad),failure
print('Offline only: 7 decoded idle clips, synthetic probes, 8 rejected fault cases')

